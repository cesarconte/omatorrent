# Omatorrent

![Omatorrent](docs/screenshot.png)

Multi-tracker torrent search for [Omarchy](https://omarchy.org), integrated directly with **Transmission** (`transmission-gtk` / `transmission-qt`).

Built in C++ and Qt Quick (Material) following Omarchy's desktop conventions: live palette and light/dark switching, Hyprland window corner rounding, live desktop language switching (with RTL support), XDG Desktop Portal file picker for custom plugins, and a standalone `nova3` search runtime.

## Features

- **Direct Transmission integration:** Sends `magnet:` URIs straight to `transmission-gtk` (falling back to `transmission-qt` or `xdg-open`), and resolves remote `.torrent` links transparently through `nova2dl.py` before handing them off.
- **Standalone `nova3` runtime:** Bundles `nova2.py`, `nova2dl.py`, `novaprinter.py`, `helpers.py`, `socks.py`, and 11 search engines (EZTV, Jackett, Kickasstorrents, LimeTorrents, The Pirate Bay, Solid Torrents, The RarBg, TorLock, TorrentProject, torrents-csv, YTS) with no qBittorrent dependency.
- **Parallel streaming & deduplication:** Launches one asynchronous `python3 -I` subprocess per enabled engine with a 15-second watchdog, streaming results as they arrive and deduplicating by `btih` infohash.
- **Omarchy-native UI:** Follows `~/.local/state/omarchy/current/theme/colors.toml`, `hyprctl` `decoration:rounding` via Hyprland's event socket, and `~/.config/omarchy/language` (`en`, `es`, `da`, `ar` included).
- **Plugin management:** Enable, disable, remove, check for upstream updates, or install custom `.py` `nova3` plugins via `org.freedesktop.portal.FileChooser`.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+F` / `/` | Focus search |
| `Ctrl+L` | Filter results |
| `Up` / `Down` | Select torrent |
| `Return` | Download in Transmission |
| `C` | Copy magnet or torrent link |
| `O` | Open description page |
| `S` | Toggle seeded-only filter |
| `Ctrl+B` | Toggle sidebar |
| `Ctrl+E` | Manage engines |
| `Ctrl+U` | Update engines |
| `Ctrl+T` | Open Transmission |
| `Escape` | Stop search or close dialog |
| `?` / `F1` | Show or hide shortcuts |
| `Q` / `Ctrl+Q` | Quit |

## Build and test

Dependencies on Arch / Omarchy:

- `qt6-base`, `qt6-declarative`, `qt6-svg`, `qt6-wayland`, `xdg-desktop-portal`, `hicolor-icon-theme`, `python`, `transmission-gtk` (or `transmission-qt`)
- Build dependencies: `cmake`, `gcc`, `make`

```bash
./bin/build
./bin/test -V
```

Install into `~/.local` so it appears in the Omarchy app launcher (`Super + Space`):

```bash
cmake --install build --prefix ~/.local
```

Run with sample open-source torrents:

```bash
omatorrent --demo
```
