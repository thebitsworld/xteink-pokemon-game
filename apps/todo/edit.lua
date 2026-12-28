-- Changing a task, or the day on a reader without a clock:
--   E = smudge.dofile("edit.lua")(A)   A: the state main.lua shares
--   E.open(i) a task, E.open() the day; E.draw/button/tap

return function(A)
local E = {}
local Store, Days = A.Store, A.Store.Days
local page, done = nil, nil  -- the panel shown, and what its button does

local function open(title, f)
    page = nil
    collectgarbage("collect")
    page = smudge.dofile("panel.lua")(title)
    done = f
end

-- Asks once more, then takes the item away (or goes back() to it).
local function confirmDelete(title, line, i, back)
    open(title, function(label)
        if label ~= "Delete" then return back() end
        table.remove(A.items, i)
        A.changed()
        A.list(true)
    end)
    page.set({ line, "This cannot be undone." }, { { "Keep" }, { "Delete" } })
end

local function task(i)
    local t = Store.task(A.items[i])
    local function show()
        A.items[i] = Store.line(t)
        page.set({ t.text, t.due and Days.long(t.due) .. " (" .. Days.due(t.due, A.today) .. ")" or "No day" },
                 { { "No day", "Today", "Tomorrow" }, { "- 1 day", "+ 1 day", "+ 1 week" }, { "Rename", "Delete" },
                   { "Back" } })
    end
    open("Task", function(label)
        if not label or label == "Back" then
            A.list(true)
        elseif label == "Rename" then
            A.type("Rename the task", t.text, math.max(Store.MAX_TEXT, #t.text), i)
        elseif label == "Delete" then
            confirmDelete("Delete the task?", t.text, i, function() task(i) end)
        else
            if label == "No day" then t.due = nil
            elseif label == "Today" then t.due = A.today
            elseif label == "Tomorrow" then t.due = A.today + 1
            elseif label == "- 1 day" then t.due = (t.due or A.today) - 1
            elseif label == "+ 1 day" then t.due = (t.due or A.today) + 1
            else t.due = (t.due or A.today) + 7 end
            show()
        end
    end)
    show()
end

-- Without a clock: the day is moved by hand.
local function day()
    local function show()
        page.set({ Days.long(A.today) .. " " .. Days.toCivil(A.today), "This reader has no clock running." },
                 { { "+ 1 day", "- 1 day" }, { "+ 30 days", "- 30 days" }, { "Clear done tasks" }, { "Back" } })
    end
    open("The day today", function(label)
        if label == "Clear done tasks" then
            A.clearDone()
            return A.list()
        end
        if not label or label == "Back" then return A.list() end
        A.today = A.today + (label:sub(1, 1) == "-" and -1 or 1) * (label:find("30", 1, true) and 30 or 1)
        A.day = A.today
        smudge.save("day", Days.format(A.today))
        A.refresh()
        show()
    end)
    show()
end

-- open(i): changes task i. open(i, text): what was typed for it, or for a new
-- one when i is after the last.
function E.open(i, text)
    if not i then return day() end
    if text then
        local t = A.items[i] and Store.task(A.items[i]) or { done = false }
        local old = A.items[i]
        t.text = text
        A.items[i] = Store.line(t)
        A.refresh()
        A.save()
        if A.message and not old then  -- not kept: the list is full, or the card is
            A.items[i] = nil
            A.refresh()
            return A.list()
        end
    end
    task(i)
end

function E.draw() page.draw() end

local function result(r)
    if r == nil then return end
    done(r)
    smudge.request_update()
end

function E.button(btn) result(page.button(btn)) end

function E.tap(x, y) result(page.tap(x, y)) end

return E
end
