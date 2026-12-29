<p align="center">
  <img src="rulo.svg" width="96" alt="Rulo logo">
</p>

<h1 align="center">Rulo</h1>

<p align="center">
  A small, fast spreadsheet for the desktop. One file, no dependencies, and an assistant that works on the sheet you have open.
</p>

<p align="center">
  <a href="https://rulo.znxr.dev">Website</a> ·
  <a href="#download">Download</a> ·
  <a href="#keyboard">Keyboard</a> ·
  <a href="#command-line">Command line</a> ·
  <a href="#ai-tools">AI tools</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

<p align="center">
  <img src="docs/app.webp" alt="Rulo with a sales workbook open">
</p>

Rulo is written in C++ and draws its own window, without a toolkit or a browser engine. The
whole app is one executable of less than 2 MB.

## Download

| System | File |
|---|---|
| Debian, Ubuntu, Mint (x86-64) | [`rulo-linux-x86_64.deb`](https://github.com/znxr/rulo/releases/latest/download/rulo-linux-x86_64.deb) |
| Fedora (x86-64) | [`rulo-linux-x86_64.rpm`](https://github.com/znxr/rulo/releases/latest/download/rulo-linux-x86_64.rpm) |
| Any other Linux (x86-64) | [`Rulo-linux-x86_64.AppImage`](https://github.com/znxr/rulo/releases/latest/download/Rulo-linux-x86_64.AppImage) |
| macOS 13 or later (Apple silicon) | [`Rulo-macos-arm64.dmg`](https://github.com/znxr/rulo/releases/latest/download/Rulo-macos-arm64.dmg) |
| Windows 11 (x64) | [`rulo-windows-x86_64.exe`](https://github.com/znxr/rulo/releases/latest/download/rulo-windows-x86_64.exe) |

Rulo looks for a new version once a day and tells you when there is one. It installs it only when you
click, after checking the SHA-256 of the download. The `.deb` and `.rpm` do not replace themselves: download
the new one and install it the same way.

**Linux.** It needs X11 or XWayland, which every common desktop has. The `.deb` and `.rpm` add Rulo to your
applications menu:

```bash
sudo apt install ./rulo-linux-x86_64.deb
sudo dnf install ./rulo-linux-x86_64.rpm
```

The AppImage needs no installation: make it executable and open it. For the terminal alone, there is also a
single executable:

```bash
mkdir -p ~/.local/bin
curl -fL -o ~/.local/bin/rulo https://github.com/znxr/rulo/releases/latest/download/rulo-linux-x86_64
chmod +x ~/.local/bin/rulo
```

**macOS.** Open the disk image and drag Rulo into Applications. Rulo is not notarized by Apple, so the
first time macOS refuses to open it: go to System Settings › Privacy & Security and click **Open
Anyway**. For the terminal, run
`sudo ln -s /Applications/Rulo.app/Contents/MacOS/rulo /usr/local/bin/rulo`.

**Windows.** It is one program with nothing to install: put it in any folder and open it. Rulo is not
signed, so SmartScreen may warn you: click **More info**, then **Run anyway**.

## What it does

**Files.** Opens and saves CSV, TSV and Excel (`.xlsx`), and opens OpenDocument (`.ods`). When an
Excel file has something Rulo does not keep, such as images or pivot tables, it asks before
saving over it.

**Formulas.** More than 100 functions, among them `XLOOKUP`, `SUMIFS`, `SUMPRODUCT` and `INDEX`, with
references to other sheets.

**Charts.** Columns, bars, lines and pies that follow their cells.

**Format.** Colors, styles, borders, merged cells, number and date formats, frozen rows, filters
and sorting, in a light or a dark theme.

**Assistant.** A side panel that reads and changes the sheet in front of you, with undo. It works
with Claude Code or Codex if you have them installed, or with your own Anthropic or OpenAI key.

Rulo has no macros, pivot tables or real-time collaboration.

## Benchmark

`make bench`, on the free machines of GitHub Actions. They are shared and modest, so your computer is
probably faster. The CSV has 3 million rows and weighs 115 MB.

| | Linux | macOS | Windows |
|---|--:|--:|--:|
| Draw the whole window | 0.41 ms | 0.54 ms | 0.45 ms |
| Open the CSV | 157 ms | 62 ms | 116 ms |
| `SUM` of a column of the CSV | 41 ms | 13 ms | 35 ms |
| `SUMIFS` with two conditions over the CSV | 9 ms | 6 ms | 8 ms |
| `XLOOKUP` of its last row | 65 ms | 42 ms | 64 ms |
| Sort the CSV by a number | 153 ms | 215 ms | 240 ms |
| Save the CSV | 326 ms | 415 ms | 1224 ms |
| Open an Excel file with 100,000 rows | 231 ms | 193 ms | 193 ms |
| Save that Excel file | 158 ms | 183 ms | 364 ms |

Best of several runs where the test can be repeated, on `ubuntu-24.04`, `macos-26` and `windows-2025`,
on December 28, 2026. The times to save include waiting for the disk.

## Keyboard

`F1` lists every shortcut. On a Mac, use `⌘` in place of `Ctrl`.

| | |
|---|---|
| Open, save, save as | `Ctrl+O`, `Ctrl+S`, `Ctrl+Shift+S` |
| Undo, redo | `Ctrl+Z`, `Ctrl+Y` |
| Find | `Ctrl+F` |
| Filter | `Ctrl+Shift+L` |

## Command line

```bash
rulo sales.xlsx                       # open a window
rulo sales.csv -e 'SUM(C:C)'          # calculate a formula
rulo sales.xlsx -s Summary -p         # print the values of a sheet
rulo sales.xlsx -o sales.csv          # convert
cat sales.csv | rulo - -e 'MAX(C:C)'  # read standard input
```

PowerShell doesn't wait for programs that have a window, so pipe the result there:
`.\rulo-windows-x86_64.exe sales.csv -e 'SUM(C:C)' | more`.

## AI tools

`rulo --mcp` is an [MCP](https://modelcontextprotocol.io) server. It works on the window you have
open, live, or on files without a window.

```bash
claude mcp add rulo -- rulo --mcp
codex mcp add rulo -- rulo --mcp
```

## Your data

Rulo has no account and no telemetry. It goes online once a day to look for a new version, which you
can turn off in Settings, and when you use the assistant, which sends what it reads from your sheet
to the provider you chose. Settings and keys stay in
`~/.config/rulo`, or `%APPDATA%\rulo` on Windows.

## Build from source

Rulo builds with [FTLC](https://github.com/rysana-os/ftlc) on Linux and [Zig](https://ziglang.org)'s C++
compiler for macOS and Windows. `make compiler` downloads the versions Rulo uses, checks them, and puts
them in `~/.ftlc`. On a Mac you also need Xcode's command line tools.

```bash
make compiler
make
make test
make bench
```

On Linux, `make install` copies Rulo to `~/.local` and adds it to your applications menu, `make default`
also makes it the app that opens spreadsheets, `make packages` builds the `.deb`, `.rpm` and AppImage,
and `make rulo.exe` builds it for Windows. On a Mac, `make Rulo.app` builds the app.

## License

[MIT](LICENSE).
