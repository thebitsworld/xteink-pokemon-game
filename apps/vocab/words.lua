-- The words to review: read from the looked-up words list (/Vocabulary.txt,
-- one JSON object a line, written by Settings > Reader > Save Looked-up Words)
-- and the review state kept beside it. No drawing: tested on a computer by
-- test/lua_apps/vocab_test.lua.
--
-- The state is keyed by the word itself (lower case), never by its place in
-- the list, so the list may be edited, sorted, synced or written anew: a word
-- taken out is only not asked, and goes on where it was when it comes back.
--
-- Files in /.crosspoint/apps-data/vocab/:
--   cards-a.txt, cards-b.txt  the state, written in turn: "gen N", a line for
--                             each word, "#end <lines>". The highest N with its
--                             end line counts; the other is the one before.
--   pending.txt               the answers since, one line each, applied over it
-- A line: word, stability, difficulty, last day, due day, reviews, lapses,
-- first day, "." - with tabs between; days since 1970-01-01.
--
-- This part is always in memory: the lines of these files. load.lua finds what
-- is to be asked, then deck.lua asks it; only one of the two is loaded.

return function(io, dir, list)
local Words = {
    MAX_DUE = 30, COMPACT_AT = 50, LIST = list, PENDING = dir .. "/pending.txt",
    FILES = { dir .. "/cards-a.txt", dir .. "/cards-b.txt" },
}

local CHUNK = 2048
local MAX_LINE = 4096
local MAX_DEFINITION = 400

-- Reading ----------------------------------------------------------------------

-- step() hands the lines of the next piece to f(line, whole, start) and returns
-- false at the end; `whole` is false for a last line without its line end,
-- `start` where it begins in the file.
function Words.reader(path, f)
    local at, rest, start = 0, "", 0
    return function()
        local s = io.read(path, CHUNK, at) or ""
        local base = at
        at = at + #s
        if s == "" then
            if rest ~= "" then f(rest, false, start) end
            return false
        end
        local from = 1
        while true do
            local nl = s:find("\n", from, true)
            if not nl then break end
            f((rest .. s:sub(from, nl - 1)):gsub("\r$", ""), true, start)
            rest, from = "", nl + 1
            start = base + nl
        end
        rest = #rest < MAX_LINE and rest .. s:sub(from) or rest
        return true
    end
end

local function utf8char(c)
    if c < 0x80 then return string.char(c) end
    if c < 0x800 then return string.char(0xC0 | c >> 6, 0x80 | c & 63) end
    if c < 0x10000 then return string.char(0xE0 | c >> 12, 0x80 | c >> 6 & 63, 0x80 | c & 63) end
    return string.char(0xF0 | c >> 18, 0x80 | c >> 12 & 63, 0x80 | c >> 6 & 63, 0x80 | c & 63)
end

-- The string value of a key in one flat JSON object, or nil.
local function jsonText(line, key)
    local _, at = line:find('"' .. key .. '"%s*:%s*"')
    if not at then return nil end
    local stop = at + 1
    while true do
        stop = line:find('["\\]', stop)
        if not stop then return nil end  -- cut short
        if line:byte(stop) == 34 then break end
        stop = stop + 2
    end
    local s = line:sub(at + 1, stop - 1)
    if not s:find("\\", 1, true) then return s end
    s = s:gsub("\\u([dD][89abAB]%x%x)\\u([dD][c-fC-F]%x%x)", function(a, b)
        return utf8char(0x10000 + ((tonumber(a, 16) - 0xD800) << 10) + tonumber(b, 16) - 0xDC00)
    end)
    s = s:gsub("\\u(%x%x%x%x)", function(a) return a:lower() == "005c" and "\\\\" or utf8char(tonumber(a, 16)) end)
    return (s:gsub("\\(.)", function(c) return (c == "n" or c == "t" or c == "r") and " " or c end))
end

local function tidy(s) return (s:gsub("%c", " "):gsub("%s+", " "):gsub("^ ", ""):gsub(" $", "")) end

local function cut(s, max)
    if #s <= max then return s end
    return s:sub(1, max + 1):gsub("[^\128-\191][\128-\191]*$", "", 1) .. "..."
end

-- word, definition, where it was read; nil for a line without a word. Lines
-- that are not JSON are read as "word<tab>meaning", for a list made by hand.
function Words.entry(line)
    if line:sub(1, 3) == "\239\187\191" then line = line:sub(4) end
    if line:match("^%s*{") then
        local word = jsonText(line, "word")
        word = word and tidy(word)
        if not word or word == "" then return nil end
        return word, cut(tidy(jsonText(line, "definition") or ""), MAX_DEFINITION), tidy(jsonText(line, "book") or "")
    end
    local word, meaning = line:match("^([^\t]+)\t?(.*)$")
    word = word and tidy(word)
    if not word or word == "" or word:sub(1, 1) == "#" then return nil end
    return word, cut(tidy(meaning), MAX_DEFINITION), ""
end

-- Cards -------------------------------------------------------------------------

function Words.format(c)
    return string.format("%s\t%.6g\t%.6g\t%d\t%d\t%d\t%d\t%d\t.", c.key, c.s, c.d, c.last, c.due, c.reps, c.lapses,
                         c.first)
end

function Words.parse(line)
    local key, s, d, last, due, reps, lapses, first =
        line:match("^([^\t]+)\t([^\t]+)\t([^\t]+)\t(%d+)\t(%d+)\t(%d+)\t(%d+)\t(%d+)\t%.$")
    s, d = tonumber(s), tonumber(d)
    if not s or not d or not (s > 0) or not (d >= 1 and d <= 10) then return nil end
    return { key = key, s = s, d = d, last = tonumber(last), due = tonumber(due), reps = tonumber(reps),
             lapses = tonumber(lapses), first = tonumber(first) }
end

return Words
end
