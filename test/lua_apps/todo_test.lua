-- Tests for apps/todo (run by ctest: LuaAppLogic_todo): days, the two files and saving them.
local Days = dofile(APPS .. "/todo/days.lua")
local Store = dofile(APPS .. "/todo/store.lua")(Days)
dofile(APPS .. "/todo/tasks.lua")(Store)
dofile(APPS .. "/todo/habits.lua")(Store)
local Safe = dofile(APPS .. "/todo/safefile.lua")

local function slurp(path)
    local f = assert(io.open(path, "rb"))
    local s = f:read("a")
    f:close()
    return s
end
assert(slurp(APPS .. "/todo/days.lua") == slurp(APPS .. "/vocab/days.lua"), "the two days.lua differ")

-- Days: every day from 1999 to 2101 follows the one before, month ends and leap days included.
assert(Days.fromCivil(1970, 1, 1) == 0 and Days.weekday(0) == 3)
assert(Days.fromCivil(2026, 12, 28) == 20815 and Days.weekday(20815) == 0)
local len = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }
local n = Days.fromCivil(1999, 1, 1)
for y = 1999, 2101 do
    for m = 1, 12 do
        local last = len[m]
        if m == 2 and y % 4 == 0 and (y % 100 ~= 0 or y % 400 == 0) then last = 29 end
        for d = 1, last do
            assert(Days.fromCivil(y, m, d) == n)
            local y2, m2, d2 = Days.toCivil(n)
            assert(y2 == y and m2 == m and d2 == d)
            n = n + 1
        end
    end
end
assert(Days.parse("2028-02-29") and not Days.parse("2027-02-29") and not Days.parse("2026-13-01"))
assert(not Days.parse("2026-04-31") and not Days.parse("2026-1-1") and not Days.parse("2026-00-10"))
local today = Days.parse("2026-12-28")
assert(Days.format(today + 4) == "2027-01-01")
assert(Days.long(today) == "Mon 28 Dec")
assert(Days.due(today, today) == "Today" and Days.due(today + 1, today) == "Tomorrow")
assert(Days.due(today - 1, today) == "1 day late" and Days.due(today - 40, today) == "40 days late")
assert(Days.due(today + 3, today) == "Thu" and Days.due(today + 7, today) == "4 Jan 2027")

-- The reader's clock: none on the X4, and firmware without `valid`.
assert(Days.fromClock({ year = 2026, month = 12, day = 28, hour = 0, min = 0 }) == today)
assert(Days.fromClock({ year = 2026, month = 12, day = 27, hour = 23, min = 59, valid = true }) == today - 1)
assert(Days.fromClock({ year = 2026, month = 10, day = 2, hour = 12, min = 0 }) == nil)
assert(Days.fromClock({ year = 2026, month = 10, day = 2, hour = 12, min = 0, valid = true }))
assert(Days.fromClock({ year = 2026, month = 12, day = 28, hour = 9, min = 0, valid = false }) == nil)
local d, hand = Store.today(nil, "2026-12-28")
assert(d == today and hand)
d, hand = Store.today(today + 1, "2026-12-28")
assert(d == today + 1 and not hand)
assert(Store.today(nil, "") and Store.today(nil, "junk"))

