# simpy: Abhängigkeiten und Code-Pfade

Dieses Tutorial erklärt am Beispiel von `simpy`, wie eine LUI-Anwendung
aufgebaut ist und welchen Weg ein Klick vom Startskript bis zum Widget-Code
nimmt. Es richtet sich an Anwender, die eine eigene LUI-App bauen oder `simpy`
erweitern wollen.

Die zentrale Kette:

```
Startskript
  → commander_runner
  → Lua-Interpreter
  → LUI-Parser/Backend
  → Xt-Widgets
  → Xt-Event
  → Wcl-Callback
  → C-Callback (LUA_callback)
  → Lua-Callback
  → Transport/Player
  → gui.set / xtsetvalue
  → Widget set_values / Redraw
```

## 1. Überblick

`simpy` besteht aus drei Schichten:

| Schicht | Dateien | Aufgabe |
|---|---|---|
| Host | `commander/commander_runner` | Xt-Event-Loop, Theme, Lua-State, C-Bindings |
| LUI | `lui/*.lua`, `wbuild_widgets/*` | S-Expressions parsen, Makros expandieren, Widgets bauen |
| App | `apps/mp3player/*.lua` | Queue, Player, Transport, Callbacks, UI-String |

C bleibt auf die Dinge beschränkt, die C brauchen:

- `mp3engine.so` – DSP/Decoding
- `mp3fft.so` – FFT/Spektrum (von `simpy` nicht genutzt)
- `commander_runner` – Xt/X11/Lua-Host

GUI, Layout, Callbacks und Zustandslogik liegen in Lua.

## 2. Startkette

### 2.1 `run_simpy.sh`

`apps/mp3player/run_simpy.sh`:

1. setzt `MP3PLAYER_ROOT`
2. setzt `MP3PLAYER_CONFIG` (Argument oder `apps/mp3player/config.lua`)
3. baut bei Bedarf `apps/mp3player/c/mp3engine.so`
4. startet:

```bash
exec "$ROOT/run_lui.sh" "$DIR/simpy.lua" \
    -themeFile "$DIR/theme.hdf" -theme default
```

### 2.2 `run_lui.sh`

`run_lui.sh` ist der Wrapper um den Runner:

- löst den Lua-Skriptpfad auf
- wechselt nach `commander/`
- startet `commander_runner` (headless über `xvfb-run`, wenn kein `DISPLAY` gesetzt ist)

```bash
commander_runner -Luafile /pfad/zu/simpy.lua \
    -themeFile /pfad/zu/theme.hdf -theme default
```

Wichtige Runner-Optionen:

| Option | Bedeutung |
|---|---|
| `-Luafile <pfad>` | Lua-Entry-Point (z. B. `simpy.lua`) |
| `-themeFile <pfad>` | Theme-HDF |
| `-theme <name>` | aktives Theme |
| `-Tracelevel <n>` | Trace-Ausgabe |

Wichtig: Der Runner läuft aus `commander/`. Deshalb funktioniert
`package.path = '../lui/?.lua;...'` im Bootstrap.

### 2.3 `commander_runner`

In `commander/commander_runner.c` passiert vor dem App-Skript:

```c
TopLevel = XtOpenApplication(...);   /* Xt-Shell */
XtcwRegister(app);                   /* alle XTCW-Widgetklassen */
XpRegisterAll(app);
theme_init(TopLevel);
task_manager_init(app);
luaxt_init();
L_GLOBAL = luaL_newstate();
luaL_openlibs(L_GLOBAL);
lua_bridge_register_bindings();      /* xtcreate, xtsetvalue, ... */
register_task_lua(L_GLOBAL);
script_process_register(L_GLOBAL);
luaopen_luaxt(L_GLOBAL);
XtAppAddActions(app, ...);           /* LUA-Action */
wcreg_action(TopLevel, "LUA", LUA_action);
wcreg_callback(TopLevel, LUA_callback, "LUA");
WcInitialize(TopLevel);
```

Danach:

1. Theme-Datei laden und Theme auswählen
2. `lui_bootstrap(...)` → App-Skript laden
3. Theme auf alle Widgets anwenden
4. `XtRealizeWidget(TopLevel)`
5. `XtMapWidget(TopLevel)`
6. `XtAppMainLoop(app)`

