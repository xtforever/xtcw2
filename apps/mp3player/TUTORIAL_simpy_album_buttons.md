# simpy um Prev/Next-Album erweitern

Diese Anleitung zeigt, wie der minimale `simpy`-Player um zwei Buttons
erweitert wird: **PREV ALBUM** und **NEXT ALBUM**.

Der Stand in diesem Repository enthält die Änderungen bereits. Die Schritte
lassen sich aber genauso in einer eigenen Kopie nachvollziehen.

## Ziel

`simpy` soll zusätzlich zur Track-Navigation die Album-Navigation anbieten:

```
[ PREV ALBUM ] [ PREV ] [ PLAY ] [ STOP ] [ NEXT ] [ NEXT ALBUM ]
```

## Voraussetzungen

- `simpy` startet bereits:
  ```bash
  ./apps/mp3player/run_simpy.sh
  ```
- `transport.lua` bietet die nötigen Methoden schon an:
  - `transport:prev_album()`
  - `transport:next_album()`
- `queue.lua` delegiert an `playlist_library.prev_album()` /
  `next_album()`. Die Album-Gruppen entstehen aus `albumartist` + `album`.

Es sind **keine C-Änderungen** nötig. Die neuen Buttons laufen komplett über
LUI und Lua-Callbacks.

## Überblick: Wer macht was?

```
simpy.lua
  └── _G.Simpy = SimpyCallbacks.new{ transport=..., update=... }

views/simpy_ui.lua
  └── WTransportButton :callback "LUA(Simpy.on_prev_album)"

simpy_callbacks.lua
  └── api.on_prev_album = function() ctx.transport:prev_album() ... end
```

## Schritt 1: Callbacks ergänzen

Datei: `apps/mp3player/simpy_callbacks.lua`

In `M.new(ctx)` neben `on_prev` / `on_next` einfügen:

```lua
function api.on_prev_album()
    ctx.transport:prev_album()
    ctx.update()
end

function api.on_next_album()
    ctx.transport:next_album()
    ctx.update()
end
```

Wichtig ist das `ctx.update()` danach: Es aktualisiert Album-/Titel-Label und
das Play-/Pause-Icon, falls der neue Track einen anderen Zustand hat.

## Schritt 2: Layout und Buttons

Für die Buttons gibt es zwei LUI-Varianten. `simpy` nutzt aktuell die
**VBox/HBox**-Variante; die frühere **Gridbox**-Variante bleibt als Vergleich
dokumentiert.

### Variante A: Gridbox (vorher)

Die erste simpy-Version nutzte ein `Gridbox` mit expliziten Koordinaten:

```lua
(window :id "win" :title %q :width 760 :height 260 :background "#141210"
  (grid :id "root" :weightx 1 :weighty 1
    (Wlabel :id "album" :label %q
            :gridx 0 :gridy 0 :gridWidth 6 :weightx 1 :weighty 0 :fill 3 ...)
    (Wlabel :id "title" :label %q
            :gridx 0 :gridy 1 :gridWidth 6 :weightx 1 :weighty 0 :fill 3 ...)
    (WTransportButton :id "prevalbum" :icon "prev_album" :label "PREV ALBUM"
            :gridx 0 :gridy 2 :weightx 1 :weighty 1 :fill 3
            :callback "LUA(Simpy.on_prev_album)")
    (WTransportButton :id "prev" :icon "prev" :label "PREV"
            :gridx 1 :gridy 2 :weightx 1 :weighty 1 :fill 3
            :callback "LUA(Simpy.on_prev)")
    (WTransportButton :id "play" :icon "play" :label "PLAY"
            :gridx 2 :gridy 2 :weightx 1 :weighty 1 :fill 3
            :callback "LUA(Simpy.on_play)")
    (WTransportButton :id "stop" :icon "stop" :label "STOP"
            :gridx 3 :gridy 2 :weightx 1 :weighty 1 :fill 3
            :callback "LUA(Simpy.on_stop)")
    (WTransportButton :id "next" :icon "next" :label "NEXT"
            :gridx 4 :gridy 2 :weightx 1 :weighty 1 :fill 3
            :callback "LUA(Simpy.on_next)")
    (WTransportButton :id "nextalbum" :icon "next_album" :label "NEXT ALBUM"
            :gridx 5 :gridy 2 :weightx 1 :weighty 1 :fill 3
            :callback "LUA(Simpy.on_next_album)")
  ))
```