-- The to-do list: the same file lib/Desk/Agenda.cpp is tested with.
local tasks, notes = Store.parseTasks(slurp(APPS .. "/../test/desk/data/todo_sample.txt"))
local want = {
    { "Pay the rent", false, "2026-12-28" }, { "Buy milk", true, "2026-12-27" }, { "Old thing", true },
    { "Call the bank", false }, { "From a Markdown list", false, "2027-01-01" }, { "2026-02-30 Not a day", false },
    { "2026-12-31", false }, { "Mua b\xc3\xa1nh ch\xc6\xb0ng", false, "2027-02-28" },
    { "09:00 Dentist", false, "2026-12-01" },
}
assert(#tasks == #want)
for i, x in ipairs(want) do
    local t = Store.task(tasks[i])
    assert(t.text == x[1] and t.done == x[2], i .. ": " .. t.text)
    assert((t.due and Days.format(t.due)) == x[3], i)
    assert(Store.line(t) == tasks[i])
end
assert(#notes == 1 and notes[1] == "# shopping goes in Notes")
local text = Store.formatTasks(tasks, notes)
assert(text:sub(1, 53) == "# shopping goes in Notes\n[ ] 2026-12-28 Pay the rent\n")
local again, notes2 = Store.parseTasks(text)
assert(Store.formatTasks(again, notes2) == text and #again == #tasks)
assert(Store.formatTasks({}, {}) == "" and #Store.parseTasks("") == 0)

local names = {}
for i, k in ipairs(Store.order(tasks)) do names[i] = Store.task(tasks[k]).text:sub(1, 8) end
assert(table.concat(names, "|") ==
       "09:00 De|Pay the |From a M|Mua b\xc3\xa1n|Call the|2026-02-|2026-12-|Buy milk|Old thin")
local due, open = Store.count(tasks, today)
assert(due == 2 and open == 7)
assert(#Store.clearDone(tasks) == 7)
assert(Store.cleanText("  # [x] tidy\tup ") == "tidy up" and Store.cleanText("- [ ] a") == "a" and Store.cleanText("#") == "")

-- Habits.
assert(Store.parseDays("mon,wed,fri") == 21 and Store.daysText(21) == "mon,wed,fri")
assert(Store.parseDays("daily") == 127 and Store.daysText(31) == "weekdays" and Store.parseDays("someday") == nil)
assert(Store.monthText(Store.parseMonth("1-5,8,28-31")) == "1-5,8,28-31")
assert(Store.monthText(-1) == "1-31" and Store.monthText(0) == "" and Store.parseMonth("31") ~= 0)
local src = "habit daily Read 20 minutes\n2026-11 30\n2026-12 1-5,8,26-27\nhabit mon,wed,fri Run\n"
local habits = Store.parseHabits(src)
assert(#habits == 2 and Store.formatHabits(habits) == src)
local read, run = habits[1], habits[2]
-- 26 and 27 ticked: the row holds on the 28th until the day is over, and over the month end.
assert(Store.streak(read, today) == 2 and Store.streak(read, today + 1) == 0)
Store.toggle(read, today)
assert(Store.ticked(read, today) and Store.streak(read, today) == 3)
Store.toggle(read, today)
assert(not Store.ticked(read, today))
assert(Store.streak(read, Days.parse("2026-12-05")) == 6)
-- Monday, Wednesday and Friday: the days between do not break the row.
for _, x in ipairs({ "2026-12-28", "2026-12-25", "2026-12-23", "2026-12-18" }) do Store.toggle(run, Days.parse(x)) end
assert(Store.streak(run, today) == 3 and Store.streak(run, today + 1) == 3)
-- New Year's Eve to New Year.
Store.toggle(run, Days.parse("2026-12-30"))
Store.toggle(run, Days.parse("2027-01-01"))
assert(Store.streak(run, Days.parse("2027-01-02")) == 5)
-- Old months are let go, the newest kept.
for i = 0, 40 do Store.toggle(run, Days.fromCivil(2030 + i // 12, i % 12 + 1, 31 % (i % 28 + 1) + 1)) end
local kept = Store.parseHabits(Store.formatHabits({ run }))[1]
local months = 0
for _ in pairs(kept.months) do months = months + 1 end
assert(months == Store.KEEP_MONTHS and kept.months[2033 * 12 + 4] and not kept.months[2026 * 12 + 11])

-- Saving, with the power cut after every possible byte.
local card, budget
local function spend(s)
    if #s <= budget then budget = budget - #s return s, true end
    s = s:sub(1, budget)
    budget = 0
    return s, false
end
local fake = {
    exists = function(p) return card[p] ~= nil end,
    read = function(p, bytes, at) return card[p] and card[p]:sub((at or 0) + 1, (at or 0) + bytes) end,
    delete = function(p)
        if budget > 0 then budget = budget - 1 card[p] = nil end
    end,
    write = function(p, s, append)
        if budget == 0 then return false end
        budget = budget - 1  -- opening the file already empties it
        local part, ok = spend(s)
        card[p] = (append and card[p] or "") .. part
        return ok
    end,
}
local old, new = "[ ] one\n[ ] two\n", "[x] one\n[ ] two\n[ ] #end 5\n[ ] three\n"
local sawOld, sawNew
for cut = 0, 200 do
    card, budget = { list = old }, cut
    local ok = Safe.save(fake, "list", new)
    budget = 1000000
    local back = Safe.load(fake, "list", 8192)
    assert(back == old or back == new, "lost at " .. cut)
    if ok then assert(back == new) end
    if back == old then sawOld = true else sawNew = true end
    assert(Safe.load(fake, "list", 8192) == back and not card["list.new"])
end
assert(sawOld and sawNew)
card, budget = {}, 1000000
assert(Safe.load(fake, "none", 100) == "")
assert(Safe.save(fake, "none", "") and Safe.load(fake, "none", 100) == "")
card.big = string.rep("x", 101)
local s, why = Safe.load(fake, "big", 100)
assert(s == nil and why == "big")
-- A read cut short (little memory) is not taken for the whole list.
local short = setmetatable({ read = function(p, bytes, at) return fake.read(p, math.min(bytes, 20), at) end },
                           { __index = fake })
card.big = string.rep("x", 60)
s, why = Safe.load(short, "big", 100)
assert(s == nil and why == "read")

print("todo ok")