Der eigentliche Event-Loop ist **Xt**, nicht Lua. `gui.loop()` und
`lui.loop()` werden im Bootstrap absichtlich durch No-Ops ersetzt.

## 3. Lua-Interpreter und LUI-Bootstrap

`lui_bootstrap()` in `commander_runner.c` führt einen kleinen Lua-Chunk aus:

```lua
package.path  = '../lui/?.lua;' .. package.path
package.cpath = '../lui/?.so;' .. package.cpath
local gui = require('gui_xt')
local lui = require('lui')
lui.loop = function() end
gui.loop = function() end
_G.__shell_name__ = '...'
local ok, err = lui.load('/pfad/zu/simpy.lua')
if not ok then print('LUI load error: ' .. tostring(err)) end
```

Wichtig:

- `gui_xt` und `lui` sind damit **vor** dem App-Skript geladen.
- `lui.lua` lädt seinerseits `parser`, `macros`, `backend_xt`, `gui_xt`.
- `lui.lua` setzt `_G.lui = M`; `gui_xt.lua` setzt `_G.gui = M`.
- Eine App kann die Globals `lui`/`gui` technisch ohne `require` nutzen.
  Empfohlen bleibt der explizite `require`, weil er die Abhängigkeit sichtbar
  macht und auch außerhalb des Runners funktioniert.

`lui.load()` unterstützt zwei Formen:

- eine Lua-Datei (wie `simpy.lua`) → wird ausgeführt
- eine reine LUI-S-Expression-Datei → wird direkt an `lui.run()` gegeben

## 4. `simpy.lua`: Entry-Point

`apps/mp3player/simpy.lua` macht der Reihe nach:

```lua
-- 1. Pfade, damit bootstrap/config gefunden werden
package.path  = root .. '/apps/mp3player/?.lua;' .. package.path
package.cpath = root .. '/apps/mp3player/c/?.so;' .. package.cpath

-- 2. Config + Root
local boot = require('bootstrap').init()
local cfg = boot.cfg

-- 3. GUI-/LUI-Module
local lui = require('lui')
local gui = require('gui_xt')

-- 4. App-Module
local Queue     = require('queue')
local Engine    = require('engine')
local Transport = require('transport')
local display   = require('display')
local SimpyCallbacks = require('simpy_callbacks')
local SimpyUI   = require('views.simpy_ui')

-- 5. Queue + Player + Transport
local queue, info = Queue.load(cfg)
local player, engine_type = Engine.create(cfg)
local transport = Transport.new{
    player = player,
    queue = queue,
    cfg = cfg,
    volume = 100,          -- OS-Mixer regelt die Lautstärke
    engine_type = engine_type,
}

-- 6. UI-Callbacks als globale Tabelle exportieren
_G.Simpy = SimpyCallbacks.new{
    transport = transport,
    update = update,
}

-- 7. LUI bauen
local ok, err = lui.run(SimpyUI.build{})
if not ok then error('simpy: ' .. tostring(err)) end

-- 8. UI aktualisieren + Timer
update()
print('SIMPY READY')
xtapptimeout(200, tick)
```

### 4.1 Warum `_G.Simpy`?

Die UI-Callbacks heißen `LUA(Simpy.on_play)` usw. Der C-Callback baut daraus
einen Lua-Chunk:

```lua
Simpy.on_play()
```

Dieser Chunk läuft in der **globalen** Lua-Umgebung. `Simpy` muss deshalb
global erreichbar sein. Die Callback-Funktionen selbst liegen als Closures in
der Tabelle und teilen sich den Upvalue `ctx` (Transport + update).

### 4.2 Queue, Engine, Transport

- `Queue.load(cfg)` liest Playlist/Bibliothek (`playlist_library`, `library`).
- `Engine.create(cfg)` wählt:
  - `player_dsp` → `mp3engine.so` (DSP)
  - sonst `player` → mpg123-Fallback
- `Transport.new` verbindet Player + Queue und kapselt:
  - `toggle_or_play`, `stop`, `next`, `prev`, `next_album`, `prev_album`
  - `seek`, `set_volume`, `update`, `snapshot`, `quit`

