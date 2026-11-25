-- Unit tests for apps/mp3player/eq.lua
package.path = (os.getenv("XTCW_ROOT") or ".") .. "/apps/mp3player/?.lua;" .. package.path
local Eq = require("eq")

local function fail(msg) io.stderr:write("FAIL: " .. msg .. "\n"); os.exit(1) end
local function eq(a, b, msg)
    if a ~= b then fail((msg or "value") .. ": expected " .. tostring(b) .. ", got " .. tostring(a)) end
end

eq(Eq.label(1000), "1 kHz", "label kHz")
eq(Eq.label(250), "250 Hz", "label Hz")
eq(#Eq.subbands(60), 2, "low band clamps to two subbands")
eq(#Eq.subbands(1000), 3, "three subbands")

local dsp = { db = {} }
function dsp:set_eq_band(i, db) self.db[i] = db end
local e = Eq.new({ eq_bands = { 60, 250, 1000, 4000, 12000 }, eq_gain = { 3, 0, 0, 0, 0 } })
eq(e.values[1], 300, "initial centibel")
e:apply_band(dsp, 1, 300)
eq(dsp.db[1], 3.0, "dsp dB")
eq(e.values[1], 300, "stored centibel")

local mpg = { calls = {}, running = true }
function mpg:is_running() return self.running end
function mpg:set_eq(band, mult) self.calls[#self.calls + 1] = { band = band, mult = mult } end
e:apply_band(mpg, 3, 0)
eq(#mpg.calls, 3, "mpg123 subband calls")
eq(mpg.calls[1].mult, 1.0, "0 dB multiplier")

e:apply(dsp)
eq(dsp.db[1], 3.0, "apply keeps band 1")
eq(dsp.db[2], 0.0, "apply band 2")

print("test_mp3_eq: OK")
