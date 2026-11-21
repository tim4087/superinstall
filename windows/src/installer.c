// installer.c — универсальный установщик.
// Один exe: запустил → окно с галочками → кнопка «Установить».
#include "common.h"
#include <process.h>

// ---------------- состояние ----------------

typedef struct {
    wchar_t name[128];
    wchar_t exe[MAX_PATH];   // относительный путь главного exe
    wchar_t version[64];
    wchar_t publisher[128];
    wchar_t slug[128];
} AppInfo;

static AppInfo g_app;
static Payload g_pay;
static int     g_pay_ok;
static wchar_t g_self[MAX_PATH];

static HWND g_hwnd, g_lblTitle, g_lblSub, g_lblPath;
static HWND g_edit, g_btnBrowse, g_chkDesktop, g_chkStart, g_chkRun;
static HWND g_btnInstall, g_progress, g_status;
static HFONT g_fTitle, g_fSub, g_fMain, g_fBtn;
static int   g_installing;   // идёт установка
static int   g_installed;    // завершена
static int   g_silent;
static wchar_t g_dir[MAX_PATH * 2];

#define IDC_EDIT      100
#define IDC_BROWSE    101
#define IDC_CHK_DESK  102
#define IDC_CHK_START 103
#define IDC_INSTALL   104
#define IDC_CHK_RUN   107

// ---------------- вспомогательное ----------------

static wchar_t *fmt_err(const wchar_t *msg, const wchar_t *arg)
{
    wchar_t buf[1024];
    swprintf_s(buf, _countof(buf), msg, arg ? arg : L"");
    return dup_w(buf);
}

static void set_percent(int pct)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (g_hwnd) PostMessage(g_hwnd, WM_APP_PROGRESS, (WPARAM)pct, 0);
}

// ---------------- установка ----------------

typedef struct {
    int         desktop, startmenu;
    const wchar_t *dir;
    uint64_t    total, done;
} InstallCtx;

// копирует запись payload в файл, обновляя прогресс
static wchar_t *extract_entry(InstallCtx *c, int idx, const wchar_t *dest)
{
    FILE *src = payload_open_entry(&g_pay, idx);
    if (!src) return fmt_err(L"Не удалось прочитать данные внутри установщика.", NULL);

    wchar_t dir[MAX_PATH];
    wcscpy_s(dir, _countof(dir), dest);
    wchar_t *sl = wcsrchr(dir, L'\\');
    if (sl) {
        *sl = 0;
        if (!mkdir_p_w(dir)) { fclose(src); return fmt_err(L"Не удалось создать папку:\n%s", dir); }
    }

    FILE *dst = _wfopen(dest, L"wb");
    if (!dst) { fclose(src); return fmt_err(L"Не удалось создать файл:\n%s", dest); }

    char buf[1 << 20];
    uint64_t remain = g_pay.entries[idx].size;
    while (remain) {
        size_t chunk = remain > sizeof(buf) ? sizeof(buf) : (size_t)remain;
        size_t got = fread(buf, 1, chunk, src);
        if (got == 0 || fwrite(buf, 1, got, dst) != got) {
            fclose(src); fclose(dst);
            return fmt_err(L"Ошибка записи файла:\n%s", dest);
        }
        remain -= got;
        c->done += got;
        if (c->total) set_percent((int)(c->done * 100 / c->total));
    }
    fclose(src); fclose(dst);
    return NULL;
}

// копирует entry в массив байтов (для manifest/manager)
static char *read_entry_bytes(int idx, uint64_t *out_size)
{
    FILE *src = payload_open_entry(&g_pay, idx);
    if (!src) return NULL;
    uint64_t n = g_pay.entries[idx].size;
    char *buf = (char*)malloc((size_t)n + 1);
    if (!buf) { fclose(src); return NULL; }
    if (n && fread(buf, 1, (size_t)n, src) != n) { free(buf); fclose(src); return NULL; }
    buf[n] = 0;
    fclose(src);
    if (out_size) *out_size = n;
    return buf;
}

