-- Unit tests for apps/mp3player/queue.lua
package.path = (os.getenv("XTCW_ROOT") or ".") .. "/apps/mp3player/?.lua;" .. package.path
local Queue = require("queue")

local function fail(msg) io.stderr:write("FAIL: " .. msg .. "\n"); os.exit(1) end
local function eq(a, b, msg)
    if a ~= b then fail((msg or "value") .. ": expected " .. tostring(b) .. ", got " .. tostring(a)) end
end

local tracks = {
    { path = "a.mp3", album = "One", albumartist = "X" },
    { path = "b.mp3", album = "One", albumartist = "X" },
    { path = "c.mp3", album = "Two", albumartist = "Y" },
}

local q = Queue.from_tracks(tracks, 1)
eq(q:count(), 3, "count")
eq(q:current().path, "a.mp3", "current")
eq(q:next().path, "b.mp3", "next")
eq(q:next().path, "c.mp3", "next 2")
eq(q:next().path, "a.mp3", "next wraps")
eq(q:prev().path, "c.mp3", "prev wraps")
eq(q:index_of("b.mp3"), 2, "index_of")
eq(q:index_of("missing"), nil, "index_of missing")
eq(q:next_album().path, "a.mp3", "next_album wraps to first album")
eq(q:prev_album().path, "c.mp3", "prev_album wraps to last album")

local empty = Queue.from_tracks({}, 1)
eq(empty:count(), 0, "empty count")
eq(empty:current(), nil, "empty current")
eq(empty:next(), nil, "empty next")

print("test_mp3_queue: OK")
