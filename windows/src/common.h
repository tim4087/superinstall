// common.h — общие функции установщика и менеджера
#ifndef SUPERINSTALL_COMMON_H
#define SUPERINSTALL_COMMON_H

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

// ---- формат полезной нагрузки (приклеена в конец exe) ----
// [файлы][8 байт магия "SPINST01"][u64 размер][u32 кол-во файлов]
#define PAYLOAD_MAGIC   "SPINST01"
#define FOOTER_SIZE     20

typedef struct {
    char     *name;     // utf-8, относительный путь с '/'
    uint64_t  offset;   // абсолютное смещение данных в exe
    uint64_t  size;
} PEntry;

typedef struct {
    wchar_t *path;    // путь к exe-установщику
    PEntry  *entries;
    uint32_t count;
    uint64_t payload_size;
} Payload;

int   payload_open(const wchar_t *exePath, Payload *p);
void  payload_close(Payload *p);
int   payload_find(const Payload *p, const char *name);
FILE *payload_open_entry(const Payload *p, int idx); // новый FILE, позиционированный на данные
uint64_t payload_sum_bytes(const Payload *p);        // сумма всех файлов, кроме manifest.ini

// ---- строки ----
void u8_to_w(const char *s, wchar_t *out, int cch);
void w_to_u8(const wchar_t *s, char *out, int cb);
void slug_w(const wchar_t *name, wchar_t *out, int cch); // имя -> ключ реестра
wchar_t *dup_w(const wchar_t *s);

// ---- ini (utf-8, секция [App]) ----
int ini_get(const char *ini, const char *key, char *out, size_t outsz);

// ---- файловая система ----
int mkdir_p_w(const wchar_t *path);
int get_known_dir(int csidl, wchar_t *out);
int write_file_w(const wchar_t *path, const void *data, size_t n);
int file_exists_w(const wchar_t *path);
int delete_tree_w(const wchar_t *dir);
int remove_dir_if_empty_w(const wchar_t *p);
int dir_of_w(const wchar_t *path, wchar_t *out, int cch);

// ---- ярлыки ----
int create_shortcut(const wchar_t *exe, const wchar_t *args,
                    const wchar_t *lnkPath, const wchar_t *desc);

// ---- реестр ----
int reg_set_sz(HKEY root, const wchar_t *sub, const wchar_t *val, const wchar_t *data);
int reg_set_dword(HKEY root, const wchar_t *sub, const wchar_t *val, DWORD d);
int reg_get_sz(HKEY root, const wchar_t *sub, const wchar_t *val, wchar_t *out, DWORD cch);
DWORD reg_get_dword(HKEY root, const wchar_t *sub, const wchar_t *val, DWORD def);
int reg_del_tree(HKEY root, const wchar_t *sub);

// ---- прочее ----
int  is_elevated(void);
int  relaunch_elevated(const wchar_t *file, const wchar_t *params); // 1 = перезапущен
void get_date_str(wchar_t *out, int cch);
int  has_arg(const wchar_t *arg); // поиск аргумента командной строки

// ---- общие константы ----
#define REG_BASE     L"Software\\SuperInstall"
#define REG_PROGRAMS L"Software\\SuperInstall\\Programs"
#define REG_ARP      L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall"
#define MARKER_FILE  L".superinstall"

void manager_dir_w(wchar_t *out, int cch); // %LOCALAPPDATA%\SuperInstall
void manager_exe_w(wchar_t *out, int cch);

// сообщения GUI установщика
#define WM_APP_PROGRESS (WM_APP + 1) // wparam = проценты
#define WM_APP_PHASE    (WM_APP + 2) // lparam = id фазы
#define WM_APP_DONE     (WM_APP + 3) // wparam = 1 успех; lparam = ошибка (wchar_t*, free!)

// id фаз
enum {
    PH_FILES = 1, PH_MANAGER, PH_SHORTCUTS, PH_REGISTRY
};

#endif