static wchar_t *install_manager(InstallCtx *c)
{
    int mi = payload_find(&g_pay, "__manager.exe");
    if (mi < 0) return NULL; // менеджер не вложен — не страшно

    wchar_t mdir[MAX_PATH * 2], mexe[MAX_PATH * 2];
    manager_dir_w(mdir, _countof(mdir));
    manager_exe_w(mexe, _countof(mexe));
    if (!mkdir_p_w(mdir)) return fmt_err(L"Не удалось создать папку менеджера:\n%s", mdir);

    uint64_t n;
    char *bytes = read_entry_bytes(mi, &n);
    if (!bytes) return fmt_err(L"Не удалось прочитать встроенный менеджер программ.", NULL);
    int ok = write_file_w(mexe, bytes, (size_t)n);
    free(bytes);
    if (!ok) return fmt_err(L"Не удалось записать менеджер:\n%s", mexe);

    c->done += n / 2; if (c->total) set_percent((int)(c->done * 100 / c->total));

    // ярлык менеджера в «Пуск» (перезаписывается = автообновление)
    wchar_t sm[MAX_PATH];
    if (get_known_dir(CSIDL_PROGRAMS, sm)) {
        wchar_t lnk[MAX_PATH * 2];
        swprintf_s(lnk, _countof(lnk), L"%s\\Менеджер программ.lnk", sm);
        create_shortcut(mexe, L"", lnk, L"Менеджер установленных программ");
    }
    return NULL;
}