Merkmale:

- jede Zelle wird über `gridx`/`gridy`/`gridWidth` adressiert
- `weightx`/`weighty`/`fill` steuern, wie freier Platz verteilt wird
- sehr flexibel, aber viele Koordinaten

### Variante B: VBox/HBox (aktuell)

Die aktuelle `simpy`-Version nutzt verschachtelte Boxen:

```lua
(defmacro transport (id icon label callback)
  (WTransportButton :id id :icon icon :label label :callback callback))

(window :id "win" :title %q :width 760 :height 260 :background "#141210"
  (grid :id "root" :weightx 1 :weighty 1
    (VBox :id "content" :vgap 6 :background "#141210"
            :gridx 0 :gridy 0 :gridWidth 1 :weightx 1 :weighty 1 :fill 3
      (Wlabel :id "album" :label %q ...)
      (Wlabel :id "title" :label %q ...)
      (HBox :id "buttons" :hgap 6 :background "#141210"
        (transport "prevalbum" "prev_album" "PREV ALBUM" "LUA(Simpy.on_prev_album)")
        (transport "prev" "prev" "PREV" "LUA(Simpy.on_prev)")
        (transport "play" "play" "PLAY" "LUA(Simpy.on_play)")
        (transport "stop" "stop" "STOP" "LUA(Simpy.on_stop)")
        (transport "next" "next" "NEXT" "LUA(Simpy.on_next)")
        (transport "nextalbum" "next_album" "NEXT ALBUM" "LUA(Simpy.on_next_album)")
      )
    )
  ))
```

Merkmale:

- `VBox` stapelt seine Kinder von oben nach unten, `HBox` von links nach rechts.
- Beide verteilen den verfügbaren Platz **gleichmäßig** auf ihre Kinder; es gibt
  kein `weightx`/`weighty`/`fill` wie bei `Gridbox`.
- `vgap`/`hgap` setzen die Abstände zwischen den Kindern.
- `VBox`/`HBox` melden dem Parent ihre **bevorzugte** Größe. Ein `VBox` direkt
  unter `window` bleibt deshalb auf Preferred-Größe; die Buttons würden nur
  56 px hoch und die zweizeiligen Labels (`PREV ALBUM`) würden abgeschnitten.
- Deshalb liegt die `VBox` hier in einem **Gridbox-Filler** mit
  `:weightx 1 :weighty 1 :fill 3`. Der Filler gibt der `VBox` die volle
  Fensterfläche; die eigentliche Anordnung ist trotzdem
  `VBox(Label, Label, HBox(Buttons))`.
- Die `VBox` verteilt ihre Höhe auf drei Kinder; die `HBox` bekommt dadurch
  genug Höhe für die zweizeiligen Button-Labels.

### `defmacro` für die Transport-Buttons

Die sechs Buttons unterscheiden sich nur in `id`, `icon`, `label` und
`callback`. Dafür definiert `simpy_ui.lua` ein LUI-Makro:

```lua
(defmacro transport (id icon label callback)
  (WTransportButton :id id :icon icon :label label :callback callback))
```

Aufruf:

```lua
(transport "prev" "prev" "PREV" "LUA(Simpy.on_prev)")
```

Wichtig:

- `defmacro` ist eine **Compile-Time-Transformation** im LUI-Parser, keine
  Lua-Funktion zur Laufzeit.
- Der Makro-Rumpf kann ein komplettes Widget-Node sein (wie hier) oder eine
  Folge von Properties (wie `grid_opts` in `demos/demo_wbutton.lua`).
- Argumente werden ersetzt; `"PREV ALBUM"` ist wegen der Anführungszeichen
  **ein** Argument, obwohl es ein Leerzeichen enthält.
- Die Makro-Definition steht vor dem `(window ...)` und wird nicht als Widget
  gebaut.
- IDs, Icons, Labels und Callbacks bleiben pro Button explizit; nur das
  wiederholte `WTransportButton`-Gerüst verschwindet.
- Das Makro funktioniert in beiden Layouts (Gridbox und VBox/HBox).

### Warum `:width 760`?

