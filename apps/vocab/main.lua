-- Word Review for Xteink Pokemon (Lua app): the words looked up while reading,
-- asked again just before they would be forgotten (fsrs.lua says how, deck.lua
-- where the words and their state are kept).
--
-- Buttons (X3/X4): Left/Right (or Up/Down) pick a button, Confirm presses it,
-- Back leaves. Touch: tap; a tap on the word shows its meaning.

-- Only what is needed is in memory: load.lua while the words are read, then
-- days.lua, fsrs.lua, deck.lua and ui.lua.

local io = { write = smudge.write_file, exists = smudge.file_exists, delete = smudge.delete_file }
function io.read(path, bytes, at)
    local s = smudge.read_file(path, bytes, at)
    -- Nearly out of memory the reader returns "", which would pass for the end
    -- of the file: stop rather than write a state with half the words.
    if s == "" and smudge.get_memory().free_heap < 17000 then error("not enough memory") end
    return s
end

local Words = smudge.dofile("words.lua")(io, "/.crosspoint/apps-data/vocab", "/Vocabulary.txt")

local A = { today = 0, byHand = false, newPerDay = 10, maxDue = Words.MAX_DUE }
local load, ui = nil, nil
local queue, torn = nil, false  -- from load.lua, for deck.lua
local drawn = false       -- the loading page is up: reading may start

local function findDay()
    local Days = smudge.dofile("days.lua")
    local clock = Days.fromClock(smudge.get_date())
    A.byHand = clock == nil
    if clock then return clock end
    return Days.parse(smudge.load("day", "")) or Days.fromCivil(2027, 1, 1)
end

-- The next on_update starts over (ui.lua may still be running now).
function A.reload()
    load, ui, queue, drawn = nil, nil, nil, false
    smudge.request_update()
end

function on_draw()
    smudge.clear()
    if ui then
        ui.draw()
        return
    end
    smudge.header("Word Review", "")
    local _, h = smudge.get_bounds()
    smudge.centered_text(h // 2 - 20, "Reading your words...", "ui12", "bold", true)
    smudge.button_hints(smudge.has_touch() and "" or "Exit", "", "", "")
    drawn = true
end

-- Reads the list a few pieces at a time once the loading page is up. Each part
-- is loaded in a call of its own: only then is the one before out of memory.
function on_update()
    if ui or not drawn then return end
    if queue then
        collectgarbage("collect")
        A.Days, A.Fsrs = smudge.dofile("days.lua"), smudge.dofile("fsrs.lua")
        ui = smudge.dofile("ui.lua")(A, smudge.dofile("deck.lua")(io, Words, A.Fsrs, queue, A.today, torn))
        queue = nil
        smudge.request_update()
    elseif not load then
        A.Fsrs, A.Days = nil, nil
        A.today = findDay()
        collectgarbage("collect")
        load = smudge.dofile("load.lua")(io, Words, smudge.dofile)
        load.open(A.today, A.newPerDay)
    else
        for _ = 1, 4 do
            if not load.step() then
                A.listFound, A.dueCount, A.newCount = load.listFound, load.dueCount, load.newCount
                queue, torn, load = load.queue, load.torn, nil
                return
            end
        end
    end
end

function on_init()
    A.newPerDay = tonumber(smudge.load("new", "10")) or 10
end

function on_button(btn, pressed)
    if not pressed then return end
    if btn == "back" then
        smudge.exit()
    elseif ui then
        ui.button(btn)
    end
end

function on_tap(x, y)
    if ui then ui.tap(x, y) end
end