static wchar_t *do_install(const wchar_t *dir, int desktop, int startmenu)
{
    InstallCtx c;
    memset(&c, 0, sizeof(c));
    c.desktop = desktop;
    c.startmenu = startmenu;
    c.total = payload_sum_bytes(&g_pay);
    if (!c.total) c.total = 1;

    wchar_t *err;

    // 1. файлы программы
    if (g_hwnd) PostMessage(g_hwnd, WM_APP_PHASE, 0, PH_FILES);
    if (!mkdir_p_w(dir)) return fmt_err(L"Не удалось создать папку установки:\n%s", dir);
    for (uint32_t i = 0; i < g_pay.count; i++) {
        const char *nm = g_pay.entries[i].name;
        if (!strcmp(nm, "manifest.ini") || !strcmp(nm, "__manager.exe")) continue;
        wchar_t rel[MAX_PATH];
        u8_to_w(nm, rel, MAX_PATH);
        for (wchar_t *p = rel; *p; p++) if (*p == L'/') *p = L'\\';
        wchar_t dest[MAX_PATH * 2];
        swprintf_s(dest, _countof(dest), L"%s\\%s", dir, rel);
        err = extract_entry(&c, (int)i, dest);
        if (err) return err;
    }

    // маркер для безопасного удаления
    wchar_t marker[MAX_PATH * 2];
    swprintf_s(marker, _countof(marker), L"%s\\%s", dir, MARKER_FILE);
    write_file_w(marker, "SuperInstall", 12);

    // 2. менеджер
    if (g_hwnd) PostMessage(g_hwnd, WM_APP_PHASE, 0, PH_MANAGER);
    err = install_manager(&c);
    if (err) return err;

    // 3. ярлыки
    if (g_hwnd) PostMessage(g_hwnd, WM_APP_PHASE, 0, PH_SHORTCUTS);
    wchar_t exeAbs[MAX_PATH * 2];
    exeAbs[0] = 0;
    if (g_app.exe[0]) {
        swprintf_s(exeAbs, _countof(exeAbs), L"%s\\%s", dir, g_app.exe);
        wchar_t desk[MAX_PATH], smenu[MAX_PATH];
        if (desktop && get_known_dir(CSIDL_DESKTOPDIRECTORY, desk)) {
            wchar_t lnk[MAX_PATH * 2];
            swprintf_s(lnk, _countof(lnk), L"%s\\%s.lnk", desk, g_app.name);
            create_shortcut(exeAbs, L"", lnk, g_app.name);
        }
        if (startmenu && get_known_dir(CSIDL_PROGRAMS, smenu)) {
            wchar_t lnk[MAX_PATH * 2];
            swprintf_s(lnk, _countof(lnk), L"%s\\%s.lnk", smenu, g_app.name);
            create_shortcut(exeAbs, L"", lnk, g_app.name);
        }
    }

    // 4. реестр
    if (g_hwnd) PostMessage(g_hwnd, WM_APP_PHASE, 0, PH_REGISTRY);
    wchar_t key[MAX_PATH * 2], date[32];
    swprintf_s(key, _countof(key), L"%s\\%s", REG_PROGRAMS, g_app.slug);
    get_date_str(date, _countof(date));
    reg_set_sz (HKEY_CURRENT_USER, key, L"Name",            g_app.name);
    reg_set_sz (HKEY_CURRENT_USER, key, L"Version",         g_app.version);
    reg_set_sz (HKEY_CURRENT_USER, key, L"Publisher",       g_app.publisher);
    reg_set_sz (HKEY_CURRENT_USER, key, L"InstallPath",     dir);
    reg_set_sz (HKEY_CURRENT_USER, key, L"ExeFile",         g_app.exe);
    reg_set_dword(HKEY_CURRENT_USER, key, L"DesktopShortcut",  desktop ? 1 : 0);
    reg_set_dword(HKEY_CURRENT_USER, key, L"StartMenuShortcut", startmenu ? 1 : 0);
    reg_set_sz (HKEY_CURRENT_USER, key, L"InstallDate",     date);

    // запись в «Параметры → Приложения» Windows
    wchar_t mexe[MAX_PATH * 2], unkargs[256], arpkey[MAX_PATH * 2];
    manager_exe_w(mexe, _countof(mexe));
    swprintf_s(unkargs, _countof(unkargs), L"--uninstall %s", g_app.slug);
    swprintf_s(arpkey, _countof(arpkey), L"%s\\%s", REG_ARP, g_app.slug);
    reg_set_sz (HKEY_CURRENT_USER, arpkey, L"DisplayName", g_app.name);
    reg_set_sz (HKEY_CURRENT_USER, arpkey, L"DisplayVersion", g_app.version);
    reg_set_sz (HKEY_CURRENT_USER, arpkey, L"Publisher",   g_app.publisher);
    reg_set_sz (HKEY_CURRENT_USER, arpkey, L"InstallLocation", dir);
    reg_set_sz (HKEY_CURRENT_USER, arpkey, L"InstallDate", date);
    reg_set_dword(HKEY_CURRENT_USER, arpkey, L"EstimatedSize", (DWORD)(c.total / 1024));
    wchar_t unstr[MAX_PATH * 4];
    swprintf_s(unstr, _countof(unstr), L"\"%s\" %s", mexe, unkargs);
    reg_set_sz (HKEY_CURRENT_USER, arpkey, L"UninstallString", unstr);
    swprintf_s(unstr, _countof(unstr), L"\"%s\" %s --silent", mexe, unkargs);
    reg_set_sz (HKEY_CURRENT_USER, arpkey, L"QuietUninstallString", unstr);

    set_percent(100);
    return NULL;
}

// ---------------- поток установки ----------------

typedef struct { wchar_t dir[MAX_PATH * 2]; int desktop, startmenu; } Job;

static unsigned __stdcall install_thread(void *param)
{
    Job *j = (Job*)param;
    wchar_t *err = do_install(j->dir, j->desktop, j->startmenu);
    if (g_hwnd)
        PostMessage(g_hwnd, WM_APP_DONE, err ? 0 : 1, (LPARAM)err);
    else
        free(err);
    free(j);
    return 0;
}

static int start_install(const wchar_t *dir, int desktop, int startmenu)
{
    Job *j = (Job*)malloc(sizeof(Job));
    if (!j) return 0;
    wcscpy_s(j->dir, _countof(j->dir), dir);
    j->desktop = desktop;
    j->startmenu = startmenu;
    HANDLE th = (HANDLE)_beginthreadex(NULL, 0, install_thread, j, 0, NULL);
    if (!th) { free(j); return 0; }
    CloseHandle(th);
    return 1;
}

// ---------------- GUI ----------------

