-- Main player view: the fixed WAudioChassis LUI tree.

local M = {}

function M.build(opts)
    opts = opts or {}
    local labels = opts.eq_labels or {}
    local width = opts.width or 1160
    local height = opts.height or 770
    return string.format([[
(WAudioChassis :id "chassis" :title "XTCW MP3 Player" :width %d :height %d :chassisWidth %d :chassisHeight %d
    (WVfdDisplay :id "vfd" :x 36 :y 36 :width 1088 :height 178
            :album "NO ALBUM" :title "NO TRACKS" :playState "IDLE")

    (WModulePanel :id "vupanel_l" :x 36 :y 218 :width 508 :height 96 :showScrews 0
        (WVuMeter :id "vu_l" :label "LEFT" :x 18 :y 16 :width 472 :height 64
                :xftFont "DejaVu Sans Condensed-9" :transparent 1))
    (WModulePanel :id "vupanel_r" :x 576 :y 218 :width 488 :height 96 :showScrews 0
        (WVuMeter :id "vu_r" :label "RIGHT" :x 18 :y 16 :width 452 :height 64
                :xftFont "DejaVu Sans Condensed-9" :transparent 1))

    (WModulePanel :id "volpanel" :x 1072 :y 218 :width 80 :height 196
            :showScrews 0
        (EqFader :id "vol" :label "VOL" :x 8 :y 8 :width 64 :height 180
             :value %d :minValue 0 :maxValue 100 :tickStep 20 :showDb 0 :showTicks 1 :hideEndLabels 1
             :scaleFont "DejaVu Sans Condensed-8" :xftFont "DejaVu Sans Condensed-10" :background "#141210"
             :labelColor "#d8b06a" :tickColor "#6b5a3a" :transparent 1
             :thumbColor "#ff8c1a" :thumbBorder "#111111" :callback "LUA(on_volume)"))

    (Wbutton :id "library" :label "LIBRARY" :x 1072 :y 420 :width 80 :height 24
             :fontSize 9 :bg_norm "#141210" :fg_norm "#d8b06a" :callback "LUA(on_library)")

    (WTransportButton :id "prevalbum" :icon "prev_album" :label "PREV ALBUM"
             :x 44 :y 330 :width 84 :height 72 :panelColor "#141210" :hoverColor "#24272a" :callback "LUA(on_prev_album)")
    (WTransportButton :id "prev" :icon "prev" :label "PREV TRACK"
             :x 136 :y 330 :width 84 :height 72 :panelColor "#141210" :hoverColor "#24272a" :callback "LUA(on_prev)")
    (WTransportButton :id "playbtn" :icon "play" :label "PLAY/PAUSE"
             :x 228 :y 330 :width 84 :height 72 :panelColor "#141210" :hoverColor "#24272a" :callback "LUA(on_play)")
    (WTransportButton :id "stop" :icon "stop" :label "STOP"
             :x 320 :y 330 :width 84 :height 72 :panelColor "#141210" :hoverColor "#24272a" :callback "LUA(on_stop)")
    (WTransportButton :id "next" :icon "next" :label "NEXT TRACK"
             :x 412 :y 330 :width 84 :height 72 :panelColor "#141210" :hoverColor "#24272a" :callback "LUA(on_next)")
    (WTransportButton :id "nextalbum" :icon "next_album" :label "NEXT ALBUM"
             :x 504 :y 330 :width 84 :height 72 :panelColor "#141210" :hoverColor "#24272a" :callback "LUA(on_next_album)")

    (WModulePanel :id "seekpanel" :x 596 :y 324 :width 472 :height 84
            :showScrews 0
        (WSeekBar :id "seek" :x 8 :y 6 :width 456 :height 72
            :xftFont "DejaVu Sans-10" :showBorder 0 :callback "LUA(on_seek)"))

    (WModulePanel :id "eqpanel" :x 36 :y 448 :width 708 :height 282 :showScrews 0
        (EqFader :id "eq1" :label "%s" :x 20 :y 18 :width 110 :height 250
                 :value 0 :tickStep 300 :scaleFont "DejaVu Sans Condensed-7"
                 :xftFont "DejaVu Sans Condensed-9" :showTicks 1 :labelOnTop 1 :transparent 1
                 :background "#141210" :labelColor "#d8b06a" :tickColor "#6b5a3a"
                 :thumbColor "#ff8c1a" :thumbBorder "#111111" :callback "LUA(on_eq, 1)")
        (EqFader :id "eq2" :label "%s" :x 160 :y 18 :width 110 :height 250
                 :value 0 :tickStep 300 :scaleFont "DejaVu Sans Condensed-7"
                 :xftFont "DejaVu Sans Condensed-9" :showTicks 1 :labelOnTop 1 :transparent 1
                 :background "#141210" :labelColor "#d8b06a" :tickColor "#6b5a3a"
                 :thumbColor "#ff8c1a" :thumbBorder "#111111" :callback "LUA(on_eq, 2)")
        (EqFader :id "eq3" :label "%s" :x 300 :y 18 :width 110 :height 250
                 :value 0 :tickStep 300 :scaleFont "DejaVu Sans Condensed-7"
                 :xftFont "DejaVu Sans Condensed-9" :showTicks 1 :labelOnTop 1 :transparent 1
                 :background "#141210" :labelColor "#d8b06a" :tickColor "#6b5a3a"
                 :thumbColor "#ff8c1a" :thumbBorder "#111111" :callback "LUA(on_eq, 3)")
        (EqFader :id "eq4" :label "%s" :x 440 :y 18 :width 110 :height 250
                 :value 0 :tickStep 300 :scaleFont "DejaVu Sans Condensed-7"
                 :xftFont "DejaVu Sans Condensed-9" :showTicks 1 :labelOnTop 1 :transparent 1
                 :background "#141210" :labelColor "#d8b06a" :tickColor "#6b5a3a"
                 :thumbColor "#ff8c1a" :thumbBorder "#111111" :callback "LUA(on_eq, 4)")
        (EqFader :id "eq5" :label "%s" :x 580 :y 18 :width 110 :height 250
                 :value 0 :tickStep 300 :scaleFont "DejaVu Sans Condensed-7"
                 :xftFont "DejaVu Sans Condensed-9" :showTicks 1 :labelOnTop 1 :transparent 1
                 :background "#141210" :labelColor "#d8b06a" :tickColor "#6b5a3a"
                 :thumbColor "#ff8c1a" :thumbBorder "#111111" :callback "LUA(on_eq, 5)")
    )

    (WSpectrum :id "spec" :x 820 :y 448 :width 300 :height 282
            :bands 24 :xftFont "DejaVu Sans Condensed-9"
            :levels "-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50,-50")

)
]], width, height, width, height,
    opts.volume or 80,
    labels[1] or "", labels[2] or "", labels[3] or "", labels[4] or "", labels[5] or "")
end

return M
