-- VISL: engine sounds of a mod's own, the list of a car's parts (API of VISE v1.2.0 by letilav0, MIT). Loaded by visl_world.
return function(s, vise, api, paint, W)
    local vm, own, try, hub, finite = api.vm, W.own, W.try, W.hub, W.finite or api.finite

    -- 1. the parts of a car's model ------------------------------------------------------------------------------------------------------------------------
    local function parts(car)
        local at, id = nil, nil
        if type(car) == "string" and #car == 16 then
            at, id = vm.entity(car)
        end
        return if at then vm.parts(id) else nil
    end
    own["VISE::_GET_VEHICLE_PART_COUNT"] = function(_, car)
        local p = parts(car)
        return if p then #p else -1
    end
    own["VISE::_GET_VEHICLE_PART_ID_AT"] = function(_, car, i)
        local p = parts(car)
        return if p and type(i) == "number" then p[i + 1] or 0 else 0
    end

    -- 2. engine sounds: one to four loops, each recorded at a speed of its own. Which are heard and how fast they run follows the car's engine (rules of VISE's engine_audio.cpp)
    local audio, binds, last = vise.audio, {}, 0
    local function wrong(t, ...)
        error("audio.engine_bind " .. string.format(t, ...), 3)
    end
    local function option(o, k, d)
        local v = o[k]
        if v == nil then
            return d
        end
        if not finite(v) then
            wrong("%s must be a finite number", k)
        end
        return v
    end
    rawset(audio, "engine_bind", function(car, o)
        if type(car) ~= "string" or #car ~= 16 then
            error("engine_bind: a car (16-byte handle) expected", 2)
        end
        if type(o) ~= "table" then
            error("engine_bind: a table expected", 2)
        end
        local vol, near, far = option(o, "volume", 1), option(o, "near", 3), option(o, "far", 60)
        if vol < 0 or vol > 4 then
            wrong("volume must be 0 to 4")
        end
        if near <= 0 or far <= near then
            wrong("needs 0 < near < far")
        end
        if o.ref_rpm ~= nil and not (finite(o.ref_rpm) and o.ref_rpm > 0 and o.ref_rpm <= 100000) then
            wrong("ref_rpm must be a finite positive number")
        end
        local pedal = o.throttle_control
        if type(pedal) == "string" then
            pedal = vise.joaat(pedal)
        elseif pedal ~= nil and type(pedal) ~= "number" then
            wrong("throttle_control must be a name or a hash")
        end
        if type(o.loops) ~= "table" then
            wrong("requires opts.loops table")
        end
        if #o.loops < 1 or #o.loops > 4 then
            wrong("loops must contain 1 to 4 entries")
        end
        local e = { car = car, vol = vol, ref = o.ref_rpm, pedal = pedal, loops = {} }
        for i, l in o.loops do
            if type(l) ~= "table" then
                wrong("loops[%d] must be a table", i)
            end
            if type(l.path) ~= "string" or l.path == "" or #l.path > 1024 or string.find(l.path, "%z") then
                wrong("loops[%d].path must be 1 to 1024 non-NUL bytes", i)
            end
            if not (finite(l.rpm) and l.rpm > 0 and l.rpm <= 100000) then
                wrong("loops[%d].rpm must be a finite positive number", i)
            end
            if i > 1 and l.rpm <= o.loops[i - 1].rpm then
                wrong("loops must have strictly ascending positive rpm values")
            end
        end
        local n = 0
        for _ in binds do
            n += 1
        end
        if n >= 4 then
            return nil
        end
        for _, l in o.loops do
            local f = api.sound_file and api.sound_file(l.path)
            local id = if f then vm.snd(7, 0, 0, 0, 0, 0, near, far, f) else nil
            if not id then
                for _, q in e.loops do
                    vm.snd(3, q.id)
                end
                return nil
            end
            table.insert(e.loops, { id = id, rpm = l.rpm })
        end
        last += 1
        binds[last] = e
        return last
    end)
    local function stop(id)
        local e = binds[id]
        if not e then
            return false
        end
        for _, l in e.loops do
            vm.snd(3, l.id)
        end
        binds[id] = nil
        return true
    end
    rawset(audio, "engine_unbind", function(id)
        return type(id) == "number" and stop(id)
    end)
    W.each(function()
        for id, e in binds do
            local ok, rpm = try("VEHICLE::GET_VEHICLE_ENVEFF_SCALE", "h->f32", e.car) -- on this game: how fast the engine turns
            if not ok or not finite(rpm) or not vm.entity(e.car) then
                rpm = -1
            end
            local ok2, x, y, z = try("ENTITY::GET_ENTITY_COORDS", "h,b->v3", e.car, true)
            if type(x) == "table" or type(x) == "vector" then
                x, y, z = x.x, x.y, x.z
            end
            if not (ok2 and finite(x) and finite(y) and finite(z)) then
                x, y, z = nil, nil, nil
            end
            local push = 1
            if e.pedal then
                local ok3, v = try("PAD::GET_CONTROL_NORMAL", "i32,u32->f32", 0, e.pedal)
                push = if ok3 and finite(v) then math.clamp(v, 0, 1) else 0
            end
            local loud, n = 0.25 + 0.75 * push, #e.loops
            for i, l in e.loops do
                local gain = 0
                if rpm >= 0 then
                    local lo, hi = e.loops[i - 1], e.loops[i + 1]
                    if rpm <= l.rpm then
                        gain = if not lo
                            then 1
                            elseif rpm >= lo.rpm then math.sin((rpm - lo.rpm) / (l.rpm - lo.rpm) * math.pi / 2)
                            else 0
                    else
                        gain = if not hi
                            then 1
                            elseif rpm <= hi.rpm then math.cos((rpm - l.rpm) / (hi.rpm - l.rpm) * math.pi / 2)
                            else 0
                    end
                end
                vm.snd(8, l.id, x, y, z, gain * loud * e.vol, 0, 0, "", math.clamp(rpm / (e.ref or l.rpm), 0.5, 2.5))
            end
        end
    end)
    vise.on_unload(function()
        for id in binds do
            stop(id)
        end
    end)

    -- 3. small ones ----------------------------------------------------------------------------------------------------------------------------------------
    local base = tonumber(vm.base)
    local function num(rva, n)
        local b = vm.read(base + rva, n)
        if not b then
            return nil
        end
        return if n == 8 then buffer.readu32(b, 0) + buffer.readu32(b, 4) * 2 ^ 32 else buffer.readi32(b, 0)
    end
    own["VISE::_GAME_MEMORY"] = function() -- the game's main heap: all of it +0x1230, in use +0x1238, free +0x1240
        local all, used, free = num(0xE0EFB40 + 0x1230, 8), num(0xE0EFB40 + 0x1238, 8), num(0xE0EFB40 + 0x1240, 8)
        return if all and used and free and all > 0 and used + free == all then free // 2 ^ 20 else -1
    end
    local saves, saving -- the game's save machine: 6 while it writes a save game
    W.each(function()
        if saves then
            local now = num(0xC359740, 4) == 6
            if now and not saving then
                saves += 1
            end
            saving = now
        end
    end)
    own["VISE::_STORY_SAVE_WRITE_COUNT"] = function()
        if not saves then
            saves, saving = 0, num(0xC359740, 4) == 6
        end
        return saves
    end

    -- cars added by Vehicle Forge: the list it writes, VehicleForge/addons.tsv in a mod's folder (the payload sends it). Rules of VISE's vehicle_addons.hpp
    local function hex(id)
        local h = vise.mm3_64(id)
        return if type(h) == "string" then string.lower((string.gsub(h, "^0[xX]", ""))) else nil
    end
    local addons, candidates, held = nil, {}, {}
    local allowed = { ducativ4=true, ltr450v=true, nrgbi=true, rmz250b=true, superleg=true, yz450sm=true, yzf450a=true }
    local status = {}
    local function registered(model)
        for _, fn in { "IS_MODEL_IN_CDIMAGE", "IS_MODEL_VALID", "IS_MODEL_A_VEHICLE" } do
            local ok, valid = try("STREAMING::" .. fn, "u64->b", model)
            if not ok or type(valid) ~= "boolean" then return false, "unavailable" end
            if not valid then return false, fn end
        end
        return true, "registered"
    end
    local function release(id)
        local lease = held[id]
        if not lease then return false, "not_requested" end
        local ok = try("STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED", "u64->", lease.model)
        if ok then held[id] = nil end
        return ok, if ok then "released" else "release_failed"
    end
    local function refresh(a)
        local valid, stage = registered("0x" .. a.hash)
        status[a.id] = stage
        local index = table.find(addons, a)
        if not valid then
            if index then table.remove(addons, index) end
            if held[a.id] then release(a.id) end
        elseif not index and #addons < 256 then
            table.insert(addons, a)
        end
        return valid
    end
    local function all()
        if addons then
            return addons
        end
        addons = {}
        local path, seen, bike = "", {}, false
        for line in string.gmatch(vm.text("@addons.tsv") or "", "[^\n]+") do
            line = string.gsub(line, "\r$", "")
            if string.byte(line) == 1 or string.byte(line) == 2 then
                bike = string.byte(line) == 2
                path = string.sub(line, 2)
                continue
            end
            if bike then
                local id, label = string.match(line, "^([a-z0-9_]+)\t([^\t]+)$")
                if allowed[id] and #label <= 64 and not string.find(label, "%c") and not candidates[id] then
                    local h = hex(id)
                    if h and #h == 16 and string.match(h, "^%x+$") then
                        candidates[id] = { id=id, model=id, hash=h, name=label, maker="", category="", path=path }
                    end
                end
                continue
            end
            line = string.gsub(line, "^\239\187\191", "")
            local id, h, name = string.match(line, "^([a-z0-9_]+)\t([0-9a-f]+)\t([^\t]+)$")
            if
                not id
                or #id > 64
                or #h ~= 16
                or #name > 64
                or string.find(name, "%c")
                or seen[id]
                or hex(id) ~= h
                or #addons >= 256
            then
                continue
            end
            seen[id] = true
            table.insert(addons, { id = id, name = name, model = id, hash = h, maker = "", category = "", path = path })
        end
        local queue, cursor, nextCheck = {}, 0, 0
        for id, a in candidates do
            if seen[id] then candidates[id] = nil else table.insert(queue, a) end
        end
        if #queue > 0 then
            W.each(function()
                local now = api.clock()
                for id, lease in held do
                    if now >= lease.deadline then
                        lease.deadline = now + 1000
                        release(id)
                    end
                end
                if now >= nextCheck then
                    cursor = cursor % #queue + 1
                    refresh(queue[cursor])
                    nextCheck = now + 150
                end
            end)
            vise.on_unload(function()
                for id in held do release(id) end
            end)
        end
        return addons
    end
    rawset(vise.vehicle_addons, "bike_status", function()
        all()
        local result = {}
        for id in candidates do result[id] = status[id] or "unchecked" end
        return result
    end)
    rawset(vise.vehicle_addons, "request_bike", function(id)
        all()
        local a = candidates[id]
        if not a then return false, "unknown" end
        if not refresh(a) then return false, "unregistered" end
        local model = "0x" .. a.hash
        if not held[id] then
            if not try("STREAMING::REQUEST_MODEL", "u64,b->", model, false) then return false, "request_failed" end
            held[id] = { model=model, deadline=api.clock() + 12000 }
        end
        local ok, done = try("STREAMING::HAS_MODEL_LOADED", "u64->b", model)
        if not ok then
            release(id)
            return false, "query_failed"
        end
        return done == true, if done == true then "loaded" else "pending"
    end)
    rawset(vise.vehicle_addons, "release_bike", release)
    rawset(vise.vehicle_addons, "list", function()
        local t = {}
        for i, a in all() do
            t[i] = table.clone(a)
        end
        return t
    end)
    rawset(vise.vehicle_addons, "has", function(q)
        local name, h
        if type(q) == "number" then
            if not finite(q) or q < 0 or q > 2 ^ 53 or q % 1 ~= 0 then
                return false
            end
            h = string.format("%08x%08x", q // 2 ^ 32, q % 2 ^ 32)
        elseif type(q) == "string" then
            name = string.match(q, "^[ \t]*(.-)[ \t]*$")
            if name == "" or #name > 128 or string.find(name, "%c") then
                return false
            end
            local d = string.match(name, "^0[xX](.*)$")
            if d then
                if #d > 16 or not string.match(d, "^%x+$") then
                    return false
                end
                h, name = string.rep("0", 16 - #d) .. string.lower(d), d
            elseif #name == 16 and string.match(name, "^%x+$") then
                h = string.lower(name)
            end
            name = string.lower(name)
        else
            error("vehicle_addons.has: string or number expected", 2)
        end
        for _, a in all() do
            if a.hash == h or name and (string.lower(a.id) == name or string.lower(a.name) == name) then
                return true
            end
        end
        return false
    end)

    -- 4. crashes: the windows of bulletproof cars, how far the metal bends, who flies through the windscreen (VISE's vehicle_durability, letilav0, MIT)
    local veh = rawget(vise, "vehicle")
    if not veh then
        veh = {}
        rawset(vise, "vehicle", veh)
    end
    local D, safe, inside = {}, false, false
    rawset(veh, "durability", D)
    local function refused()
        return (vm.glass()) == 2 or (vm.bend()) == 2 or (vm.thrown()) == 2
    end
    local function all_there()
        return vm.may(3) and not refused()
    end
    rawset(veh, "durability_available", all_there)
    rawset(D, "is_available", all_there)
    hub.bend = hub.bend or {} -- the rules of all mods in the order they came, the first that fits a piece of metal counts
    local rules, me = hub.bend, {}
    local function bend_now()
        local t = {}
        for _, r in rules do
            table.insert(t, r.lo)
            table.insert(t, r.hi)
            table.insert(t, r.keep)
        end
        vm.bend(t)
    end
    local function id_ok(id)
        return type(id) == "string" and #id > 0 and #id < 64 and not string.find(id, "[^%w_%-:%.]")
    end
    local function fine(n)
        return type(n) == "number" and n == n and n >= 0 and n < 3.4e38
    end
    rawset(D, "add_crumple_rule", function(r)
        if
            type(r) ~= "table"
            or not id_ok(r.id)
            or not fine(r.min_strength)
            or not fine(r.dent_scale)
            or r.dent_scale > 1
        then
            return false, "invalid_rule"
        end
        local hi = if r.max_strength == nil then 0 else r.max_strength
        if not fine(hi) or hi > 0 and hi <= r.min_strength then
            return false, "invalid_rule"
        end
        if not vm.may(3) then
            W.once("metal in a crash is switched off in off.txt")
            return false, "unavailable"
        end
        if (vm.bend()) == 2 then
            return false, "unavailable"
        end
        local at
        for _, o in rules do
            if o.id == r.id then
                at = o
            end
        end
        if at and at.owner ~= me then
            return false, "id_in_use"
        end
        if not at then
            if #rules >= 32 then
                return false, "rule_limit_reached"
            end
            at = { id = r.id, owner = me }
            table.insert(rules, at)
        end
        at.lo, at.hi, at.keep = r.min_strength, hi, r.dent_scale
        bend_now()
        return true
    end)
    local function drop(id)
        local n = 0
        for i = #rules, 1, -1 do
            if rules[i].owner == me and (not id or rules[i].id == id) then
                table.remove(rules, i)
                n += 1
            end
        end
        if n > 0 then
            bend_now()
        end
        return n > 0
    end
    rawset(D, "remove_crumple_rule", function(id)
        if not id_ok(id) then
            return false, "invalid_rule"
        end
        if drop(id) then
            return true
        end
        return false, "not_found"
    end)
    rawset(D, "clear_crumple_rules", function()
        drop()
        return true
    end)
    hub.thrown = hub.thrown or { n = 0 }
    local function belt(on)
        if on ~= inside then
            inside = on
            hub.thrown.n += if on then 1 else -1
            vm.thrown(hub.thrown.n > 0)
        end
    end
    rawset(D, "set_bulletproof_windscreen_eject_safe", function(on)
        if type(on) ~= "boolean" then
            return false, "enabled must be a boolean"
        end
        if not vm.may(3) then
            W.once("the windscreen in a crash is switched off in off.txt")
            return false, "unavailable"
        end
        if (vm.thrown()) == 2 then
            return false, "unavailable"
        end
        belt(on)
        return true
    end)
    rawset(D, "set_vehicle_dent_scale", function(car, scale)
        if type(car) ~= "number" and type(car) ~= "string" then
            return false, "invalid_vehicle"
        end
        if type(scale) ~= "number" or scale ~= scale or scale > 4 or scale == -math.huge then
            return false, "invalid_scale"
        end
        return false, "not_supported" -- VISE's own answer, on the PC too
    end)
    hub.glass = hub.glass or { n = 0 }
    local function glass(on)
        if on ~= safe then
            safe = on
            hub.glass.n += if on then 1 else -1
            vm.glass(hub.glass.n > 0)
        end
    end
    rawset(D, "set_bulletproof_glass_crash_safe", function(on)
        if type(on) ~= "boolean" then
            return false, "enabled must be a boolean"
        end
        if not vm.may(3) then
            W.once("windows in a crash are switched off in off.txt")
            return false, "unavailable"
        end
        if vm.glass() == 2 then
            return false, "unavailable"
        end
        glass(on)
        return true
    end)
    vise.on_unload(function()
        glass(false)
        belt(false)
        drop()
    end)
    rawset(D, "stats", function()
        local got, hits, kept = vm.glass()
        local bent, calls, rows, want, left, same = vm.bend()
        local put, out, stay = vm.thrown()
        return {
            crashes = calls,
            dents_applied = rows,
            dents_suppressed = math.max(want - left, 0),
            glass_hits = hits,
            glass_kept = kept,
            ejections = out,
            ejections_blocked = stay,
            rules = #rules,
            glass_safe_owners = hub.glass.n,
            windscreen_safe_owners = hub.thrown.n,
            hooks_mask = (if bent == 1 then 1 else 0) + (if got == 1 then 14 else 0) + (if put == 1 then 16 else 0),
            faults = 0,
            fast_forwards = same,
            wanted_u = want,
            kept_u = left,
        }
    end)
end
