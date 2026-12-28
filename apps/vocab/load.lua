-- Finds the words to ask today (words.lua says where everything is kept):
--   Load = smudge.dofile("load.lua")(io, Words, smudge.dofile); Load.open(day, newPerDay)
--   while Load.step() do end   -- a piece at a time: lists can be longer than
--                              -- the memory of an X3
-- Then dueCount, newCount, listFound, torn and queue: strings, which take the
-- least memory: where the word is in the list, a tab, its state line or, for a
-- new word, the word.

return function(io, Words, dofile)
local Load = {}
local list = Words.LIST

-- A set of words in little memory: four bytes for each, in 64 strings.
local function newSet()
    local buckets = {}
    local function find(key)
        local hash = 0x811C9DC5
        for i = 1, #key do hash = (hash ~ key:byte(i)) * 16777619 end
        local b, four = hash & 63, string.pack("<i4", hash)
        local s = buckets[b] or ""
        local at = 0
        repeat at = s:find(four, at + 1, true) until not at or at % 4 == 1
        return at ~= nil, b, s, four
    end
    return {
        has = function(key) return (find(key)) end,
        add = function(key)
            local there, b, s, four = find(key)
            if not there then buckets[b] = s .. four end
        end,
    }
end

-- Reading goes in phases. A phase is a function that sets `step` (one piece of
-- its work; false when done) and returns what to call then: that gives the
-- next phase, or nil when the queue is ready.

local today, budget
local step, leave
local pending, pendingCount
local known, listed          -- sets: words with a state; words in the list (only when too many are due)
local order, source, gen     -- the state files to try, and the one in use with its number
local due, dueCount, newToday  -- due: cards { key, state line, where its word is in the list, due day }
local fresh                  -- new words in the list's order: { key, false, where }

local cardsPhase, wordsPhase, compactPhase

-- The due ones into `due`, the longest overdue first; what does not fit waits
-- for the next session.
local function takeDue(c, line)
    if c.due > today or (listed and not listed.has(c.key)) then return end
    dueCount = dueCount + 1
    local at = #due + 1
    while at > 1 and due[at - 1][4] > c.due do at = at - 1 end
    if at <= Words.MAX_DUE then
        table.insert(due, at, { c.key, line, false, c.due })
        due[Words.MAX_DUE + 1] = nil
    end
end

local function takeKnown(c)
    known.add(c.key)
    if c.first == today then newToday = newToday + 1 end
end

-- Hands every state to take(card, line): the file's, then the answers since.
-- after(whole) gives the next phase; `whole`: the file has its end line.
local function eachCard(path, take, after)
    local count, whole = 0, path == nil
    local function line(text)
        local c = Words.parse(text)
        if c then take(c, text) end
    end
    step = path and Words.reader(path, function(text)
        local n = text:match("^#end (%d+)$")
        if n then
            whole = tonumber(n) == count
        elseif count == 0 and not whole and text:match("^gen %d+$") then
            gen = tonumber(text:sub(5))
        else
            count = count + 1
            local key = text:match("^[^\t]+")
            if not (key and pending[key]) then line(text) end
        end
    end) or function() return false end
    return function()
        for _, text in pairs(pending) do line(text) end
        return after(whole)
    end
end

local function enough() return pendingCount >= Words.COMPACT_AT and compactPhase or wordsPhase end

-- Too many are due: those no longer in the list must not take the places. The
-- words of the list and the words with a state are never in memory together.
local function knownPhase()
    listed, known, newToday = nil, newSet(), 0
    return eachCard(source, takeKnown, enough)
end

local function duePhase()
    due, dueCount = {}, 0
    return eachCard(source, takeDue, function() return knownPhase end)
end

local function listPhase()
    known, due, listed = nil, nil, newSet()
    step = Words.reader(list, function(line)
        local word = Words.entry(line)
        if word then listed.add(word:lower()) end
    end)
    return function() return duePhase end
end

function cardsPhase(files)
    due, dueCount, newToday, known = {}, 0, 0, newSet()
    source, gen = table.remove(files, 1), 0
    return eachCard(source, function(c, line)
        takeKnown(c)
        takeDue(c, line)
    end, function(whole)
        if not whole then return function() return cardsPhase(files) end end
        return dueCount > Words.MAX_DUE and listPhase or enough()
    end)
end

-- compact.lua, in memory only while it writes.
function compactPhase()
    local work, finish = dofile("compact.lua")(io, Words, source, gen, pending)
    step = work
    return function()
        local target = finish()
        if target then
            io.delete(Words.PENDING)
            source, gen, pending, pendingCount = target, gen + 1, {}, 0
            Load.torn = false
        end
        return wordsPhase
    end
end

function wordsPhase()
    listed = nil
    fresh = {}
    local byKey = {}
    for _, c in ipairs(due) do byKey[c[1]] = c end
    local room = math.max(0, budget - newToday)
    step = Words.reader(list, function(line, _, start)
        local word, meaning = Words.entry(line)
        if not word then return end
        local key = word:lower()
        local c = byKey[key]
        if not c and #fresh < room and not known.has(key) then
            c = { key, false, false }
            fresh[#fresh + 1] = c
            byKey[key] = c
        end
        -- The same word looked up again: the later line, unless it has no meaning.
        if c and (meaning ~= "" or not c[3]) then c[3] = start end
    end)
    return function()
        local q = {}
        for i, c in ipairs(due) do
            if c[3] then q[#q + 1] = c[3] .. "\t" .. c[2] end
            due[i] = false
        end
        Load.dueCount, Load.newCount = #q, #fresh
        for _, c in ipairs(fresh) do q[#q + 1] = c[3] .. "\t" .. c[1] end
        Load.queue, due, fresh, known = q, nil, nil, nil
        return nil
    end
end

-- Starts reading for `day` with at most `newPerDay` new words that day.
function Load.open(day, newPerDay)
    today, budget = day, newPerDay
    pending, pendingCount, listed, source, gen = {}, 0, nil, nil, 0
    Load.torn = false
    Load.queue, Load.dueCount, Load.newCount = {}, 0, 0
    Load.listFound = io.exists(list)
    step = Words.reader(Words.PENDING, function(line, whole)
        Load.torn = not whole
        local key = whole and Words.parse(line) and line:match("^[^\t]+")
        if key then
            if not pending[key] then pendingCount = pendingCount + 1 end
            pending[key] = line
        end
    end)
    leave = function()
        local gens, files = {}, {}
        for i, path in ipairs(Words.FILES) do
            local head = io.exists(path) and io.read(path, 24, 0) or ""
            gens[path] = tonumber(head:match("^gen (%d+)\n")) or -1
            if gens[path] >= 0 then files[#files + 1] = path end
        end
        table.sort(files, function(a, b) return gens[a] > gens[b] end)
        return function() return cardsPhase(files) end
    end
end

-- One piece of the reading; true while there is more.
function Load.step()
    collectgarbage("collect")  -- else the garbage of all these lines fills an X3
    if step() then return true end
    local phase = leave()
    if not phase then return false end
    leave = phase()
    return true
end

return Load
end
