// manager.c — менеджер установленных программ: список, запуск, удаление.
#include "common.h"
#include <commctrl.h>

typedef struct {
    wchar_t slug[128];
    wchar_t name[128];
    wchar_t version[64];
    wchar_t path[MAX_PATH * 2];
    wchar_t exe[MAX_PATH];
} ProgItem;

static HWND g_hwnd, g_list, g_btnRun, g_btnFolder, g_btnDel, g_lblInfo, g_status;
static HFONT g_fMain, g_fTitle, g_fBtn;

#define IDC_LIST   200
#define IDC_RUN    201
#define IDC_FOLDER 202
#define IDC_DEL    203
#define IDC_INFO   204

// ---------------- удаление ----------------

// 1 = ок, 0 = ошибка, -1 = нужны права администратора
static int uninstall_slug(const wchar_t *slug, int *had_files)
{
    wchar_t key[MAX_PATH * 2];
    wchar_t name[128], path[MAX_PATH * 2], exe[MAX_PATH];
    DWORD desk, smenu;

    swprintf_s(key, _countof(key), L"%s\\%s", REG_PROGRAMS, slug);
    if (!reg_get_sz(HKEY_CURRENT_USER, key, L"Name", name, 128)) {
        wcscpy_s(name, 128, slug);
        path[0] = 0;
    }
    reg_get_sz(HKEY_CURRENT_USER, key, L"InstallPath", path, _countof(path));
    reg_get_sz(HKEY_CURRENT_USER, key, L"ExeFile", exe, _countof(exe));
    desk = reg_get_dword(HKEY_CURRENT_USER, key, L"DesktopShortcut", 0);
    smenu = reg_get_dword(HKEY_CURRENT_USER, key, L"StartMenuShortcut", 0);

    int result = 1;
    if (had_files) *had_files = 0;

    // 1. ярлыки
    wchar_t base[MAX_PATH], lnk[MAX_PATH * 2];
    if (desk && get_known_dir(CSIDL_DESKTOPDIRECTORY, base)) {
        swprintf_s(lnk, _countof(lnk), L"%s\\%s.lnk", base, name);
        DeleteFileW(lnk);
    }
    if (smenu && get_known_dir(CSIDL_PROGRAMS, base)) {
        swprintf_s(lnk, _countof(lnk), L"%s\\%s.lnk", base, name);
        DeleteFileW(lnk);
    }

    // 2. файлы (только если есть наш маркер — защита от случайных папок)
    if (path[0]) {
        wchar_t marker[MAX_PATH * 2];
        swprintf_s(marker, _countof(marker), L"%s\\%s", path, MARKER_FILE);
        if (file_exists_w(marker)) {
            if (had_files) *had_files = 1;
            if (!delete_tree_w(path)) {
                // возможно, нет прав или файл занят
                if (!is_elevated())
                    result = -1;
                else
                    result = 0;
            }
        }
    }

    // 3. реестр
    reg_del_tree(HKEY_CURRENT_USER, key);
    swprintf_s(key, _countof(key), L"%s\\%s", REG_ARP, slug);
    reg_del_tree(HKEY_CURRENT_USER, key);

    return result;
}

// ---------------- список ----------------

static void free_items(void)
{
    int n = (int)SendMessageW(g_list, LVM_GETITEMCOUNT, 0, 0);
    for (int i = 0; i < n; i++) {
        LVITEMW it;
        memset(&it, 0, sizeof(it));
        it.mask = LVIF_PARAM;
        it.iItem = i;
        SendMessageW(g_list, LVM_GETITEMW, 0, (LPARAM)&it);
        free((void*)it.lParam);
    }
}

