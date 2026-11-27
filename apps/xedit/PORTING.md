# Porting xedit to xtcw — plan and status

> Status: **MVP started** — LUI + `KaroEd` editor surface, file open/save,
> undo/redo, find/replace, dirty tracking and a headless smoke test.
> Source analysed: xedit 1.2.2 from `x11-apps` (X.Org, MIT), installed against
> `libXaw.so.7`; UI defaults in `/etc/X11/app-defaults/Xedit` and `Xedit-color`.
> Target: `apps/xedit/`, xtcw widgets, LUI, optional C core.

---

## 1. Verdict

xedit is not lost: it is still packaged, but it is unmaintained and tied to
Athena/Xaw (no Xft). A revival under xtcw is feasible. The only real new widget
is a production multi-line text editor. Everything else already exists in
`wbuild_widgets/`: `WPaned`, `WFormLayout`, `Gridbox`, `HBox`, `VBox`,
`Wbutton`, `Wcheckbox`, `Wlabel`, `WMenuBar`, `Wmenu`, `WPopupMenu`,
`WDialog`, `WfileChooser`, `WfileSelector`, `WListView`, `Wviewport`,
`WSeparator`.

**Base decision (updated):** use **`KaroEd`** as the xedit MVP editor surface.
KaroEd is line-oriented, matches xedit's plain-text model, and is fast: a
benchmark on `commander/COMMANDER_RUNNER_TUTORIAL.md` (27 KB, 843 lines) showed
about 1–4 ms per insert, versus about 400 ms with Wbravo. Wbravo's retex layout
re-flows the whole document on every keystroke, which makes it unsuitable for
plain-text typing at this size. Wbravo remains the rich-text editor and a
reference for piece-table/undo; it is not the xedit typing surface.

KaroEd now provides undo/redo, `set_caret`, `set_selection`, `insert_text` and
`SetFocus` actions. Remaining gaps for xedit:

1. read-only mode and line numbers,
2. multiple views on one buffer for split windows,
3. a piece-table core for very large files (KaroEd uses a line array),
4. extracting the editor core from the UI for the C UI and LUI parity.

---

## 2. Architecture

```text
apps/xedit/
  main.lua              LUI MVP: UI, commands, file I/O, search/replace
  util.lua              pure-Lua UTF-8, file and search helpers
  tests/
    test_util.lua       pure-Lua tests (no X server)
    smoke.sh            headless Xvfb smoke test
  PORTING.md            this document
  README.md             usage
```

Long-term target (after the MVP):

```text
apps/xedit/
  core/                 no Xt/Xaw
    buffer.[ch]         UTF-8 text, line index, dirty flag, filename
    view.[ch]           cursor, selection, scroll, wrap; many views per buffer
    edit.[ch]           insert/delete/replace, undo/redo transactions
    search.[ch]         literal/regex, forward/backward, replace one/all
    file.[ch]           load, atomic save, backups, read-only
    commands.[ch]       named commands: open/save/undo/find/split/...
    lisp/               optional, feature-flagged
  ui_xtcw/              C UI with xtcw widgets
  ui_lui/               LUI UI, same commands
```

Rules:

- `core/` contains no `Widget`, `Display*` or `Xt*` types.
- UI layers call named commands, not buffer internals.
- `WtextEditor` (or a `Wbravo` plain mode) owns display and input, not the only
  copy of the text. Split views share a buffer through the core.
- Keep xedit command names (`save-file`, `find-file`, `split-window`, `undo`,
  `line-edit`, …) for familiarity and testability.

---

## 3. Widget mapping

| xedit / Xaw | xtcw target | Notes |
|---|---|---|
| `Paned` | `WPaned` | main layout, split windows |
| `Form`, `Box` | `WFormLayout`, `Gridbox`, `HBox`, `VBox` | chrome |
| `Command` | `Wbutton` | Quit/Save/Load |
| `Toggle` | `Wcheckbox` | wrap, case, auto-fill |
| `Label` | `Wlabel` | filename, status, messages |
| `MenuButton` + `SimpleMenu` + `SmeBSB`/`SmeLine` | `WMenuBar`, `Wmenu`, `WPopupMenu`, `WSeparator` | File/Edit/Option menus |
| `Dialog` / `TransientShell` / Prompt | `WDialog` | search/replace, confirmations |
| `FileSelectionDialog` | `WfileChooser` / `WfileSelector` | open/save |
| `List`, `Viewport`, `Scrollbar` | `WListView`, `Wviewport` | directory, ispell, scrolling |
| `AsciiText` / `Text` | **`KaroEd` now, `WtextEditor` later** | editor, message, search fields |
| Xaw text actions/translations | `KaroEd` actions + core commands | undo, search, split, indent |

---

## 4. Phases

### M0 — Baseline and inventory (done in plan, source pending)

- [x] Identify xedit version, licence, dependencies and app-defaults.
- [x] Inventory the Xaw widget classes and Xt actions used by xedit.
- [x] Map the Xaw UI to xtcw widgets.
- [ ] Vendor/pin upstream xedit source under `apps/xedit/upstream/` (MIT).
- [ ] Build upstream xedit under Xvfb and capture a baseline widget tree and
      screenshots for regression comparison.