`WTransportButton` hat eine bevorzugte Mindestbreite von 110 px. Sechs Buttons
brauchen also mindestens ca. 660 px plus fünf Gaps à 6 px. Mit 760 px bleibt
genug Platz, und die zweizeiligen Labels (`PREV ALBUM`, `NEXT ALBUM`) passen.

## Schritt 3: `simpy.lua` muss nicht geändert werden

`simpy.lua` exportiert die Callback-Tabelle bereits:

```lua
_G.Simpy = SimpyCallbacks.new{
    transport = transport,
    update = update,
}
```

Neue Funktionen in `simpy_callbacks.lua` landen automatisch in dieser Tabelle.
Die UI-Strings `LUA(Simpy.on_prev_album)` finden sie dadurch ohne weitere
Registrierung.

## Schritt 4: Starten und prüfen

```bash
./apps/mp3player/run_simpy.sh
```

Erwartung:

- sechs Buttons in einer Reihe
- **PREV ALBUM** / **NEXT ALBUM** springen zum ersten Track des vorherigen
  bzw. nächsten Albums
- Album-/Titel-Label aktualisieren sich
- Play/Pause-Icon bleibt korrekt

## Schritt 5: Tests

### Transport-Ebene

`tests/test_mp3_transport.lua` prüft die Album-Navigation mit einem
Fake-Player:

```lua
local tracks = {
    { path = "a.mp3", album = "One", albumartist = "X" },
    { path = "b.mp3", album = "One", albumartist = "X" },
    { path = "c.mp3", album = "Two", albumartist = "Y" },
}
...
eq(transport:next_album(), true, "next_album")
eq(player.loaded, "c.mp3", "next_album loaded c")
eq(transport:prev_album(), true, "prev_album")
eq(player.loaded, "a.mp3", "prev_album loaded a")
```

Ausführen:

```bash
XTCW_ROOT=. lua5.3 tests/test_mp3_transport.lua
```

### Headless-Smoke

`tests/test_simpy.sh` prüft, dass alle Buttons tatsächlich realisiert werden:

```bash
for widget in prevalbum prev play stop next nextalbum; do
    grep -q "$widget: expose" "$TMP/run.log" || fail=1
done
```

Ausführen:

```bash
bash tests/test_simpy.sh
```

## Wie `LUA(Simpy.on_prev_album)` aufgelöst wird

1. Der C-Callback `LUA_callback()` bekommt den String `Simpy.on_prev_album`.
2. Er baut daraus den Lua-Chunk:
   ```lua
   Simpy.on_prev_album()
   ```
3. Der Chunk läuft in der globalen Umgebung. `Simpy` ist die globale
   Callback-Tabelle; `on_prev_album` ist eine Closure darin.
4. Die Closure greift über ihr Upvalue `ctx` auf `transport` und `update` zu.
5. `ctx.transport:prev_album()` ruft die bereits vorhandene Transport-Methode
   auf.

Es gibt also nur **einen** globalen Namen (`Simpy`); die Callback-Namen bleiben
im Tabellen-Namespace.

## Troubleshooting

**Button reagiert nicht**
- Callback-String prüfen: `LUA(Simpy.on_prev_album)` (Groß-/Kleinschreibung).
- Prüfen, ob `_G.Simpy` vor `lui.run()` gesetzt ist.
- Im Log nach `Lua CB Error` suchen.

**Fenster ist zu schmal / Buttons werden abgeschnitten**
- `:width` erhöhen (Faustregel: 6 × 110 px + Ränder).
- Oder die Buttons auf zwei Grid-Zeilen verteilen.

**Album-Sprung landet am falschen Track**
- `playlist_library.album_groups()` gruppiert nach `albumartist` und `album`.
- Bei fehlenden/abweichenden ID3-Tags entstehen unerwartete Gruppen.

**Play-/Pause-Icon aktualisiert nicht**
- In beiden neuen Callbacks `ctx.update()` aufrufen.

## Optional: Tastatur-Shortcuts

Wenn die Album-Buttons später auch per Tastatur erreichbar sein sollen, kann
man in `simpy.lua` zusätzlich globale Handler registrieren und dieselben
Transport-Methoden aufrufen. Für den minimalen `simpy` sind die Buttons
ausreichend.
