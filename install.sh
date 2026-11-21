#!/bin/bash
# SuperInstall — установка одним скриптом (Linux)
# Использование:  ./install.sh [https://github.com/ВНИК/superinstall]
set -e

REPO_URL="${1:-https://github.com/superinstall-app/superinstall}"
DEST="$HOME/.local/share/superinstall/repo"

# проверки зависимостей
miss=()
command -v python3 >/dev/null 2>&1 || miss+=("python")
python3 -c "import gi" 2>/dev/null || miss+=("gtk3 (pygobject)")
command -v git >/dev/null 2>&1 || miss+=("git")
if [ ${#miss[@]} -gt 0 ]; then
  echo "Не хватает пакетов: ${miss[*]}"
  echo "Arch:    sudo pacman -S --needed python pygobject git gtk3"
  echo "Debian:  sudo apt install python3 python3-gi git"
  exit 1
fi

# репозиторий
if [ ! -d "$DEST" ]; then
  echo "Клонирую SuperInstall…"
  mkdir -p "$(dirname "$DEST")"
  git clone --depth 1 "$REPO_URL" "$DEST"
else
  echo "Обновляю SuperInstall…"
  git -C "$DEST" pull --ff-only 2>/dev/null || true
fi

"$DEST/linux/superinstall" --install-manager

echo
echo "✅ Готово! В меню приложений:"
echo "   • Магазин программ"
echo "   • Менеджер программ"
echo "   Двойной клик по любому .AppImage теперь открывает окно установки."
