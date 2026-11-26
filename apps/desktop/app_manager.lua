-- Loads app modules into separate top-level shells in one Xt process.
local lui = require('lui')

local M = {
    apps = {},
    entries = {},
    instances = {},
    next_instance = 1,
}

function M.init(opts)
    opts = opts or {}
    M.bus = opts.bus
    M.rpc = opts.rpc
    M.health = opts.health
    M.root = opts.root
    M.loader = opts.loader
    M.apps = opts.apps or {}
    M.on_change = opts.on_change
    M.entries = {}
    for _, entry in ipairs(opts.entries or {}) do
        M.entries[entry.key] = entry
    end
    M.instances = {}
    M.next_instance = 1
end

function M.list_running()
    local ids = {}
    for id in pairs(M.instances) do ids[#ids + 1] = id end
    table.sort(ids)
    return ids
end

function M.is_open(id)
    return M.instances[id] ~= nil
end

function M.get(id)
    return M.instances[id]
end

-- Direct app-to-app call: manager.call("clock", "method", ...).
function M.call(id, method, ...)
    local inst = M.instances[id]
    if not inst then return nil, 'app not open: ' .. tostring(id) end
    local fn = inst.app[method]
    if type(fn) ~= 'function' then
        return nil, 'app has no method: ' .. tostring(method)
    end
    return fn(inst.ctx, ...)
end

local function notify()
    if M.on_change then M.on_change(M.list_running()) end
end

function M.open(id, opts)
    opts = opts or {}
    local entry = M.entries[id]
    local app = M.apps[id]

    if not entry and app then
        entry = { key = id, title = app.title or id, kind = 'app' }
    end
    if not entry and not app then
        return nil, 'unknown app: ' .. tostring(id)
    end
    if M.instances[id] then
        return nil, 'already open: ' .. id
    end

    local instance = M.next_instance
    M.next_instance = instance + 1
    local shell_name = 'app_' .. id .. '_' .. tostring(instance)
    local title = (app and app.title) or entry.title or id
    local geom = type(opts.geometry) == 'table' and opts.geometry or nil
    local width = geom and tonumber(geom.width) or 0
    local height = geom and tonumber(geom.height) or 0
    if width <= 0 then width = (app and app.width) or 640 end
    if height <= 0 then height = (app and app.height) or 480 end

    local shell = xtcw_shell_create(shell_name, title, width, height)
    if not shell then return nil, 'cannot create shell for ' .. id end

    local ctx = {
        id = id,
        shell = shell,
        shell_name = shell_name,
        instance = instance,
        prefix = 'app' .. tostring(instance) .. '_',
        bus = M.bus,
        rpc = M.rpc,
        manager = M,
        root_dir = M.root,
        active = true,
        callbacks = {},
        close = function() return M.close(id) end,
        set_title = function(t) xtcw_shell_set_title(shell, t) end,
    }

    -- Demo entries are loaded by the sandbox adapter, which builds the UI
    -- directly into ctx.shell.  Regular apps provide app.ui.
    if not app and entry.kind == 'demo' and M.loader then
        local err
        app, err = M.loader(entry, ctx)
        if not app then
            xtcw_shell_destroy(shell)
            return nil, err
        end
    end
    if not app then
        xtcw_shell_destroy(shell)
        return nil, 'unknown app: ' .. tostring(id)
    end

    if app.ui then
        local root = lui.run_in(shell, app.ui)
        if not root then
            xtcw_shell_destroy(shell)
            return nil, 'cannot build UI for ' .. id
        end
        ctx.root = root
    end

    if ctx.root then
        xtcw_shell_fit(shell, ctx.root)
    end

    M.instances[id] = {
        app = app,
        shell = shell,
        shell_name = shell_name,
        ctx = ctx,
    }

    xtcw_shell_show(shell)

    if geom and xtcw_shell_set_geometry then
        xtcw_shell_set_geometry(shell,
            tonumber(geom.x) or 0, tonumber(geom.y) or 0,
            tonumber(geom.width) or width, tonumber(geom.height) or height)
    end

    if app.start then
        local ok, err = pcall(app.start, ctx)
        if not ok then
            print('app start error [' .. id .. ']: ' .. tostring(err))
        end
    end

    if opts.state ~= nil and type(app.session_restore) == 'function' then
        local ok, err = pcall(app.session_restore, ctx, opts.state)
        if not ok then
            print('app session restore error [' .. id .. ']: ' .. tostring(err))
        end
    end

    if M.bus then M.bus:emit('app.opened', { id = id, title = app.title or title }) end
    if M.health then M.health:watch(id, ctx, app) end
    notify()
    return ctx
end

function M.mark_unhealthy(id)
    local inst = M.instances[id]
    if not inst then return end
    local title = inst.app.title or id
    print('health: app ' .. id .. ' did not respond within 3s; killing')
    M.close(id)
    if M.bus then
        M.bus:emit('app.unhealthy', { id = id, title = title })
    end
end

function M.close(id)
    local inst = M.instances[id]
    if not inst then return false end

    if M.health then M.health:unwatch(id) end
    inst.ctx.active = false
    if inst.app.stop then
        local ok, err = pcall(inst.app.stop, inst.ctx)
        if not ok then
            print('app stop error [' .. id .. ']: ' .. tostring(err))
        end
    end

    M.instances[id] = nil
    xtcw_shell_destroy(inst.shell)
    if M.bus then M.bus:emit('app.closed', { id = id, title = inst.app.title or id }) end
    notify()
    return true
end

function M.close_by_shell(shell_name)
    for id, inst in pairs(M.instances) do
        if inst.shell_name == shell_name then return M.close(id) end
    end
    return false
end

function M.close_all()
    for _, id in ipairs(M.list_running()) do M.close(id) end
end

return M
