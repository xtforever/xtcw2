# xedit on xtcw

A modern revival of the classic X11 `xedit` editor, built with xtcw widgets and
LUI. The current MVP uses `KaroEd` as the editor surface: a line-oriented
plain-text editor with UTF-8, selection, clipboard and undo/redo. KaroEd keeps
typing responsive on large text files; Wbravo's retex layout re-flows the whole
document per keystroke and is reserved for rich text.

## Run

```bash
# from the repository root
./run_lui.sh apps/xedit/main.lua

# open a file at startup
XEDIT_FILE=/tmp/notes.txt ./run_lui.sh apps/xedit/main.lua
```

When `DISPLAY` is unset, `run_lui.sh` uses `xvfb-run` automatically.

## Features (MVP)

- New / Open / Save / Save As / Quit
- Undo / Redo / Cut / Copy / Paste / Select All
- Find… / Find Next / Replace…
- Dirty tracking and an unsaved-changes prompt on quit
- UTF-8-aware search and selection
- `XEDIT_SMOKE` headless smoke mode

Keyboard shortcuts: `Ctrl+Z` undo, `Ctrl+Y` redo, `Ctrl+C` copy, `Ctrl+X` cut,
`Ctrl+V` paste, `Ctrl+A` select all.

## Test

```bash
lua5.3 apps/xedit/tests/test_util.lua
apps/xedit/tests/smoke.sh
```

## Status

The full porting plan, widget mapping, phases and risks are in
[`PORTING.md`](PORTING.md). The MVP deliberately keeps search/replace and file
I/O in Lua; the next steps are read-only/line numbers, split views and
extraction of a reusable editor core for the C UI.
