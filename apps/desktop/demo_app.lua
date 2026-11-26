-- Generic app adapter for the legacy t1.sh demos.
--
-- The demo file runs in its own Lua environment.  Its lui/gui modules are
-- proxied so that:
--   * lui.run() builds into the app's own top-level shell
--   * widget ids are namespaced per app (no collisions between demos)
--   * LUA(...) callbacks resolve inside the demo's environment
--   * quit_cb / xtappexitflag / os.exit close only the app window
--   * timers and gui calls are ignored after the app has been closed
--
-- This lets every existing demo run as an in-process app without rewriting it.
local lui = require('lui')
local gui = require('gui_xt')

local M = {}

local function resolve_path(env, path)
    local cur = env
    for part in path:gmatch('[^.]+') do
        if cur == nil then return nil end
        cur = cur[part]
    end
    return cur
end

local function prefixed(ctx, id)
    if type(id) == 'string' then return ctx.prefix .. id end
    return id
end

local function make_gui(ctx)
    local proxy = {}

    proxy.set = function(id, prop, val)
        if not ctx.active then return end
        return gui.set(prefixed(ctx, id), prop, val)
    end
    proxy.get = function(id, prop)
        if not ctx.active then return nil end
        return gui.get(prefixed(ctx, id), prop)
    end
    proxy.get_widget = function(id)
        if not ctx.active then return nil end
        return gui.get_widget(prefixed(ctx, id))
    end
    proxy.set_string_list = function(id, prop, rows)
        if not ctx.active then return end
        return gui.set_string_list(prefixed(ctx, id), prop, rows)
    end

    local function with_id(name)
        local fn = gui[name]
        if type(fn) ~= 'function' then return nil end
        return function(id, ...)
            if not ctx.active then return nil end
            return fn(prefixed(ctx, id), ...)
        end
    end
    proxy.manage = with_id('manage')
    proxy.unmanage = with_id('unmanage')
    proxy.destroy = with_id('destroy')
    proxy.update = with_id('update')
    proxy.geometry = with_id('geometry')
    proxy.set_model = with_id('set_model')
    proxy.set_model_filter = with_id('set_model_filter')
    proxy.sort_model = with_id('sort_model')
    proxy.model_refresh = with_id('model_refresh')
    proxy.get_model = function(id)
        if not ctx.active then return nil end
        return gui.get_model(prefixed(ctx, id))
    end

    return setmetatable(proxy, {
        __index = function(_, key)
            local fn = gui[key]
            if type(fn) == 'function' then
                return function(...)
                    if not ctx.active then return nil end
                    return fn(...)
                end
            end
            return fn
        end
    })
end