static void refresh_list(void)
{
    SendMessageW(g_list, WM_SETREDRAW, FALSE, 0);
    free_items();
    SendMessageW(g_list, LVM_DELETEALLITEMS, 0, 0);

    HKEY k;
    int count = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, REG_PROGRAMS, 0, KEY_READ, &k) == ERROR_SUCCESS) {
        wchar_t slug[256];
        DWORD idx = 0;
        while (RegEnumKeyExW(k, idx, slug, &(DWORD){256}, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
            idx++;
            wchar_t key[MAX_PATH * 2];
            swprintf_s(key, _countof(key), L"%s\\%s", REG_PROGRAMS, slug);

            ProgItem *pi = (ProgItem*)calloc(1, sizeof(ProgItem));
            wcscpy_s(pi->slug, 128, slug);
            reg_get_sz(HKEY_CURRENT_USER, key, L"Name", pi->name, 128);
            if (!pi->name[0]) wcscpy_s(pi->name, 128, slug);
            reg_get_sz(HKEY_CURRENT_USER, key, L"Version", pi->version, 64);
            reg_get_sz(HKEY_CURRENT_USER, key, L"InstallPath", pi->path, MAX_PATH * 2);
            reg_get_sz(HKEY_CURRENT_USER, key, L"ExeFile", pi->exe, MAX_PATH);

            LVITEMW it;
            memset(&it, 0, sizeof(it));
            it.mask = LVIF_TEXT | LVIF_PARAM;
            it.iItem = count;
            it.pszText = pi->name;
            it.lParam = (LPARAM)pi;
            int row = (int)SendMessageW(g_list, LVM_INSERTITEMW, 0, (LPARAM)&it);

            LVITEMW sub;
            memset(&sub, 0, sizeof(sub));
            sub.mask = LVIF_TEXT;
            sub.iItem = row;
            sub.iSubItem = 1; sub.pszText = pi->version[0] ? pi->version : (LPWSTR)L"—";
            SendMessageW(g_list, LVM_SETITEMW, 0, (LPARAM)&sub);
            sub.iSubItem = 2; sub.pszText = pi->path[0] ? pi->path : (LPWSTR)L"—";
            SendMessageW(g_list, LVM_SETITEMW, 0, (LPARAM)&sub);
            wchar_t date[64];
            if (reg_get_sz(HKEY_CURRENT_USER, key, L"InstallDate", date, 64)) {
                sub.iSubItem = 3; sub.pszText = date;
                SendMessageW(g_list, LVM_SETITEMW, 0, (LPARAM)&sub);
            }
            count++;
        }
        RegCloseKey(k);
    }

    wchar_t st[256];
    if (count == 0)
        wcscpy_s(st, _countof(st), L"Установленных программ нет. Установите что-нибудь!");
    else if (count == 1)
        wcscpy_s(st, _countof(st), L"Установлена 1 программа");
    else
        swprintf_s(st, _countof(st), L"Установлено программ: %d", count);
    SetWindowTextW(g_status, st);

    EnableWindow(g_btnRun, 0);
    EnableWindow(g_btnFolder, 0);
    EnableWindow(g_btnDel, 0);

    SendMessageW(g_list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_list, NULL, TRUE);
}