`simpy` übergibt `volume = 100`, damit die Lautstärke ausschließlich über den
OS-Mixer läuft.

### 4.3 Timer

`tick()` ruft alle 200 ms:

```lua
transport:update()
update()
xtapptimeout(200, tick)
```

`update()` liest `transport:snapshot()` und aktualisiert Labels und Play-Icon
über `gui.set(...)`.

### 4.4 Autoplay/Autoclose

- `MP3PLAYER_AUTOPLAY=1` → startet nach 200 ms `Simpy.on_play()`
- `MP3PLAYER_AUTOCLOSE=<ms>` → beendet die App nach `<ms>` über
  `Simpy.on_close()`

## 5. UI-String und Widget-Erzeugung

`apps/mp3player/views/simpy_ui.lua` liefert einen String:

```lua
(defmacro transport (id icon label callback)
  (WTransportButton :id id :icon icon :label label :callback callback))

(window :id "win" :title "XTCW Simpy" :width 760 :height 260
  (grid :id "root" ...
    (VBox :id "content" ...
      (Wlabel :id "album" ... :themeFont "font_large")
      (Wlabel :id "title" ... :themeFont "font_ui")
      (HBox :id "buttons" ...
        (transport "prev" "prev" "PREV" "LUA(Simpy.on_prev)")
        ...))))
```

### 5.1 LUI-Pipeline

`lui.run(source)`:

1. `parser.parse(source)` → AST
2. `macros.expand(ast)` → Makros wie `transport` werden zu Widget-Nodes
3. für jeden Top-Level-Node: `backend.build(node)`
4. `gui.manage(first_widget)` für das Root-Fenster

`backend.build` ruft für jeden Node `xtcreate(...)` auf. Das ist ein
C-Binding:

```c
/* commander/xt_bridge.c */
xtcreate_lua()
  → TypedArgListToArgListWithClass(parent, class, ...)
  → XtCreateWidget(name, class, parent, args, n)
  → XtManageChild(w)
```

Damit entstehen echte Xt-Widgets. Die Widget-Klassen kommen aus
`XtcwRegister(app)` (`register_wb.c`), z. B. `Wlabel`, `WTransportButton`,
`Gridbox`, `VBox`, `HBox`.

**Wichtig für das Verständnis des Root-Fensters:** Der Runner erzeugt bereits
`TopLevel` als `sessionShellWidgetClass`. Das LUI-`(window ...)` wird von
`backend_xt.build` für das erste Widget unter dem Root in einen `Gridbox`
umgewandelt und als gemanagtes Kind unter `TopLevel` gehängt. Der Name des
Root-Shells kommt aus `_G.__shell_name__`, das `lui_bootstrap` setzt. Deshalb
gibt es in der App kein zusätzliches Xt-Shell-Widget; `TopLevel` bleibt der
Host.

### 5.2 Property-Mapping

`lui/backend_xt.lua` mappt LUI-Properties auf Xt-Ressourcen:

| LUI | Xt-Ressource |
|---|---|
| `:callback` | `callback` |
| `:on-click` | `callback` |
| `:align` | `alignment` |
| `:smallCaps` | `fontFeatures` |
| `:fontSize` | `fontSize` |
| `:themeFont` | `themeFont` |

Der Callback-String `LUA(Simpy.on_prev)` bleibt zunächst ein String und wird
als `callback`-Ressource am Widget gespeichert.

## 6. Klick-Pfad: Xt → C → Lua

Beispiel: Klick auf **PREV**.

```
X-Server
  → XtAppMainLoop
  → WTransportButton: <Btn1Up> → release()
  → XtCallCallbackList($, $callback, event)
  → Wcl-Callback ("LUA")
  → LUA_callback(w, client_data="Simpy.on_prev", call_data)
  → run_lua_chunk("Simpy.on_prev()")
  → luaL_loadstring + lua_pcall
  → Simpy.on_prev() (Closure in simpy_callbacks.lua)
  → ctx.transport:prev()
  → Transport:prev() → Queue:prev() → player:load(...)
  → ctx.update()
  → gui.set("album", "label", ...)
```