local function make_lui(ctx, env)
    local proxy = {}

    local function prepare(source)
        -- Namespace widget ids: :id "win" -> :id "app3_win".
        source = source:gsub(':id%s+"([^"]+)"', function(id)
            return ':id "' .. ctx.prefix .. id .. '"'
        end)

        -- The C quit_cb exits the whole Xt application.  Route it through the
        -- per-app Lua callback instead.
        source = source:gsub('"quit_cb"', '"LUA(quit_cb)"')
        source = source:gsub("'quit_cb'", "'LUA(quit_cb)'")

        -- Rewrite LUA(fn, data) to a unique global wrapper.  The wrapper
        -- resolves fn in the demo environment at call time.
        local counter = 0
        source = source:gsub('LUA%(%s*([%w_%.]+)', function(name)
            counter = counter + 1
            local unique = ctx.prefix .. 'cb' .. tostring(counter)
            _G[unique] = function(data)
                if not ctx.active then return end
                local target = resolve_path(env, name)
                if type(target) ~= 'function' then
                    print('demo ' .. ctx.id .. ': missing callback ' .. tostring(name))
                    return
                end
                if data ~= nil then
                    return target(data)
                end
                return target()
            end
            ctx.callbacks[#ctx.callbacks + 1] = unique
            return 'LUA(' .. unique
        end)
        return source
    end

    proxy.run = function(source)
        if not ctx.active then return nil, 'app closed' end
        local root, err = lui.run_in(ctx.shell, prepare(source))
        if not root then return nil, err end
        ctx.root = root
        return true
    end

    proxy.run_in = function(parent, source)
        return lui.run_in(parent, prepare(source))
    end

    proxy.load = function(filename)
        local chunk, err = loadfile(filename, 't', env)
        if not chunk then return nil, err end
        local ok, run_err = pcall(chunk)
        if not ok then return nil, run_err end
        return true
    end

    proxy.loop = function() end
    return proxy
end

local function make_env(ctx, env, app_lui, app_gui)
    env._G = env
    env._ENV = env
    env.lui = app_lui
    env.gui = app_gui

    env.xtcw_app_id = ctx.id
    env.xtcw_prefix = ctx.prefix
    env.xtcw_bus = ctx.bus
    env.xtcw_pub = function(topic, payload)
        if ctx.active and ctx.bus then ctx.bus:emit(topic, payload) end
    end
    env.xtcw_sub = function(topic, fn)
        if ctx.active and ctx.bus then ctx.bus:on(topic, fn, ctx) end
    end
    env.xtcw_unsub = function(topic, fn)
        if ctx.bus then ctx.bus:off(topic, fn, ctx) end
    end
    env.xtcw_rpc_request = function(method, params, callback)
        if not ctx.active or not ctx.rpc then return nil end
        return ctx.rpc:request(method, params, callback)
    end
    env.xtcw_close = function() ctx.close() end

    env.quit_cb = function() ctx.close() end
    env.xtappexitflag = function() ctx.close() end
    env.xtapptimeout = function(ms, fn)
        if not ctx.active then return nil end
        return xtapptimeout(ms, function()
            if ctx.active then fn() end
        end)
    end

    local function guard(name, fallback)
        local real = _G[name]
        if type(real) ~= 'function' then return real end
        return function(...)
            if not ctx.active then return fallback end
            local args = { ... }
            if type(args[1]) == 'string' then args[1] = ctx.prefix .. args[1] end
            return real(table.unpack(args))
        end
    end
    env.xtaction = guard('xtaction', nil)
    env.xtsetvalue = guard('xtsetvalue', nil)
    env.xtgetvalue = guard('xtgetvalue', nil)
    env.xtdestroy = guard('xtdestroy', nil)
    env.xtmanage = guard('xtmanage', nil)
    env.xtunmanage = guard('xtunmanage', nil)
    env.xtgeometry = guard('xtgeometry', nil)
    env.xtkaroed_get_text = guard('xtkaroed_get_text', nil)

    local app_os = {}
    for k, v in pairs(os) do app_os[k] = v end
    app_os.exit = function(_code) ctx.close() end
    env.os = app_os

    env.dofile = function(path)
        local chunk, err = loadfile(path, 't', env)
        if not chunk then error(err) end
        return chunk()
    end
    env.loadfile = function(path, mode)
        return loadfile(path, mode or 't', env)
    end
    env.load = function(chunk, name, mode)
        return load(chunk, name, mode or 't', env)
    end

    env.require = function(name)
        if name == 'lui' then return app_lui end
        if name == 'gui_xt' then return app_gui end
        return require(name)
    end
end

function M.loader(entry, ctx)
    local path
    if entry.file then
        path = ctx.root_dir .. '/' .. entry.file
    else
        path = ctx.root_dir .. '/demos/demo_' .. entry.key .. '.lua'
    end
    local env = setmetatable({}, { __index = _G })
    local app_gui = make_gui(ctx)
    local app_lui = make_lui(ctx, env)
    make_env(ctx, env, app_lui, app_gui)

    local chunk, err = loadfile(path, 't', env)
    if not chunk then return nil, err end

    local ok, run_err = pcall(chunk)
    if not ok then return nil, run_err end
    if not ctx.root then
        return nil, 'demo did not build a UI: ' .. tostring(entry.key)
    end

    return {
        id = entry.key,
        title = entry.title,
        stop = function(stop_ctx)
            -- rawget: do not fall through the sandbox __index to the
            -- desktop's global on_close().  Only a handler defined by the
            -- demo itself belongs to this app.
            local demo_on_close = rawget(env, 'on_close')
            if type(demo_on_close) == 'function' then pcall(demo_on_close) end
            stop_ctx.active = false
            for _, name in ipairs(ctx.callbacks) do _G[name] = nil end
            ctx.callbacks = {}
            if ctx.bus then ctx.bus:off_owner(ctx) end
        end,
    }
end

return M
