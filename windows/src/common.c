// common.c — реализация общих функций
#include "common.h"

// ================= ПОЛЕЗНАЯ НАГРУЗКА =================

int payload_open(const wchar_t *exePath, Payload *p)
{
    memset(p, 0, sizeof(*p));

    // сначала читаем оглавление
    FILE *f = _wfopen(exePath, L"rb");
    if (!f) return 0;

    _fseeki64(f, 0, SEEK_END);
    int64_t end = _ftelli64(f);
    if (end < FOOTER_SIZE + 8) { fclose(f); return 0; }

    _fseeki64(f, -(int64_t)FOOTER_SIZE, SEEK_END);
    char magic[8];
    uint64_t psz;
    uint32_t cnt;
    if (fread(magic, 1, 8, f) != 8)           { fclose(f); return 0; }
    if (fread(&psz, 8, 1, f) != 1)            { fclose(f); return 0; }
    if (fread(&cnt, 4, 1, f) != 1)            { fclose(f); return 0; }
    if (memcmp(magic, PAYLOAD_MAGIC, 8) != 0) { fclose(f); return 0; }

    int64_t pstart = end - FOOTER_SIZE - (int64_t)psz;
    if (pstart < 0 || cnt > 100000) { fclose(f); return 0; }

    p->entries = (PEntry*)calloc(cnt ? cnt : 1, sizeof(PEntry));
    if (!p->entries) { fclose(f); return 0; }

    _fseeki64(f, pstart, SEEK_SET);
    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t nl;
        uint64_t dsz;
        if (fread(&nl, 4, 1, f) != 1 || nl == 0 || nl > 4096) goto fail;
        char *nm = (char*)malloc(nl + 1);
        if (!nm) goto fail;
        if (fread(nm, 1, nl, f) != nl) { free(nm); goto fail; }
        nm[nl] = 0;
        if (fread(&dsz, 8, 1, f) != 1) { free(nm); goto fail; }
        p->entries[i].name = nm;
        p->entries[i].offset = _ftelli64(f); // абсолютное смещение данных
        p->entries[i].size = dsz;
        _fseeki64(f, (int64_t)dsz, SEEK_CUR);
    }
    if (_ftelli64(f) != end - FOOTER_SIZE) goto fail; // целостность структуры
    fclose(f);

    p->path = _wcsdup(exePath);
    p->count = cnt;
    p->payload_size = psz;
    return 1;
fail:
    for (uint32_t i = 0; i < cnt; i++) free(p->entries[i].name);
    free(p->entries);
    memset(p, 0, sizeof(*p));
    fclose(f);
    return 0;
}

void payload_close(Payload *p)
{
    for (uint32_t i = 0; i < p->count; i++) free(p->entries[i].name);
    free(p->entries);
    free(p->path);
    memset(p, 0, sizeof(*p));
}

int payload_find(const Payload *p, const char *name)
{
    for (uint32_t i = 0; i < p->count; i++)
        if (strcmp(p->entries[i].name, name) == 0) return (int)i;
    return -1;
}

FILE *payload_open_entry(const Payload *p, int idx)
{
    if (!p->path || idx < 0 || (uint32_t)idx >= p->count) return NULL;
    FILE *g = _wfopen(p->path, L"rb");
    if (!g) return NULL;
    if (_fseeki64(g, (int64_t)p->entries[idx].offset, SEEK_SET) != 0) {
        fclose(g);
        return NULL;
    }
    return g;
}

uint64_t payload_sum_bytes(const Payload *p)
{
    uint64_t s = 0;
    for (uint32_t i = 0; i < p->count; i++) {
        if (!strcmp(p->entries[i].name, "manifest.ini")) continue;
        s += p->entries[i].size;
    }
    return s;
}

// ================= СТРОКИ =================

void u8_to_w(const char *s, wchar_t *out, int cch)
{
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cch);
}

void w_to_u8(const wchar_t *s, char *out, int cb)
{
    WideCharToMultiByte(CP_UTF8, 0, s, -1, out, cb, NULL, NULL);
}