### 6.1 Widget-Seite

`WTransportButton` definiert Translationen:

```c
@trans <Btn1Down>: press()
@trans <Btn1Up>:   release()
```

`release()` ruft:

```c
XtCallCallbackList($, $callback, event);
```

Der `callback`-Resource ist eine Wcl-Callback-Liste. Wcl wurde in
`commander_runner.c` registriert:

```c
wcreg_callback(TopLevel, LUA_callback, "LUA");
```

### 6.2 C-Callback

`LUA_callback()` in `commander/commander_runner.c`:

1. liest `client_data` (z. B. `"Simpy.on_prev"`)
2. trennt Funktionsname und optionales Datenargument
3. baut `funcname()` oder `funcname("data")`
4. führt den Chunk mit `luaL_loadstring` + `lua_pcall` aus

Fehler landen als `Lua CB Error: ...` auf stderr.

### 6.3 Lua-Callback

`Simpy.on_prev` ist eine Closure aus `simpy_callbacks.lua`:

```lua
function api.on_prev()
    ctx.transport:prev()
    ctx.update()
end
```

`ctx` ist ein Upvalue; die Funktion sieht `transport` und `update`, ohne dass
diese global gespeichert sind.

## 7. GUI-Update: Lua → C → Widget

`update()` ruft:

```lua
gui.set("album", "label", "Albumname")
gui.set("title", "label", "Titel")
gui.set("play", "icon", "pause")
```

Der Weg:

```
gui.set(id, prop, value)              (lui/gui_xt.lua)
  → backend_xt.process_property(...)
  → xtsetvalue(widget, prop, value)   (commander/xt_bridge.c)
  → TypedArgListToArgListWithClass(...)
  → XtSetValues(widget, args, n)
  → Widget set_values()
  → Widget redraw()
```

Beispiele:

- `Wlabel.set_values()` aktualisiert `label`, `fontFace`, `fontSize`, Layout
  und zeichnet neu.
- `WTransportButton.set_values()` aktualisiert `icon`/`label` und ruft
  `redraw()`.

`gui.get(id, prop)` geht den umgekehrten Weg über `xtgetvalue` →
`XtGetValues`.

## 8. Xt-Actions und Timer

### 8.1 Xt-Actions

`xtaction(widget, action, ...)` (C) ruft:

```c
XtCallActionProc(widget, action, NULL, args, n);
```

Damit lassen sich Widget-Actions direkt aus Lua auslösen, z. B. `press`,
`release`, `notify`. `simpy` nutzt das nicht, aber Tests und andere Apps
können es verwenden.

`LUA(...)` kann auch als Action registriert werden (`LUA_action`); die
Parameterregeln sind dieselben wie bei Callbacks.

### 8.2 Timer

`xtapptimeout(ms, fn)` (C):

1. legt die Lua-Funktion per `luaL_ref` in der Registry ab
2. ruft `XtAppAddTimeOut(LUAXT_APP, ms, timeout_callback, ...)`
3. `timeout_callback` holt die Funktion und ruft `lua_pcall`

So kommt der 200-ms-Tick in `simpy.lua` zustande, ohne dass die App den
Xt-Event-Loop selbst betreten muss.

## 9. Die drei Lua↔C-Schnittstellen

| Schnittstelle | Richtung | Einstieg | Beispiel |
|---|---|---|---|
| `LUA(expr)` | C → Lua | `LUA_callback` / `LUA_action` | `:callback "LUA(Simpy.on_play)"` |
| `gui.set/get`, `xtsetvalue`, `xtaction` | Lua → C | `gui_xt.lua`, `xt_bridge.c` | `gui.set("play","icon","pause")` |
| Exportierte C-Funktionen/-Module | C → Lua | `lua_bridge.c`, `.so` | `mp3engine.new`, `xtapptimeout` |

Bei `LUA(...)` gilt: Das optionale Datenargument wird als **String** übergeben
(`on_eq("3")`), und der Zielausdruck muss in der globalen Lua-Umgebung
auflösbar sein (deshalb `_G.Simpy`).

Für `simpy` gilt:

- Callbacks: `LUA(Simpy.on_*)` — kein C nötig
- GUI-Updates: `gui.set` — kein C nötig
- DSP: `mp3engine.so` — C nötig
- FFT: `mp3fft.so` — in `simpy` nicht verwendet
- `xtaction`: in `simpy` nicht verwendet

## 10. Abhängigkeiten und Dateien

### 10.1 Host

- `commander/commander_runner` — Xt/X11/Lua-Host
- `run_lui.sh` — Wrapper, setzt cwd und startet den Runner
- `apps/mp3player/run_simpy.sh` — App-Start, Config, Engine-Build

#### Wcl-Compatibility

Der LUI/Commander-Pfad linkt **kein `libwcl`** mehr. Die benötigte Teilmenge
liegt in `utils/wcl_compat.c`:

- `XtRString -> XtRCallback`-Konverter für `LUA(...)` und registrierte Namen
- Callback- und Action-Registry
- Klassen-Registry (`lui_register_class` / `lui_find_class`)
- Widget-Namens-Registry (`lui_widget_by_name`)
- Ressourcentyp-Lookup (`lui_get_resource_type`)
- `MapAg`-Minimalimplementierung in `utils/mapag_compat.c` für `micro_vars`

`libwcl` bleibt optional für die alten `.ad`-Anwendungen (`make wcl`). Der
Commander verlangt jetzt `-Luafile`; der frühere `WcWidgetCreation`-Pfad ohne
Lua ist entfernt.

Wichtig für Erweiterungen: `xtcreate` bekommt den Parent als Widget-Userdata,
nicht als Pfadstring. `backend_xt.lua` gibt deshalb das gerade erzeugte Widget
an seine Kinder weiter.

### 10.2 LUI

- `lui/lui.lua` — `run`, `load`
- `lui/parser.lua` — S-Expression-Parser
- `lui/macros.lua` — `defmacro`, `include`, `lua`-Blöcke
- `lui/backend_xt.lua` — AST → Xt-Widgets, Property-Mapping
- `lui/gui_xt.lua` — `gui.set/get`, `gui.manage`, Handler
- `lui/registry.lua` — Widget-Tags/Aliase
- `lui/list_scrollbar.lua` — Listen-Scrollbar-Helfer

### 10.3 App

- `simpy.lua` — Entry-Point
- `bootstrap.lua` — Root/Pfade/Config
- `config.lua` — Defaults
- `queue.lua` — Queue/Album-Navigation
- `engine.lua` — DSP/mpg123-Auswahl
- `transport.lua` — Player+Queue-Fassade
- `display.lua` — Text-/Zeitformatierung
- `simpy_callbacks.lua` — Callback-Tabelle (`_G.Simpy`)
- `views/simpy_ui.lua` — LUI-String
- `run_simpy.sh` — Startskript

### 10.4 C-Module

- `apps/mp3player/c/mp3engine.c` → `mp3engine.so` (DSP)
- `apps/mp3player/c/mp3fft.c` → `mp3fft.so` (FFT, optional)
- `commander/*.c` — Bindings, Callback-Dispatch, Timer

### 10.5 Daten/Config

- `apps/mp3player/theme.hdf` — Theme (Farben, `font_ui`, `font_large`, ...)
- `MP3PLAYER_CONFIG` — alternative Config-Datei
- `MP3PLAYER_ROOT` — Repo-Root
- `MP3PLAYER_AUTOPLAY`, `MP3PLAYER_AUTOCLOSE` — Test-/Demo-Hooks

## 11. ThemeFont und Fonts

`simpy` nutzt in der UI:

```lua
(Wlabel :id "album" ... :themeFont "font_large")
(Wlabel :id "title" ... :themeFont "font_ui")
```

`Wlabel` löst `themeFont` gegen die aktive Theme-Datei auf. Explizite
`:fontSize`/`:fontFace` funktionieren weiterhin, wenn `fontSize > 0` und
`themeFont` nicht explizit gesetzt ist. Details: `Wlabel.widget`,
`theme.c`.

## 12. Debugging und typische Fehler

### Log-Marker

