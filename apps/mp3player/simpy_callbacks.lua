-- Callback table for simpy.  simpy.lua exports it as _G.Simpy so the
-- C-side LUA(Simpy.on_play) chunk can resolve it; all callback names stay
-- namespaced inside this table.

local M = {}

function M.new(ctx)
    local api = {}

    function api.on_play()
        ctx.transport:toggle_or_play()
        ctx.update()
    end

    function api.on_stop()
        ctx.transport:stop()
        ctx.update()
    end

    function api.on_prev()
        ctx.transport:prev()
        ctx.update()
    end

    function api.on_next()
        ctx.transport:next()
        ctx.update()
    end

    function api.on_prev_album()
        ctx.transport:prev_album()
        ctx.update()
    end

    function api.on_next_album()
        ctx.transport:next_album()
        ctx.update()
    end

    function api.on_close()
        ctx.transport:quit()
        xtappexitflag()
    end

    return api
end

return M
