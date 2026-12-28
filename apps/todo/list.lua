-- The list on screen, tasks or habits, and its buttons:
--   L = smudge.dofile("list.lua")(A)   A: the state main.lua shares
-- Not in memory while something is typed or changed.

return function(A)
local L = {}
local Store, Days = A.Store, A.Store.Days
local w, h = smudge.get_bounds()
local m = smudge.get_metrics()
local touch = smudge.has_touch()

-- Layout ---------------------------------------------------------------------

local function rowH() return A.tab == "todo" and 58 or 76 end

local function buttons()
    local mode = A.editing and "Tick" or "Edit"
    if A.tab == "todo" then return { "Habits", "Add", mode, A.byHand and "Day" or "Clear done" } end
    return { "To-do", "Add", mode, "< Day", "Day >" }
end

local function layout()
    local first = m.top_padding + m.header_height + 44
    local actions = h - m.button_hints_height - 8 - 48
    return first, actions, math.max(1, (actions - 34 - first) // rowH())
end

local function buttonRect(k, count)
    local _, actions = layout()
    local wide = A.tab == "todo" and 40 or 0  -- the last one there has a longer label
    local bw = (w - 32 - wide - (count - 1) * 8) // count
    return 16 + (k - 1) * (bw + 8), actions, k == count and bw + wide or bw, 48
end

local function scrollTo()
    local _, _, visible = layout()
    if A.sel <= #A.items then
        if A.sel < A.top then A.top = A.sel end
        if A.sel >= A.top + visible then A.top = A.sel - visible + 1 end
    end
    A.top = math.max(1, math.min(A.top, #A.items - visible + 1))
end

-- Drawing --------------------------------------------------------------------

local function fit(text, font, style, width)
    if smudge.text_width(text, font, style) <= width then return text end
    while #text > 0 and smudge.text_width(text .. "...", font, style) > width do
        text = text:gsub("[^\128-\191][\128-\191]*$", "", 1)
    end
    return text .. "..."
end

local function checkbox(x, y, size, on, ink)
    smudge.rect(x, y, size, size, false, ink, 2)
    if on then
        -- Not thick_line: it draws black whatever the colour (firmware up to 2.19).
        for d = 0, 2 do
            smudge.line(x + size // 5, y + size // 2 + d, x + size * 2 // 5, y + size * 3 // 4 + d, 1, ink)
            smudge.line(x + size * 2 // 5, y + size * 3 // 4 + d, x + size * 5 // 6, y + size // 4 + d, 1, ink)
        end
    end
end

-- The row of item i: rowtask.lua or rowhabit.lua.
local drawRow = smudge.dofile(A.tab == "todo" and "rowtask.lua" or "rowhabit.lua")(A, fit, checkbox)

function L.draw()
    local first, actions, visible = layout()
    local n = #A.items
    if A.tab == "todo" then
        local due, open = Store.count(A.items, A.today)
        smudge.header("To-do", (due > 0 and due .. " due, " or "") .. open .. " open")
    else
        local ticked = 0
        for _, x in ipairs(A.items) do
            if Store.ticked(x, A.day) then ticked = ticked + 1 end
        end
        smudge.header("Habits", ticked .. " of " .. n .. " done")
    end
    local line = (A.day == A.today and "Today, " or "") .. Days.long(A.day)
    if A.byHand then line = line .. " (no clock: set by hand)" end
    smudge.text(16, first - 32, line, "ui10", "regular", "left", true)
    if A.editing then smudge.text(w - 16, first - 32, "Pick one to edit", "ui10", "bold", "right", true) end
    if n == 0 then
        local a, b = "Nothing to do.", "Add a task: Desk shows it too."
        if A.tab == "habits" then a, b = "No habits yet.", "Add one and tick it each day." end
        smudge.centered_text(first + 40, a, "ui12", "bold", true)
        smudge.centered_text(first + 76, b, "ui10", "regular", true)
    end
    for i = A.top, math.min(n, A.top + visible - 1) do
        local y = first + (i - A.top) * rowH()
        local here = not touch and i == A.sel
        smudge.rounded_rect(16, y, w - 32, rowH() - 8, 8, here, here and true or 1)
        drawRow(i, y, not here)
    end
    if A.message then
        smudge.text(16, actions - 28, fit(A.message, "ui10", "bold", w - 32), "ui10", "bold", "left", true)
    elseif n > visible then
        smudge.text(w - 20, actions - 28, string.format("%d-%d of %d", A.top, math.min(n, A.top + visible - 1), n),
                    "ui10", "regular", "right", true)
    end
    local bs = buttons()
    for k, label in ipairs(bs) do
        local x, y, bw, bh = buttonRect(k, #bs)
        local here = not touch and A.sel == n + k
        smudge.rounded_rect(x, y, bw, bh, 8, here, here and true or 2)
        local font = smudge.text_width(label, "ui12", "bold") > bw - 8 and "ui10" or "ui12"
        smudge.text(x + bw // 2, y + (bh - smudge.line_height(font)) // 2, label, font, "bold", "center", not here)
    end
    if touch then
        smudge.button_hints("", "", "", "")
    else
        smudge.button_hints("Exit", A.sel > n and "Select" or A.editing and "Edit" or "Tick", "Up", "Down")
    end
end

-- Input ------------------------------------------------------------------------

local function activate(i)
    A.message = nil
    local n = #A.items
    if i <= n then
        local at = A.tab == "todo" and A.order[i] or i
        if A.editing then
            A.edit(at)
        elseif A.tab == "todo" then
            -- The row stays where it is until the list is opened again.
            local t = Store.task(A.items[at])
            t.done = not t.done
            A.items[at] = Store.line(t)
            A.save()
        else
            Store.toggle(A.items[at], A.day)
            A.refresh()
            A.save()
        end
    else
        local label = buttons()[i - n]
        if label == "Add" then
            if A.tab == "habits" and n >= Store.MAX_HABITS then
                A.message = "At most " .. Store.MAX_HABITS .. " habits"
            else
                local todo = A.tab == "todo"
                A.type(todo and "New task" or "New habit", "", todo and Store.MAX_TEXT or 40, n + 1)
            end
        elseif label == "Edit" or label == "Tick" then
            A.editing = not A.editing
            if A.editing and n > 0 then A.sel, A.top = 1, 1 end
        elseif label == "Clear done" then A.clearDone()
        elseif label == "Day" then A.edit()
        elseif label == "< Day" then A.day = A.day - 1
        elseif label == "Day >" then A.day = math.min(A.today, A.day + 1)
        else A.openTab(A.tab == "todo" and "habits" or "todo") end
    end
    scrollTo()
    smudge.request_update()
end

function L.button(btn)
    local n = #A.items
    local total = n + #buttons()
    if btn == "back" then
        smudge.exit()
        return
    elseif btn == "confirm" then
        activate(A.sel)
        return
    elseif btn == "up" or btn == "page_back" then
        A.sel = (A.sel - 2) % total + 1
    elseif btn == "down" or btn == "page_forward" then
        A.sel = A.sel % total + 1
    elseif btn == "left" and A.sel > n + 1 then
        A.sel = A.sel - 1
    elseif btn == "right" and A.sel > n and A.sel < total then
        A.sel = A.sel + 1
    end
    scrollTo()
    smudge.request_update()
end

function L.tap(x, y)
    local first, actions, visible = layout()
    local n = #A.items
    local bs = buttons()
    for k = 1, #bs do
        if smudge.in_rect(x, y, buttonRect(k, #bs)) then
            activate(n + k)
            return
        end
    end
    -- The page label scrolls on.
    if n > visible and y >= actions - 34 and y < actions then
        A.top = A.top + visible
        if A.top > n then A.top = 1 end
        smudge.request_update()
        return
    end
    if y >= first and y < first + visible * rowH() then
        local i = A.top + (y - first) // rowH()
        if i <= n then
            A.sel = i
            activate(i)
        end
    end
end

scrollTo()
return L
end