wchar_t *dup_w(const wchar_t *s)
{
    size_t n = (wcslen(s) + 1) * sizeof(wchar_t);
    wchar_t *p = (wchar_t*)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

void slug_w(const wchar_t *name, wchar_t *out, int cch)
{
    int o = 0;
    for (int i = 0; name[i] && o < cch - 1; i++) {
        wchar_t c = name[i];
        if (c == L' ' || c == L'.' || c == L'/' || c == L'\\') c = L'_';
        if (IsCharAlphaNumericW(c) || c == L'_' || c == L'-')
            out[o++] = c;
    }
    out[o] = 0;
    if (!o) wcscpy_s(out, cch, L"app");
}

// ================= INI =================

static void trim(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n-1]=='\n' || s[n-1]=='\r' || s[n-1]==' ' || s[n-1]=='\t')) s[--n] = 0;
    char *p = s;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
}

int ini_get(const char *ini, const char *key, char *out, size_t outsz)
{
    // ищем Key= в секции [App]; ini — utf8 текст
    const char *p = ini;
    int inApp = 0;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[512];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = 0;
        trim(line);
        if (line[0] == '[') {
            inApp = (_strnicmp(line, "[App]", 5) == 0);
        } else if (inApp) {
            char *eq = strchr(line, '=');
            if (eq) {
                *eq = 0;
                char k[128], v[384];
                snprintf(k, sizeof(k), "%s", line);
                snprintf(v, sizeof(v), "%s", eq + 1);
                trim(k); trim(v);
                if (_stricmp(k, key) == 0) {
                    snprintf(out, outsz, "%s", v);
                    return 1;
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    return 0;
}

// ================= ФАЙЛОВАЯ СИСТЕМА =================

int mkdir_p_w(const wchar_t *path)
{
    wchar_t buf[MAX_PATH * 2];
    wcscpy_s(buf, _countof(buf), path);
    for (wchar_t *p = buf + (wcslen(buf) > 2 && buf[1] == L':' ? 3 : 0); *p; p++) {
        if (*p == L'\\' && p[-1] != L':') {
            *p = 0;
            if (!CreateDirectoryW(buf, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
                return 0;
            *p = L'\\';
        }
    }
    if (!CreateDirectoryW(buf, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return 0;
    return 1;
}

int get_known_dir(int csidl, wchar_t *out)
{
    return SUCCEEDED(SHGetFolderPathW(NULL, csidl | CSIDL_FLAG_CREATE, NULL, 0, out));
}

int write_file_w(const wchar_t *path, const void *data, size_t n)
{
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD wr = 0;
    int ok = (WriteFile(h, data, (DWORD)n, &wr, NULL) && wr == n);
    CloseHandle(h);
    return ok;
}

int file_exists_w(const wchar_t *path)
{
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

int delete_tree_w(const wchar_t *dir)
{
    wchar_t buf[MAX_PATH + 2];
    DWORD n = GetFullPathNameW(dir, MAX_PATH, buf, NULL);
    if (!n || n >= MAX_PATH) return 0;
    buf[n] = 0; buf[n + 1] = 0; // двойной нуль для SHFileOperation
    SHFILEOPSTRUCTW op;
    memset(&op, 0, sizeof(op));
    op.wFunc = FO_DELETE;
    op.pFrom = buf;
    op.fFlags = FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    return SHFileOperationW(&op) == 0;
}

int remove_dir_if_empty_w(const wchar_t *p)
{
    if (!RemoveDirectoryW(p)) return 0;
    return 1;
}

int dir_of_w(const wchar_t *path, wchar_t *out, int cch)
{
    wcscpy_s(out, cch, path);
    wchar_t *sl = wcsrchr(out, L'\\');
    if (!sl) return 0;
    *sl = 0;
    return 1;
}

// ================= ЯРЛЫКИ =================

int create_shortcut(const wchar_t *exe, const wchar_t *args,
                    const wchar_t *lnkPath, const wchar_t *desc)
{
    if (!exe || !lnkPath) return 0;
    HRESULT hr;
    IShellLinkW *psl = NULL;
    IPersistFile *ppf = NULL;
    int ok = 0;

    hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int need_uninit = SUCCEEDED(hr);

    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                   &IID_IShellLinkW, (void**)&psl))) {
        wchar_t dir[MAX_PATH];
        dir_of_w(exe, dir, MAX_PATH);
        psl->lpVtbl->SetPath(psl, exe);
        if (args && *args) psl->lpVtbl->SetArguments(psl, args);
        if (dir[0])        psl->lpVtbl->SetWorkingDirectory(psl, dir);
        psl->lpVtbl->SetDescription(psl, desc ? desc : L"");
        psl->lpVtbl->SetIconLocation(psl, exe, 0);
        if (SUCCEEDED(psl->lpVtbl->QueryInterface(psl, &IID_IPersistFile, (void**)&ppf))) {
            if (SUCCEEDED(ppf->lpVtbl->Save(ppf, lnkPath, TRUE))) ok = 1;
            ppf->lpVtbl->Release(ppf);
        }
        psl->lpVtbl->Release(psl);
    }
    if (need_uninit) CoUninitialize();
    return ok;
}

// ================= РЕЕСТР =================

int reg_set_sz(HKEY root, const wchar_t *sub, const wchar_t *val, const wchar_t *data)
{
    HKEY k;
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS)
        return 0;
    LONG r = RegSetValueExW(k, val, 0, REG_SZ, (const BYTE*)data,
                            (DWORD)((wcslen(data) + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

int reg_set_dword(HKEY root, const wchar_t *sub, const wchar_t *val, DWORD d)
{
    HKEY k;
    if (RegCreateKeyExW(root, sub, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS)
        return 0;
    LONG r = RegSetValueExW(k, val, 0, REG_DWORD, (const BYTE*)&d, sizeof(d));
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

int reg_get_sz(HKEY root, const wchar_t *sub, const wchar_t *val, wchar_t *out, DWORD cch)
{
    out[0] = 0;
    HKEY k;
    if (RegOpenKeyExW(root, sub, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return 0;
    DWORD type = 0, cb = cch * sizeof(wchar_t);
    LONG r = RegQueryValueExW(k, val, 0, &type, (BYTE*)out, &cb);
    RegCloseKey(k);
    if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) { out[0] = 0; return 0; }
    out[cb / sizeof(wchar_t) - (cb % sizeof(wchar_t) ? 0 : 1)] = 0;
    // гарантия завершающего нуля
    if (cb % sizeof(wchar_t) == 0 && cb >= sizeof(wchar_t))
        out[cb / sizeof(wchar_t) - 1] = 0;
    return out[0] != 0;
}

DWORD reg_get_dword(HKEY root, const wchar_t *sub, const wchar_t *val, DWORD def)
{
    HKEY k;
    if (RegOpenKeyExW(root, sub, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return def;
    DWORD d = 0, type = 0, cb = sizeof(d);
    LONG r = RegQueryValueExW(k, val, 0, &type, (BYTE*)&d, &cb);
    RegCloseKey(k);
    return (r == ERROR_SUCCESS && type == REG_DWORD) ? d : def;
}

int reg_del_tree(HKEY root, const wchar_t *sub)
{
    LONG r = RegDeleteTreeW(root, sub);
    if (r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND) return 1;
    return 0;
}

// ================= ПРОЧЕЕ =================

int is_elevated(void)
{
    HANDLE tok = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return 0;
    TOKEN_ELEVATION te; DWORD ret = 0;
    BOOL ok = GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &ret)
              && te.TokenIsElevated;
    CloseHandle(tok);
    return ok ? 1 : 0;
}

int relaunch_elevated(const wchar_t *file, const wchar_t *params)
{
    SHELLEXECUTEINFOW sei;
    memset(&sei, 0, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"runas";
    sei.lpFile = file;
    sei.lpParameters = params;
    sei.nShow = SW_SHOWNORMAL;
    sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_NOCLOSEPROCESS;
    if (!ShellExecuteExW(&sei)) return 0;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, INFINITE);
        CloseHandle(sei.hProcess);
    }
    return 1;
}

void get_date_str(wchar_t *out, int cch)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    swprintf_s(out, cch, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
}

int has_arg(const wchar_t *arg)
{
    int n = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!argv) return 0;
    int found = 0;
    for (int i = 1; i < n; i++)
        if (_wcsicmp(argv[i], arg) == 0) { found = 1; break; }
    LocalFree(argv);
    return found;
}

void manager_dir_w(wchar_t *out, int cch)
{
    wchar_t base[MAX_PATH];
    if (get_known_dir(CSIDL_LOCAL_APPDATA, base))
        swprintf_s(out, cch, L"%s\\SuperInstall", base);
    else
        swprintf_s(out, cch, L"C:\\SuperInstall");
}

void manager_exe_w(wchar_t *out, int cch)
{
    wchar_t base[MAX_PATH * 2];
    manager_dir_w(base, _countof(base));
    swprintf_s(out, cch, L"%s\\Manager.exe", base);
}
