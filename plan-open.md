# plan-open.md — offene Punkte & vorgeschlagene Verbesserungen

> **Stand:** 2026-11-30, gegen das Repository verifiziert (Review-Pass #2).
> **Review:** Status-/Design-Aussagen gegen den tatsächlichen Code abgeglichen;
> teilweise erledigte Punkte sind jetzt als 🟡 markiert und enger gefasst.
> **Konsolidiert aus:** [`Improved-Widget-Set.md`](Improved-Widget-Set.md),
> [`plan-xtcw-completed.md`](plan-xtcw-completed.md),
> [`drawcanvas-plan.md`](drawcanvas-plan.md).
> Die drei Dokumente bleiben als Historie erhalten; **maßgeblich für offene
> Arbeit ist nur noch diese Datei.**
>
> **Legende:** ⬜ offen · 🟡 teilweise · ✅ erledigt (nur zur Abgrenzung)
> **Priorität:** **P0** = blockiert Alltag/Deployment/Korrektheit ·
> **P1** = blockiert ein Kern-Feature · **P2** = Politur/optional.
> Quellen in Klammern: `[IWS]` = Improved-Widget-Set, `[PXC]` =
> plan-xtcw-completed, `[DCP]` = drawcanvas-plan.

---

## 1. P0 — sofort erledigen

### 1.1 Fehlende P0-Widgets

| # | Widget | Ziel | Hinweise / Bauweise | Status |
|---|---|---|---|---|
| 1.1.1 | **WPlainTextEdit** | Einfacher mehrzeiliger Texteditor für Formulare/Notizen: Style-Guide-Chrome, Zeile/Spalte-Status, Undo/Redo, Clipboard. | Bewusst einfacher als `KaroEd` (Code) und `Wbravo` (Rich). Auf `KaroEd` (abgespeckte Variante) aufsetzen: Zeilenmodell, Undo/Redo und Selection sind dort vorhanden. `WeditMV` ist einzeilig, `Retex` ist Rich-Text und als Basis ungeeignet. LUI-Tag + `tests/widgets/`-Probe + C-Test. `[IWS P0-10]` `[PXC 5]` | ⬜ |
| 1.1.2 | **WIconButton / WToolButton** | SVG/XPM-Icon + optional Text, Toggle, Menü-Pfeil, primary/secondary, `icon_size`. | Auf `Wbutton`/`WpixBtn` aufbauen; ersetzt `WpixBtn` per Alias. Einsatz: Toolbar, File-Chooser, `t1_menu`. `[IWS P0-17]` | ⬜ |
| 1.1.3 | **WSearchField** | Lupe + Clear-Button + Completion, `Enter`/debounced `on-change`. | Auf `WLineEdit` + `IconSVG` + `WListView`-Popup (wie `WComboBoxEdit`) + `XtAppAddTimeOut`-Debounce aufbauen. `WToolTip` ist nur der Hover-Tooltip-Presenter und kein Completion-Popup. Cookbook-Suche ist heute nur ein `WLineEdit` am Modellfilter. `[IWS P0-18]` `[PXC Search/filter]` | ⬜ |

### 1.2 Host- und Build-Robustheit

| # | Aufgabe | Konkret | Status |
|---|---|---|---|
| 1.2.1 | **LUI-Fehler propagieren** | `commander/commander_runner.c` (`lui_bootstrap`): `luaL_dostring`-Fehler beenden bereits mit `-1`; offen ist der geschluckte `lui.load`-Fehler (`if not __ok` → nur `print`, kein Return). Diesen als Fehler propagieren (Return ≠0), Kontext (Datei/Zeile/Sexp-Snippet) ausgeben; optional einheitlich `-LuiStrict` (nicht `--lui-strict`). Verhindert „leeres Fenster startet erfolgreich“ und falsch-positive Smoke-Tests. `[PXC B1/G6]` | 🟡 |
| 1.2.2 | **Vorzeichen im LUI-Zahlenparser** | `lui/parser.lua` `number_raw` (L43): optionales `-` (und ggf. `+`) erlauben, damit `:value -1` parst; Parser-Test ergänzen. `[PXC B2/G7]` | ⬜ |
| 1.2.3 | **`commander_runner` ortsunabhängig** | Hartkodiertes `../lui/?.lua` (L212–213) und `../themes.hdf` (L306) durch Install-Prefix, `-LuiPath`/`XT_LUI_PATH` oder Env-Variable ersetzen; Assets relativ zur App auflösen. `[PXC B3/G5]` | ⬜ |
| 1.2.4 | **Per-App-Smoke-Helper generalisieren** | `cookbook/scripts/smoke-test.sh` und `apps/xedit/tests/smoke.sh` existieren bereits; zu einem wiederverwendbaren `tools/smoke_app.sh` generalisieren (Headless-Start, X11-Fehler zählen, Exit-Code). Noch keine zentrale Implementierung. `[PXC B4/G23]` | 🟡 |

### 1.3 Datenansicht, Modell und Dialoge

| # | Aufgabe | Konkret | Status |
|---|---|---|---|
| 1.3.1 | **`table-view` Zell-Editing** | Editieren über Delegate + `WLineEdit`/`WSpinBox` + `WValidator`; lokales Sortieren muss die Original-Reihenfolge wiederherstellbar machen. `[IWS P0-12]` `[PXC C2/Table UX]` | 🟡 |
| 1.3.2 | **`WModel`-Vertrag vervollständigen** | `flags`, Delegates, Tree-Knoten und ein C-seitiger Fast-Path; ein Modell für `WListView`, `WTableView`, `WTreeView`, `WComboBox`. `[IWS P0-11]` `[PXC Model]` | 🟡 |
| 1.3.3 | **Dialog-Fokus härten** | Vollständige Tab-Falle in `WDialog`, Fokus-Restore zum Öffner; dedizierte `WMessageBox`/`WInputDialog`-API und Validierung im `WInputDialog`. `WDialog` hat `messageType`, `icon`, `details`, `checkbox`, `inputKind`, `inputValue` bereits. `[IWS P0-13]` `[PXC C7]` | 🟡 |
| 1.3.4 | **`WlsMulti`/`WlistMulti` `BadAlloc`** | Pixmap-Größen sind in `WlistMulti` auf 4000 geklemmt (`WlistMulti.widget:787–793`); offen: Pixmap-Erzeugung beim Resize vermeiden (nur bei tatsächlicher Größenänderung neu allozieren) und Regressionstest mit `list-view` in verschachteltem `Gridbox` (`know_bugs.md` ist nachgezogen). `[PXC C1]` | 🟡 |
| 1.3.5 | **Tastatur/Fokus durchziehen** | `WAction.shortcut` verdrahten, Alt-Mnemonics, Tab-Reihenfolge, Enter/Esc, Home/End/PageUp/PageDown, Type-Ahead, Fokusring. `[IWS Cross-cutting 6]` `[PXC Keyboard/focus]` | 🟡 |

### 1.4 Theme und QA

| # | Aufgabe | Konkret | Status |
|---|---|---|---|
| 1.4.1 | **Per-Theme-Screenshot-Baselines** | Layout-Trace-Baselines existieren (`tests/baselines/`, `verify_layout.sh`); visuelle PNG-Baselines pro Theme (hell/dunkel/Cookbook) fehlen. Xvfb-Screenshot + Perceptual-Diff in `run_all_tests.sh` ergänzen. `[PXC Theme/QA]` | 🟡 |
| 1.4.2 | **X11-Fehlercounter in Tests** | Globalen X-Error-Handler installieren und Fehler als Testfehler zählen; per-Test-Handler existiert bereits in 26 C-Tests, ein globaler Zähler in `run_all_tests.sh` fehlt (historisch häufigste unsichtbare Bugs: 65534px-Breiten, abgeschnittener Text). `[PXC E1/G21]` | 🟡 |

---

## 2. P1 — Kern-Features

### 2.1 Widgets

| # | Widget / Aufgabe | Offener Rest | Status |
|---|---|---|---|
| 2.1.1 | **WTreeView** | Lazy Children, Virtualisierung, vollständiges Modell; heute nur MLS-Knoten + Scroll/Fokus/Tastatur. `[IWS P1]` `[PXC D5]` | 🟡 |
| 2.1.2 | **WTableHeader** | Wiederverwendbarer Header aus `WListView` herauslösen; Resize, Sort-Indikator, Ausrichtung. `[IWS P1]` | 🟡 |
| 2.1.3 | **WSortFilterModel / WItemDelegate** | Proxy über `WModel`; Render-/Edit-Hooks inkl. Lua-Custom-Draw. `ProxyModel` (Sort/Filter) existiert in `lui/wmodel.lua`; offen: formales `WSortFilterModel` und `WItemDelegate`. `[IWS P1]` | 🟡 |
| 2.1.4 | **WCompleter / WValidator** | Modellbasierte Completion; Int/Double/Regex-Validatoren, gemeinsam für LineEdit/SpinBox/ComboBox/Dialoge. `WComboBoxEdit` hat Prefix-Filter + Inline-Completion; offen: wiederverwendbarer `WCompleter` + `WValidator`. `[IWS P1]` | 🟡 |
| 2.1.5 | **WFileDialog** | `WfileChooser` polieren: Shortcuts, Multi-Select, Overwrite-Confirm, Recent Places, Tastatur. `[IWS P1]` | 🟡 |
| 2.1.6 | **WColorDialog / WFontDialog** | Theme-bewusste Picker. `[IWS P1]` | ⬜ |
| 2.1.7 | **WDateEdit / WTimeEdit / WDateTimeEdit / WCalendarWidget** | Themed Datum/Zeit. `[IWS P1]` `[PXC D4]` | ⬜ |
| 2.1.8 | **WProgressDialog** | Fortschritt + Cancel. `[IWS P1]` | ⬜ |
| 2.1.9 | **WSplitter konsolidieren** | `WSplitter`/`WPaned` zusammenführen; Tastatur-Resize, Collapse. Zusätzlich: ungeguardete `DEBUG:`-`fprintf` in `WPaned` entfernen/guarden (29 Vorkommen in `WPaned.widget`, z. B. L55, L81, L94, L169, L334, L427, L539, L684) (`know_bugs.md`). `[IWS P1]` | 🟡 |
| 2.1.10 | **WGroupBox** | Titel/checkable, Einsatz in Formularen. `[IWS P1]` | ⬜ |
| 2.1.11 | **WStackedWidget / WWizard** | Seiten-Stacks und mehrstufige Dialoge. `[IWS P1]` | ⬜ |
| 2.1.12 | **WContextMenu** | Rechtsklick-Menüs auf `WAction`. `[IWS P1]` | ⬜ |
| 2.1.13 | **WClipboard** | Text + Rich-Runs (Wbravo), Selection-Owner, Cut/Copy/Paste vereinheitlichen. `[IWS P1]` | 🟡 |
| 2.1.14 | **WDragDrop** | Drag-Source/Drop-Target für Liste/Tabelle/Tree/Editor. `[IWS P1]` | ⬜ |
| 2.1.15 | **WSettings** | Lua-Settings-API über Theme/Persistence-Store. `[IWS P1]` | 🟡 |
| 2.1.16 | **WNotification / WToast** | Kurzlebige Statusmeldungen. `[IWS P1]` | ⬜ |
| 2.1.17 | **WSeparator** | Horizontal/vertikal Theming und Abstände verbessern. `[IWS P1]` | 🟡 |
| 2.1.18 | **WTabWidget** | Schließbare Tabs, Overflow, Drag-Reorder. `[IWS P1]` | ⬜ |

### 2.2 Feinschliff an bestehenden Widgets

| Widget | Offener Rest | Status |
|---|---|---|
| **WSpinBox** | Hold-to-Repeat, Home/End; Double-Support (Format ist heute integer-only); `step` und `format` sind vorhanden. `[IWS P0-6]` | 🟡 |
| **WCheckBox** | Tri-State und Tastatur-Space. `[IWS P0-7]` | 🟡 |
| **WLineEdit** | Validierung, Completion, Passwort-Modus, IME-Politur. `[IWS P0-9]` | 🟡 |
| **WComboBox** | Completion (Editable-Variante ist fertig); Popup-/Theme-Feinschliff. `[IWS P0-5]` | 🟡 |
| **WRadioGroup** | Optionale Beschreibungen, Hover-Politur. `[IWS P0-8]` | 🟡 |
| **WToolTip** | Tooltip bei Tastaturfokus; die dedizierten `tooltip_*`-Rollen sind in allen Themes definiert und werden konsumiert. `[IWS P0-16]` | 🟡 |
| **WProgressBar** | Indeterminate-Animation (heute statisches Segment). `[IWS P0-14]` | 🟡 |
| **WToolBar** | Overflow „»“, Separatoren, Tooltips, primary/secondary. `[IWS P0-3]` | 🟡 |
| **WStatusBar** | Progress-/Selektions-Integration in permanente Widgets. `[IWS P0-4]` | 🟡 |
| **WMenuBar / WPopupMenu / WAction** | Alt-Mnemonics, vollständiges Action-Styling, Submenü-/Icon-Politur, Shortcut-Verdrahtung. `[IWS P0-2]` | 🟡 |
| **WAppWindow** | Slots für Menü/Toolbar/Status sind vorhanden; offen: Tastatur/Fokus. `[IWS P0-1]` | 🟡 |
| **WFormLayout** | Required-Marker, Section-Headings; Hilfetext-Rolle und S/M-Gaps existieren bereits. `[IWS P0-15]` | 🟡 |

### 2.3 Daten, Persistenz, Internationalisierung

| # | Aufgabe | Konkret | Status |
|---|---|---|---|
| 2.3.1 | **JSON / strukturiertes I/O** | Reader `utils/njson_read.c` existiert; offen: Lua-Bindings + Writer. Cookbook schreibt heute Lua-Chunks per `io`. `[PXC D1/G18]` | 🟡 |
| 2.3.2 | **Allgemeine Datei-I/O-Helfer** | Über `task_copy` hinaus (`persistence.lua` nutzt `io`/`os.execute`). `[PXC D2]` | 🟡 |
| 2.3.3 | **Rasterbild-Widget (PNG/JPEG)** | `WAudioChassis` lädt PNG bereits via cairo; ein eigenständiges, wiederverwendbares Raster-Widget für Canvas/DrawCanvas fehlt. `[PXC D3/G17]` | 🟡 |
| 2.3.4 | **i18n / Einheiten** | Lokalisierungs- und Unit-Conversion-Framework. `[PXC D6/G20]` | ⬜ |
| 2.3.5 | **Model→View-Auto-Refresh** | Modelländerung → Widget-Refresh, Selektion → Detail-Binding ohne manuelles `refresh`. `[PXC C6/X1]` | 🟡 |

### 2.4 DrawCanvas

| # | Offener Punkt | Konkret | Status |
|---|---|---|---|
| 2.4.1 | **Scene-/Retained-API + Hit-Testing** | Heute Immediate-Mode-Plugin; Helfer für Objektlisten und Treffer-Test. Dirty-Regionen existieren bereits (`mark_dirty_area`/`damage`). `[DCP §8]` `[IWS QGraphicsView P2]` | ⬜ |
| 2.4.2 | **Lua-Zeichenbrücke** | Roher `draw_canvas_t`-Kontext (X11/GC/Xft) erzwingt C. Vorschlag: einfache 2D-Kommandoliste (`line`, `rect`, `text`, `image`, `path`) aus Lua, in C gerendert. `[DCP §8]` | ⬜ |
| 2.4.3 | **Plugin-Registrierung verallgemeinern** | `drawcanvas`, `iconeditor` und `snake` laufen als drei feste `*_plugin_init`-Aufrufe im Host (`commander_runner.c`: L287–289); offen: generische Registrierung (`drawcanvas_plugin_register(name, cb)`) statt harter Verdrahtung. `[DCP §4/§8]` | ⬜ |
| 2.4.4 | **Scroll-/Wheel-Callback** | Key/Mouse/Tick existieren; Wheel/Touch und Fokusring für Accessibility ergänzen. | ⬜ |
| 2.4.5 | **Tests** | Nur `test_canvas_geometry` + Demo; `tests/test_drawcanvas.c` und `tests/widgets/drawcanvas.lui` ergänzen (Callback feuert, Timer, Doppelbuffer). `[DCP §6]` | ⬜ |
| 2.4.6 | **HiDPI-Skalierung** | Zoom-/Scale-Helfer für Canvas-Koordinaten und Font-Metriken. | ⬜ |

### 2.5 QA

| # | Aufgabe | Konkret | Status |
|---|---|---|---|
| 2.5.1 | **Widget-Verifikationsmatrix** | TRACE(50) + Property-Roundtrip für jede Widget-Klasse; viele Legacy-Klassen sind ungetestet. `[PXC E2/G22]` | 🟡 |
| 2.5.2 | **Tastatur-/Persistenz-/Suchpfade testen** | Diese Pfade sind nur teilweise abgedeckt. `[PXC QA]` | 🟡 |
| 2.5.3 | **Probes für neue Widgets** | `tests/widgets/` für `WPlainTextEdit`, `WIconButton`, `WSearchField` sowie die mp3player-Widgets (C-Tests `test_mp3_widgets.c`/`test_mp3_chassis.c` existieren; LUI-Probes fehlen). `[IWS Testing]` | ⬜ |

---

## 3. P2 — Politur / optional

- **WDockWidget**, **WToolBox**, **WMdiArea**.
- **WGraphicsView/WGraphicsScene** (über `DrawCanvas`/`Canvas`), **WOpenGLWidget**.
- **WWebView**, **WMediaPlayer**, **WSystemTrayIcon** — nur bei konkretem Produktbedarf.
- **WLCDNumber**, **WDial**, Kalender-Extras.
- **WgridView** (Tabellenkalkulations-ähnlich).
- **Accessibility**: accessible names/roles, Fokusringe, reine Tastaturpfade, Screenreader-Hooks.
- **High-DPI**: Font-Metriken, Icon-Skalierung, Tab-Strip, Pixel-Snapping.
- **Input Methods / RTL**, falls benötigt.
- **Distribution**: App-Template/Dist-Packaging (`cookbook/Dockerfile`, `cookbook/dist/` als Basis) finalisieren und dokumentieren. `[PXC A6]`
- **Legacy-Migration abschließen**: Cookbook/`t1_menu`/Demos auf die neuen Widgets, Alt-Widgets einfrieren, tote Xaw-Abhängigkeiten entfernen, finales Set dokumentieren.

---

## 4. Vorgeschlagene Verbesserungen (neu, nicht in den alten Plänen)

1. **`WSearchField` als dünne Komposition, nicht als neues Monster.**
   `WLineEdit` + Lupe (`IconSVG`) + Clear + `XtAppAddTimeOut`-Debounce
   (z. B. 150 ms) + optionales `WListView`-Popup für Completion. Damit bleiben
   Modellfilter und Suche entkoppelt.
2. **Zell-Editing über einen gemeinsamen Edit-Overlay statt Widget pro Zelle.**
   Ein einziger, temporär über der Zelle positionierter Editor
   (`WLineEdit`/`WSpinBox`/`WComboBoxEdit`), gesteuert vom Delegate. Hält die
   „keine per-Cell-Widgets“-Regel ein und ist mit Virtualisierung kompatibel.
3. **C-Fast-Path für `WModel`.** Ein kompaktes C-Array (Zeilen × Spalten,
   String-Interning) plus `gui.set_model_c` als optionale API; Lua-Modelle
   bleiben der bequeme Default. Ziel: 10k Zeilen ohne GC-Druck.
4. **Theme-Screenshot-Baselines pragmatisch halten.** Nur pro Theme ein
   Referenzfenster (App-Shell + Kern-Widgets) statt jedes Widget einzeln;
   Diff über Pixel-Toleranz + Region-Maske. Das deckt die häufigsten
   Regressionsklassen (Kontrast, abgeschnittener Text, fehlender Hintergrund)
   mit wenig Pflegeaufwand ab.
5. **Host-Pfade über eine einzige Ressource.** `-LuiPath`/`XT_LUI_PATH` und
   `-ThemeFile`/`XT_THEME_FILE` zentral auflösen; `package.path`,
   Theme-Suche und App-Assets leiten daraus ab. Reduziert drei verstreute
   Kandidatenlisten auf eine.
6. **LUI-Fehler mit Exit-Code und Kontext.** Bei Parse-/Lade-/Callback-Fehlern
   Datei, Zeile und Sexp-Snippet ausgeben und mit ≠0 beenden; einheitlich
   `-LuiStrict` als Opt-in für CI, damit Alt-Apps weiter toleriert starten.
7. **`WDialog`-Fokus über Xt-Fokus-Traversal statt Handarbeit.**
   Beim Öffnen `XtSetKeyboardFocus` auf das erste fokussierbare Kind, Fokus-
   Widget merken und beim Schließen zurückgeben; Tab-Falle über
   `XtFocusNext`/`XtFocusPrev` mit Wrap-around. Weniger Sonderfälle pro Dialog.
8. **DrawCanvas-Plugin-Registry.** `drawcanvas_plugin_register(name, cb)`
   statt fester Init-Aufrufe; LUI wählt per `:callback "name"`. Erlaubt mehrere
   Zeichen-Plugins (Snake, Icon-Editor, Paint) in einer App und macht
   `commander_runner.c` plugin-agnostisch.
9. **DrawCanvas-Test über ein deterministisches Test-Plugin.** Ein Plugin, das
   in eine Offscreen-Pixmap zeichnet und einen Prüfsummen-/Pixel-Hash liefert;
   damit lassen sich Rendering und Timer ohne Screenshot-Vergleich prüfen.
10. **mp3player-Widgets in die LUI-QA aufnehmen.** `WAudioChassis`, `WVuMeter`,
    `WSeekBar`, `WTransportButton`, `WVfdDisplay`, `WModulePanel`, `WSpectrum`
    haben bereits C-Tests (`tests/test_mp3_widgets.c`,
    `tests/test_mp3_chassis.c`), aber keine `tests/widgets/`-Probes. Mindestens
    Geometrie-/Theme-Probes ergänzen, damit sie nicht still regressieren.
11. **`WSeparator`/`WToolBar` gemeinsame Metriken geben.**
    Ein `separator_*`-Rollen-/Metrik-Satz, den Toolbar, Menü und Formulare
    teilen, verhindert divergierende Abstände.
12. **`run_widget.sh` auf `WAppWindow` umstellen.**
    Der Probe-Harness (`lui/widget_harness.lua`) nutzt noch ein handgebautes
    `Gridbox`; mit `WAppWindow` testen Probes nebenbei die App-Shell und deren
    Slot-Layout.

---

## 5. Empfohlene Reihenfolge

1. **1.2.1 (nur noch Load-Fehler) / 1.2.2** — billig, macht CI und
   Smoke-Tests vertrauenswürdig.
2. **1.1.1–1.1.3** (`WPlainTextEdit`, `WIconButton`, `WSearchField`) — schließt
   die drei fehlenden P0-Widgets und die Cookbook-Suche.
3. **1.3.4** (`WlsMulti`-`BadAlloc`: nur noch Resize-Allokation +
   Regressionstest) — konkreter Crash in listenlastigen UIs.
4. **1.3.1 / 1.3.2** (Zell-Editing, `WModel`-Fast-Path) — größter
   Funktionssprung für Datenansichten.
5. **1.3.3 / 1.3.5** (Dialog-Fokus, Tastatur durchziehen) — Bedienbarkeit.
6. **1.4.1 / 1.4.2 / 2.5.x** (visuelle Baselines, X11-Fehler, Matrix) —
   Gewinne absichern, bevor P1-Widgets dazukommen.
7. **1.2.3 / 1.2.4** (Ortsunabhängigkeit, Smoke-Helper) — Deployment.
8. **2.x** — P1-Widgets und -Plattformfeatures in der Tabellenreihenfolge
   (inkl. `2.1.9`-Cleanup der `WPaned`-Debug-Ausgaben).
9. **3.x** — optional.

---

## 6. Abnahmekriterien (Definition of Done)

Jedes neue oder verbesserte Widget braucht:

- C-Unit-Test (`tests/test_<widget>.c`) für Ressourcen, Callbacks, Tastatur,
  Modell-Updates und Destroy.
- `tests/widgets/<widget>.lui`-Probe über `run_widget.sh`.
- Lua/LUI-Smoke-Test und Demo- oder Cookbook-Nutzung.
- Xvfb-Screenshot-/Layout-Prüfung (Layout, Theme, Kontrast).
- Live-Theme-Wechsel über alle Style-Guide-Rollen.
- Reinen Tastaturpfad (Tab, Pfeile, Enter/Esc, Mnemonics).
- HiDPI-Check (Font-Metriken, Icon-Skalierung).
- Lifecycle-Check (keine Leaks bei Destroy/`os.exit()`).
- Performance-Budget: 10k-Zeilen-Liste/Tabelle bei interaktiver Rate, keine
  per-Row-Widgets.
- Keine ungeguardeten Debug-Ausgaben im Normalpfad (stderr sauber).
- Aufnahme in `run_all_tests.sh`.

---

## 7. Verifiziert erledigt (nicht mehr offen)

Diese Punkte aus den alten Plänen sind laut Repository-Stand **fertig** und
sollen nicht erneut geplant werden:

- Build: Produktionsmodus respektiert `debug_enable`; `distclean` existiert;
  keine Test-Binaries mehr im Git-Index; CI installiert `bison`/`flex`/`swig`/
  `xvfb`/`x11-utils` und fährt `run_all_tests.sh` sowie den Cookbook-Job.
- App-Chrome: `WAppWindow`, `WMenuBar`/`WPopupMenu`/`WAction`, `WToolBar`,
  `WStatusBar`, `WtabWidget`.
- Formulare/Eingaben: `WComboBox` (read-only), `WComboBoxEdit`, `WRadioGroup`,
  `WLineEdit`, `WSpinBox`, `WCheckBox`, `WFormLayout`, `WProgressBar`.
- Datenansichten: `WListView`, `table-view` (Sortierung, Spalten-Resize,
  Sort-Indikator), `WTreeView` (Scroll/Fokus/Tastatur), `WDialog` mit
  Input-Reihe und `gui.alert/confirm/prompt`.
- Theme: `menu_*`, `toolbar_*`, `status_*`, `dialog_*`, `tooltip_*`, `tree_*`,
  `table_*`, `progress_*` sind in allen ausgelieferten Themes definiert und
  werden konsumiert.
- QA: Widget-Probes für die bereits implementierten P0-Widgets; für
  `WPlainTextEdit`, `WIconButton` und `WSearchField` fehlen sie noch (§2.5.3).
  `tests/test_cookbook_widgets.sh` und Layout-Trace-Baselines
  (`tests/baselines/`) existieren.
- `Wretex`-`autoHeight`-Endlosschleife behoben; Cookbook-Workaround entfernt.
- DrawCanvas: Widget, `drawcanvas-draw.{c,h}` (Typ `draw_canvas_t`),
  Key/Mouse/Tick-Callbacks, Timer-Dirty-Repaint, optionaler Doppelbuffer,
  Demo `demo_drawcanvas.lua`; Build und Widget-Registrierung laufen
  automatisch. Die Plugin-Init-Aufrufe bleiben weiterhin fest verdrahtet
  (§2.4.3).
