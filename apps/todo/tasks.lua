-- The to-do half of store.lua: smudge.dofile("tasks.lua")(Store).
--
-- A list is a table of file lines ("[ ] 2026-12-31 Pay the rent"), read apart
-- with Store.task() only when one is shown or changed: a table for each of a
-- hundred tasks would not fit the X3's 75 KB.

return function(Store)
local Days, trim = Store.Days, Store.trim

-- Any line of the file: { text =, done =, due = day number or nil }.
function Store.task(line)
    line = line:gsub("^[-*]%s+%[", "[", 1)
    local done = false
    local mark, rest = line:match("^%[([ xX])%]%s*(.*)$")
    if mark then done, line = mark ~= " ", rest end
    local date, text = line:match("^(%d%d%d%d%-%d%d%-%d%d)%s+(.+)$")
    local due = date and Days.parse(date) or nil
    return { text = due and text or line, done = done, due = due }
end

-- And back, the way the file keeps it.
function Store.line(t)
    return (t.done and "[x] " or "[ ] ") .. (t.due and Days.format(t.due) .. " " or "") .. t.text
end

local function isDone(line) return line:sub(1, 3) == "[x]" end

-- Only the day of a line, or nil.
local function dueOf(line)
    local date = line:match("^%[ %] (%d%d%d%d%-%d%d%-%d%d) ")
    return date and Days.parse(date) or nil
end

-- The list, and the comment lines.
function Store.parseTasks(s)
    local items, notes = {}, {}
    for line in Store.lines(s) do
        line = trim(line)
        if line:sub(1, 1) == "#" then
            notes[#notes + 1] = line
        elseif line ~= "" then
            local t = Store.task(line)
            if t.text ~= "" then items[#items + 1] = Store.line(t) end
        end
    end
    return items, notes
end

function Store.formatTasks(items, notes)
    items[#items + 1] = ""  -- for the last line's end, without a second copy of the text
    local s = table.concat(items, "\n")
    items[#items] = nil
    if notes and #notes > 0 then s = table.concat(notes, "\n") .. "\n" .. s end
    return s
end

-- The order on screen, as indexes: open with a day (soonest first), open
-- without one, done.
function Store.order(items)
    local out, keys = {}, {}
    for i, line in ipairs(items) do
        out[i] = i
        keys[i] = isDone(line) and 2147483647 or dueOf(line) or 2147483646
    end
    table.sort(out, function(a, b)
        if keys[a] ~= keys[b] then return keys[a] < keys[b] end
        return a < b
    end)
    return out
end

-- How many open tasks are due by `today`, and how many are open.
function Store.count(items, today)
    local due, open = 0, 0
    for _, line in ipairs(items) do
        if not isDone(line) then
            open = open + 1
            local d = dueOf(line)
            if d and d <= today then due = due + 1 end
        end
    end
    return due, open
end

function Store.clearDone(items)
    local out = {}
    for _, line in ipairs(items) do
        if not isDone(line) then out[#out + 1] = line end
    end
    return out
end

return Store
end
