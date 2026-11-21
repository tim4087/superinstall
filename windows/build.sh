#!/bin/bash
# build.sh — компилирует все компоненты SuperInstall
set -e
cd "$(dirname "$0")"

CC=${CC:-x86_64-w64-mingw32-gcc}
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
if ! command -v "$CC" >/dev/null 2>&1; then
  echo "Ошибка: не найден компилятор $CC" >&2
  echo "Установи mingw-w64 (Arch: sudo pacman -S mingw-w64-gcc)" >&2
  echo "или укажи путь: CC=... WINDRES=... ./build.sh" >&2
  exit 1
fi

mkdir -p build dist res
CFLAGS="-O2 -municode -mwindows -DUNICODE -D_UNICODE -finput-charset=UTF-8 -fwide-exec-charset=UTF-16LE -Wall"
LIBS="-lole32 -luuid -lshell32 -ladvapi32 -lcomctl32"

echo "== иконки =="
python3 tools/gen_icons.py res || exit 1
cp -f res/installer.ico res/demo.ico 2>/dev/null || true

echo "== заготовка установщика =="
"$WINDRES" res/installer.rc -O coff -o build/installer_res.o
"$CC" $CFLAGS src/installer.c src/common.c build/installer_res.o -o build/installer_stub.exe $LIBS

echo "== менеджер программ =="
"$WINDRES" res/manager.rc -O coff -o build/manager_res.o
"$CC" $CFLAGS src/manager.c src/common.c build/manager_res.o -o build/Manager.exe $LIBS

echo "== демо-программа =="
mkdir -p build/demo
"$WINDRES" res/demo.rc -O coff -o build/demo_res.o
"$CC" $CFLAGS src/demo_app.c build/demo_res.o -o build/demo/DemoApp.exe

echo "== демо-установщик =="
python3 build.py \
  --name "Демо Программа" \
  --version "1.0" \
  --publisher "SuperInstall" \
  --exe "DemoApp.exe" \
  --app-dir build/demo \
  --out "dist/Демо-Программа-установщик.exe"

echo
echo "Всё собрано:"
ls -la dist build/*.exe