Acceptance: a documented mapping, a pinned source, and a running baseline.

### M1 — Editor core extraction

- [ ] `apps/xedit/core/` with buffer, view, undo, search, file, commands.
- [ ] No Xt/Xaw dependency in the core (`nm -u`, `ldd`).
- [ ] Port file/buffer/undo/search logic from xedit; use `KaroEd`'s line model
      and `Wbravo`'s piece table as references.
- [ ] C unit tests for open/save/undo/search/replace/read-only/backups.

Acceptance: headless core tests pass; `xedit.c` becomes UI + command wiring.

### M2 — Editor widget

Current MVP uses `KaroEd` directly. Done:

- [x] Undo/redo snapshot history with `Ctrl+Z`/`Ctrl+Y`.
- [x] `set_caret`, `set_selection`, `insert_text` and `SetFocus` actions.
- [x] Fast load path: no per-line redraw or callback during `set_text`.

Next steps:

- [ ] Read-only mode and optional line numbers.
- [ ] Multiple views on one buffer for split windows.
- [ ] Large-file test (10 MB); move to a piece-table core if needed.
- [ ] Search/replace in the core rather than only in LUI.
- [ ] Keep `KaroEd` and `Wbravo` tests green.

Acceptance: `make widgets`, LUI demo, keystroke tests, large-file test,
screenshot baseline.

### M3 — C UI with xtcw

- [ ] Replace Xaw chrome with xtcw widgets.
- [ ] Wire xedit actions to commands.
- [ ] File dialogs, menus, status, split views.
- [ ] `ldd` shows no `libXaw`.

Acceptance: open/edit/save/quit, menu actions, search/replace, undo/redo.

### M4 — LUI UI as second UI

- [ ] Same commands as the C UI.
- [ ] `run_lui.sh apps/xedit/main.lua`.
- [ ] Theme/font changes without C changes.

Acceptance: behaviour matches the C UI for the MVP scope.

### M5 — Parity backlog

1. Multiple buffers / file switching
2. Split windows and `other-window`
3. Line-edit mode
4. Regex search/replace
5. Directory window
6. Tags
7. Ispell
8. Lisp integration
9. Internationalisation, backups, read-only, print

Each item gets its own test and acceptance criterion. Lisp/Ispell/Tags do not
block the MVP.

---

## 5. Current MVP scope

Implemented in `apps/xedit/main.lua`:

- LUI window with `KaroEd` editor, menu bar, toolbar and status bar.
- New / Open / Save / Save As / Quit.
- Undo / Redo / Cut / Copy / Paste / Select All via `KaroEd` actions.
- Find… / Find Next / Replace… using pure-Lua search over the editor text.
- Dirty tracking via the `KaroEd` change callback plus a cheap poll fallback.
- UTF-8-aware conversion between byte offsets and `KaroEd` line/column
  coordinates.
- `XEDIT_FILE` to open a file at startup.
- `XEDIT_SMOKE` headless smoke mode.

Non-goals for the MVP: Lisp, Ispell, Tags, split windows, regex, line-edit
mode, multi-buffer, read-only, C core extraction.

---

## 6. Tests

```bash
# pure Lua helpers
lua5.3 apps/xedit/tests/test_util.lua

# headless GUI smoke test
apps/xedit/tests/smoke.sh

# interactive
./run_lui.sh apps/xedit/main.lua
XEDIT_FILE=/tmp/notes.txt ./run_lui.sh apps/xedit/main.lua
```

The smoke test writes a file, edits it, undoes/redoes, finds and replaces text,
saves it, and checks the result. It runs under `xvfb-run` when no `DISPLAY` is
set.

Regression checks for later phases:

- `make` and `make run_tests` stay green.
- `tests/widgets/karoed.lui` and Wbravo tests stay green.
- `ldd` no `libXaw` once the Xaw chrome is gone.
- `nm -u` no Xt symbols in the core.
- Screenshot baselines via `tools/widget_shot.sh`.

---

## 7. Risks and mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| KaroEd line array vs. very large files | slow loads/edits | benchmark 10 MB; move to a piece-table core if needed |
| KaroEd undo snapshots use memory | many edits on large files | `undo_max` caps history (default 200) |
| One buffer per widget | split views need rework | plan buffer/view split in the core |
| KaroEd known bugs | regressions | use `tests/widgets/karoed.lui` and `know_bugs.md` |
| Large files and dirty polling | slow status checks | `KaroEd` change callback updates immediately; poll is fallback |
| Read-only/line numbers missing | feature gap | add to KaroEd or the core in M2/M3 |
| Xft metrics vs. Xaw | cursor/wrap differences | golden tests and property-based cursor tests |
| Upstream source/build | M0 blocked | Debian/Ubuntu source package or X.Org git; pin commit |
| Lisp scope | schedule risk | feature flag, not MVP |

---

## 8. Repo conventions

- `.widget` files are the source of truth; do not edit generated `build/`
  files.
- Run GitNexus impact analysis before editing existing symbols and
  `detect-changes` before committing.
- Record discovered bugs and fixes in `know_bugs.md`.
- Keep the root `make` and `make run_tests` green.
