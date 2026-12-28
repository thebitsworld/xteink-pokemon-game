-- A page of big buttons under a few lines of text, loaded only while it is
-- open (a task's day, a habit's days, the day without a clock):
--   local p = smudge.dofile("panel.lua")(title)
--   p.set(lines, rows)     rows of labels: { { "Today", "Tomorrow" }, { "Back" } }
--   p.draw(); local label = p.button(btn) / p.tap(x, y)
-- button/tap return nil until a button is pressed, then its label, or false on
-- Back. A label that starts with "*" is drawn filled (switched on).

return function(title)
local P = {}
local w, h = smudge.get_bounds()
local m = smudge.get_metrics()
local touch = smudge.has_touch()
local lines, rows = {}, {}
local sr, sc = 1, 1
local GAP = 10

function P.set(newLines, newRows)
    lines, rows = newLines, newRows
    sr = math.min(sr, #rows)
    sc = math.min(sc, #rows[sr])
end

local function rect(r, c)
    local top = m.top_padding + m.header_height + 24 + #lines * 34 + 16
    local bottom = h - m.button_hints_height - 12
    local bh = math.min(60, (bottom - top - (#rows - 1) * GAP) // #rows)
    local n = #rows[r]
    local bw = (w - 32 - (n - 1) * GAP) // n
    return 16 + (c - 1) * (bw + GAP), top + (r - 1) * (bh + GAP), bw, bh
end

function P.draw()
    smudge.header(title, "")
    local y = m.top_padding + m.header_height + 24
    for i, line in ipairs(lines) do
        local text = line
        local style = i == 1 and "bold" or "regular"
        while smudge.text_width(text, "ui12", style) > w - 32 and #text > 0 do
            text = text:gsub("[^\128-\191][\128-\191]*$", "", 1)
        end
        smudge.text(16, y, text, "ui12", style, "left", true)
        y = y + 34
    end
    for r, row in ipairs(rows) do
        for c, label in ipairs(row) do
            local x, by, bw, bh = rect(r, c)
            local on = label:sub(1, 1) == "*"
            if on then label = label:sub(2) end
            local here = not touch and r == sr and c == sc
            smudge.rounded_rect(x, by, bw, bh, 8, on, on and true or 2)
            if here then smudge.rounded_rect(x + 4, by + 4, bw - 8, bh - 8, 6, false, 3, not on) end
            local font = smudge.text_width(label, "ui12", "bold") > bw - 16 and "ui10" or "ui12"
            smudge.text(x + bw // 2, by + (bh - smudge.line_height(font)) // 2, label, font, "bold", "center", not on)
        end
    end
    if touch then smudge.button_hints("", "", "", "") else smudge.button_hints("Back", "Select", "<", ">") end
end

local function label(r, c) return (rows[r][c]:gsub("^%*", "")) end

function P.button(btn)
    if btn == "back" then return false end
    if btn == "confirm" then return label(sr, sc) end
    if btn == "up" or btn == "page_back" then sr = (sr - 2) % #rows + 1
    elseif btn == "down" or btn == "page_forward" then sr = sr % #rows + 1
    elseif btn == "left" then sc = sc - 1
    elseif btn == "right" then sc = sc + 1 end
    sc = (sc - 1) % #rows[sr] + 1
    smudge.request_update()
    return nil
end

function P.tap(x, y)
    for r, row in ipairs(rows) do
        for c = 1, #row do
            local bx, by, bw, bh = rect(r, c)
            if smudge.in_rect(x, y, bx, by, bw, bh) then return label(r, c) end
        end
    end
    return nil
end

return P
end
