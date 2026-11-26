-- HDF-backed desktop session store.
--
-- HDF is the project's human-oriented data format (see ~/git/hdf/why-hdf.md):
-- readable, comment-preserving and diff-friendly.  The session file is plain
-- HDF, not JSON, so it can be inspected and edited by hand.
--
-- API:
--   Session.init({ root = ..., shell = ... })
--   Session.attach(AppManager)
--   Session.restore()              -- open saved apps, apply geometry
--   Session.save()                 -- write current state now
--   Session.mark_dirty()           -- debounced save
--   Session.start_autosave()
--   Session.serialize(data) / parse(text) / write_file(path, data) / read_file(path)

local hdf = require("hdf")
local hdf_write = require("hdf_write")

local M = {}

local function shellquote(s)
    return "'" .. tostring(s):gsub("'", "'\\''") .. "'"
end

local function default_file()
    local base = os.getenv("XDG_STATE_HOME")
    if not base or base == "" then
        local home = os.getenv("HOME")
        if not home or home == "" then home = "." end
        base = home .. "/.local/state"
    end
    return base .. "/xtcw/desktop-session.hdf"
end

local function ensure_parent(path)
    local dir = path:match("^(.*)/[^/]+$")
    if not dir or dir == "" then return true end
    local ok = os.execute("mkdir -p " .. shellquote(dir))
    return ok == true or ok == 0
end

function M.init(opts)
    opts = opts or {}
    M.root = opts.root
    M.shell = opts.shell or _G.__shell_name__
    M.manager = nil
    M.file = os.getenv("DESKTOP_SESSION_FILE")
    if not M.file or M.file == "" then M.file = opts.file or default_file() end
    M.enabled = os.getenv("DESKTOP_NO_SESSION") ~= "1"
    M.restore_enabled = os.getenv("DESKTOP_NO_RESTORE") ~= "1"
    M.autosave_ms = tonumber(os.getenv("DESKTOP_SESSION_AUTOSAVE_MS") or "5000") or 5000
    M.debounce_ms = tonumber(os.getenv("DESKTOP_SESSION_DEBOUNCE_MS") or "750") or 750
    M.dirty = false
    M.debounce_timer = nil
    M.autosave_timer = nil
end

function M.attach(manager)
    M.manager = manager
end

function M.path()
    return M.file
end

function M.serialize(data)
    return hdf_write.encode(data, {
        header = "XTCW desktop session; generated automatically. " ..
                 "HDF keeps this file readable and diff-friendly.",
    })
end

function M.parse(text)
    local doc = hdf.parse_text(text)
    local data = hdf.to_data(doc)
    if type(data) ~= "table" then return nil, "session root is not an object" end
    if data.kind ~= "desktop-session" then
        return nil, "not an XTCW desktop session"
    end
    local version = tonumber(data.schema_version)
    if version ~= 1 then
        return nil, "unsupported session schema_version: " .. tostring(data.schema_version)
    end
    return data
end

function M.write_file(path, data)
    if not ensure_parent(path) then
        return nil, "cannot create directory for " .. path
    end
    local tmp = path .. ".tmp." .. tostring(os.time()) .. "." ..
                tostring(math.random(100000, 999999))
    local f, err = io.open(tmp, "w")
    if not f then return nil, err end
    local ok, write_err = f:write(M.serialize(data))
    f:close()
    if not ok then
        os.remove(tmp)
        return nil, write_err
    end
    local renamed, rename_err = os.rename(tmp, path)
    if not renamed then
        os.remove(tmp)
        return nil, rename_err
    end
    return true
end

function M.read_file(path)
    local f, err = io.open(path, "r")
    if not f then return nil, err end
    local text = f:read("*a")
    f:close()
    local ok, data, parse_err = pcall(M.parse, text)
    if not ok then return nil, data end
    return data, parse_err
end