- `SIMPY READY` — UI wurde gebaut
- `LUI load error: ...` — App-Skript konnte nicht geladen werden
- `LUI Bootstrap Error: ...` — Bootstrap-Chunk fehlgeschlagen
- `Lua CB Error: ...` — Callback-Chunk fehlgeschlagen
- `xtapptimeout callback error: ...` — Timer-Callback fehlgeschlagen
- `xft converter ...` — Font-Konvertierung (meist harmlos)

### Häufige Ursachen

**Button tut nichts**
- Callback-String prüfen: `LUA(Simpy.on_prev)`
- `_G.Simpy` muss vor `lui.run` gesetzt sein
- `Simpy.on_prev` muss eine Funktion in der Tabelle sein

**`Simpy.on_prev` ist nil**
- Tippfehler im Callback-String
- Callback-Tabelle nicht global exportiert

**`gui.set` ohne Wirkung**
- Widget-ID falsch
- Propertyname falsch (siehe `backend_xt.process_property`)
- Widget noch nicht gebaut (vor `lui.run`)

**Fenster leer / keine Widgets**
- `lui.run` gab `nil, err` zurück
- LUI-String fehlerhaft (Klammern, Makro-Argumente)
- Theme/Config fehlt (dann oft Fallback-Theme)

**Timer läuft nicht**
- `xtapptimeout` wurde vor dem Event-Loop registriert? Das ist okay; Xt
  führt ihn im Loop aus.
- App hat den Loop vorzeitig beendet (`xtappexitflag`).

## 13. Erweiterungs-Checkliste

Neuer Transport-Button:

1. Callback in `simpy_callbacks.lua` ergänzen
2. Button im LUI-String ergänzen (`(transport ...)`)
3. ggf. `Transport`-Methode ergänzen
4. `tests/test_simpy.sh` prüfen (Widget wird exposed)
5. Screenshot/Test

Neues Label:

1. `(Wlabel :id "..." :label "..." ...)` im UI-String
2. `gui.set("...", "label", text)` in `update()`
3. ggf. `themeFont` setzen

Neue C-Funktion:

1. C-Funktion in `commander/xt_bridge.c` oder als `.so` implementieren
2. in `lua_bridge_register_bindings()` registrieren
3. in Lua über den globalen Namen oder `require` nutzen

## 14. Tests

```bash
# Headless-Smoke
bash tests/test_simpy.sh

# ThemeFont-Priorität
ASAN_OPTIONS=detect_leaks=0 xvfb-run -a ./run_lui.sh \
    tests/test_wlabel_theme_font.lua \
    -themeFile /pfad/zu/apps/mp3player/theme.hdf -theme default

# Haupt-Player
bash tests/test_mp3player.sh

# Transport-/Queue-/EQ-Module
XTCW_ROOT=. lua5.3 tests/test_mp3_transport.lua
XTCW_ROOT=. lua5.3 tests/test_mp3_queue.lua
XTCW_ROOT=. lua5.3 tests/test_mp3_eq.lua
```

## 15. Kurzreferenz

| Frage | Antwort |
|---|---|
| Wo startet die App? | `apps/mp3player/run_simpy.sh` |
| Wer hostet Xt/Lua? | `commander/commander_runner` |
| Wer baut die UI? | `lui.run(SimpyUI.build{})` |
| Wo ist der UI-String? | `apps/mp3player/views/simpy_ui.lua` |
| Wo sind die Callbacks? | `apps/mp3player/simpy_callbacks.lua` |
| Wie heißt die globale Callback-Tabelle? | `_G.Simpy` |
| Wie wird ein Klick dispatcht? | `XtCallCallbackList` → `LUA_callback` → `lua_pcall` |
| Wie wird die UI aktualisiert? | `gui.set` → `xtsetvalue` → `XtSetValues` |
| Wer macht den Tick? | `xtapptimeout(200, tick)` → Xt-Timer |
| Wo ist der Event-Loop? | `XtAppMainLoop` in `commander_runner.c` |
| Was ist `gui.loop`/`lui.loop`? | Im Runner No-Ops; Xt läuft |
| Wo ist DSP? | `apps/mp3player/c/mp3engine.c` → `mp3engine.so` |
| Wird FFT genutzt? | In `simpy` nein |
