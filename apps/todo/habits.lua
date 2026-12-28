-- The habits half of store.lua: smudge.dofile("habits.lua")(Store).

return function(Store)
local Days, trim, lines = Store.Days, Store.trim, Store.lines

local NAMES = { "mon", "tue", "wed", "thu", "fri", "sat", "sun" }
local ALL, WEEKDAYS, WEEKENDS = 127, 31, 96

function Store.parseDays(s)
    if s == "daily" then return ALL end
    if s == "weekdays" then return WEEKDAYS end
    if s == "weekends" then return WEEKENDS end
    local mask = 0
    for part in s:gmatch("[^,]+") do
        local found = false
        for i, n in ipairs(NAMES) do
            if part == n then mask, found = mask | 1 << (i - 1), true end
        end
        if not found then return nil end
    end
    return mask ~= 0 and mask or nil
end

function Store.daysText(mask)
    if mask == ALL then return "daily" end
    if mask == WEEKDAYS then return "weekdays" end
    if mask == WEEKENDS then return "weekends" end
    local out = {}
    for i, n in ipairs(NAMES) do
        if mask & 1 << (i - 1) ~= 0 then out[#out + 1] = n end
    end
    return table.concat(out, ",")
end

-- The days of a month as bits (bit 0: the 1st) from "1-5,8,28", and back.
function Store.parseMonth(s)
    local bits = 0
    for a, b in s:gmatch("(%d+)%-?(%d*)") do
        a = tonumber(a)
        b = b ~= "" and tonumber(b) or a
        for d = math.max(a, 1), math.min(b, 31) do bits = bits | 1 << (d - 1) end
    end
    return bits
end

function Store.monthText(bits)
    local out = {}
    local d = 1
    while d <= 31 do
        if bits & 1 << (d - 1) ~= 0 then
            local from = d
            while d < 31 and bits & 1 << d ~= 0 do d = d + 1 end
            out[#out + 1] = from == d and tostring(d) or from .. "-" .. d
        end
        d = d + 1
    end
    return table.concat(out, ",")
end

-- { { name =, days = weekday bits, months = { [year * 12 + month - 1] = bits } }, ... }
function Store.parseHabits(s)
    local habits, h = {}, nil
    for line in lines(s) do
        line = trim(line)
        local days, name = line:match("^habit%s+(%S+)%s+(.+)$")
        if days then
            h = { name = name, days = Store.parseDays(days) or ALL, months = {} }
            habits[#habits + 1] = h
        elseif h then
            local y, m, list = line:match("^(%d%d%d%d)%-(%d%d)%s+([%d,%- ]+)$")
            m = tonumber(m)
            if m and m >= 1 and m <= 12 then
                local key = tonumber(y) * 12 + m - 1
                h.months[key] = (h.months[key] or 0) | Store.parseMonth(list)
            end
        end
    end
    return habits
end

function Store.formatHabits(habits)
    local out = {}
    for _, h in ipairs(habits) do
        out[#out + 1] = "habit " .. Store.daysText(h.days) .. " " .. h.name
        local keys = {}
        for k, bits in pairs(h.months) do
            if bits ~= 0 then keys[#keys + 1] = k end
        end
        table.sort(keys)
        for i = math.max(1, #keys - Store.KEEP_MONTHS + 1), #keys do
            local k = keys[i]
            out[#out + 1] = string.format("%04d-%02d %s", k // 12, k % 12 + 1, Store.monthText(h.months[k]))
        end
    end
    out[#out + 1] = ""
    return table.concat(out, "\n")
end

local function place(day)
    local y, m, d = Days.toCivil(day)
    return y * 12 + m - 1, 1 << (d - 1)
end

function Store.ticked(h, day)
    local key, bit = place(day)
    return (h.months[key] or 0) & bit ~= 0
end

function Store.toggle(h, day)
    local key, bit = place(day)
    h.months[key] = (h.months[key] or 0) ~ bit
end

-- Whether the habit is planned on that day.
function Store.planned(h, day) return h.days & 1 << Days.weekday(day) ~= 0 end

-- Planned days kept in a row up to `today`. Today counts once it is ticked and
-- does not break the row before that; a tick on an unplanned day counts too.
function Store.streak(h, today)
    local n = 0
    if Store.ticked(h, today) then n = 1 end
    for day = today - 1, today - 31 * Store.KEEP_MONTHS, -1 do
        if Store.ticked(h, day) then
            n = n + 1
        elseif Store.planned(h, day) then
            break
        end
    end
    return n
end

return Store
end
