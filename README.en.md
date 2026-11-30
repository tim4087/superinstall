# SuperInstall

**One-click app installs on Linux** — AppImage, Flathub and Homebrew together.

**[Русский](README.md)**

Downloaded an `.AppImage`? **Double-click it** → a window with checkboxes →
**Install** → the app is in your system with all the shortcuts. Need a
catalog? The built-in **store** searches Flathub, Homebrew and AppImage
catalogs — and you can add your own sources.

![Store](docs/store.png)

## Features

- **AppImage installer**: double-click any downloaded `.AppImage` to get an
  install dialog (desktop/menu shortcut checkboxes, install path, icon
  extracted from the AppImage itself, optional "delete the downloaded file").
- **Store**: search across Flathub (flatpak), Homebrew (brew) and AppImage
  catalogs; built-in catalog (LocalSend, Joplin, AppFlowy, Upscayl, Zettlr,
  VSCodium…); add your own JSON AppImage catalogs or flatpak remotes in the
  settings; one-click no-root Homebrew setup (`~/.linuxbrew`).
- **Manager**: single list of everything installed (AppImage + Flathub +
  Homebrew), launch / open folder / **completely uninstall** (files,
  shortcuts, icons, records).
- **Single-file installers**: `--pack app.AppImage -o installer` bundles an
  app into one self-contained executable you can share (AppImage-style).

![Installer](docs/installer.png)
![Manager](docs/manager.png)

## Install

```bash
git clone https://github.com/tim4087/superinstall.git && cd superinstall
./install.sh
```

Requirements: `python3`, `pygobject` (GTK3), `git`.

## CLI

```
superinstall-manager --store / --settings / --manager
superinstall-manager --install app.AppImage
superinstall-manager --search query
superinstall-manager --list
superinstall-manager --uninstall <name> --silent
superinstall --pack app.AppImage -o installer
```

## Custom sources

In store settings → “Add source”:

- **AppImage catalog (JSON URL)**:
  `{"apps": [{"name": "...", "description": "...", "url": "https://….AppImage"},
  {"name": "...", "gh": "owner/repo"}]}` — `gh` picks the latest `.AppImage`
  from GitHub Releases.
- **Flatpak remote (URL)** — any flatpak repository.

## How it works

The whole Linux app is a single file: an `sh` stub + Python/GTK3 code with an
optional binary payload appended (`SPINST01` footer) — the same file acts as a
script and as a data carrier, which is how single-file installers are built.
The manager and the store are the same script without a payload.

A Windows version (C + WinAPI) lives in `windows/`.

## License

MIT — see [LICENSE](LICENSE).
