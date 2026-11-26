-- Minimal clock app for the desktop.
--
-- Deliberately uses only a Gridbox and two Wlabels: no WAppWindow, no buttons.
-- The task manager closes it; desktop broadcasts are shown in the window title.
local gui = require('gui_xt')

local M = {
    id = 'clock',
    title = 'Clock',
    width = 648,
    height = 235,
}

M.ui = [[
(grid :id "clock_root" :width 648 :height 235 :weightx 1 :weighty 1
  (label :id "clock_time" :label "00:00:00" :fontSize 64 :alignment "center"
         :gridx 0 :gridy 0 :weightx 1 :weighty 1 :fill 3)
  (label :id "clock_date" :label "" :fontSize 14 :alignment "center"
         :gridx 0 :gridy 1 :weightx 1 :weighty 0 :fill 3))
]]

local active = false
local ctx_ref = nil
local last_tick = 0
local last_date = nil

function M.start(ctx)
    active = true
    ctx_ref = ctx
    last_tick = os.time()
    last_date = nil

    local function tick()
        if not active then return end
        local now = os.time()
        last_tick = now
        local t = os.date('%H:%M:%S', now)
        local d = os.date('%A, %d %B %Y', now)
        gui.set('clock_time', 'label', t)
        if d ~= last_date then
            gui.set('clock_date', 'label', d)
            last_date = d
        end
        if ctx.bus then
            ctx.bus:emit('clock.tick', { id = 'clock', time = t, date = d })
        end
        if os.getenv('DESKTOP_TEST_CLOCK_STALL') == '1' then return end
        xtapptimeout(1000, tick)
    end

    ctx.bus:on('desktop.broadcast', function(payload)
        if active then
            ctx.set_title('Clock: ' .. tostring(payload and payload.text or ''))
        end
    end, ctx)

    xtapptimeout(0, tick)
end

function M.health(ctx)
    -- The timer must still be advancing.  A stalled clock is unhealthy.
    return active and (os.time() - last_tick) <= 5
end

function M.stop(ctx)
    active = false
    if ctx and ctx.bus then ctx.bus:off_owner(ctx) end
    ctx_ref = nil
end

function M.get_time()
    return os.date('%H:%M:%S')
end

_G.ClockApp = M
return M
