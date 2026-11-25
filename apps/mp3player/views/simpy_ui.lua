-- Minimal LUI view for the simpy player: album/title plus transport.

local M = {}

function M.build(opts)
    opts = opts or {}
    return string.format([[
(defmacro transport (id icon label callback)
  (WTransportButton :id id :icon icon :label label :callback callback))

(window :id "win" :title %q :width 760 :height 260 :background "#141210"
  (grid :id "root" :weightx 1 :weighty 1
    (VBox :id "content" :vgap 6 :background "#141210"
            :gridx 0 :gridy 0 :gridWidth 1 :weightx 1 :weighty 1 :fill 3
      (Wlabel :id "album" :label %q
              :themeFont "font_ui" :fg_norm "#8ff7ff" :bg_norm "#141210")
      (Wlabel :id "title" :label %q
              :themeFont "font_small" :fg_norm "#d8b06a" :bg_norm "#141210")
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
]], opts.title or "XTCW Simpy",
    opts.album or "NO ALBUM",
    opts.track or "NO TRACK")
end

return M
