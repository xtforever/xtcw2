-- Tiny in-process RPC over the desktop bus.
--
-- Apps call request(); the desktop registers handlers with handle().  The
-- request/reply topics are ordinary bus messages, so the same protocol can
-- later be moved to a socket/DBus transport without changing app code.
local Rpc = {}
Rpc.__index = Rpc

function Rpc.new(bus)
    return setmetatable({
        bus = bus,
        next_id = 1,
        handlers = {},
    }, Rpc)
end

function Rpc:handle(method, fn)
    self.handlers[method] = fn
end

function Rpc:request(method, params, callback)
    local id = self.next_id
    self.next_id = id + 1
    local topic = 'rpc.reply.' .. tostring(id)

    if callback then
        self.bus:on(topic, function(reply)
            self.bus:off(topic, nil, self)
            callback(reply.ok, reply.result, reply.error)
        end, self)
    end

    self.bus:emit('rpc.request', {
        id = id,
        method = method,
        params = params or {},
        reply_topic = topic,
    })
    return id
end

function Rpc:reply(request, ok, result, error)
    self.bus:emit(request.reply_topic, {
        ok = ok and true or false,
        result = result,
        error = error,
    })
end

function Rpc:dispatch(request)
    local fn = self.handlers[request.method]
    if not fn then
        self:reply(request, false, nil,
                   'unknown RPC method: ' .. tostring(request.method))
        return
    end
    local ok, err = pcall(fn, request)
    if not ok then
        self:reply(request, false, nil, tostring(err))
    end
end

return Rpc
