-- Simple digital clock built with LUI + Wlabel.
--
-- Run from anywhere with:
--   ./apps/clock/run.sh
--
-- Optional environment:
--   CLOCK_AUTOCLOSE=<seconds>   exit automatically (useful for tests)
--   CLOCK_24H=0                 use 12-hour time (default: 24-hour)

local lui = require('lui')
local gui = require('gui_xt')

local use_24h = os.getenv('CLOCK_24H') ~= '0'
local time_format = use_24h and '%H:%M:%S' or '%I:%M:%S %p'
local date_format = '%A, %d %B %Y'

local ui = [[
(window :id "clock_win" :title "Digital Clock" :width 460 :height 240
  (grid :id "clock_root" :weightx 1 :weighty 1
    (label :id "clock_time"
           :label "00:00:00"
           :fontSize 64
           :alignment "center"
           :gridx 0 :gridy 0 :weightx 1 :weighty 1 :fill 3)
    (label :id "clock_date"
           :label ""
           :fontSize 16
           :alignment "center"
           :gridx 0 :gridy 1 :weightx 1 :weighty 0 :fill 3)
    (button :id "clock_quit"
            :label "Quit"
            :gridx 0 :gridy 2 :weightx 0 :weighty 0
            :on-click "LUA(on_quit)")))
]]

function on_quit()
    os.exit(0)
end

-- LUI calls the global on_close() for WM_DELETE_WINDOW.
function on_close()
    os.exit(0)
end

local function update()
    local now = os.time()
    gui.set('clock_time', 'label', os.date(time_format, now))
    gui.set('clock_date', 'label', os.date(date_format, now))
end

local ok, err = lui.run(ui)
if not ok then
    error('clock: ' .. tostring(err))
end

update()
print("CLOCK READY")

local function tick()
    update()
    xtapptimeout(1000, tick)
end
xtapptimeout(1000, tick)

local autoclose = tonumber(os.getenv('CLOCK_AUTOCLOSE') or '0') or 0
if autoclose > 0 then
    xtapptimeout(autoclose * 1000, function() os.exit(0) end)
end
