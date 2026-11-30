# SuperInstall

**Установка программ на Linux в один клик** — AppImage, Flathub и Homebrew в одном флаконе.

[![Platform](https://img.shields.io/badge/platform-Linux-blue)]()
[![License: MIT](https://img.shields.io/badge/license-MIT-green)]()
[![Python](https://img.shields.io/badge/python-3-GTK3-blue)]()

**[English](README.en.md)** • Установка • Магазин • Менеджер

Скачал `.AppImage`? **Двойной клик** → окно с галочками → **«Установить»** →
программа в системе со всеми ярлыками. Нужен каталог программ? Встроенный
**магазин** ищет по Flathub, Homebrew и каталогам AppImage — и можно добавлять
свои источники.

![Магазин](docs/store.png)

## Возможности

### 📦 Установщик AppImage (двойной клик)
- двойной клик по любому скачанному `.AppImage` открывает окно установки
  (регистрируется обработчиком типа файлов);
- галочки: **ярлык на рабочий стол**, **ярлык в меню приложений**;
- путь установки на выбор (по умолчанию `~/Applications/<Имя>/`);
- имя, версия и **иконка вытаскиваются из самого AppImage**;
- опция «удалить скачанный файл после установки» (в корзину);
- однофайловые установщики: `--pack файл.AppImage -o Установщик` — один
  самодостаточный файл для передачи другу (как AppImage).

![Установщик](docs/installer.png)

### 🛒 Магазин программ
- поиск сразу по всем источникам или по выбранному;
- **Flathub** (flatpak), **Homebrew** (brew), **каталоги AppImage**;
- встроенный каталог: LocalSend, Joplin, AppFlowy, Upscayl, Zettlr, VSCodium…;
- установка AppImage из каталога идёт через наш установщик — со всеми
  ярлыками и интеграцией;
- свои источники в настройках: **JSON-каталог AppImage по ссылке** или
  **любой flatpak-репозиторий**;
- кнопка установки Homebrew **без root** (в `~/.linuxbrew`).

### 📋 Менеджер программ
- единый список: AppImage + Flathub + Homebrew;
- запуск (двойной клик), открыть папку;
- **полное удаление**: файлы, ярлыки, иконки, записи — подчистую;
- защита: папка удаляется только при наличии маркера `.superinstall`.

![Менеджер](docs/manager.png)

## Установка

```bash
git clone https://github.com/tim4087/superinstall.git && cd superinstall
./install.sh
```

Требования: `python3`, `pygobject` (GTK3), `git` — на Arch:
`sudo pacman -S --needed python pygobject git gtk3`.

После `install.sh` в меню приложений появятся «Магазин программ» и
«Менеджер программ», а двойной клик по `.AppImage` начнёт открывать окно
установки.

## Команды

```
superinstall-manager --store                    # магазин
superinstall-manager --settings                 # настройки
superinstall-manager --manager                  # менеджер
superinstall-manager --install файл.AppImage    # окно установки
superinstall-manager --search запрос            # поиск в терминале
superinstall-manager --list                     # список программ
superinstall-manager --uninstall <имя> --silent # тихое удаление
superinstall --pack файл.AppImage -o Установщик # однофайловый установщик
```

## Свои источники (настройки → «+ Добавить свой источник»)

**Каталог AppImage** — JSON по ссылке:

```json
{
  "apps": [
    {"name": "Моя программа", "description": "что делает",
     "url": "https://example.com/app.AppImage"},
    {"name": "Из GitHub", "description": "по релизам", "gh": "owner/repo"}
  ]
}
```

`url` — прямая ссылка на AppImage, `gh` — репозиторий, из которого возьмётся
последний `.AppImage` из GitHub Releases.

**Flatpak-репозиторий** — URL репозитория (например, Flathub beta), добавится
через `flatpak remote-add --user`.

Настройки хранятся в `~/.config/superinstall/settings.json`.

## Как это устроено

Весь код Linux-версии — **один файл** `linux/superinstall` (~2000 строк,
Python + GTK3):

```
[sh-заглушка][python-код][приклеенная полезная нагрузка]["SPINST01"|размер|кол-во]
```

sh-заглушка вырезает python-часть и запускает её, передав путь к себе —
поэтому файл остаётся и скриптом, и носителем данных (формат «как AppImage»).
Менеджер и магазин — тот же скрипт без нагрузки.

Данные: `~/.local/share/superinstall/` (база `programs.json`, иконки,
менеджер), настройки: `~/.config/superinstall/settings.json`.

В папке `windows/` — та же система для Windows (C + WinAPI): Program Files,
меню «Пуск», реестр, UAC. Кросс-компиляция из Linux: `cd windows && ./build.sh`.

## Откат

Убрать перехват двойного клика: удали строку `application/vnd.appimage=…`
из `[Default Applications]` в `~/.config/mimeapps.list`.
Полное удаление: `flatpak`-программы — через менеджер, файлы SuperInstall —
`rm -rf ~/.local/share/superinstall ~/.config/superinstall` + ярлыки из
`~/.local/share/applications/superinstall-*.desktop`.

## Лицензия

MIT — см. [LICENSE](LICENSE).
