-- Minimal HDF (Human Data Forms) writer.
--
-- Mirrors the subset understood by tools/hdf.lua: objects `(key value ...)`,
-- arrays `(seq ...)`, quoted strings, numbers, booleans and null.  Strings are
-- always quoted so titles and paths need no special casing at the call site.
--
-- API:
--   local text = hdf_write.encode(data, { header = "..." })
--   local arr  = hdf_write.seq({ "a", "b" })   -- force a seq for empty lists

local M = {}

local function quote(s)
    s = tostring(s)
    s = s:gsub("\\", "\\\\")
         :gsub('"', '\\"')
         :gsub("\n", "\\n")
         :gsub("\r", "\\r")
         :gsub("\t", "\\t")
    s = s:gsub("[%z\1-\8\11\12\14-\31]", function(c)
        return string.format("\\x%02x", c:byte())
    end)
    return '"' .. s .. '"'
end

local function is_array(t)
    local mt = getmetatable(t)
    if mt and mt.__hdf_seq then return true end
    local n = 0
    for k in pairs(t) do
        if type(k) ~= "number" then return false end
        n = n + 1
    end
    for i = 1, n do
        if t[i] == nil then return false end
    end
    return true
end

local function scalar(v)
    if v == nil then return "null" end
    local t = type(v)
    if t == "string" then return quote(v) end
    if t == "number" then
        if v ~= v or v == math.huge or v == -math.huge then return "null" end
        if math.floor(v) == v then return string.format("%d", v) end
        return tostring(v)
    end
    if t == "boolean" then return v and "true" or "false" end
    return quote(tostring(v))
end

local function encode_value(v, indent)

    if type(v) ~= "table" then return scalar(v) end

    local pad = string.rep("  ", indent)
    local lines = {}

    if is_array(v) then
        lines[#lines + 1] = "(seq"
        for _, item in ipairs(v) do
            lines[#lines + 1] = pad .. "  " .. encode_value(item, indent + 1)
        end
        lines[#lines + 1] = pad .. ")"
        return table.concat(lines, "\n")
    end

    local mt = getmetatable(v)
    local order = mt and mt.__hdf_order or nil
    local keys, seen = {}, {}
    if order then
        for _, k in ipairs(order) do
            if v[k] ~= nil then
                keys[#keys + 1] = k
                seen[k] = true
            end
        end
    end
    local rest = {}
    for k in pairs(v) do
        if not seen[k] then rest[#rest + 1] = k end
    end
    table.sort(rest, function(a, b) return tostring(a) < tostring(b) end)
    for _, k in ipairs(rest) do keys[#keys + 1] = k end

    lines[#lines + 1] = "("
    for _, k in ipairs(keys) do
        lines[#lines + 1] = pad .. "  " .. tostring(k) .. " " ..
                           encode_value(v[k], indent + 1)
    end
    lines[#lines + 1] = pad .. ")"
    return table.concat(lines, "\n")
end

function M.seq(t)
    return setmetatable(t or {}, { __hdf_seq = true })
end

function M.ordered(t, keys)
    return setmetatable(t or {}, { __hdf_order = keys or {} })
end

function M.encode(data, opts)
    opts = opts or {}
    local out = {}
    if opts.header and opts.header ~= "" then
        out[#out + 1] = "(rem " .. quote(opts.header) .. ")"
    end
    out[#out + 1] = encode_value(data, 0)
    return table.concat(out, "\n") .. "\n"
end

return M
