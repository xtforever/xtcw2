-- simpy: minimal second player on the shared mp3player modules.
--
-- GUI is plain LUI; the callbacks are namespaced in _G.Simpy and referenced
-- as LUA(Simpy.on_play).  Only the DSP engine (mp3engine.so) is C; there is
-- no FFT, no EQ, no seek and no in-app volume.  The OS mixer controls the
-- loudness, so the engine runs at unity gain.

-- The module search path must include this directory before the shared
-- bootstrap module can be required.
local root = os.getenv("MP3PLAYER_ROOT")
if not root or root == "" then root = "." end
package.path = root .. "/apps/mp3player/?.lua;" .. package.path
package.cpath = root .. "/apps/mp3player/c/?.so;" .. package.cpath

local boot = require("bootstrap").init()
local cfg = boot.cfg

local lui = require("lui")
local gui = require("gui_xt")
local Queue = require("queue")
local Engine = require("engine")
local Transport = require("transport")
local display = require("display")
local SimpyCallbacks = require("simpy_callbacks")
local SimpyUI = require("views.simpy_ui")

local queue, info = Queue.load(cfg)
if not queue then
    queue = Queue.from_tracks({}, 1)
end

local player, engine_type = Engine.create(cfg)
local transport = Transport.new{
    player = player,
    queue = queue,
    cfg = cfg,
    volume = 100,
    engine_type = engine_type,
}

local last = {}
local function set(id, prop, value)
    value = tostring(value or "")
    local key = id .. "." .. prop
    if last[key] ~= value then
        last[key] = value
        gui.set(id, prop, value)
    end
end

local function update()
    local s = transport:snapshot()
    set("album", "label", display.album_line(s.track))
    set("title", "label", display.title_line(s.track))
    set("play", "icon", s.state == "playing" and "pause" or "play")
end

_G.Simpy = SimpyCallbacks.new{
    transport = transport,
    update = update,
}

-- The LUI lifecycle calls the global on_close() for WM_DELETE_WINDOW.
function on_close()
    _G.Simpy.on_close()
end

-- The view owns its default title/labels; update() fills the labels
-- immediately after the window is built.
local ok, err = lui.run(SimpyUI.build{})
if not ok then error("simpy: " .. tostring(err)) end
update()
print("SIMPY READY")

local function tick()
    transport:update()
    update()
    xtapptimeout(200, tick)
end
xtapptimeout(200, tick)

if os.getenv("MP3PLAYER_AUTOPLAY") == "1" then
    xtapptimeout(200, function() _G.Simpy.on_play() end)
end

local autoclose = tonumber(os.getenv("MP3PLAYER_AUTOCLOSE") or "0") or 0
if autoclose > 0 then
    xtapptimeout(autoclose, function() _G.Simpy.on_close() end)
end
