-- Pure-Lua tests for apps/xedit/util.lua. No X server required.
--
-- Run from the repository root:
--   lua5.3 apps/xedit/tests/test_util.lua

local src = debug.getinfo(1, "S").source
local script_dir = src:match("^@(.*)/[^/]+$") or "."
local app_dir = script_dir:match("^(.*)/[^/]+$") or "."
package.path = app_dir .. "/?.lua;" .. package.path

local util = require('util')

local function eq(got, want, label)
    if got ~= want then
        error(string.format("%s: got %q, want %q", label, tostring(got), tostring(want)))
    end
end

local function ok(cond, label)
    if not cond then error(label) end
end

-- Newlines ---------------------------------------------------------------
eq(util.normalize_newlines("a\r\nb\rc\n"), "a\nb\nc\n", "normalize_newlines")

-- UTF-8 ------------------------------------------------------------------
eq(util.utf8_len(""), 0, "utf8_len empty")
eq(util.utf8_len("abc"), 3, "utf8_len ascii")
eq(util.utf8_len("aé"), 2, "utf8_len 2-byte")
eq(util.utf8_len("a€"), 2, "utf8_len 3-byte")
eq(util.utf8_len("a😀"), 2, "utf8_len 4-byte")
eq(util.utf8_len("é中😀"), 3, "utf8_len mixed")

local s = "aé中😀z"
eq(util.byte_to_cp(s, 1), 0, "byte_to_cp start")
eq(util.byte_to_cp(s, 2), 1, "byte_to_cp after a")
eq(util.byte_to_cp(s, 4), 2, "byte_to_cp after é")
eq(util.byte_to_cp(s, 7), 3, "byte_to_cp after 中")
eq(util.byte_to_cp(s, 11), 4, "byte_to_cp after 😀")
eq(util.byte_to_cp(s, #s + 1), 5, "byte_to_cp end")

eq(util.cp_to_byte(s, 0), 1, "cp_to_byte 0")
eq(util.cp_to_byte(s, 1), 2, "cp_to_byte 1")
eq(util.cp_to_byte(s, 2), 4, "cp_to_byte 2")
eq(util.cp_to_byte(s, 3), 7, "cp_to_byte 3")
eq(util.cp_to_byte(s, 4), 11, "cp_to_byte 4")
eq(util.cp_to_byte(s, 5), #s + 1, "cp_to_byte end")

for cp = 0, util.utf8_len(s) do
    local b = util.cp_to_byte(s, cp)
    eq(util.byte_to_cp(s, b), cp, "round-trip cp " .. cp)
end

-- Search -----------------------------------------------------------------
local text = "one two one TWO"
local a, b = util.find_plain(text, "one", 1, false)
eq(a, 1, "find first start")
eq(b, 3, "find first end")

a, b = util.find_plain(text, "one", 2, false)
eq(a, 9, "find second start")
eq(b, 11, "find second end")

a, b = util.find_plain(text, "TWO", 1, true)
eq(a, 5, "find case-insensitive start")
eq(b, 7, "find case-insensitive end")

eq(util.find_plain(text, "missing", 1, false), nil, "find missing")
eq(util.find_plain(text, "", 1, false), nil, "find empty needle")

-- Replace ----------------------------------------------------------------
local replaced, count = util.replace_all_plain("a-b-a-b", "a", "X", false)
eq(count, 2, "replace_all count")
eq(replaced, "X-b-X-b", "replace_all text")

replaced, count = util.replace_all_plain("one two one", "one", "1", false)
eq(count, 2, "replace_all count 2")
eq(replaced, "1 two 1", "replace_all text 2")

replaced, count = util.replace_all_plain("abc", "x", "y", false)
eq(count, 0, "replace_all none count")
eq(replaced, "abc", "replace_all none text")

-- Byte offsets -> line/column -------------------------------------------
local l, c = util.byte_to_line_col("abc\ndef", 1)
eq(l, 0, "line_col start line")
eq(c, 0, "line_col start col")

l, c = util.byte_to_line_col("abc\ndef", 5)
eq(l, 1, "line_col second line")
eq(c, 0, "line_col second col")

l, c = util.byte_to_line_col("abc\ndef", 6)
eq(l, 1, "line_col second line +1")
eq(c, 1, "line_col second col +1")

l, c = util.byte_to_line_col("abc\ndef", 8)
eq(l, 1, "line_col end line")
eq(c, 3, "line_col end col")

local u = "aé\n中x"
l, c = util.byte_to_line_col(u, 4)
eq(l, 0, "line_col utf8 newline line")
eq(c, 2, "line_col utf8 newline col")

l, c = util.byte_to_line_col(u, 5)
eq(l, 1, "line_col utf8 second line")
eq(c, 0, "line_col utf8 second col")

l, c = util.byte_to_line_col(u, 8)
eq(l, 1, "line_col utf8 x line")
eq(c, 1, "line_col utf8 x col")

-- File I/O ---------------------------------------------------------------
local tmp = os.tmpname()
local data = "line 1\nline 2\n"
local wrote, werr = util.write_file_atomic(tmp, data)
ok(wrote, "write_file_atomic failed: " .. tostring(werr))
local read, rerr = util.read_file(tmp)
ok(read, "read_file failed: " .. tostring(rerr))
eq(read, data, "file round-trip")
os.remove(tmp)
os.remove(tmp .. ".xtcw-tmp")

-- Basename ---------------------------------------------------------------
eq(util.basename("/tmp/foo.txt"), "foo.txt", "basename path")
eq(util.basename("foo.txt"), "foo.txt", "basename plain")
eq(util.basename(""), "", "basename empty")

print("test_xedit_util: PASSED")
