-- VISL: data of a mod inside the player's story saves (API and rules of VISE v1.2.0 by letilav0, MIT: core/src/save_blob.cpp). Loaded by visl_world.
-- On the PC the data goes into the save itself. Here the game's save stays as it is: the payload says which save the game has just written or read (payload/saves.hpp,
-- a number made from the save's first bytes), and the data is kept beside it under that number. So it comes back with exactly that save, also an older or a copied one.
return function(s, vise, api, paint, W)
    local vm, hub = api.vm, W.hub
    local SAME, WAIT = 60000, 15000 -- the same save read again this soon is the same load; how long an answer of the payload may take
    local V = hub.story_saves
    if not V then
        V = { names = {}, count = 0, gen = 0, seen = 0, out = {}, asks = 0, at = -1, last_at = 0 }
        hub.story_saves = V
        local a, late = string.match(vm.text("@saves") or "", "^(%x+) (%d)")
        V.ring = a and tonumber(a, 16) or nil
        local n = V.ring and vm.read(V.ring, 4)
        V.seen = if n then buffer.readu32(n, 0) else 0
        if V.seen > 0 then
            V.seen -= 1
            V.first = true -- the last save written or read before the scripts began: that is the story being played
        elseif late == "1" then
            V.gen, V.lost = 1, true
        end -- a save was read before VISL was there: nobody knows which
    end
    local function entry(name)
        local e = V.names[name]
        if e then
            return e
        end
        if V.count >= 16 then
            return nil
        end
        V.count += 1
        e = { known = V.gen == 0 or (not V.reading and not V.lost and V.doc ~= nil), data = nil }
        if e.known and V.doc then
            e.data = V.doc[name]
        end
        V.names[name] = e
        return e
    end
    local function parse(t) -- what was kept -> name = data
        local doc, at = {}, 1
        while at <= #t do
            if at + 8 > #t + 1 then
                return nil
            end
            local tag, n, d = string.unpack("<I4I2I2", t, at)
            at += 8
            if tag ~= 0x45564153 or n == 0 or n > 64 or d > 4096 or at + n + d > #t + 1 then
                return nil
            end
            doc[string.sub(t, at, at + n - 1)] = string.sub(t, at + n, at + n + d - 1)
            at += n + d
        end
        return doc
    end
    local function loaded(doc, slot) -- doc nil: it could not be read
        V.reading = nil
        local now = api.clock()
        local same = V.once and not V.set and slot == V.slot and now - V.last_at < SAME and doc ~= nil
        if same then
            for name, e in V.names do
                if e.known and e.data ~= doc[name] then
                    same = false
                end
            end
        end
        V.once, V.slot, V.last_at = true, slot, now
        if same then
            V.doc = doc
            return
        end
        V.gen += 1
        V.set, V.lost, V.doc = false, doc == nil, doc
        for name, e in V.names do
            e.known = doc ~= nil
            e.data = if doc then doc[name] else nil
        end
    end
    local function written(key) -- what every mod has now belongs to this save
        local all, n = {}, 0
        for name, data in V.doc or {} do
            if not V.names[name] then
                all[name] = data
            end
        end -- a mod that is switched off keeps its data
        for name, e in V.names do
            if e.data then
                all[name] = e.data
            end
        end
        local part, more = {}, {}
        for name, data in all do
            local piece = string.pack("<I4I2I2", 0x45564153, #name, #data) .. name .. data
            if n + #piece <= 60000 then
                n += #piece
                table.insert(part, piece)
            else
                table.insert(more, piece)
            end
        end
        if #part == 0 then
            return
        end
        if #more > 0 then
            table.insert(V.out, { "@story/" .. key .. "+", table.concat(more) })
        end
        table.insert(V.out, { "@story/" .. key, table.concat(part) })
    end
    local function events()
        local n = vm.read(V.ring, 4)
        n = if n then buffer.readu32(n, 0) else V.seen
        if n == V.seen then
            return
        end
        if n - V.seen > 16 or n < V.seen then
            V.seen = math.max(n - 16, 0)
        end
        while V.seen < n and not V.reading do
            local want = V.seen + 1
            local b = vm.read(V.ring + 16 + (V.seen % 16) * 32, 32)
            if not b then
                return
            end
            local no = buffer.readu32(b, 20)
            if no ~= want then
                V.tries = (V.tries or 0) + 1 -- just being written, or already written over
                if V.tries < 60 then
                    return
                end
            else
                local slot = string.match(buffer.readstring(b, 0, 8), "^SARC%w%w%w%w")
                local key = slot and string.format("%08x%08x-%s", buffer.readu32(b, 12), buffer.readu32(b, 8), slot)
                if key and (buffer.readu32(b, 16) == 2 or V.first) then
                    V.asks += 1
                    V.reading = { ask = key .. " " .. V.asks, slot = slot, till = api.clock() + WAIT }
                    table.insert(V.out, { "@story?", V.reading.ask })
                elseif key then
                    written(key)
                end
            end
            V.tries, V.first = nil, nil
            V.seen = want
        end
    end
    local function tick()
        if not V.ring or V.at == api.clock() then
            return
        end -- once a frame, whichever mod comes first
        V.at = api.clock()
        local r = V.reading
        if r then
            local t = vm.text("@story") or ""
            if string.sub(t, 1, #r.ask + 1) == r.ask .. " " then
                local how, from = string.match(t, "^(%l+)\n()", #r.ask + 2)
                loaded(if how == "yes" then parse(string.sub(t, from)) elseif how == "no" then {} else nil, r.slot)
            elseif r.till < api.clock() then
                loaded(nil, r.slot)
            end
        end
        events()
        local o = V.out[1]
        if o and vm.out(o[1], o[2]) then
            table.remove(V.out, 1)
        end
    end
    W.each(tick)
    local function name_of(name)
        if type(name) ~= "string" then
            error("string expected", 3)
        end
        if string.find(name, "\0", 1, true) then
            error("a save name holds no NUL", 3)
        end
        return name ~= ""
            and #name <= 64
            and not string.find(name, "[^\32-\126]")
            and name ~= "Save Game Data"
            and name ~= "Save Game Header"
    end
    rawset(vise.gameui, "save_get", function(name)
        local ok = name_of(name)
        if not V.ring then
            return false, "unavailable"
        end
        if not ok then
            return false, "invalid_arg"
        end
        local e = entry(name)
        if not e then
            return false, "out_of_memory"
        end
        if not e.known then
            return V.gen, nil, "not_read"
        end
        return V.gen, e.data
    end)
    rawset(vise.gameui, "save_set", function(name, gen, data)
        local ok = name_of(name)
        if not s.up then
            error("vise.gameui.save_set is not available while the script loads; call it from a tick", 2)
        end
        if type(gen) ~= "number" or gen ~= math.floor(gen) or gen < 0 or gen > 9007199254740992 then
            error("expected a generation from save_get", 2)
        end
        if type(data) == "number" then
            data = tostring(data)
        end
        if type(data) ~= "string" then
            error("string expected", 2)
        end
        if #data > 4096 then
            error("at most 4096 bytes", 2)
        end
        if not V.ring then
            return false, "unavailable"
        end
        if not ok then
            return false, "invalid_arg"
        end
        local e = entry(name)
        if not e then
            return false, "out_of_memory"
        end
        if gen ~= V.gen or not e.known or V.reading then
            return false, "not_found"
        end
        e.data, V.set = data, true
        return true
    end)
    rawset(vise.gameui, "save_reset", function()
        if not s.up then
            error("vise.gameui.save_reset is not available while the script loads; call it from a tick", 2)
        end
        if not V.ring then
            return false, "unavailable"
        end
        V.gen += 1
        V.set, V.reading, V.lost, V.slot, V.last_at, V.doc = false, nil, nil, nil, 0, {}
        for _, e in V.names do
            e.known, e.data = true, nil
        end
        vise.events.emit("vise.save.new_game", { generation = V.gen })
        return V.gen
    end)
end
