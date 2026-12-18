<p align="center">
  <img src="packaging/icons/dux-256.png" width="112" alt="dux logo">
</p>

<h1 align="center">dux</h1>

<p align="center">
  <b>See where your disk space went.</b><br>
  A fast, beautiful disk usage explorer for Windows, macOS and Linux.<br>
  <sub>a stykharev production</sub>
</p>

<p align="center">
  <a href="README.ru.md">Русская версия</a>
</p>

![dux showing /usr as a treemap](docs/screenshots/results.png)

## Features

- **Interactive treemap.** Every folder is a rectangle sized by how much space it takes, nested up to 4 levels deep. Hover for details, double-click to dive in, `Backspace` to go back.
- **Fast.** A multithreaded scanner reads 100,000+ files per second. A live radar screen shows progress, and you can cancel at any time.
- **Answers the real question.** Three views side by side:
  - **Contents**: the current folder, sortable by size, name or file count.
  - **Largest files**: the biggest files anywhere in the scan, one click away from their folder.
  - **File types**: space by category (video, images, archives, code…) and by extension.
- **Color by folder or by file type.** The legend, the list and the treemap use the same colors.
- **Three themes:** *Nebula* (deep space), *Daylight* (clean and light) and *Phosphor* (a retro green CRT terminal with a monospace font).
- **English and Russian UI.** The system language is picked automatically.
- **Easy to use.** Quick-start tiles for Home, Desktop, Downloads… and every drive with its free space, a list of recent scans, drag & drop a folder onto the window, a themed folder browser, and a right-click menu (open, show in file manager, copy path, scan only this folder).
- **Correct numbers.** Real on-disk usage by default (or file length, if you prefer). Hard links are counted once, symlinks are never followed, and `/proc`, `/sys` and macOS firmlink duplicates are skipped.
- **Also a CLI.** The `dux` command prints the same analysis as a colored tree or as JSON.
- **Small and self-contained.** Written in C++17 and drawn with the GPU (Dear ImGui + OpenGL). No Qt, no Electron. The fonts are embedded.

## Screenshots

| Scanning | File types |
|---|---|
| ![Scanning](docs/screenshots/scanning.png) | ![File types](docs/screenshots/file-types.png) |
| **Daylight theme** | **Phosphor theme** |
| ![Daylight](docs/screenshots/theme-daylight.png) | ![Phosphor](docs/screenshots/theme-phosphor.png) |

![Start screen](docs/screenshots/welcome.png)

## Download

Ready-made builds are attached to every [release](../../releases):

| Platform | File | Notes |
|---|---|---|
| Windows 10/11 (x64) | `dux-<version>-windows-x64.zip` | Run `Dux.exe`. The command-line tool is `dux-cli.exe`. |
| macOS 10.15+ (Apple Silicon and Intel) | `dux-<version>-macos-universal.zip` | The app is not notarized. On first launch, right-click `Dux.app` and choose **Open**, or run `xattr -dr com.apple.quarantine Dux.app`. |
| Linux (x86-64) | `dux-<version>-linux-x86_64.tar.gz` | Run `./dux-gui`. A `.desktop` file and an icon are included. |

To scan protected folders on macOS (Desktop, Documents, Mail…), give Dux **Full Disk Access** in *System Settings → Privacy & Security*.

## Build from source

You need CMake 3.16 or newer and a C++17 compiler (MSVC 2019+, Clang 10+ or GCC 9+).
Dear ImGui and GLFW are downloaded automatically when you configure the project.

```sh
git clone https://github.com/<you>/dux.git
cd dux
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release      # run the tests
```

Linux also needs the X11 and OpenGL headers:

```sh
# Debian / Ubuntu
sudo apt install libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev libxkbcommon-dev
# Fedora
sudo dnf install libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel mesa-libGL-devel libxkbcommon-devel
```

The build produces:

| | Windows | macOS | Linux |
|---|---|---|---|
| Desktop app | `build/Release/Dux.exe` | `build/Dux.app` | `build/dux-gui` |
| Command-line tool | `build/Release/dux-cli.exe` | `build/dux` | `build/dux` |

Build options:

| Option | Default | Meaning |
|---|---|---|
| `DUX_BUILD_GUI` | `ON` | Build the desktop app |
| `DUX_BUILD_CLI` | `ON` | Build the `dux` command |
| `DUX_BUILD_TESTS` | `ON` | Build the tests |
| `DUX_GLFW_WAYLAND` | `OFF` | Native Wayland on Linux (X11/XWayland works everywhere) |

For offline builds, point CMake at local checkouts:
`-DFETCHCONTENT_SOURCE_DIR_IMGUI=/path/to/imgui -DFETCHCONTENT_SOURCE_DIR_GLFW=/path/to/glfw`.

