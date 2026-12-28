-- The to-do list and the habits as plain text (no drawing: see
-- test/lua_apps/todo_test.lua). Both files are in /.crosspoint/apps-data/todo/
-- and can be written on a computer.
--
-- todo.txt, one task a line, as a Notes list with an optional day:
--   [ ] 2026-12-31 Pay the rent
--   [x] Buy milk
--   Call the bank            (no mark: open)
--   # a comment, kept
-- Desk reads the same file (lib/Desk/Agenda.cpp): change both together.
--
-- habits.txt, a line for each habit and one for each month with ticked days:
--   habit daily Read 20 minutes
--   2026-12 1-5,8,28
-- The days are daily, weekdays, weekends or a list such as mon,wed,fri.
--
-- tasks.lua and habits.lua hold what one page needs and add it to this table:
-- only the page on screen is in memory (the X3 and X4 give an app 75 KB).

return function(Days)
local Store = { Days = Days }

Store.DIR = "/.crosspoint/apps-data/todo"
Store.TODO = Store.DIR .. "/todo.txt"
Store.HABITS = Store.DIR .. "/habits.txt"
Store.MAX_BYTES = 4096  -- about a hundred tasks; more does not fit the X3's memory
Store.MAX_TEXT = 80
Store.MAX_HABITS = 12
Store.KEEP_MONTHS = 24

local function trim(s) return s:match("^%s*(.-)%s*$") end
Store.trim = trim

function Store.lines(s)
    if s:sub(1, 3) == "\239\187\191" then s = s:sub(4) end  -- a Windows editor's mark
    return (s .. "\n"):gmatch("([^\n]*)\n")
end

-- One line of typed or pasted text: a leading "#", "[ ]" or day would read
-- back as something else.
function Store.cleanText(s)
    s = trim((s:gsub("%c", " ")))
    while s:match("^#") or s:match("^[-*]?%s*%[[ xX]%]") do
        s = trim((s:gsub("^#+", "", 1):gsub("^[-*]?%s*%[[ xX]%]", "", 1)))
    end
    return s
end

-- Today, and whether it was set by hand. `clock` is the reader's day or nil,
-- `saved` the last day the app knew ("2026-12-28" or ""). Without a clock the
-- app stays on that day until the user moves it on.
function Store.today(clock, saved)
    if clock then return clock, false end
    return Days.parse(saved or "") or Days.fromCivil(2027, 1, 1), true
end

return Store
end
