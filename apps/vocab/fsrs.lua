-- FSRS-6, the spaced-repetition scheduler of Open Spaced Repetition: the
-- formulas and default weights of py-fsrs (github.com/open-spaced-repetition/
-- py-fsrs, fsrs/scheduler.py at 388ea079, MIT licence, Copyright (c) 2022 Open
-- Spaced Repetition; described in the wiki of open-spaced-repetition/
-- fsrs4anki, "The Algorithm"). Written anew for whole days: no learning steps
-- of minutes and no random spread of the intervals.
--
-- S (stability) is the days until the chance of remembering falls to 90%, D
-- (difficulty) runs from 1 to 10. Tested against py-fsrs' own test values in
-- test/lua_apps/vocab_test.lua; the reader's floats have about 7 digits, which
-- moves S by less than one part in a thousand.

local F = {}

local W = { [0] = 0.212, 1.2931, 2.3065, 8.2956, 6.4133, 0.8334, 3.0194, 0.001, 1.8722, 0.1666, 0.796, 1.4835, 0.0614,
            0.2629, 1.6483, 0.6014, 1.8729, 0.5425, 0.0912, 0.0658, 0.1542 }
local DECAY = -W[20]
local FACTOR = 0.9 ^ (1 / DECAY) - 1
local S_MIN = 0.001
local exp, min, max = math.exp, math.min, math.max

F.AGAIN, F.HARD, F.GOOD, F.EASY = 1, 2, 3, 4
F.RETENTION = 0.9
F.MAX_DAYS = 3650

local function firstD(g) return W[4] - exp(W[5] * (g - 1)) + 1 end

local function clampD(d) return min(max(d, 1), 10) end

-- The chance of remembering `days` after the last review.
function F.recall(s, days) return (1 + FACTOR * max(days, 0) / s) ^ DECAY end

-- Whole days until the chance falls to `retention`.
function F.interval(s, retention)
    local days = s / FACTOR * ((retention or F.RETENTION) ^ (1 / DECAY) - 1)
    return min(max(math.floor(min(days, F.MAX_DAYS) + 0.5), 1), F.MAX_DAYS)
end

local function nextD(d, g)
    local moved = d + (10 - d) * -(W[6] * (g - 3)) / 9
    return clampD(W[7] * firstD(4) + (1 - W[7]) * moved)
end

local function nextS(s, d, g, days)
    if days < 1 then
        -- Again on the same day.
        local gain = exp(W[17] * (g - 3 + W[18])) * s ^ -W[19]
        if g >= 2 then gain = max(gain, 1) end
        return s * gain
    end
    local r = F.recall(s, days)
    if g == 1 then
        return min(W[11] * d ^ -W[12] * ((s + 1) ^ W[13] - 1) * exp((1 - r) * W[14]), s / exp(W[17] * W[18]))
    end
    local bonus = g == 2 and W[15] or g == 4 and W[16] or 1
    return s * (1 + exp(W[8]) * (11 - d) * s ^ -W[9] * (exp((1 - r) * W[10]) - 1) * bonus)
end

-- S and D after the answer `g` (1 again, 2 hard, 3 good, 4 easy), `days` after
-- the last one; s and d are nil for a new card.
function F.review(s, d, g, days)
    if not s then return max(W[g - 1], S_MIN), clampD(firstD(g)) end
    return max(nextS(s, d, g, days), S_MIN), nextD(d, g)
end

return F