local function capture()
    local data = hdf_write.ordered({
        kind = "desktop-session",
        schema_version = 1,
        saved_at = os.date("!%Y-%m-%dT%H:%M:%SZ"),
    }, { "kind", "schema_version", "saved_at", "desktop", "apps" })

    if M.shell then
        local g = xtgeometry(M.shell)
        if g then
            data.desktop = hdf_write.ordered({
                kind = "desktop",
                x = g.x or 0,
                y = g.y or 0,
                width = g.width or 0,
                height = g.height or 0,
            }, { "kind", "x", "y", "width", "height" })
        end
    end

    local apps = {}
    if M.manager then
        for _, id in ipairs(M.manager.list_running()) do
            local inst = M.manager.get(id)
            if inst and inst.shell then
                local g = xtgeometry(inst.shell) or {}
                local app = hdf_write.ordered({
                    kind = "app",
                    key = id,
                    title = (inst.app and inst.app.title) or id,
                    x = g.x or 0,
                    y = g.y or 0,
                    width = g.width or 0,
                    height = g.height or 0,
                }, { "kind", "key", "title", "x", "y", "width", "height", "state" })
                if inst.app and type(inst.app.session_save) == "function" then
                    local ok, state = pcall(inst.app.session_save, inst.ctx)
                    if ok and type(state) == "table" then
                        app.state = state
                    elseif not ok then
                        print("session save error [" .. id .. "]: " .. tostring(state))
                    end
                end
                apps[#apps + 1] = app
            end
        end
    end
    data.apps = hdf_write.seq(apps)
    return data
end

function M.capture()
    return capture()
end

function M.save()
    if not M.enabled then return false end
    local ok, data = pcall(capture)
    if not ok then
        print("session capture error: " .. tostring(data))
        return false
    end
    local written, err = M.write_file(M.file, data)
    if not written then
        print("session write error: " .. tostring(err))
        return false
    end
    M.dirty = false
    return true
end

function M.mark_dirty()
    if not M.enabled then return end
    M.dirty = true
    if M.debounce_timer then return end
    M.debounce_timer = xtapptimeout(M.debounce_ms, function()
        M.debounce_timer = nil
        if M.dirty then M.save() end
    end)
end

function M.start_autosave()
    if not M.enabled or M.autosave_timer then return end
    local function tick()
        if M.dirty then M.save() end
        M.autosave_timer = xtapptimeout(M.autosave_ms, tick)
    end
    M.autosave_timer = xtapptimeout(M.autosave_ms, tick)
end

local function apply_geometry(shell, g)
    if not shell or type(g) ~= "table" then return end
    local x = tonumber(g.x) or 0
    local y = tonumber(g.y) or 0
    local w = tonumber(g.width) or 0
    local h = tonumber(g.height) or 0
    if w <= 0 or h <= 0 then return end
    if xtcw_shell_set_geometry then
        xtcw_shell_set_geometry(shell, x, y, w, h)
    else
        xtsetvalue(shell, "x", x, "y", y, "width", w, "height", h)
    end
end

function M.restore()
    if not M.enabled or not M.restore_enabled or not M.manager then
        return 0
    end

    local data, err = M.read_file(M.file)
    if not data then
        if err and not tostring(err):match("No such file") then
            print("session read error: " .. tostring(err))
        end
        return 0
    end

    -- The main shell is usually not realized yet when Lua bootstrap runs.
    -- Apply its geometry once the event loop starts, after XtRealizeWidget().
    if data.desktop then
        local desktop = data.desktop
        xtapptimeout(0, function() apply_geometry(M.shell, desktop) end)
    end

    local opened = 0
    for _, app in ipairs(data.apps or {}) do
        local key = app.key
        local entry = type(key) == "string" and M.manager.entries[key] or nil
        local known = M.manager.apps[key] or
                      (entry and (entry.kind == "app" or entry.kind == "demo"))
        if known then
            local ctx, open_err = M.manager.open(key, {
                geometry = app,
                state = app.state,
            })
            if ctx then
                opened = opened + 1
            else
                print("session restore [" .. key .. "]: " .. tostring(open_err))
            end
        end
    end
    return opened
end

return M
