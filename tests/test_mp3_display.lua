-- Unit tests for apps/mp3player/display.lua
package.path = (os.getenv("XTCW_ROOT") or ".") .. "/apps/mp3player/?.lua;" .. package.path
local display = require("display")

local function fail(msg) io.stderr:write("FAIL: " .. msg .. "\n"); os.exit(1) end
local function eq(a, b, msg)
    if a ~= b then fail((msg or "value") .. ": expected " .. tostring(b) .. ", got " .. tostring(a)) end
end

eq(display.shorten("abcdef", 6), "abcdef", "shorten keeps fitting")
eq(display.shorten("abcdef", 4), "abc…", "shorten ellipsis")
eq(display.fmt_time(65), "01:05", "fmt_time")
eq(display.fmt_time(-3), "00:00", "fmt_time clamps")

eq(display.album_line({ album = "A", artist = "B" }), "A  ·  B", "album_line")
eq(display.album_line({ album = "A" }), "A", "album_line without artist")
eq(display.album_line(nil), "NO ALBUM", "album_line nil")
eq(display.title_line({ title = "T" }), "T", "title_line")
eq(display.title_line(nil), "NO TRACK", "title_line nil")

print("test_mp3_display: OK")
