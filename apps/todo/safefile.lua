-- Saving a small text file so that power lost half way never loses it. The new
-- text goes to <path>.new first, ended by a line with its length; only when
-- that is on the card is the file itself written, and then .new is deleted.
-- After a cut one of the two is always whole: a .new with its end line wins,
-- one without it is thrown away. Desk reads the to-do list by the same rule
-- (lib/Desk/Agenda.cpp).
--
-- `io` is { read = function(path, bytes, offset), write = function(path, text,
-- append), exists = function(path), delete = function(path) }: smudge's on the
-- reader, a pretend card in test/lua_apps/todo_test.lua.

local Safe = {}

local CHUNK = 512

local function same(io, path, text)
    for at = 0, #text, CHUNK do
        if (io.read(path, CHUNK, at) or "") ~= text:sub(at + 1, at + CHUNK) then return false end
    end
    return (io.read(path, 1, #text) or "") == ""
end

-- The text of a finished .new file, nil when it was cut short.
function Safe.whole(s)
    local text, size = s:match("^(.*)#end (%d+)\n$")
    if text and tonumber(size) == #text then return text end
    return nil
end

-- True when `text` is on the card. After false the old text is still there, or
-- the new one waits in .new for the next load.
function Safe.save(io, path, text)
    local new = path .. ".new"
    local tail = "#end " .. #text .. "\n"
    if not (io.write(new, text, false) and io.write(new, tail, true) and io.read(new, #tail + 1, #text) == tail) then
        io.delete(new)
        return false
    end
    if not (io.write(path, text, false) and same(io, path, text)) then return false end
    io.delete(new)
    return true
end

-- The file's text ("" when there is none), or nil and a reason: "big" (over
-- `max` bytes) or "read". After nil it must not be saved over.
function Safe.load(io, path, max)
    local new = path .. ".new"
    if io.exists(new) then
        local s = io.read(new, max + 32, 0)
        if not s then return nil, "read" end
        local text = Safe.whole(s)
        if text then
            if io.write(path, text, false) and same(io, path, text) then io.delete(new) end
            return text
        end
        io.delete(new)
    end
    if not io.exists(path) then return "" end
    local s = io.read(path, max + 1, 0)
    if not s then return nil, "read" end
    if #s > max then return nil, "big" end
    -- Short of memory the reader hands out only the start of a file.
    if (io.read(path, 1, #s) or "") ~= "" then return nil, "read" end
    return s
end

return Safe
