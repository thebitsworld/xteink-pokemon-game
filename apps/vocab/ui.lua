-- The pages once the words are read: how many wait, a word, its meaning, the end.
--   U = smudge.dofile("ui.lua")(A, Deck)   A: main.lua's counts and settings

return function(A, Deck)
local U = {}
local Fsrs, Days = A.Fsrs, A.Days
local w, h = smudge.get_bounds()
local m = smudge.get_metrics()
local touch = smudge.has_touch()
local screen = "home"  -- "home", "front", "back", "done"
local NEW = { 0, 5, 10, 20, 40 }
local sel = 1
local message = nil
local answered, forgotten = 0, 0

local function buttons()
    if screen == "home" then
        local out = {}
        if #Deck.queue > 0 then out[1] = "Start" end
        out[#out + 1] = "New a day: " .. A.newPerDay
        if A.byHand then out[#out + 1] = "Next day" end
        return out
    elseif screen == "front" then
        return { "Show the meaning" }
    elseif screen == "back" then
        return { "Again", "Hard", "Good", "Easy" }
    end
    return { "Finish", "More" }
end

local function buttonRect(k, count)
    local bh = screen == "back" and 72 or 56
    local y = h - m.button_hints_height - 12 - bh
    if screen == "home" then return 40, y - (count - k) * (bh + 12), w - 80, bh end
    local bw = (w - 32 - (count - 1) * 8) // count
    return 16 + (k - 1) * (bw + 8), y, bw, bh
end

local function span(days)
    if days == 0 then return "soon" end
    if days < 31 then return days == 1 and "1 day" or days .. " days" end
    if days < 365 then return string.format("%.1f mo", days / 30.4) end
    return string.format("%.1f yr", days / 365)
end

-- Text in the middle, wrapped; returns the y under it.
local function block(y, text, font, style, lines)
    local r = smudge.wrapped_text(text, w - 48, font, style, lines)
    for _, line in ipairs(r.lines) do
        smudge.centered_text(y, line, font, style, true)
        y = y + smudge.line_height(font)
    end
    return y
end

local function drawCard(first)
    local c = Deck.card()
    local y = block(first + (screen == "front" and 150 or 40), c.word, "noto16", "bold", 3)
    if screen == "back" then
        y = y + 14
        smudge.line(60, y, w - 60, y, 1, true)
        y = y + 18
        local _, by = buttonRect(1, 4)
        local bookH = c.book and c.book ~= "" and 40 or 0
        local lines = math.max(1, (by - 20 - bookH - y) // smudge.line_height("noto12"))
        local text = c.meaning ~= "" and c.meaning or "(no meaning was saved)"
        block(y, text, "noto12", "regular", lines)
        if bookH > 0 then smudge.centered_text(by - 40, smudge.wrapped_text(c.book, w - 48, "ui10", "regular", 1).lines[1],
                                               "ui10", "regular", true) end
    elseif not c.s then
        smudge.centered_text(y + 16, "New word", "ui10", "regular", true)
    end
end

function U.draw()
    local first = m.top_padding + m.header_height + 20
    local right = ""
    if screen == "front" or screen == "back" then right = #Deck.queue .. " left" end
    smudge.header("Word Review", right)
    if screen == "home" then
        local y = first + 40
        if not A.listFound then
            y = block(y, "No words yet", "ui12", "bold", 1) + 16
            y = block(y, "Turn on Save Looked-up Words in Settings > Reader, then look words up while you read. They are "
                         .. "kept in /Vocabulary.txt on the SD card and asked here.", "ui10", "regular", 6)
        elseif #Deck.queue == 0 then
            y = block(y, "All done for today", "ui12", "bold", 1) + 16
            y = block(y, "Come back tomorrow, or look up more words.", "ui10", "regular", 3)
        else
            y = block(y, A.dueCount .. (A.dueCount >= A.maxDue and "+" or "") .. " to review", "ui12", "bold", 1)
            y = block(y + 8, A.newCount == 1 and "1 new word" or A.newCount .. " new words", "ui12", "bold", 1)
        end
        block(y + 24, Days.long(A.today) .. (A.byHand and " (no clock: set by hand)" or ""), "ui10", "regular", 1)
    elseif screen == "done" then
        local y = block(first + 120, "Well done", "ui12", "bold", 1) + 12
        y = block(y, answered == 1 and "1 answer" or answered .. " answers", "ui10", "regular", 1)
        block(y + 4, forgotten == 0 and "nothing forgotten" or forgotten .. " forgotten", "ui10", "regular", 1)
    else
        drawCard(first)
    end
    local bs = buttons()
    local ahead = screen == "back" and Deck.previews()
    if message then
        local _, y = buttonRect(1, #bs)
        smudge.centered_text(y - 34, message, "ui10", "bold", true)
    end
    for k, label in ipairs(bs) do
        local x, y, bw, bh = buttonRect(k, #bs)
        local here = not touch and sel == k
        smudge.rounded_rect(x, y, bw, bh, 8, here, here and true or 2)
        local font = smudge.text_width(label, "ui12", "bold") > bw - 8 and "ui10" or "ui12"
        local ty = y + (bh - smudge.line_height(font)) // 2
        if ahead then
            ty = y + 8
            smudge.text(x + bw // 2, y + 42, span(ahead[k]), "ui10", "regular", "center", not here)
        end
        smudge.text(x + bw // 2, ty, label, font, "bold", "center", not here)
    end
    if touch then
        smudge.button_hints("", "", "", "")
    else
        smudge.button_hints("Exit", #bs > 0 and "Select" or "", #bs > 1 and "<" or "", #bs > 1 and ">" or "")
    end
end

local function press(k)
    message = nil
    local label = buttons()[k]
    if not label then return end
    if screen == "home" then
        if label == "Start" then
            screen, sel = "front", 1
        elseif label == "Next day" then
            smudge.save("day", Days.format(A.today + 1))
            A.reload()
        else
            local at = 1
            for i, n in ipairs(NEW) do
                if n == A.newPerDay then at = i % #NEW + 1 end
            end
            A.newPerDay = NEW[at]
            smudge.save("new", tostring(A.newPerDay))
            A.reload()
        end
    elseif screen == "front" then
        screen, sel = "back", 3
    elseif screen == "back" then
        if Deck.answer(k) then
            answered = answered + 1
            if k == Fsrs.AGAIN then forgotten = forgotten + 1 end
            sel = 1
            screen = #Deck.queue > 0 and "front" or "done"
        else
            message = "Not saved: is the card full?"
        end
    elseif label == "More" then
        A.reload()
    else
        smudge.exit()
    end
    smudge.request_update()
end

function U.button(btn)
    local n = #buttons()
    if btn == "confirm" then
        press(sel)
        return
    elseif btn == "left" or btn == "up" or btn == "page_back" then
        sel = (sel - 2) % n + 1
    else
        sel = sel % n + 1
    end
    smudge.request_update()
end

function U.tap(x, y)
    local n = #buttons()
    for k = 1, n do
        if smudge.in_rect(x, y, buttonRect(k, n)) then
            press(k)
            return
        end
    end
    if screen == "front" and y > m.top_padding + m.header_height then press(1) end
end

return U
end
