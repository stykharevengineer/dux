# dux

**Fast, multithreaded disk usage analyzer for the terminal.** Think `du -sh * | sort -h`, but
as a colored tree that instantly shows where your space went.

```
$ dux /usr -d 2 -n 3
  7.1G 100% ████████████████████ /usr
  2.6G  37% ███████░░░░░░░░░░░░░ ├─ local/
  1.9G  27% █████░░░░░░░░░░░░░░░ │  ├─ lib/
  286M   4% █░░░░░░░░░░░░░░░░░░░ │  ├─ go1.24.7/
  242M   3% █░░░░░░░░░░░░░░░░░░░ │  ├─ go1.25.1/
  181M   2% ░░░░░░░░░░░░░░░░░░░░ │  └─ … 11 more
  2.3G  33% ███████░░░░░░░░░░░░░ ├─ lib/
  1.1G  15% ███░░░░░░░░░░░░░░░░░ │  ├─ x86_64-linux-gnu/
  387M   5% █░░░░░░░░░░░░░░░░░░░ │  ├─ llvm-18/
  310M   4% █░░░░░░░░░░░░░░░░░░░ │  ├─ libreoffice/
  618M   9% ██░░░░░░░░░░░░░░░░░░ │  └─ … 55 more
  ...
151,082 files, 15,574 dirs in 0.13s
```

## Features

- **Fast** — parallel directory walk on a work queue (`openat`/`fstatat` on POSIX), faster than `du -sh` on the same tree
- **Correct sizes** — real disk usage (allocated blocks) by default, file length with `-a`; hard links are counted once; symlinks are never followed
- **Readable** — tree with percentage bars, largest entries first, the rest folded into `… N more`
- **Low memory** — only the files that can actually be displayed are kept in memory
- **Scriptable** — `--json` output with the same depth/top-N limits
- **Zero dependencies** — C++17 standard library only; Linux, macOS, Windows

## Build

Requires CMake ≥ 3.16 and a C++17 compiler (GCC 8+, Clang 7+, MSVC 2019+).

```sh
git clone https://github.com/<you>/dux.git
cd dux
cmake -S . -B build
cmake --build build -j
ctest --test-dir build        # run tests
sudo cmake --install build    # installs to /usr/local/bin
```

## Usage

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

### Examples

```sh
dux                               # current directory, 2 levels
dux ~ -d 1 -n 20                  # 20 biggest things in your home dir
dux / -x -m 1                     # root fs only, hide anything under 1%
dux . -e node_modules -e '*.log'  # skip by name
dux ~/projects --json | jq '.children[] | {name, size}'
```

### JSON format

```json
{"name": "/usr/share", "type": "dir", "size": 1280028672, "files": 52254,
 "children": [{"name": "fonts", "type": "dir", "size": 463495168, "files": 492}],
 "other": {"entries": 153, "size": 293113856}}
```

`size` is in bytes; `other` summarizes entries not listed because of `--top` / `--min-percent`.
Several paths produce a JSON array.

Exit code is `0` on success, `1` if some entries could not be read, `2` on bad arguments.

## How it works

1. A pool of worker threads pulls directories from a shared LIFO queue (depth-first keeps memory low).
2. Each worker reads one directory with `fdopendir` + `fstatat(AT_SYMLINK_NOFOLLOW)`, creates child
   nodes for subdirectories and pushes them back to the queue.
3. Only the `--top` largest files per directory are kept; the rest are folded into a counter.
4. After the walk, sizes are summed bottom-up and the tree is rendered.

## Project layout

```
src/scanner.*   parallel filesystem walk
src/render.*    tree and JSON output
src/util.*      glob matching, size formatting, JSON escaping
src/main.cpp    command-line interface
tests/          dependency-free tests (run via ctest)
```

## Contributing

Issues and PRs are welcome. Ideas for next steps: interactive TUI mode, sorting by file count,
filtering by file age, `--exclude-from` file.

## License

MIT