`sudo cmake --install build` installs the binaries on Linux, along with the `.desktop` file and the icon.

## Using the app

Start it, then pick a folder: type a path, click a quick-start tile, choose **Browse**, or drop a folder onto the window.
You can also pass a folder on the command line: `dux-gui ~/Downloads`.

| Action | Mouse | Keyboard |
|---|---|---|
| Open a folder | Double-click it in the treemap or the list | `Enter` on the selected folder |
| Go up | ↑ button, a breadcrumb, or the mouse *back* button | `Backspace` or `Alt + ←` |
| Context menu | Right-click a block or a row | |
| Rescan | ⟳ button | `F5` or `Ctrl + R` |
| Scan another folder | Search button, or click the logo | `Ctrl + O` (`⌘ O` on macOS) |
| Cancel a scan | **Cancel** | `Esc` |

In the top bar, **Color** switches between coloring by folder and by file type, and **Depth** sets how many levels the treemap nests.
The theme, the language and the size mode (on disk or file length) are in ⚙ **Settings**, and they are remembered between launches.

## Command-line tool

```
$ dux /usr -d 2 -n 3
  7.1G 100% ████████████████████ /usr
  2.6G  37% ███████░░░░░░░░░░░░░ ├─ local/
  1.9G  27% █████░░░░░░░░░░░░░░░ │  ├─ lib/
  286M   4% █░░░░░░░░░░░░░░░░░░░ │  ├─ go1.24.7/
  242M   3% █░░░░░░░░░░░░░░░░░░░ │  ├─ go1.25.1/
  181M   2% ░░░░░░░░░░░░░░░░░░░░ │  └─ … 11 more
  ...
151,082 files, 15,574 dirs in 0.13s
```

```
dux [OPTIONS] [PATH...]

  -d, --depth N          levels of the tree to show (default: 2)
  -n, --top N            entries shown per directory, 0 = all (default: 10)
  -m, --min-percent P    hide entries smaller than P% of the total
  -a, --apparent         use file length instead of disk usage
  -x, --one-file-system  do not cross filesystem boundaries
  -e, --exclude GLOB     skip entries whose name matches GLOB (repeatable)
  -j, --threads N        worker threads (default: number of CPUs)
  -b, --bytes            print exact byte counts
  -w, --bar-width N      width of the usage bar (default: 20)
      --json             print JSON instead of a tree
      --ascii            use ASCII characters only
      --no-color         disable colors (also honored: NO_COLOR env var)
```

`dux ~/projects --json | jq '.children[] | {name, size}'`: `size` is in bytes, and `other` sums up the entries hidden by `--top` or `--min-percent`.
The exit code is `0` on success, `1` if some entries could not be read, and `2` on bad arguments.

## How it works

1. A pool of worker threads takes directories from a shared LIFO queue. Going depth-first keeps memory low.
2. Each worker reads one directory with `fdopendir` + `fstatat(AT_SYMLINK_NOFOLLOW)` on POSIX, or `std::filesystem` on Windows, and pushes the subdirectories it finds back onto the queue.
3. Only the 200 largest files of each folder are kept in memory. The rest are folded into a "smaller files" block. Sizes per extension are collected on the fly.
4. After the walk, sizes are summed bottom-up and children are sorted. The GUI lays out a [squarified treemap](https://www.win.tue.nl/~vanwijk/stm.pdf) every frame, and only for what is visible.
5. The UI is an immediate-mode Dear ImGui app. It redraws continuously only while something moves (scanning, transitions). Otherwise it sleeps until input arrives.

## Project layout

```
src/core/        scanner, treemap layout, file categories, text/JSON report (no GUI deps)
src/cli/         the dux command
src/gui/         desktop app: screens, treemap view, themes, widgets, i18n, platform glue
assets/fonts/    embedded fonts (OFL) + licenses
assets/icons/    raw window icons (generated)
packaging/       app icons (.ico/.icns/.png), Info.plist, Windows resources, .desktop file,
                 make_icons.py to regenerate the icons
cmake/           dependency fetching and asset embedding
tests/           dependency-free tests, run by ctest
.github/         CI for all three platforms + sanitizers; tag-triggered release builds
```

## Releasing

Push a tag such as `git tag v0.2.0 && git push --tags`. GitHub Actions then builds the Windows, macOS (universal) and Linux packages and attaches them to a new release.

## Contributing

Issues and pull requests are welcome. Some ideas: moving files to the trash from the context menu, filtering by date, comparing two scans, a sunburst view, more languages.

## License

MIT © 2026 stykharev production. The bundled fonts are under the SIL Open Font License. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<p align="center"><sub>a <b>STYKHAREV PRODUCTION</b></sub></p>
