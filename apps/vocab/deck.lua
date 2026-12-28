-- Asks the queue load.lua made:
--   Deck = smudge.dofile("deck.lua")(io, Words, Fsrs, Load.queue, day, Load.torn)
-- Deck.card() is the first card with its word and meaning, read from the list.

return function(io, Words, Fsrs, queue, today, torn)
local Deck = { queue = queue }
local shown, card = nil, nil  -- the queue's entry `card` was read for

function Deck.card()
    local q = queue[1]
    if not q then return nil end
    if q ~= shown then
        card = nil
        collectgarbage("collect")
        local at, state = q:match("^(%d+)\t(.*)$")
        card = Words.parse(state) or { key = state }
        local word, meaning, book = Words.entry((io.read(Words.LIST, 4096, tonumber(at)) or ""):match("^[^\n]*"))
        if not word or word:lower() ~= card.key then word, meaning, book = card.key, "", "" end
        card.word, card.meaning, card.book = word, meaning, book
        shown = q
    end
    return card
end

-- Days until the card comes back after each of the four answers (0: again
-- today), for the buttons.
function Deck.previews()
    local c = Deck.card()
    local out = {}
    for g = 1, 4 do
        out[g] = g == 1 and 0 or Fsrs.interval((Fsrs.review(c.s, c.d, g, c.last and today - c.last or 0)))
    end
    return out
end

-- Answers the first card. A forgotten one comes back in the same session.
-- False when the answer could not be written (the card stays).
function Deck.answer(g)
    local c = Deck.card()
    local s, d = Fsrs.review(c.s, c.d, g, c.last and today - c.last or 0)
    local line = Words.format({ key = c.key, s = s, d = d, last = today,
                                due = g == 1 and today or today + Fsrs.interval(s), reps = (c.reps or 0) + 1,
                                lapses = (c.lapses or 0) + (g == 1 and c.s and 1 or 0), first = c.first or today })
    -- After a cut the last line may have no end: close it first.
    if not io.write(Words.PENDING, (torn and "\n" or "") .. line .. "\n", true) then
        torn = true
        return false
    end
    torn = false
    local at = table.remove(queue, 1):match("^%d+")
    if g == 1 then table.insert(queue, math.min(#queue + 1, 6), at .. "\t" .. line) end
    return true
end

return Deck
end
