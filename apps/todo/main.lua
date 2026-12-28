-- To-do & Habits for Xteink Pokemon (Lua app). One to-do list with days, which
-- the reader's Desk also shows, and habits ticked day by day. The files are
-- plain text (store.lua), saved so that a cut never loses them (safefile.lua).
-- Only what is on screen is in memory: tasks.lua or habits.lua with its file,
-- and one of list.lua, keyboard.lua, or edit.lua / edithabit.lua with panel.lua.
--
-- Buttons (X3/X4): Up/Down move through the rows and on to the buttons under
-- them, Left/Right along the buttons, Confirm ticks or presses, Back leaves.
-- Touch: tap.

local Days = smudge.dofile("days.lua")
local Safe = smudge.dofile("safefile.lua")
local makeStore = smudge.dofile("store.lua")
local Store = nil

-- What the pages share: tab ("todo" or "habits"), items (its task
-- lines or habits), order (of the tasks on screen), streaks (of the habits), today,
-- day (the one the habits show), byHand (no clock), sel and top (the row
-- picked, the first on screen), editing (picking a row opens it instead of
-- ticking it), message (over the buttons until the next key).
local A = { tab = "todo", items = {}, order = {}, streaks = {}, today = 0, day = 0, sel = 1, top = 1 }
local notes = {}
local locked = nil         -- why the page's file cannot be saved, or nil
local page = nil           -- the page on screen
local nextPage = nil       -- opens the page asked for

-- The card --------------------------------------------------------------------

local io = { write = smudge.write_file, exists = smudge.file_exists, delete = smudge.delete_file }
function io.read(path, bytes, offset)
    local s = smudge.read_file(path, bytes, offset)
    -- Nearly out of memory the reader returns "" for a file that has text.
    if s == "" and (offset or 0) == 0 and smudge.get_memory().free_heap < 20000 then return nil end
    return s
end

local WHY = {
    big = "This list is over 4 KB: shorten it on a computer",
    read = "The file could not be read: nothing will be saved",
}

function A.save()
    if locked then
        A.message = WHY[locked]
        return
    end
    local todo = A.tab == "todo"
    local text = todo and Store.formatTasks(A.items, notes) or Store.formatHabits(A.items)
    if #text > Store.MAX_BYTES then
        A.message = "The list is full: clear or delete something"
    elseif not Safe.save(io, todo and Store.TODO or Store.HABITS, text) then
        A.message = "Not saved: is the card full?"
    else
        A.message = nil
    end
    collectgarbage("collect")
end

-- After the items or the day changed: the order of the tasks, the rows of days.
function A.refresh()
    if A.tab == "todo" then
        A.order = Store.order(A.items)
    else
        for i, x in ipairs(A.items) do A.streaks[i] = Store.streak(x, A.today) end
    end
end

-- Opens a page: its code and its file.
local function openTab(tab)
    A.tab, A.items, A.day = tab, {}, A.today
    A.order, A.streaks, A.Store = {}, {}, nil
    A.sel, A.top, A.editing = 1, 1, false
    notes, Store, page = {}, nil, nil
    collectgarbage("collect")
    Store = makeStore(Days)
    smudge.dofile(tab == "todo" and "tasks.lua" or "habits.lua")(Store)
    A.Store = Store
    local s
    s, locked = Safe.load(io, tab == "todo" and Store.TODO or Store.HABITS, Store.MAX_BYTES)
    if tab == "todo" then
        A.items, notes = Store.parseTasks(s or "")
    else
        A.items = Store.parseHabits(s or "")
    end
    A.message = WHY[locked]
    A.refresh()
    s = nil
    collectgarbage("collect")
    page = smudge.dofile("list.lua")(A)
end

-- An item was added or taken away: back to the first row.
function A.changed()
    A.refresh()
    A.sel, A.top = 1, 1
end

function A.clearDone()
    A.items = Store.clearDone(A.items)
    A.changed()
    A.save()
end

-- The ways to another page. They wait until the page that asked has
-- returned, so that it can be dropped before the next one is loaded.
function A.openTab(tab) nextPage = function() openTab(tab) end end

-- Item i to change (with `text`: typed for it), or without i the day.
function A.edit(i, text)
    nextPage = function()
        page = smudge.dofile(A.tab == "todo" and "edit.lua" or "edithabit.lua")(A)
        page.open(i, text)
    end
end

-- The keyboard, alone on screen and in memory; then A.edit(i, what was typed).
function A.type(title, text, max, i)
    nextPage = function()
        if A.items[i] then A.save() end
        local kb = smudge.dofile("keyboard.lua")(title, text, max)
        local function finish(r)
            if r == nil then return end
            r = r and Store.cleanText(r) or ""
            if r ~= "" then A.edit(i, r) elseif A.items[i] then A.edit(i) else A.list() end
        end
        page = { draw = kb.draw, button = function(btn) finish(kb.button(btn)) end,
                 tap = function(x, y) finish(kb.tap(x, y)) end }
    end
end

-- The list again; `changed`: saves first, with nothing else in memory.
function A.list(changed)
    nextPage = function()
        if changed then
            A.refresh()
            A.save()
        end
        page = smudge.dofile("list.lua")(A)
    end
end

local function turnPage()
    while nextPage do
        local open = nextPage
        nextPage, page = nil, nil
        collectgarbage("collect")
        open()
        open = nil
        smudge.request_update()
    end
end

-- Follows the clock past midnight; without one the day moves by hand.
local function checkDay()
    local clock = Days.fromClock(smudge.get_date())
    local now, hand = Store.today(clock, clock and "" or smudge.load("day", ""))
    if now == A.today and hand == A.byHand then return end
    if A.day == A.today or A.day > now then A.day = now end
    A.today, A.byHand = now, hand
    if clock then smudge.save("day", Days.format(clock)) end
    A.refresh()
end

-- Callbacks --------------------------------------------------------------------

function on_init()
    openTab("todo")
    checkDay()
    A.day = A.today
end

function on_draw()
    checkDay()
    smudge.clear()
    page.draw()
end

function on_button(btn, pressed)
    if not pressed then return end
    checkDay()
    page.button(btn)
    turnPage()
end

function on_tap(x, y)
    checkDay()
    page.tap(x, y)
    turnPage()
end
