-- Calendar days as whole numbers: days since 1970-01-01, local time. No
-- drawing and no clock, so it can be tested on a computer. The To-do and the
-- Word Review apps each carry a copy (apps cannot share files);
-- test/lua_apps/todo_test.lua checks that the two are the same.

local Days = {}

local WEEKDAYS = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" }
local MONTHS = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }
Days.WEEKDAYS = WEEKDAYS

function Days.fromCivil(y, m, d)
    if m <= 2 then y = y - 1 end
    local era = y // 400
    local yoe = y - era * 400
    local doy = (153 * (m + (m > 2 and -3 or 9)) + 2) // 5 + d - 1
    return era * 146097 + yoe * 365 + yoe // 4 - yoe // 100 + doy - 719468
end

function Days.toCivil(n)
    n = n + 719468
    local era = n // 146097
    local doe = n - era * 146097
    local yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365
    local doy = doe - (365 * yoe + yoe // 4 - yoe // 100)
    local mp = (5 * doy + 2) // 153
    local m = mp + (mp < 10 and 3 or -9)
    return yoe + era * 400 + (m <= 2 and 1 or 0), m, doy - (153 * mp + 2) // 5 + 1
end

-- 0 Monday ... 6 Sunday.
function Days.weekday(n) return (n + 3) % 7 end

-- "2026-12-31" to a day number, nil when there is no such day.
function Days.parse(s)
    local y, m, d = s:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)$")
    if not y then return nil end
    y, m, d = tonumber(y), tonumber(m), tonumber(d)
    if y < 1970 or m < 1 or m > 12 or d < 1 or d > 31 then return nil end
    local n = Days.fromCivil(y, m, d)
    local _, m2 = Days.toCivil(n)
    return m2 == m and n or nil
end

function Days.format(n) return string.format("%04d-%02d-%02d", Days.toCivil(n)) end

-- "Mon 28 Dec".
function Days.long(n)
    local _, m, d = Days.toCivil(n)
    return WEEKDAYS[Days.weekday(n) + 1] .. " " .. d .. " " .. MONTHS[m]
end

-- A due day seen from `today`: "Today", "Tomorrow", "3 days late", "Thu", "9 Jan", "9 Jan 2028".
function Days.due(n, today)
    local ahead = n - today
    if ahead == 0 then return "Today" end
    if ahead == 1 then return "Tomorrow" end
    if ahead == -1 then return "1 day late" end
    if ahead < 0 then return -ahead .. " days late" end
    if ahead < 7 then return WEEKDAYS[Days.weekday(n) + 1] end
    local y, m, d = Days.toCivil(n)
    local text = d .. " " .. MONTHS[m]
    if y ~= Days.toCivil(today) then text = text .. " " .. y end
    return text
end

-- Today from smudge.get_date()'s table; nil when the reader has no clock (the
-- X4) or it was never set. Firmware before 2.20 has no `valid` field and gives
-- one fixed date then.
function Days.fromClock(d)
    if d.valid == false then return nil end
    if d.valid == nil and d.year == 2026 and d.month == 10 and d.day == 2 and d.hour == 12 and d.min == 0 then
        return nil
    end
    return Days.fromCivil(d.year, d.month, d.day)
end

return Days
