-- Pure-Lua helpers for the xedit MVP: file I/O, UTF-8 offsets and plain-text
-- search/replace. Kept free of Xt/LUI dependencies so it can be tested with a
-- plain Lua interpreter.

local M = {}

function M.normalize_newlines(s)
    s = s or ""
    s = s:gsub("\r\n", "\n")
    s = s:gsub("\r", "\n")
    return s
end

function M.read_file(path)
    local f, err = io.open(path, "rb")
    if not f then return nil, err end
    local data, rerr = f:read("*a")
    f:close()
    if not data then return nil, rerr end
    return data
end

-- Write through a sibling temporary file and rename it into place. The
-- temporary file lives in the same directory, so the rename is atomic on
-- normal filesystems.
function M.write_file_atomic(path, data)
    if type(path) ~= "string" or path == "" then
        return nil, "empty path"
    end
    if type(data) ~= "string" then
        return nil, "data must be a string"
    end

    local tmp = path .. ".xtcw-tmp"
    local f, err = io.open(tmp, "wb")
    if not f then return nil, err end

    local ok, werr = f:write(data)
    f:close()
    if not ok then
        os.remove(tmp)
        return nil, werr
    end

    local rok, rerr = os.rename(tmp, path)
    if not rok then
        os.remove(tmp)
        return nil, rerr
    end
    return true
end

-- Number of bytes in the UTF-8 sequence whose lead byte is b. Invalid lead
-- bytes are treated as single-byte sequences; the helpers stay usable on
-- malformed input instead of throwing.
local function utf8_seq_len(b)
    if not b then return 0 end
    if b >= 0xF0 then return 4 end
    if b >= 0xE0 then return 3 end
    if b >= 0xC0 then return 2 end
    return 1
end

function M.utf8_next(s, i)
    local b = s:byte(i)
    if not b then return nil end
    local n = utf8_seq_len(b)
    if i + n - 1 > #s then n = 1 end
    return i + n
end

function M.utf8_len(s)
    local n = 0
    local i = 1
    while i <= #s do
        i = M.utf8_next(s, i)
        n = n + 1
    end
    return n
end

-- byte_index is a 1-based Lua byte index. Returns the 0-based code-point index
-- of the character that starts at or before byte_index.
function M.byte_to_cp(s, byte_index)
    if byte_index <= 1 then return 0 end
    local cp = 0
    local i = 1
    while i < byte_index and i <= #s do
        local nxt = M.utf8_next(s, i)
        if nxt > byte_index then break end
        cp = cp + 1
        i = nxt
    end
    return cp
end

-- cp_index is a 0-based code-point index. Returns a 1-based byte index. A
-- cp_index at or beyond the end returns #s + 1.
function M.cp_to_byte(s, cp_index)
    if cp_index <= 0 then return 1 end
    local cp = 0
    local i = 1
    while cp < cp_index and i <= #s do
        i = M.utf8_next(s, i)
        cp = cp + 1
    end
    return i
end

-- Plain (non-pattern) search. start_byte is a 1-based Lua byte index. Returns
-- the 1-based start and end byte indices, or nil.
function M.find_plain(haystack, needle, start_byte, case_insensitive)
    if needle == nil or needle == "" then return nil end
    start_byte = tonumber(start_byte) or 1
    if start_byte < 1 then start_byte = 1 end
    if start_byte > #haystack + 1 then return nil end
    if case_insensitive then
        return haystack:lower():find(needle:lower(), start_byte, true)
    end
    return haystack:find(needle, start_byte, true)
end

function M.basename(path)
    if not path or path == "" then return "" end
    return (path:gsub(".*/", ""))
end

-- Convert a 1-based Lua byte offset into 0-based (line, column) coordinates.
-- Columns count UTF-8 code points, matching KaroEd's cursor model.
function M.byte_to_line_col(text, byte_index)
    local line = 0
    local line_start = 1
    local i = 1
    while i < byte_index do
        local nl = text:find("\n", i, true)
        if not nl or nl >= byte_index then break end
        line = line + 1
        line_start = nl + 1
        i = nl + 1
    end
    local prefix = text:sub(line_start, byte_index - 1)
    return line, M.utf8_len(prefix)
end

-- Replace every plain-text occurrence. Returns the new text and the number of
-- replacements.
function M.replace_all_plain(text, needle, replacement, case_insensitive)
    if not needle or needle == "" then return text, 0 end
    local out = {}
    local pos = 1
    local count = 0
    while true do
        local s, e = M.find_plain(text, needle, pos, case_insensitive)
        if not s then break end
        out[#out + 1] = text:sub(pos, s - 1)
        out[#out + 1] = replacement or ""
        pos = e + 1
        count = count + 1
    end
    out[#out + 1] = text:sub(pos)
    return table.concat(out), count
end

return M
