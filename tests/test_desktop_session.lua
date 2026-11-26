-- Unit test for the HDF desktop session store (no GUI required).
local root = os.getenv("XTCW_ROOT") or "."
package.path = root .. "/apps/?.lua;" .. root .. "/tools/?.lua;" .. package.path

local Session = require("desktop.session")
local hdf_write = require("hdf_write")

local data = {
    kind = "desktop-session",
    schema_version = 1,
    saved_at = "2026-11-26T12:00:00Z",
    desktop = {
        kind = "desktop",
        x = 10, y = 20, width = 1100, height = 720,
    },
    apps = hdf_write.seq({
        {
            kind = "app",
            key = "clock",
            title = 'Clock "main"',
            x = 1, y = 2, width = 3, height = 4,
        },
        {
            kind = "app",
            key = "notes",
            title = "Notes\nline",
            x = 5, y = 6, width = 7, height = 8,
            state = { text = "hello\nworld" },
        },
    }),
}

local text = Session.serialize(data)
assert(text:find("(rem ", 1, true), "missing HDF header comment")
assert(text:find('kind "desktop-session"', 1, true), "missing kind")

local parsed, err = Session.parse(text)
assert(parsed, "parse failed: " .. tostring(err))
assert(parsed.kind == "desktop-session")
assert(parsed.schema_version == 1)
assert(parsed.desktop.width == 1100)
assert(#parsed.apps == 2)
assert(parsed.apps[1].key == "clock")
assert(parsed.apps[1].title == 'Clock "main"')
assert(parsed.apps[2].title == "Notes\nline")
assert(parsed.apps[2].state.text == "hello\nworld")

local path = os.tmpname() .. ".hdf"
local ok, write_err = Session.write_file(path, data)
assert(ok, "write failed: " .. tostring(write_err))
local loaded, read_err = Session.read_file(path)
assert(loaded, "read failed: " .. tostring(read_err))
assert(loaded.apps[2].state.text == "hello\nworld")

local f = assert(io.open(path, "r"))
local raw = f:read("*a")
f:close()
assert(raw:find("desktop-session", 1, true), "session kind missing from file")
os.remove(path)

local bad_path = os.tmpname() .. ".hdf"
local bf = assert(io.open(bad_path, "w"))
bf:write("(kind other)\n")
bf:close()
local bad, bad_err = Session.read_file(bad_path)
assert(bad == nil and bad_err, "invalid session accepted")
os.remove(bad_path)

print("test_desktop_session passed")
