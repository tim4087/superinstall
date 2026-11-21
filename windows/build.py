#!/usr/bin/env python3
# build.py — упаковывает папку с программой в один установочный exe.
#
# Пример:
#   python3 build.py --name "Моя Программа" --version 1.0 --publisher "Я" \
#            --exe MyApp.exe --app-dir app --out dist/Моя-Программа-установщик.exe
#
# Формат: [stub.exe][файлы][manifest.ini][__manager.exe]["SPINST01"][u64 size][u32 count]
import argparse, os, struct, sys

MAGIC = b"SPINST01"

def build_payload(args):
    entries = []  # (name_utf8, bytes)

    # 1. manifest.ini
    manifest = "[App]\n"
    manifest += f"Name={args.name}\n"
    manifest += f"Version={args.version}\n"
    manifest += f"Publisher={args.publisher}\n"
    if args.exe:
        manifest += f"Exe={args.exe.replace(os.sep, '/')}\n"
    entries.append(("manifest.ini", manifest.encode("utf-8")))

    # 2. файлы программы
    app_dir = args.app_dir
    if not os.path.isdir(app_dir):
        sys.exit(f"Папка не найдена: {app_dir}")
    count = 0
    for root, dirs, files in os.walk(app_dir):
        for fn in sorted(files):
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, app_dir).replace(os.sep, "/")
            if rel == "manifest.ini" or rel.startswith("__"):
                sys.exit(f"Зарезервированное имя файла: {rel}")
            with open(full, "rb") as f:
                data = f.read()
            entries.append((rel, data))
            count += 1
    print(f"Файлов программы: {count}")

    # 3. встроенный менеджер
    if args.manager and os.path.isfile(args.manager):
        with open(args.manager, "rb") as f:
            entries.append(("__manager.exe", f.read()))
        print("Менеджер программ: встроен")
    else:
        print("ВНИМАНИЕ: manager.exe не найден — ярлык менеджера создан не будет")

    payload = b""
    for name, data in entries:
        nb = name.encode("utf-8")
        payload += struct.pack("<I", len(nb)) + nb
        payload += struct.pack("<Q", len(data)) + data
    return payload, len(entries)

def main():
    p = argparse.ArgumentParser(description="Упаковка программы в установщик SuperInstall")
    p.add_argument("--name", required=True, help="Название программы")
    p.add_argument("--version", default="1.0", help="Версия")
    p.add_argument("--publisher", default="", help="Издатель")
    p.add_argument("--exe", default="", help="Главный exe относительно папки")
    p.add_argument("--app-dir", required=True, help="Папка с файлами программы")
    p.add_argument("--stub", default="build/installer_stub.exe", help="Заготовка установщика")
    p.add_argument("--manager", default="build/Manager.exe", help="manager.exe для встраивания")
    p.add_argument("--out", required=True, help="Куда записать установщик")
    a = p.parse_args()

    if not os.path.isfile(a.stub):
        sys.exit(f"Заготовка не найдена: {a.stub} (сначала запустите build.sh)")
    with open(a.stub, "rb") as f:
        stub = f.read()

    payload, count = build_payload(a)
    out = stub + payload + MAGIC + struct.pack("<Q", len(payload)) + struct.pack("<I", count)

    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    with open(a.out, "wb") as f:
        f.write(out)
    print(f"Готово: {a.out} ({len(out)/1048576:.1f} МБ, файлов: {count})")

if __name__ == "__main__":
    main()
