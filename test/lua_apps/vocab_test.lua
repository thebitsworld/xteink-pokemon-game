-- Tests for apps/vocab (run by ctest: LuaAppLogic_vocab): FSRS-6 and the deck.
local F = dofile(APPS .. "/vocab/fsrs.lua")
local function near(a, b, rel) return math.abs(a - b) <= math.abs(b) * (rel or 1e-3) end

-- FSRS: the values py-fsrs' own tests publish (tests/test_basic.py at 388ea079).
-- test_memo_state: again, then five times good, 0, 0, 1, 3, 8, 21 days apart.
local s, d
for i, days in ipairs({ 0, 0, 1, 3, 8, 21 }) do s, d = F.review(s, d, i == 1 and 1 or 3, days) end
assert(near(s, 53.62691) and near(d, 6.3574867), s .. " " .. d)
-- test_review_card: the intervals in days. Its first good and its two agains wait minutes (0 days).
s, d = nil, nil
local want = { 0, 2, 11, 46, 163, 498, 0, 0, 2, 4, 7, 12, 21 }
local wait = 0
for i, days in ipairs(want) do
    local g = (i == 7 or i == 8) and 1 or 3
    s, d = F.review(s, d, g, wait)
    wait = (i == 1 or g == 1) and 0 or F.interval(s)
    assert(wait == days, i .. ": " .. wait)
end
-- test_repeated_correct_reviews: easy ten times at once brings the difficulty to 1.
s, d = nil, nil
for i = 0, 9 do s, d = F.review(s, d, 4, i > 0 and 1 or 0) end
assert(d == 1)
-- The same formulas worked out in double precision (S = 20, D = 5; after 25 days, and on the same day).
for g, x in ipairs({ { 1.99567868, 5.83042030, 8.34176237 }, { 47.5704071, 20, 6.66599537 },
                     { 65.8437099, 20, 4.99022837 }, { 105.860684, 29.6834333, 3.31446137 } }) do
    s, d = F.review(20.0, 5.0, g, 25)
    assert(near(s, x[1]) and near(d, x[3]), g .. ": " .. s .. " " .. d)
    s = F.review(20.0, 5.0, g, 0)
    assert(near(s, x[2]), g .. ": " .. s)
end
assert(near(F.recall(10, 30), 0.80938810) and near(F.recall(7, 7), 0.9) and F.recall(5, 0) == 1)
assert(F.interval(0.001) == 1 and F.interval(1e9) == F.MAX_DAYS and F.interval(10) == 10)
-- Never out of range, whatever the answers.
math.randomseed(7)
for _ = 1, 200 do
    s, d = nil, nil
    for _ = 1, 60 do
        s, d = F.review(s, d, math.random(4), math.random(0, 400))
        assert(s > 0 and s < 1e30 and d >= 1 and d <= 10)
    end
end

