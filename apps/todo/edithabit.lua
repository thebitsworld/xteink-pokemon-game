-- Changing a habit: as edit.lua, which has the tasks.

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

local function habit(i)
    local x = A.items[i]
    local function show()
        local days = {}
        for k, name in ipairs(Days.WEEKDAYS) do days[k] = (x.days & 1 << (k - 1) ~= 0 and "*" or "") .. name end
        page.set({ x.name, "Planned: " .. Store.daysText(x.days):gsub(",", " ") },
                 { { days[1], days[2], days[3], days[4] }, { days[5], days[6], days[7] }, { "Rename", "Delete" },
                   { "Back" } })
    end
    open("Habit", function(label)
        if not label or label == "Back" then
            A.list(true)
        elseif label == "Rename" then
            A.type("Rename the habit", x.name, math.max(Store.MAX_TEXT, #x.name), i)
        elseif label == "Delete" then
            confirmDelete("Delete the habit and its days?", x.name, i, function() habit(i) end)
        else
            for k, name in ipairs(Days.WEEKDAYS) do
                local mask = x.days ~ 1 << (k - 1)
                if name == label and mask ~= 0 then x.days = mask end
            end
            show()
        end
    end)
    show()
end

-- open(i): changes habit i. open(i, text): what was typed for it, or for a new
-- one when i is after the last.
function E.open(i, text)
    if text then
        local old = A.items[i]
        A.items[i] = old or { days = 127, months = {} }
        A.items[i].name = text
        A.refresh()
        A.save()
        if A.message and not old then  -- not kept: the list is full, or the card is
            A.items[i] = nil
            return A.list()
        end
    end
    habit(i)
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