static ProgItem *selected_item(void)
{
    int sel = (int)SendMessageW(g_list, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
    if (sel < 0) return NULL;
    LVITEMW it;
    memset(&it, 0, sizeof(it));
    it.mask = LVIF_PARAM;
    it.iItem = sel;
    SendMessageW(g_list, LVM_GETITEMW, 0, (LPARAM)&it);
    return (ProgItem*)it.lParam;
}

// ---------------- удаление с диалогами ----------------

static void do_uninstall_gui(ProgItem *pi)
{
    wchar_t msg[512];
    swprintf_s(msg, _countof(msg),
               L"Полностью удалить «%s»?\n\n"
               L"Будут удалены:\n"
               L"• файлы программы (%s)\n"
               L"• ярлыки\n"
               L"• записи в реестре",
               pi->name, pi->path[0] ? pi->path : L"—");
    if (MessageBoxW(g_hwnd, msg, L"Удаление программы", MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;

    int had_files = 0;
    int res = uninstall_slug(pi->slug, &had_files);

    if (res == -1) {
        // нет прав — перезапускаемся с повышением
        if (MessageBoxW(g_hwnd,
                        L"Для удаления нужны права администратора.\nПерезапустить с повышением прав?",
                        L"Удаление программы", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            wchar_t self[MAX_PATH], args[512];
            GetModuleFileNameW(NULL, self, MAX_PATH);
            swprintf_s(args, _countof(args), L"--uninstall %s --silent", pi->slug);
            relaunch_elevated(self, args);
        }
        refresh_list();
        return;
    }
    if (res == 0)
        MessageBoxW(g_hwnd,
                    L"Не всё удалось удалить.\nВозможно, программа запущена — закройте её и повторите.",
                    L"Удаление программы", MB_ICONWARNING);

    refresh_list();
}

// ---------------- GUI ----------------

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_RUN: {
            ProgItem *pi = selected_item();
            if (pi && pi->exe[0] && pi->path[0]) {
                wchar_t exe[MAX_PATH * 2];
                swprintf_s(exe, _countof(exe), L"%s\\%s", pi->path, pi->exe);
                ShellExecuteW(hwnd, L"open", exe, NULL, pi->path, SW_SHOWNORMAL);
            }
            break;
        }
        case IDC_FOLDER: {
            ProgItem *pi = selected_item();
            if (pi && pi->path[0])
                ShellExecuteW(hwnd, L"open", pi->path, NULL, NULL, SW_SHOWNORMAL);
            break;
        }
        case IDC_DEL: {
            ProgItem *pi = selected_item();
            if (pi) do_uninstall_gui(pi);
            break;
        }
        }
        return 0;

    case WM_NOTIFY: {
        NMHDR *nm = (NMHDR*)lp;
        if (nm->idFrom == IDC_LIST && nm->code == NM_DBLCLK) {
            ProgItem *pi = selected_item();
            if (pi && pi->exe[0] && pi->path[0]) {
                wchar_t exe[MAX_PATH * 2];
                swprintf_s(exe, _countof(exe), L"%s\\%s", pi->path, pi->exe);
                ShellExecuteW(hwnd, L"open", exe, NULL, pi->path, SW_SHOWNORMAL);
            }
        }
        if (nm->idFrom == IDC_LIST && nm->code == LVN_ITEMCHANGED) {
            NMLISTVIEW *nl = (NMLISTVIEW*)lp;
            if ((nl->uChanged & LVIF_STATE) && (nl->uNewState & LVIS_SELECTED)) {
                EnableWindow(g_btnRun, 1);
                EnableWindow(g_btnFolder, 1);
                EnableWindow(g_btnDel, 1);
            }
            if (!(nl->uNewState & LVIS_SELECTED) &&
                SendMessageW(g_list, LVM_GETSELECTEDCOUNT, 0, 0) == 0) {
                EnableWindow(g_btnRun, 0);
                EnableWindow(g_btnFolder, 0);
                EnableWindow(g_btnDel, 0);
            }
        }
        return 0;
    }

    case WM_SIZE: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        int w = rc.right, h = rc.bottom;
        SetWindowPos(g_list, NULL, 12, 40, w - 24, h - 120, SWP_NOZORDER);
        MoveWindow(g_btnRun,    12,        h - 70, 130, 36, TRUE);
        MoveWindow(g_btnFolder, 152,       h - 70, 170, 36, TRUE);
        MoveWindow(g_btnDel,    w - 212,   h - 70, 200, 36, TRUE);
        MoveWindow(g_status,    12,        h - 26, w - 24, 22, TRUE);
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        free_items();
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
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"SuperInstallManager";
    RegisterClassW(&wc);

    int W = 760, H = 480;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Менеджер программ",
                             WS_OVERLAPPEDWINDOW,
                             sx, sy, W, H, NULL, NULL, hInst, NULL);

    g_fMain  = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                           0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fTitle = CreateFontW(-19, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                           0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fBtn   = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                           0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    g_lblInfo = CreateWindowW(L"STATIC", L"Установленные программы:", WS_CHILD | WS_VISIBLE,
                              12, 10, 600, 26, g_hwnd, (HMENU)IDC_INFO, hInst, NULL);
    SendMessageW(g_lblInfo, WM_SETFONT, (WPARAM)g_fTitle, TRUE);

    g_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, NULL,
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL,
                             12, 40, W - 24, H - 120, g_hwnd, (HMENU)IDC_LIST, hInst, NULL);
    SendMessageW(g_list, WM_SETFONT, (WPARAM)g_fMain, TRUE);
    ListView_SetExtendedListViewStyle(g_list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

    LVCOLUMNW col;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.pszText = (LPWSTR)L"Программа"; col.cx = 220;
    SendMessageW(g_list, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
    col.pszText = (LPWSTR)L"Версия"; col.cx = 90;
    SendMessageW(g_list, LVM_INSERTCOLUMNW, 1, (LPARAM)&col);
    col.pszText = (LPWSTR)L"Папка"; col.cx = 280;
    SendMessageW(g_list, LVM_INSERTCOLUMNW, 2, (LPARAM)&col);
    col.pszText = (LPWSTR)L"Установлена"; col.cx = 110;
    SendMessageW(g_list, LVM_INSERTCOLUMNW, 3, (LPARAM)&col);

    g_btnRun = CreateWindowW(L"BUTTON", L"Запустить", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                             12, H - 70, 130, 36, g_hwnd, (HMENU)IDC_RUN, hInst, NULL);
    g_btnFolder = CreateWindowW(L"BUTTON", L"Открыть папку", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                152, H - 70, 170, 36, g_hwnd, (HMENU)IDC_FOLDER, hInst, NULL);
    g_btnDel = CreateWindowW(L"BUTTON", L"Удалить программу", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                             W - 212, H - 70, 200, 36, g_hwnd, (HMENU)IDC_DEL, hInst, NULL);
    SendMessageW(g_btnRun,    WM_SETFONT, (WPARAM)g_fBtn, TRUE);
    SendMessageW(g_btnFolder, WM_SETFONT, (WPARAM)g_fBtn, TRUE);
    SendMessageW(g_btnDel,    WM_SETFONT, (WPARAM)g_fBtn, TRUE);

    g_status = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                             12, H - 26, W - 24, 22, g_hwnd, NULL, hInst, NULL);
    SendMessageW(g_status, WM_SETFONT, (WPARAM)g_fMain, TRUE);

    EnableWindow(g_btnRun, 0);
    EnableWindow(g_btnFolder, 0);
    EnableWindow(g_btnDel, 0);

    refresh_list();
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
}

// ---------------- точка входа ----------------

static int arg_after(const wchar_t *flag, wchar_t *out, int cch)
{
    int n = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!argv) return 0;
    int found = 0;
    for (int i = 1; i < n - 0; i++) {
        if (_wcsicmp(argv[i], flag) == 0 && i + 1 < n) {
            wcscpy_s(out, cch, argv[i + 1]);
            found = 1;
            break;
        }
    }
    LocalFree(argv);
    return found;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show)
{
    (void)hPrev; (void)cmd; (void)show;
    SetProcessDPIAware();

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    // командный режим: Manager.exe --uninstall <имя> [--silent]
    wchar_t slug[256];
    if (arg_after(L"--uninstall", slug, 256)) {
        int silent = has_arg(L"--silent");
        wchar_t key[MAX_PATH * 2], name[128];
        swprintf_s(key, _countof(key), L"%s\\%s", REG_PROGRAMS, slug);
        if (!reg_get_sz(HKEY_CURRENT_USER, key, L"Name", name, 128))
            wcscpy_s(name, 128, slug);

        if (!silent) {
            wchar_t msg[512];
            swprintf_s(msg, _countof(msg), L"Удалить «%s»?", name);
            if (MessageBoxW(NULL, msg, L"Удаление программы", MB_YESNO | MB_ICONQUESTION) != IDYES)
                return 0;
        }
        int had = 0;
        int res = uninstall_slug(slug, &had);
        if (res == -1) {
            // не хватает прав — поднимаем и повторяем
            wchar_t self[MAX_PATH], args[512];
            GetModuleFileNameW(NULL, self, MAX_PATH);
            swprintf_s(args, _countof(args), L"--uninstall %s --elevated", slug);
            if (relaunch_elevated(self, args)) return 0;
            res = 0;
        }
        if (!res && !silent)
            MessageBoxW(NULL, L"Не всё удалось удалить. Возможно, программа запущена.",
                        L"Удаление программы", MB_ICONWARNING);
        else if (res == 1 && !silent)
            MessageBoxW(NULL, L"Программа удалена.", L"Удаление программы", MB_ICONINFORMATION);
        return res == 1 ? 0 : 1;
    }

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