-- The deck on a pretend card.
local LIST, DIR = "/Vocabulary.txt", "/d"
local card, failing = {}, false
local fake = {
    exists = function(p) return card[p] ~= nil end,
    read = function(p, n, at) return card[p] and card[p]:sub((at or 0) + 1, (at or 0) + n) end,
    write = function(p, text, append)
        if failing then
            card[p] = (append and card[p] or "") .. text:sub(1, #text // 2)
            return false
        end
        card[p] = (append and card[p] or "") .. text
        return true
    end,
    delete = function(p) card[p] = nil end,
}
local function open(day, new)
    local W = dofile(APPS .. "/vocab/words.lua")(fake, DIR, LIST)
    local L = dofile(APPS .. "/vocab/load.lua")(fake, W, function(f) return dofile(APPS .. "/vocab/" .. f) end)
    L.open(day, new or 10)
    local n = 0
    while L.step() do
        n = n + 1
        assert(n < 100000, "never ends")
    end
    local D = dofile(APPS .. "/vocab/deck.lua")(fake, W, F, L.queue, day, L.torn)
    D.listFound, D.newCount, D.dueCount, D.entry, D.MAX_DUE = L.listFound, L.newCount, L.dueCount, W.entry, W.MAX_DUE
    return D
end
local function words(D)
    local out = {}
    for i, c in ipairs(D.queue) do out[i] = c:match("\t([^\t]+)") end
    return table.concat(out, " ")
end

-- Lines of the list.
local D = open(100)
assert(not D.listFound and #D.queue == 0)
local function entry(l) return table.concat({ D.entry(l) }, "|") end
assert(entry('{"word":"run","definition":"to go\\nquickly","time":"2026-12-28 10:00","book":"A \\"B\\"","page":3}') ==
       'run|to go quickly|A "B"')
assert(entry('{"word":"caf\\u00e9","definition":"\\ud83d\\ude00 \\\\ x"}') == "caf\u{e9}|\u{1f600} \\ x|")
assert(entry('{"definition":"see \\"word\\":\\"no\\"","word":"yes"}') == 'yes|see "word":"no"|')
assert(entry("ephemeral\tshort-lived") == "ephemeral|short-lived|" and entry("bare") == "bare||")
assert(D.entry('{"word":"cut sho') == nil and D.entry("") == nil and D.entry('{"word":""}') == nil)
local _, long = D.entry("w\t" .. string.rep("\u{1ea1}", 300))
assert(#long <= 403 and long:sub(-6) == "\u{1ea1}...")

-- New words, at most so many a day, in the list's order; a repeat is one card.
local function json(w, m) return '{"word":"' .. w .. '","definition":"' .. (m or "the " .. w) .. '"}\n' end
card[LIST] = json("one") .. json("two") .. json("One", "") .. json("three") .. json("two", "a pair") .. json("four")
D = open(100, 3)
assert(D.listFound and words(D) == "one two three" and D.newCount == 3 and D.dueCount == 0)
assert(D.card().word == "one" and D.card().meaning == "the one" and tonumber(D.queue[2]:match("%d+")) > tonumber(D.queue[3]:match("%d+")))
local p = D.previews()
assert(p[1] == 0 and p[2] == 1 and p[3] == 2 and p[4] == 8)
assert(D.answer(3) and D.card().meaning == "a pair" and D.answer(1) and words(D) == "three two")
assert(D.answer(4) and D.answer(3) and #D.queue == 0)
-- Nothing left for today: three new words were begun; the next day has room again.
D = open(100, 3)
assert(#D.queue == 0)
D = open(101, 3)
assert(words(D) == "two four" and D.dueCount == 1)  -- forgotten first, so due soon
D = open(102, 3)
assert(words(D) == "two one four")

-- The list edited, sorted, words taken out: the state stays with the word.
local before = card[DIR .. "/pending.txt"]
card[LIST] = "four\tx\r\nthree\ty\r\none\tz"
D = open(102, 0)
assert(words(D) == "one" and D.card().reps == 1 and D.card().meaning == "z" and card[DIR .. "/pending.txt"] == before)
card[LIST] = nil
assert(#open(102).queue == 0)
card[LIST] = json("two") .. json("one")
assert(words(open(102, 0)) == "two one")

-- An answer that cannot be written stays, and a half line does no harm.
D = open(102, 0)
failing = true
assert(not D.answer(3) and words(D) == "two one")
failing = false
assert(D.answer(3) and D.answer(3) and #D.queue == 0)
assert(#open(102, 0).queue == 0)
card[DIR .. "/pending.txt"] = card[DIR .. "/pending.txt"] .. "one\t5\t5\t102\t2"  -- power lost while writing
D = open(200, 0)
assert(words(D) == "two one")
assert(D.answer(3) and words(open(200, 0)) == "one")

-- A long list: the state moves from the answers into its file and back and forth, nothing lost.
card = {}
local all = {}
for i = 1, 700 do all[i] = json("word" .. i) end
card[LIST] = table.concat(all)
local seen = {}
for day = 1000, 1010 do
    D = open(day, 70)
    assert(D.newCount <= 70)
    while #D.queue > 0 do
        seen[D.card().word] = true
        assert(D.answer(3))
    end
end
local n = 0
for _ in pairs(seen) do n = n + 1 end
assert(n == 700)
assert(card[DIR .. "/cards-a.txt"] and card[DIR .. "/cards-b.txt"] and #card[DIR .. "/pending.txt"] > 0)
D = open(1010, 70)
assert(D.newCount == 0)

-- A broken newest file: the one before it is used.
local function states()
    local E = open(5000, 0)
    assert(E.newCount == 0)
    return #E.queue
end
card[LIST] = table.concat(all)
assert(states() == D.MAX_DUE)
local keep = {}
for k, v in pairs(card) do keep[k] = v end
local older, newer = DIR .. "/cards-a.txt", DIR .. "/cards-b.txt"
local function gen(path) return tonumber(card[path]:match("^gen (%d+)")) end
if gen(older) > gen(newer) then older, newer = newer, older end
card[newer] = card[newer]:sub(1, #card[newer] // 2)
D = open(1010, 700)
assert(D.newCount > 0 and D.newCount <= 140, D.newCount)  -- back to the file before
for k, v in pairs(keep) do card[k] = v end

-- More due than a session takes, most of them no longer in the list: the others still get their turn.
card[LIST] = json("word699") .. json("word700") .. json("word3")
D = open(5000, 0)
assert(#D.queue == 3 and D.dueCount == 3)

-- Writing the state file fails after any number of writes: the answers stay in pending.txt, the state is whole.
card = { [LIST] = table.concat(all) }
D = open(1000, 60)
while #D.queue > 0 do assert(D.answer(3)) end
local answers = card[DIR .. "/pending.txt"]
local plain = fake.write
for allowed = 0, 5 do
    card = { [LIST] = table.concat(all), [DIR .. "/pending.txt"] = answers }
    local left = allowed
    fake.write = function(path, text, append)
        if left == 0 then
            card[path] = (append and card[path] or "") .. text:sub(1, #text // 2)
            return false
        end
        left = left - 1
        return plain(path, text, append)
    end
    open(1000, 60)
    fake.write = plain
    assert((card[DIR .. "/pending.txt"] == nil) == (allowed >= 2), allowed)
    D = open(1000, 60)
    assert(#D.queue == 0)
end

print("vocab ok")
