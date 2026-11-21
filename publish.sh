#!/bin/bash
# publish.sh — публикация SuperInstall на GitHub (запускать, когда будет готов войти)
set -e
export PATH="$PATH:$HOME/tools/gh-cli/bin"

REPO=superinstall   # название репозитория

if ! gh auth status >/dev/null 2>&1; then
  echo "=== Вход в GitHub ==="
  echo "Сейчас появится код — открой https://github.com/login/device и введи его."
  gh auth login -h github.com -p https --web
fi

echo "=== Публикую: $REPO (публичный) ==="
cd "$(dirname "$0")"
git push -u origin main 2>/dev/null || {
  gh repo create "$REPO" --public --description "Установка программ на Linux в один клик: AppImage, Flathub, Homebrew — установщик, магазин и менеджер" --source . --push
}

echo
echo "✅ Готово: https://github.com/$(gh api user -q .login)/$REPO"
echo "Не забудь поправить ссылку в README.md (git clone …) и install.sh!"
