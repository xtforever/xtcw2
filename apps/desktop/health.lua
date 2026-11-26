-- Per-app health monitor.
--
-- The desktop pings every watched app once per second.  An app must answer
-- with a matching health.pong within 3 seconds; otherwise on_fail(id) is
-- called (the AppManager closes the app).
--
-- In-process apps share the desktop's Lua/Xt event loop, so a fully blocked
-- app also blocks this monitor.  The ping/pong protocol therefore catches
-- apps that explicitly report unhealthy (app.health) or stop answering while
-- the loop still runs.  Hard timeouts for external processes use the pipe
-- heartbeat in proc_bridge.c / commander_runner.c.
local Health = {}
Health.__index = Health

function Health.new(bus, opts)
    opts = opts or {}
    return setmetatable({
        bus = bus,
        interval = opts.interval or 1,
        timeout = opts.timeout or 3,
        on_fail = opts.on_fail,
        watched = {},
        next_nonce = 1,
        tick_count = 0,
        started = false,
    }, Health)
end

function Health:watch(id, ctx, app)
    if self.watched[id] then return end

    local state = {
        id = id,
        ctx = ctx,
        app = app,
        pending = nil,
        sent_tick = 0,
    }

    local function responder(payload)
        if not payload or payload.id ~= id or not ctx.active then return end

        -- Test hook: make one app deliberately unresponsive.
        if os.getenv('DESKTOP_UNRESPONSIVE_APP') == id then return end

        if app and type(app.health) == 'function' then
            local ok, healthy = pcall(app.health, ctx)
            if not ok or healthy == false then return end
        end

        self.bus:emit('health.pong', { id = id, nonce = payload.nonce })
    end

    state.responder = responder
    self.bus:on('health.ping', responder, ctx)
    self.watched[id] = state
end

function Health:unwatch(id)
    local state = self.watched[id]
    if not state then return end
    self.watched[id] = nil
    self.bus:off('health.ping', state.responder, state.ctx)
end

function Health:start()
    if self.started then return end
    self.started = true

    self.bus:on('health.pong', function(payload)
        local state = self.watched[payload.id]
        if state and state.pending == payload.nonce then
            state.pending = nil
            state.sent_tick = 0
        end
    end, self)

    local function tick()
        self.tick_count = self.tick_count + 1
        local failed = {}

        for id, state in pairs(self.watched) do
            if state.pending then
                if self.tick_count - state.sent_tick >= self.timeout then
                    failed[#failed + 1] = id
                end
            else
                local nonce = self.next_nonce
                self.next_nonce = nonce + 1
                state.pending = nonce
                state.sent_tick = self.tick_count
                self.bus:emit('health.ping', { id = id, nonce = nonce })
            end
        end

        for _, id in ipairs(failed) do
            self:unwatch(id)
            if self.on_fail then
                local ok, err = pcall(self.on_fail, id)
                if not ok then
                    print('health on_fail error [' .. id .. ']: ' .. tostring(err))
                end
            end
        end

        xtapptimeout(self.interval * 1000, tick)
    end

    xtapptimeout(self.interval * 1000, tick)
end

return Health
