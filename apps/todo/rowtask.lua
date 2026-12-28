-- One task of list.lua: its box, text and day.

return function(A, fit, checkbox)
local Store, Days = A.Store, A.Store.Days
local w = smudge.get_bounds()

return function(i, y, ink)
    local t = Store.task(A.items[A.order[i]])
    checkbox(30, y + 12, 26, t.done, ink)
    local right = w - 30
    if t.due and not t.done then
        local style = t.due <= A.today and "bold" or "regular"
        local text = Days.due(t.due, A.today)
        smudge.text(right, y + 15, text, "ui10", style, "right", ink)
        right = right - smudge.text_width(text, "ui10", style) - 14
    end
    local style = t.done and "regular" or "bold"
    local text = fit(t.text, "ui12", style, right - 70)
    smudge.text(70, y + 11, text, "ui12", style, "left", ink)
    if t.done then smudge.line(70, y + 25, 70 + smudge.text_width(text, "ui12", style), y + 25, 2, ink) end
end
end
