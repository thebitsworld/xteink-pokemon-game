-- One habit of list.lua: its box, name, last seven days and days in a row.

return function(A, fit, checkbox)
local Store = A.Store
local w = smudge.get_bounds()

return function(i, y, ink)
    local x = A.items[i]
    checkbox(30, y + 18, 32, Store.ticked(x, A.day), ink)
    -- The seven days up to the day shown: filled when ticked, a dot when not planned.
    local size, gap = 16, 5
    local left = w - 30 - 7 * size - 6 * gap
    for k = 0, 6 do
        local d = A.day - 6 + k
        local bx = left + k * (size + gap)
        if Store.ticked(x, d) then
            smudge.rect(bx, y + 12, size, size, true, ink)
        elseif Store.planned(x, d) then
            smudge.rect(bx, y + 12, size, size, false, ink, 1)
        else
            smudge.rect(bx + 6, y + 18, 4, 4, true, ink)
        end
    end
    smudge.text(w - 30, y + 38, (A.streaks[i] or 0) .. " in a row", "ui10", "regular", "right", ink)
    smudge.text(78, y + 6, fit(x.name, "ui12", "bold", left - 92), "ui12", "bold", "left", ink)
    smudge.text(78, y + 38, Store.daysText(x.days):gsub(",", " "), "ui10", "regular", "left", ink)
end
end
