<p align="center">
  <img src="rulo.svg" width="96" alt="Rulo logo">
</p>

<h1 align="center">Rulo</h1>

<p align="center">
  A small, fast spreadsheet for the desktop. One file, no dependencies, and an assistant that works on the sheet you have open.
</p>

<p align="center">
  <a href="https://github.com/znxr/rulo/releases">Releases</a> ·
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

It runs on Linux (x86-64) today, on X11 or XWayland. Windows and macOS are being worked on.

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

## Keyboard

`F1` lists every shortcut.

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
to the provider you chose. Settings and keys stay in `~/.config/rulo`.

## Build from source

Rulo builds with [FTLC](https://github.com/rysana-os/ftlc). `make compiler` downloads the version
Rulo uses, checks it, and puts it in `~/.ftlc`.

```bash
make compiler
make
make test
make install
```

`make install` copies Rulo to `~/.local` and adds it to your applications menu. `make default` also
makes it the app that opens spreadsheets.

## License

[MIT](LICENSE).
