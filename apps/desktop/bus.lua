-- Tiny in-process publish/subscribe bus shared by all desktop apps.
local Bus = {}
Bus.__index = Bus

function Bus.new()
    return setmetatable({ topics = {} }, Bus)
end

function Bus:on(topic, fn, owner)
    if type(fn) ~= 'function' then return end
    local list = self.topics[topic]
    if not list then
        list = {}
        self.topics[topic] = list
    end
    list[#list + 1] = { fn = fn, owner = owner }
end

function Bus:off(topic, fn, owner)
    local list = self.topics[topic]
    if not list then return end
    for i = #list, 1, -1 do
        local e = list[i]
        if (not fn or e.fn == fn) and (not owner or e.owner == owner) then
            table.remove(list, i)
        end
    end
end

function Bus:off_owner(owner)
    for _, list in pairs(self.topics) do
        for i = #list, 1, -1 do
            if list[i].owner == owner then table.remove(list, i) end
        end
    end
end

function Bus:emit(topic, payload)
    local list = self.topics[topic]
    if not list then return end
    local snapshot = {}
    for i = 1, #list do snapshot[i] = list[i] end
    for _, e in ipairs(snapshot) do
        local ok, err = pcall(e.fn, payload)
        if not ok then
            print('bus error [' .. topic .. ']: ' .. tostring(err))
        end
    end
end

return Bus