static void enable_controls(int enable)
{
    EnableWindow(g_edit, enable);
    EnableWindow(g_btnBrowse, enable);
    EnableWindow(g_chkDesktop, enable);
    EnableWindow(g_chkStart, enable);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_BROWSE: {
            BROWSEINFOW bi;
            memset(&bi, 0, sizeof(bi));
            bi.hwndOwner = hwnd;
            bi.lpszTitle = L"Выберите папку для установки";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t p[MAX_PATH];
                if (SHGetPathFromIDListW(pidl, p)) {
                    // убираем возможный хвост с именем программы
                    wchar_t cur[MAX_PATH * 2];
                    GetWindowTextW(g_edit, cur, _countof(cur));
                    // если текущий путь заканчивается на имя программы — отрезаем
                    size_t nl = wcslen(g_app.name);
                    if (nl && cur[0]) {
                        size_t cl = wcslen(cur);
                        if (cl > nl && _wcsicmp(cur + cl - nl, g_app.name) == 0 &&
                            (cl - nl >= 1) && cur[cl - nl - 1] == L'\\')
                            cur[cl - nl - 1] = 0;
                    }
                    wchar_t nd[MAX_PATH * 2];
                    swprintf_s(nd, _countof(nd), L"%s\\%s", p, g_app.name);
                    SetWindowTextW(g_edit, nd);
                }
                CoTaskMemFree(pidl);
            }
            break;
        }
        case IDC_INSTALL:
            if (g_installed) { // кнопка «Готово»
                if (g_app.exe[0] && SendMessageW(g_chkRun, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                    wchar_t dir[MAX_PATH * 2], exe[MAX_PATH * 2];
                    GetWindowTextW(g_edit, dir, _countof(dir));
                    swprintf_s(exe, _countof(exe), L"%s\\%s", dir, g_app.exe);
                    ShellExecuteW(hwnd, L"open", exe, NULL, dir, SW_SHOWNORMAL);
                }
                DestroyWindow(hwnd);
                break;
            }
            if (g_installing) break;
            {
                wchar_t dir[MAX_PATH * 2];
                GetWindowTextW(g_edit, dir, _countof(dir));
                size_t n = wcslen(dir);
                while (n && dir[n-1] == L'\\') dir[--n] = 0;
                if (n < 3 || dir[1] != L':' || dir[2] != L'\\') {
                    MessageBoxW(hwnd, L"Укажите папку на диске, например:\nC:\\Program Files\\Программа",
                                g_app.name, MB_ICONWARNING);
                    break;
                }
                if (g_installing) break;
                g_installing = 1;
                enable_controls(0);
                SetWindowTextW(g_btnInstall, L"Установка...");
                EnableWindow(g_btnInstall, 0);
                ShowWindow(g_progress, SW_SHOW);
                SetWindowTextW(g_status, L"Копирование файлов...");
                int d = SendMessageW(g_chkDesktop, BM_GETCHECK, 0, 0) == BST_CHECKED;
                int s = SendMessageW(g_chkStart,  BM_GETCHECK, 0, 0) == BST_CHECKED;
                if (!start_install(dir, d, s)) {
                    g_installing = 0;
                    enable_controls(1);
                    EnableWindow(g_btnInstall, 1);
                    MessageBoxW(hwnd, L"Не удалось запустить установку.", g_app.name, MB_ICONERROR);
                }
            }
            break;
        }
        return 0;

    case WM_APP_PROGRESS:
        SendMessageW(g_progress, PBM_SETPOS, (int)wp, 0);
        return 0;

    case WM_APP_PHASE:
        switch ((int)lp) {
        case PH_FILES:     SetWindowTextW(g_status, L"Копирование файлов..."); break;
        case PH_MANAGER:   SetWindowTextW(g_status, L"Установка менеджера программ..."); break;
        case PH_SHORTCUTS: SetWindowTextW(g_status, L"Создание ярлыков..."); break;
        case PH_REGISTRY:  SetWindowTextW(g_status, L"Регистрация программы..."); break;
        }
        return 0;

    case WM_APP_DONE: {
        g_installing = 0;
        wchar_t *err = (wchar_t*)lp;
        if (wp == 1) {
            g_installed = 1;
            SendMessageW(g_progress, PBM_SETPOS, 100, 0);
            SetWindowTextW(g_status, L"Установка успешно завершена!");
            if (g_app.exe[0]) ShowWindow(g_chkRun, SW_SHOW);
            SetWindowTextW(g_btnInstall, L"Готово");
            EnableWindow(g_btnInstall, 1);
        } else {
            SetWindowTextW(g_status, L"Ошибка установки.");
            EnableWindow(g_btnInstall, 1);
            SetWindowTextW(g_btnInstall, L"Установить");
            enable_controls(1);
            if (err) MessageBoxW(hwnd, err, g_app.name, MB_ICONERROR);
        }
        if (err) free(err);
        return 0;
    }

    case WM_CLOSE:
        if (g_installing) return 0; // не закрываем во время установки
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void create_gui(HINSTANCE hInst)
{
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hIcon = LoadIconW(hInst, (LPCWSTR)1);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"SuperInstallWnd";
    RegisterClassW(&wc);

    wchar_t title[256];
    swprintf_s(title, _countof(title), L"Установка — %s", g_app.name);

    int W = 520, H = 360;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    g_hwnd = CreateWindowExW(0, wc.lpszClassName, title,
                             (WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX & ~WS_THICKFRAME),
                             sx, sy, W, H, NULL, NULL, hInst, NULL);

    // шрифты
    g_fTitle = CreateFontW(-24, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                           0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fSub    = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                           0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fMain   = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                           0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fBtn    = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                           0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    // заголовок
    wchar_t sub[256];
    if (g_app.version[0] && g_app.publisher[0])
        swprintf_s(sub, _countof(sub), L"Версия %s • %s", g_app.version, g_app.publisher);
    else if (g_app.version[0])
        wcscpy_s(sub, _countof(sub), g_app.version);
    else
        wcscpy_s(sub, _countof(sub), L"");

    g_lblTitle = CreateWindowW(L"STATIC", g_app.name, WS_CHILD | WS_VISIBLE,
                               24, 18, 460, 40, g_hwnd, NULL, hInst, NULL);
    g_lblSub   = CreateWindowW(L"STATIC", sub, WS_CHILD | WS_VISIBLE,
                               26, 60, 460, 22, g_hwnd, NULL, hInst, NULL);
    SendMessageW(g_lblTitle, WM_SETFONT, (WPARAM)g_fTitle, TRUE);
    SendMessageW(g_lblSub,   WM_SETFONT, (WPARAM)g_fSub, TRUE);

    // путь
    g_lblPath = CreateWindowW(L"STATIC", L"Куда установить:", WS_CHILD | WS_VISIBLE,
                              24, 100, 460, 20, g_hwnd, NULL, hInst, NULL);
    g_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_dir,
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                             24, 124, 380, 26, g_hwnd, (HMENU)IDC_EDIT, hInst, NULL);
    g_btnBrowse = CreateWindowW(L"BUTTON", L"Обзор...", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                412, 122, 76, 30, g_hwnd, (HMENU)IDC_BROWSE, hInst, NULL);
    SendMessageW(g_lblPath,   WM_SETFONT, (WPARAM)g_fMain, TRUE);
    SendMessageW(g_edit,      WM_SETFONT, (WPARAM)g_fMain, TRUE);
    SendMessageW(g_btnBrowse, WM_SETFONT, (WPARAM)g_fMain, TRUE);

    // галочки
    g_chkDesktop = CreateWindowW(L"BUTTON", L"Создать ярлык на рабочем столе",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                 24, 166, 460, 24, g_hwnd, (HMENU)IDC_CHK_DESK, hInst, NULL);
    g_chkStart = CreateWindowW(L"BUTTON", L"Создать ярлык в меню «Пуск»",
                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                               24, 194, 460, 24, g_hwnd, (HMENU)IDC_CHK_START, hInst, NULL);
    SendMessageW(g_chkDesktop, WM_SETFONT, (WPARAM)g_fMain, TRUE);
    SendMessageW(g_chkStart,   WM_SETFONT, (WPARAM)g_fMain, TRUE);
    SendMessageW(g_chkDesktop, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(g_chkStart,   BM_SETCHECK, BST_CHECKED, 0);

    // прогресс
    g_progress = CreateWindowExW(0, PROGRESS_CLASSW, NULL,
                                 WS_CHILD | PBS_SMOOTH,
                                 24, 232, 464, 18, g_hwnd, NULL, hInst, NULL);
    SendMessageW(g_progress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

    g_status = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                             24, 256, 460, 20, g_hwnd, NULL, hInst, NULL);
    SendMessageW(g_status, WM_SETFONT, (WPARAM)g_fMain, TRUE);

    // «Запустить после установки» (появляется в конце)
    g_chkRun = CreateWindowW(L"BUTTON", L"Запустить программу после закрытия окна",
                             WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
                             24, 284, 460, 24, g_hwnd, (HMENU)IDC_CHK_RUN, hInst, NULL);
    SendMessageW(g_chkRun, WM_SETFONT, (WPARAM)g_fMain, TRUE);
    SendMessageW(g_chkRun, BM_SETCHECK, BST_CHECKED, 0);

    // главная кнопка
    g_btnInstall = CreateWindowW(L"BUTTON", L"Установить",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                 170, 280, 180, 42, g_hwnd, (HMENU)IDC_INSTALL, hInst, NULL);
    SendMessageW(g_btnInstall, WM_SETFONT, (WPARAM)g_fBtn, TRUE);

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
}

// ---------------- точка входа ----------------

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show)
{
    (void)hPrev; (void)cmd; (void)show;
    SetProcessDPIAware();

    GetModuleFileNameW(NULL, g_self, MAX_PATH);

    if (!payload_open(g_self, &g_pay)) {
        MessageBoxW(NULL,
                    L"Этот файл не содержит данных программы.\n"
                    L"Возможно, он повреждён или переименован неверно.",
                    L"Установщик", MB_ICONERROR);
        return 1;
    }
    g_pay_ok = 1;

    // манифест
    memset(&g_app, 0, sizeof(g_app));
    int mi = payload_find(&g_pay, "manifest.ini");
    if (mi >= 0) {
        char *ini = read_entry_bytes(mi, NULL);
        if (ini) {
            char v[512];
            if (ini_get(ini, "Name", v, sizeof(v)))      u8_to_w(v, g_app.name, 128);
            if (ini_get(ini, "Exe", v, sizeof(v)))       u8_to_w(v, g_app.exe, MAX_PATH);
            if (ini_get(ini, "Version", v, sizeof(v)))   u8_to_w(v, g_app.version, 64);
            if (ini_get(ini, "Publisher", v, sizeof(v))) u8_to_w(v, g_app.publisher, 128);
            free(ini);
        }
    }
    if (!g_app.name[0]) wcscpy_s(g_app.name, 128, L"Программа");
    slug_w(g_app.name, g_app.slug, 128);

    g_silent = has_arg(L"--silent") || has_arg(L"/silent");

    // запрос прав администратора (для установки в Program Files)
    if (!has_arg(L"/elevated") && !has_arg(L"--elevated") && !is_elevated()) {
        wchar_t params[256];
        wcscpy_s(params, _countof(params), L"/elevated");
        if (g_silent) wcscat_s(params, _countof(params), L" --silent");
        if (relaunch_elevated(g_self, params))
            return 0; // пользователь согласился — работаем в поднятом процессе
        // отказались от UAC — ставим в пользовательскую папку
    }

    // папка по умолчанию
    if (is_elevated())
        swprintf_s(g_dir, _countof(g_dir), L"C:\\Program Files\\%s", g_app.name);
    else {
        wchar_t base[MAX_PATH];
        if (get_known_dir(CSIDL_LOCAL_APPDATA, base))
            swprintf_s(g_dir, _countof(g_dir), L"%s\\Programs\\%s", base, g_app.name);
        else
            swprintf_s(g_dir, _countof(g_dir), L"C:\\%s", g_app.name);
    }

    if (g_silent) {
        wchar_t *err = do_install(g_dir, 1, 1);
        if (err) {
            MessageBoxW(NULL, err, g_app.name, MB_ICONERROR);
            free(err);
            return 1;
        }
        return 0;
    }

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_PROGRESS_CLASS;
    InitCommonControlsEx(&icc);

    create_gui(hInst);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_hwnd, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    return 0;
}
