-- Unit tests for apps/mp3player/volume.lua
package.path = (os.getenv("XTCW_ROOT") or ".") .. "/apps/mp3player/?.lua;" .. package.path
local volume = require("volume")

local function fail(msg) io.stderr:write("FAIL: " .. msg .. "\n"); os.exit(1) end
local function eq(a, b, msg)
    if a ~= b then
        fail((msg or "value") .. ": expected " .. tostring(b) .. ", got " .. tostring(a))
    end
end

-- A runtime fader change must win over the config default.
eq(volume.resolve({ volume = 35 }, { volume = 80 }), 35, "runtime volume wins")
eq(volume.resolve({ volume = 0 }, { volume = 80 }), 0, "zero is kept")
eq(volume.resolve({ volume = "42" }, { volume = 80 }), 42, "string volume")

-- Fallbacks and clamping.
eq(volume.resolve({}, { volume = 60 }), 60, "config fallback")
eq(volume.resolve({}, {}), 80, "default volume")
eq(volume.resolve({ volume = 150 }, {}), 100, "clamp high")
eq(volume.resolve({ volume = -5 }, {}), 0, "clamp low")

print("test_mp3_volume: OK")
