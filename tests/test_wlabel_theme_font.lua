-- Regression test for Wlabel themeFont precedence.
-- Run with: run_lui.sh tests/test_wlabel_theme_font.lua \
--           -themeFile apps/mp3player/theme.hdf -theme default
local gui = require("gui_xt")
local lui = require("lui")

lui.run([[
(window :id "w" :title "themeFont" :width 400 :height 400
  (grid
    (Wlabel :id "default"  :label "default"  :gridx 0 :gridy 0)
    (Wlabel :id "explicit" :label "explicit" :gridx 0 :gridy 1
            :fontSize 30 :fontFace "DejaVu Sans")
    (Wlabel :id "large"    :label "large"    :gridx 0 :gridy 2
            :themeFont "font_large")
    (Wlabel :id "heading"  :label "heading"  :gridx 0 :gridy 3
            :themeFont "font_heading1")
    (Wlabel :id "both"     :label "both"     :gridx 0 :gridy 4
            :themeFont "font_large" :fontSize 30)
    (Wlabel :id "small"    :label "small"    :gridx 0 :gridy 5
            :useSmallFont 1)
    (Wlabel :id "stdalias" :label "stdalias" :gridx 0 :gridy 6
            :themeFont "font-std")
  ))
]])

xtapptimeout(300, function()
    local expected = {
        default = 12,
        explicit = 30,
        large = 18,
        heading = 22,
        both = 18,
        small = 10,
        stdalias = 12,
    }
    local fail = 0
    for id, want in pairs(expected) do
        local got = tonumber(gui.get(id, "fontSize"))
        if got ~= want then
            io.stderr:write(string.format(
                "FAIL: %s fontSize expected %d, got %s\n",
                id, want, tostring(got)))
            fail = 1
        end
    end
    if fail ~= 0 then os.exit(1) end
    print("test_wlabel_theme_font: PASSED")
    xtappexitflag()
end)
