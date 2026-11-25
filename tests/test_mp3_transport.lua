-- Unit tests for apps/mp3player/transport.lua with a fake player/queue.
package.path = (os.getenv("XTCW_ROOT") or ".") .. "/apps/mp3player/?.lua;" .. package.path
local Queue = require("queue")
local Transport = require("transport")

local function fail(msg) io.stderr:write("FAIL: " .. msg .. "\n"); os.exit(1) end
local function eq(a, b, msg)
    if a ~= b then fail((msg or "value") .. ": expected " .. tostring(b) .. ", got " .. tostring(a)) end
end

local Fake = {}
Fake.__index = Fake
function Fake.new()
    return setmetatable({
        state = "idle",
        position = 0,
        duration = 12,
        running = false,
        calls = {},
        volume = nil,
        loaded = nil,
    }, Fake)
end
function Fake:record(name) self.calls[#self.calls + 1] = name end
function Fake:is_running() return self.running end
function Fake:start() self.running = true; self:record("start"); return true end
function Fake:set_volume(v) self.volume = v; self:record("volume:" .. tostring(v)) end
function Fake:load(path) self.loaded = path; self.state = "playing"; self:record("load:" .. path); return true end
function Fake:toggle() self.state = (self.state == "playing") and "paused" or "playing"; self:record("toggle"); return true end
function Fake:stop() self.state = "stopped"; self:record("stop"); return true end
function Fake:seek(s) self.position = s; self:record("seek:" .. tostring(s)); return true end
function Fake:update() self:record("update") end
function Fake:quit() self.running = false; self.quit_called = true; self:record("quit") end

local tracks = {
    { path = "a.mp3", album = "One", albumartist = "X" },
    { path = "b.mp3", album = "One", albumartist = "X" },
    { path = "c.mp3", album = "Two", albumartist = "Y" },
}
local queue = Queue.from_tracks(tracks, 1)
local player = Fake.new()
local changed = nil
local transport = Transport.new{
    player = player,
    queue = queue,
    cfg = { volume = 80 },
    volume = 100,
    engine_type = "dsp",
    on_track_change = function(track, index) changed = { track = track, index = index } end,
}

eq(transport:toggle_or_play(), true, "first play")
eq(player.running, true, "player started")
eq(player.volume, 100, "unity volume for simpy")
eq(player.loaded, "a.mp3", "first track loaded")
eq(changed.track.path, "a.mp3", "on_track_change")
eq(player.state, "playing", "playing state")

eq(transport:next(), true, "next")
eq(player.loaded, "b.mp3", "next loaded b")
eq(transport:prev(), true, "prev")
eq(player.loaded, "a.mp3", "prev loaded a")

eq(transport:next_album(), true, "next_album")
eq(player.loaded, "c.mp3", "next_album loaded c")
eq(transport:prev_album(), true, "prev_album")
eq(player.loaded, "a.mp3", "prev_album loaded a")

transport:stop()
eq(player.state, "stopped", "stop")
transport:seek(5)
eq(player.position, 5, "seek")
transport:set_volume(40)
eq(player.volume, 40, "set_volume")

local s = transport:snapshot()
eq(s.track.path, "a.mp3", "snapshot track")
eq(s.state, "stopped", "snapshot state")
eq(s.duration, 12, "snapshot duration")

transport:quit()
eq(player.quit_called, true, "quit")

print("test_mp3_transport: OK")
