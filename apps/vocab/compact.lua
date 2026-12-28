-- Writes the state and the answers since into the other file. Nothing is
-- deleted before the new file is on the card with its end line. Returns step()
-- (false when all is read) and finish(): the new file, or nil if it is not whole.

return function(io, Words, source, gen, pending)
    local target = source == Words.FILES[1] and Words.FILES[2] or Words.FILES[1]
    local out, size, count = { "gen " .. gen + 1 }, 0, 0
    local good, started = true, false
    local function flush()
        out[#out + 1] = ""
        local s = table.concat(out, "\n")
        good = good and io.write(target, s, started)
        size, out, started = size + #s, {}, true
    end
    local function put(line)
        out[#out + 1] = line
        count = count + 1
        if #out >= 32 then flush() end
    end
    local read = source and Words.reader(source, function(line)
        local key = line:match("^([^\t]+)\t")
        if key and not pending[key] and Words.parse(line) then put(line) end
    end)
    return read or function() return false end, function()
        for _, line in pairs(pending) do put(line) end
        local tail = "#end " .. count .. "\n"
        out[#out + 1] = tail:sub(1, -2)
        flush()
        return good and io.read(target, #tail + 1, size - #tail) == tail and target or nil
    end
end
