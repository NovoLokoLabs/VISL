-- VISL: the VISE commands that change the game world (API of VISE v1.2.0 by letilav0, MIT). Sent only when a mod uses one of them.
return function(s, vise, api, paint)
    local vm, say, finite = api.vm, api.say, api.finite
    local cpu = vise.time.clock
    local native, base, NONE = vm.native, vm.base, string.rep("\0", 16)
    local function once(what)
        if not s.told[what] then
            s.told[what] = true
            say(s, what)
        end
    end
    local function try(target, sig, ...) -- a game command that may be missing: ok, results
        return pcall(native, target, sig, ...)
    end
    local function hash(v, what)
        if type(v) == "number" and v >= 0 and v <= 0xFFFFFFFF and v == math.floor(v) then
            return v
        end
        if type(v) ~= "string" or v == "" then
            error((what or "name") .. ": a name or a 32-bit number expected", 3)
        end
        return tonumber(string.match(v, "^0[xX](%x+)$") or "", 16) or vm.joaat(v)
    end
    local function handle(v)
        if type(v) ~= "string" or #v ~= 16 then
            error("a handle (16 bytes) expected", 3)
        end
        return v
    end
    local function each(fn)
        table.insert(s.each, fn)
    end

    -- 1. who may appear ----------------------------------------------------------------------------------------------------------
    local hub = vm.hub
    if not hub then
        hub = { rules = {}, id = 0, on = true, faults = 0, slow = 0, mine = {}, tc = {}, tc_n = 0 }
        vm.hub = hub
        function hub.who(car, model, x, y, z, heading, ours)
            if not hub.on then
                return nil
            end
            local kind = if car == 1 then "vehicle" else "ped"
            local now, action = model, "allow"
            local function req()
                return {
                    kind = kind,
                    source = if ours then "vise_native" else "game_hook",
                    model = now,
                    original_model = model,
                    x = x,
                    y = y,
                    z = z,
                    heading = heading,
                }
            end
            for _, r in table.clone(hub.rules) do
                if r.dead or (r.kind ~= "any" and r.kind ~= kind) then
                    continue
                end
                local say_, to = nil, nil
                if r.fn then
                    local from = cpu()
                    local old = hub.mark(r.owner.name)
                    local ok, v = pcall(r.fn, req())
                    hub.mark(old)
                    local slow = cpu() - from > 0.008
                    if not ok or slow then -- a filter that fails or takes too long is not asked again
                        r.dead = true
                        if slow then
                            hub.slow += 1
                        else
                            hub.faults += 1
                        end
                        r.owner.say("spawn filter stopped: " .. (if ok then "it took too long" else tostring(v)))
                        continue
                    end
                    if type(v) == "table" then
                        say_, to = v.action or (if v.model ~= nil then "replace" else "allow"), v.model
                    elseif v == false or v == "block" then
                        say_ = "block"
                    elseif v ~= nil and v ~= true and v ~= "allow" then
                        say_, to = "replace", v
                    end
                    if say_ == "replace" then
                        to = hub.model(to)
                        if not to then
                            say_ = nil
                        end
                    end
                elseif
                    (not r.match or r.match[now])
                    and r.chance > 0
                    and (r.chance >= 1 or math.random() < r.chance)
                then
                    say_ = r.action
                    to = if r.with then r.with[math.random(#r.with)] else nil
                end
                if say_ == "block" then
                    action = "block"
                    break
                end
                if say_ == "replace" then
                    now, action = to, "replace"
                end
            end
            if ours then
                hub.swap = if action == "replace" then { model, now, x, y, z } else nil
            end
            if hub.heard(if car == 1 then "vise:vehicle_spawn" else "vise:ped_spawn") then
                local e = req()
                e.action = action
                pcall(vise.events.emit, if car == 1 then "vise:vehicle_spawn" else "vise:ped_spawn", e)
            end
            if action == "block" then
                return false
            end
            return if now ~= model then now else nil
        end
        function hub.heard(name)
            for _, o in api.order do
                for _, l in o.listeners do
                    if l.name == name then
                        return true
                    end
                end
            end
            return false
        end
        function hub.model(v) -- "0x...", a number or a model name -> "0x" and 16 digits
            if type(v) == "number" and v > 0 and v < 2 ^ 53 and v == math.floor(v) then
                return string.format("0x%08X%08X", v // 2 ^ 32, v % 2 ^ 32)
            end
            if type(v) ~= "string" or v == "" then
                return nil
            end
            local h = string.match(v, "^0[xX](%x+)$")
            if h then
                return if #h <= 16 then "0x" .. string.rep("0", 16 - #h) .. string.upper(h) else nil
            end
            return vm.mm3_64(v)
        end
        function hub.sync() -- nobody asks any more: the game's commands run straight through again
            table.sort(hub.rules, function(a, b)
                if a.priority ~= b.priority then
                    return a.priority < b.priority
                end
                return a.id < b.id
            end)
            vm.who(if #hub.rules > 0 then hub.who else nil)
        end
    end
    hub.mark = api.mark
    local me = {
        name = s.name,
        say = function(t)
            say(s, t)
        end,
    }
    local function models(v, what)
        if v == nil then
            return nil
        end
        local list = if type(v) == "table" then v else { v }
        if #list > 256 then
            error("vise.spawn.add_rule: " .. what .. " must be a u64 hash or list of hashes", 3)
        end
        local r = {}
        for _, m in ipairs(list) do
            table.insert(
                r,
                hub.model(m) or error("vise.spawn.add_rule: " .. what .. " must be a u64 hash or list of hashes", 3)
            )
        end
        return if #r > 0 then r else nil
    end
    local function add(r)
        if #hub.rules >= 128 then
            return false, "out_of_memory"
        end
        hub.id += 1
        r.id, r.owner = hub.id, me
        table.insert(hub.rules, r)
        hub.sync()
        return r.id
    end
    local function kind_of(v, who)
        if v == nil then
            return "any"
        end
        if v ~= "ped" and v ~= "vehicle" and v ~= "any" then
            error("vise.spawn." .. who .. ": kind must be 'ped', 'vehicle', or 'any'", 3)
        end
        return v
    end
    local function filter(fn, kind, priority)
        if type(fn) ~= "function" then
            error("function expected", 3)
        end
        return add({ fn = fn, kind = kind, priority = priority or 0 })
    end
    local spawn = {
        available = function()
            return true
        end,
        is_enabled = function()
            return hub.on
        end,
        set_enabled = function(v)
            hub.on = v and true or false
            return true
        end,
        add_rule = function(o)
            if type(o) ~= "table" then
                error("table expected", 2)
            end
            local kind = kind_of(o.kind, "add_rule")
            if o.action ~= "block" and o.action ~= "replace" then
                error("vise.spawn.add_rule: action must be 'block' or 'replace'", 2)
            end
            if o.chance ~= nil and not finite(o.chance) then
                error("vise.spawn.add_rule: chance must be finite", 2)
            end
            local match = models(if o.match ~= nil then o.match else o.model, "match/model")
            local with = models(if o.replace_with ~= nil then o.replace_with else o.replace, "replace_with")
            if o.action == "replace" and not with then
                error("vise.spawn.add_rule: replace action requires non-empty replace_with", 2)
            end
            local set = nil
            if match then
                set = {}
                for _, m in match do
                    set[m] = true
                end
            end
            return add({
                kind = kind,
                action = o.action,
                chance = math.clamp(o.chance or 1, 0, 1),
                priority = o.priority or 0,
                match = set,
                with = with,
            })
        end,
        on_ped = function(fn, priority)
            return filter(fn, "ped", priority)
        end,
        on_vehicle = function(fn, priority)
            return filter(fn, "vehicle", priority)
        end,
        on_spawn = function(fn, kind, priority)
            if type(kind) == "number" then
                kind, priority = nil, kind
            end
            return filter(fn, kind_of(kind, "on_spawn"), priority)
        end,
        remove = function(id)
            for i, r in hub.rules do
                if r.id == id and r.owner == me then
                    table.remove(hub.rules, i)
                    hub.sync()
                    return true
                end
            end
            return false
        end,
        clear = function()
            local n = 0
            for i = #hub.rules, 1, -1 do
                if hub.rules[i].owner == me then
                    table.remove(hub.rules, i)
                    n += 1
                end
            end
            if n > 0 then
                hub.sync()
            end
            return n
        end,
        stats = function()
            local hooks, ps, pb, pr, vs, vb, vr, skips = vm.who_stats()
            local live, dead = 0, 0
            for _, r in hub.rules do
                if r.dead then
                    dead += 1
                else
                    live += 1
                end
            end
            return {
                active_filters = live,
                quarantined_filters = dead,
                enabled = hub.on,
                game_ped_hook_active = bit32.band(hooks, 3) == 3,
                game_vehicle_hook_active = bit32.btest(hooks, 4),
                ped_seen = ps,
                ped_blocked = pb,
                ped_replaced = pr,
                vehicle_seen = vs,
                vehicle_blocked = vb,
                vehicle_replaced = vr,
                filter_faults = hub.faults,
                filter_timeouts = hub.slow,
                recursion_skips = skips,
            }
        end,
    }
    rawset(vise, "spawn", spawn)
    vise.on_unload(function()
        spawn.clear()
    end)

    -- made by a mod, with the handle handed back: the game is asked for the closest one of that model at that place ------------------
    local wishes, own = {}, {}
    local function closest(kind, model, x, y, z)
        local ok, b
        if kind == "PED" then
            -- from the game's list: its own GET_CLOSEST_PED leaves many people out
            local _, near_ = vm.near(0, x, y, z, 3, 8)
            for i = 0, if near_ then buffer.len(near_) // 16 - 1 else -1 do
                local h = buffer.readstring(near_, i * 16, 16)
                local good, m = try("ENTITY::GET_ENTITY_MODEL", "h->u64", h)
                if good and m == model then
                    return h
                end
            end
            return nil
        elseif kind == "VEHICLE" then
            ok, b = try("VEHICLE::GET_CLOSEST_VEHICLE", "v3,f32,u64,i32->h", x, y, z, 6, model, 0)
        else
            ok, b = try("OBJECT::GET_CLOSEST_OBJECT_OF_TYPE", "v3,f32,u64,b,b->h", x, y, z, 3, model, false, false)
        end
        if not ok or not b or b == NONE then
            return nil
        end
        local good, m = try("ENTITY::GET_ENTITY_MODEL", "h->u64", b)
        return if good and m == model then b else nil
    end
    local function tracked(kind, sig, model, x, y, z, last)
        model = hub.model(model) or error("model expected", 3)
        local before = closest(kind, model, x, y, z)
        local ok, id = native(
            "VISE::_CREATE_" .. kind,
            if kind == "OBJECT" then "u64,v3,b->i32,u32" else "u64,v3,f32->i32,u32",
            model,
            x,
            y,
            z,
            if kind == "OBJECT" then last == true else last or 0
        )
        if ok ~= 1 then
            return 0
        end
        wishes[id] = { kind = kind, model = model, x = x, y = y, z = z, before = before, till = api.clock() + 12000 }
        return id
    end
    for _, k in { "PED", "VEHICLE", "OBJECT" } do
        own["VISE::_CREATE_" .. k .. "_TRACKED"] = function(sig, ...)
            return tracked(k, sig, ...)
        end
    end
    own["VISE::_CREATE_RESULT"] = function(_, id)
        local w = wishes[id]
        if not w then
            return 0, NONE
        end
        if w.h then
            return 2, w.h
        end
        if w.failed then
            return 3, NONE
        end
        local st = vm.wish(id)
        if st == 3 or api.clock() > w.till then
            w.failed = true
            return 3, NONE
        end
        if st == 2 then
            local sw = hub.swap -- a filter gave it another model
            local m = if sw
                    and sw[1] == w.model
                    and math.abs(sw[3] - w.x) + math.abs(sw[4] - w.y) < 0.1
                then sw[2]
                else w.model
            local h = closest(w.kind, m, w.x, w.y, w.z)
            if h and h ~= w.before and not hub.mine[h] then
                w.h = h
                hub.mine[h] = true
                return 2, h
            end
        end
        return 1, NONE
    end
    own["VISE::_CREATE_RELEASE"] = function(_, id)
        local w = wishes[id]
        wishes[id] = nil
        if w and w.h then
            hub.mine[w.h] = nil
        end
        return w ~= nil
    end
    vise.on_unload(function()
        for _, w in wishes do
            if w.h then
                hub.mine[w.h] = nil
            end
        end
    end)

    -- small VISE commands -------------------------------------------------------------------------------------------------------
    local function byte(rva)
        local b = vm.read(base + rva, 1)
        return if b then buffer.readu8(b, 0) else nil
    end
    local function mission()
        local b = byte(0xCC5CEC0)
        if b == nil then
            return nil, "unavailable"
        end
        return b ~= 0
    end
    own["VISE::_IS_MISSION_ACTIVE"] = function()
        return mission() == true
    end
    local function words(b)
        local t = if type(b) == "buffer" then buffer.readstring(b, 0, buffer.len(b)) else tostring(b)
        return (string.match(t, "^[^%z]*"))
    end
    own["VISE::_SHOW_SUBTITLE"] = function(_, b, ms)
        return vise.subtitle.show(words(b), ms) or 0
    end
    own["VISE::_CLEAR_SUBTITLE"] = function(_, id)
        return vise.subtitle.clear(id)
    end

    -- settings of car parts, after VISE's vehicle_part_params.cpp: the game hands out a box with the value, the box goes back changed
    local GET, SET = "VEHICLE::_GET_VEHICLE_PART_PARAMETER", "VEHICLE::_SET_VEHICLE_PART_PARAMETER"
    local kinds = {}
    local function u32(a)
        local b = vm.read(a, 4)
        return if b then buffer.readu32(b, 0) else nil
    end
    local function u64(a)
        local b = vm.read(a, 8)
        if not b then
            return nil
        end
        local v = buffer.readu32(b, 0) + buffer.readu32(b, 4) * 2 ^ 32
        return if v > 0x10000 and v < 2 ^ 47 then v else nil
    end
    local function kind_at(param) -- 1 yes/no, 2 number, 3 whole (unsigned), 4 whole
        if kinds[param] then
            return kinds[param]
        end
        local list, n = u64(base + 0xD6FFFA8), u32(base + 0xD6FFFB0)
        if not list or not n or n == 0 or n > 65536 then
            return nil
        end
        local at = u64(list + (param % n) * 8)
        for _ = 1, 64 do
            if not at then
                return nil
            end
            if u32(at) == param then
                local k = u32(at + 0x20) -- +8 the setting, +0x14 its first value: number +8, kind +4 (as the game's 0x4EF3ED0 reads it)
                kinds[param] = if k then bit32.band(k, 15) else nil
                return kinds[param]
            end
            at = u64(at + 0x30)
        end
        return nil
    end
    local function box_of(veh, part, param, want)
        local k = kind_at(param)
        if k ~= want and not (want == 4 and k == 3) then
            return nil
        end
        local ok, box = try(GET, "h,u32,u32->u64", veh, part, param)
        local at = if ok then tonumber(string.sub(box, 3), 16) else 0
        return if at > 0x10000 then box else nil, at
    end
    for name, want in { F32 = 2, I32 = 4, BOOL = 1 } do
        local none = if name == "BOOL" then false else 0
        local function value(at)
            local b = vm.read(at + 8, 4)
            if not b then
                return nil
            end
            if name == "F32" then
                local v = buffer.readf32(b, 0)
                return if finite(v) then v else nil
            end
            return if name == "I32" then buffer.readi32(b, 0) else buffer.readu8(b, 0) ~= 0
        end
        own["VISE::_GET_VEHICLE_PART_PARAM_" .. name] = function(_, veh, part, param)
            local box, at = box_of(handle(veh), part, param, want)
            local v = if box then value(at) else nil
            return v ~= nil, if v ~= nil then v else none
        end
        own["VISE::_SET_VEHICLE_PART_PARAM_" .. name] = function(_, veh, part, param, v)
            if not vm.box then
                once("changing a car's part settings is not on PS5 yet")
                return false
            end
            local box, at = box_of(handle(veh), part, param, want)
            if not box or value(at) == nil or (name ~= "BOOL" and not finite(v)) then
                return false
            end
            local b = buffer.create(4)
            if name == "F32" then
                buffer.writef32(b, 0, v)
            elseif name == "I32" then
                buffer.writei32(b, 0, v)
            else
                buffer.writeu8(b, 0, if v and v ~= 0 then 1 else 0)
            end
            if not vm.box(at, b) then
                return false
            end
            local ok, done = try(SET, "h,u32,u32,u64->b", veh, part, param, box)
            return ok and done
        end
    end
    local function settings() -- every setting a car part can have: { hash, kind }, read once
        if hub.settings then
            return hub.settings
        end
        local r, list, n = {}, u64(base + 0xD6FFFA8), u32(base + 0xD6FFFB0)
        if not list or not n or n == 0 or n > 4096 then
            return r
        end
        for i = 0, n - 1 do
            local at = u64(list + i * 8)
            for _ = 1, 64 do
                local b = if at then vm.read(at, 0x38) else nil
                if not b then
                    break
                end
                table.insert(r, { buffer.readu32(b, 0), bit32.band(buffer.readu32(b, 0x20), 15) })
                at = u64(at + 0x30)
            end
        end
        hub.settings = r
        return r
    end
    own["VISE::_GET_VEHICLE_PARAM_COUNT"] = function()
        return #settings()
    end
    own["VISE::_GET_VEHICLE_PARAM_AT"] = function(_, i)
        local v = settings()[i + 1]
        return if v then v[1] else 0, if v then v[2] else 0
    end
    own["VISE::_RESET_VEHICLE_PART_PARAM"] = function(_, veh, part, param)
        local ok, done = try("VEHICLE::_SET_VEHICLE_PARAMETER_TO_DEFAULT", "h,u32,u32->b", handle(veh), part, param)
        return ok and done
    end

    -- everything around you, after VISE's entity_pools.cpp: 0 people, 1 cars, 2 objects
    local NO = { [0] = 0, 0, 0 }
    local shots = {}
    local function kind_ok(k)
        return NO[k] ~= nil
    end
    own["VISE::_POOL_GET_CAPACITY"] = function(_, k)
        if not kind_ok(k) then
            return 0
        end
        local _, _, cap = vm.near(k, 0, 0, 0, 0, 0)
        return cap or 0
    end
    own["VISE::_POOL_GET_COUNT"] = function(_, k)
        return if kind_ok(k) then math.max(vm.near(k), 0) else 0
    end
    own["VISE::_POOL_SNAPSHOT"] = function(_, k)
        if not kind_ok(k) then
            return 0
        end
        local n, list = vm.near(k, true)
        shots[k] = if n > 0 then { n, list } else nil
        return math.max(n, 0)
    end
    own["VISE::_POOL_SNAPSHOT_AT"] = function(_, k, i)
        local v = shots[k]
        return if v and i >= 0 and i < v[1] then buffer.readstring(v[2], i * 16, 16) else NONE
    end
    own["VISE::_POOL_COUNT_IN_RADIUS"] = function(_, k, x, y, z, r)
        return if kind_ok(k) and finite(r) and r > 0 then math.max(vm.near(k, x, y, z, r, 0), 0) else 0
    end
    own["VISE::_POOL_FIND_NEAREST"] = function(_, k, x, y, z, r, not_this)
        if not kind_ok(k) or not finite(r) or r <= 0 then
            return NONE
        end
        local _, list = vm.near(k, x, y, z, r, 2)
        for i = 0, if list then buffer.len(list) // 16 - 1 else -1 do
            local h = buffer.readstring(list, i * 16, 16)
            if h ~= not_this then
                return h
            end
        end
        return NONE
    end

    -- doors of buildings, after VISE's door_natives.cpp: the game's own table, only read (opening and locking is done by the game's commands)
    local DOORS, door_list = base + 0xB053E48, {}
    local function doors() -- { id = address }, ids in order
        local b = vm.read(DOORS, 16)
        if not b then
            return {}, {}
        end
        local groups, at, order, by = buffer.readu32(b, 0), u64(DOORS + 8), {}, {}
        if groups == 0 or groups > 16384 or not at then
            return {}, {}
        end
        for g = 0, groups - 1 do
            local m = vm.read(at + g * 0x110, 0x110)
            if not m then
                break
            end
            for i = 0, 15 do
                local c, o = buffer.readu8(m, i), 16 + i * 16
                if c < 0x80 and c == bit32.band(buffer.readu32(m, o), 0x7F) then
                    local id = string.format("0x%08X%08X", buffer.readu32(m, o + 4), buffer.readu32(m, o))
                    table.insert(order, id)
                    by[id] = buffer.readu32(m, o + 8) + buffer.readu32(m, o + 12) * 2 ^ 32
                end
            end
        end
        return order, by
    end
    local function door_id(v)
        if type(v) == "number" then
            return string.format("0x%08X%08X", v // 2 ^ 32, v % 2 ^ 32)
        end
        local x = string.match(v, "^0[xX](%x+)$")
        return if x and #x <= 16 then "0x" .. string.upper(string.rep("0", 16 - #x) .. x) else door_id(tonumber(v) or 0)
    end
    local function door(v)
        local id = door_id(v)
        local groups, at = u32(DOORS), u64(DOORS + 8)
        if not at or not groups or groups == 0 or groups > 16384 or bit32.band(groups, groups - 1) ~= 0 then
            return nil
        end
        local lo, hi = tonumber(string.sub(id, 11), 16), tonumber(string.sub(id, 3, 10), 16)
        if lo == 0 and hi == 0 then
            return nil
        end
        local g = bit32.band(lo // 128, groups - 1)
        for _ = 1, groups do
            local m = vm.read(at + g * 0x110, 0x110)
            if not m then
                return nil
            end
            local free = false
            for i = 0, 15 do
                local c, o = buffer.readu8(m, i), 16 + i * 16
                if c == 0x80 then
                    free = true
                end
                if c == lo % 128 and buffer.readu32(m, o) == lo and buffer.readu32(m, o + 4) == hi then
                    local r = vm.read(buffer.readu32(m, o + 8) + buffer.readu32(m, o + 12) * 2 ^ 32, 0xF0)
                    return if r and buffer.readu32(r, 16) == lo and buffer.readu32(r, 20) == hi then r else nil
                end
            end
            if free then
                return nil
            end
            g = (g + 1) % groups
        end
        return nil
    end
    local function half(v) -- 16-bit number of the door record
        local s, e, m = if v >= 0x8000 then -1 else 1, v // 1024 % 32, v % 1024
        if e == 31 then
            return 0
        end
        return s * (if e == 0 then m / 2 ^ 24 else (1 + m / 1024) * 2 ^ (e - 15))
    end
    local function door_place(r)
        if not r then
            return nil
        end
        return vm.object(buffer.readu32(r, 0x2C))
    end
    own["VISE::_DOOR_GET_COUNT"] = function()
        return #(doors())
    end
    own["VISE::_DOOR_SNAPSHOT"] = function()
        door_list = doors()
        return #door_list
    end
    own["VISE::_DOOR_SNAPSHOT_AT"] = function(_, i)
        return door_list[i + 1] or "0x0000000000000000"
    end
    own["VISE::_DOOR_GET_INFO"] = function(_, id)
        local r = door(id)
        if not r then
            return false, 0, 0, 0
        end
        return true, buffer.readu32(r, 0x34), half(buffer.readu16(r, 0xEA)), half(buffer.readu16(r, 0xEE))
    end
    own["VISE::_DOOR_GET_POS"] = function(_, id)
        local x, y, z = door_place(door(id))
        return x ~= nil, x or 0, y or 0, z or 0
    end
    own["VISE::_DOOR_FIND_NEAREST"] = function(_, x, y, z, r)
        if not finite(r) or r <= 0 then
            return "0x0000000000000000"
        end
        local order, by = doors()
        local best, far = nil, r * r
        for _, id in order do
            local rec = vm.read(by[id], 0x40)
            local a, b, c = nil, nil, nil
            if rec then
                a, b, c = door_place(rec)
            end
            if a then
                local d = (a - x) ^ 2 + (b - y) ^ 2 + (c - z) ^ 2
                if d <= far then
                    best, far = id, d
                end
            end
        end
        return best or "0x0000000000000000"
    end

    -- how a car drives, after VISE's vehicle_handling_natives.cpp. Places read off the PS5 game's own commands; part 0x10 + 0x18 is shared by all cars of a model
    local FIELDS = {
        { "fInitialDriveMaxFlatVel", 0x10, 0x9C, 0.1, 300, "shared" },
        { "fTopSpeedModifierPct", 0x01, 0x450, -99, 100 },
        { "fGravity", 0x01, 0x438, -100, 100 },
        { "fDeformationScale", 0x01, 0x274, 0, 10 },
        { "fCheatPowerIncrease", 0x0C, 0xB8, 0.1, 20, 0xD9 },
        { "fNitrousLevel", 0x12, 0xA4, 0, 10000 },
        { "fNitrousCapacity", 0x12, 0xA8, 0, 10000 },
        { "fExteriorDirtLevel", 0x16, 0xA4, 0, 1 },
        { "fInteriorDirtLevel", 0x16, 0xAC, 0, 1 },
        { "fPetrolTankHealthOverride", 0x2E, 0x244, 0, 10000 },
    }
    local by_hash = {}
    for _, f in FIELDS do
        by_hash[vm.joaat(f[1])] = f
        by_hash[vm.joaat_lit(f[1])] = f
    end
    local function part_of(veh, part) -- a car's block of data with this number
        local at, id, kind = vm.entity(veh)
        if kind ~= 2 or bit32.band(id, 0x3E0000) ~= 0x40000 then
            return nil
        end
        local each_, index, blocks = u32(base + 0xDCDBC74), u64(base + 0xDCDBC80), u64(base + 0xDCDBC90)
        if not each_ or each_ == 0 or each_ > 256 or part >= each_ or not index or not blocks then
            return nil
        end
        local b = vm.read(index + (bit32.band(id, 0x1FFFF) * each_ + part) * 2, 2)
        local n = if b then buffer.readu16(b, 0) else 0xFFFF
        local first, size = u64(blocks + part * 16), u32(blocks + part * 16 + 8)
        return if n ~= 0xFFFF and first and size and size > 0 and size <= 0x100000 then first + n * size else nil
    end
    local function place_of(veh, f)
        local at = part_of(veh, f[2])
        if at and f[6] == "shared" then
            at = u64(at + 0x18)
        end
        return if at then at + f[3] else nil, at
    end
    local function f32(at)
        local b = vm.read(at, 4)
        local v = if b then buffer.readf32(b, 0) else nil
        return if v and finite(v) then v else nil
    end
    local function put32(at, v)
        local b = buffer.create(4)
        buffer.writef32(b, 0, v)
        return vm.poke(at, b)
    end
    local function put8(at, v)
        local b = buffer.create(1)
        buffer.writeu8(b, 0, v)
        return vm.poke(at, b)
    end
    local function u8(at)
        local b = vm.read(at, 1)
        return if b then buffer.readu8(b, 0) else nil
    end
    hub.drive = hub.drive or {} -- what the game had: { [place] = { car, field, value, switch, owner } }
    local function undo(at, o)
        hub.drive[at] = nil
        local now, part = place_of(o.veh, o.f)
        if now ~= at then
            return false
        end -- the car is gone, or its data moved: nothing of ours is left there
        local ok = put32(at, o.v)
        if type(o.f[6]) == "number" then
            ok = put8(part + o.f[6], o.on) and ok
        end
        return ok
    end
    -- weather, wind and clock, after VISE's weather_wind_natives.cpp. The PS5 game keeps the same block of numbers, in the same order
    local W, WIND, CLOCK = base + 0xD796A00, base + 0xD0B56C0, base + 0xAFB2690
    hub.sky = hub.sky or {} -- what the game had before a mod changed it: { [place] = { bytes, owner } }
    local function keep(at, n)
        if not hub.sky[at] then
            hub.sky[at] = { b = vm.read(at, n), by = s }
        else
            hub.sky[at].by = s
        end
        return hub.sky[at].b ~= nil
    end
    local function back(at)
        local o = hub.sky[at]
        hub.sky[at] = nil
        return o ~= nil and o.b ~= nil and vm.poke(at, o.b)
    end
    table.insert(s.unload, function()
        for at, o in table.clone(hub.sky) do
            if o.by == s then
                back(at)
            end
        end
    end)
    local function put_i32(at, v)
        local b = buffer.create(4)
        buffer.writei32(b, 0, v)
        return vm.poke(at, b)
    end
    own["VISE::_WEATHER_TYPE_COUNT"] = function()
        return math.min(u32(W) or 0, 256)
    end
    own["VISE::_WEATHER_TYPE_AT"] = function(_, i)
        local list = u64(W + 0x38)
        return if list and i >= 0 and i < math.min(u32(W) or 0, 256) then u32(list + i * 0x38) or 0 else 0
    end
    for name, at in { SNOW = W + 0x588, WETNESS = W + 0x590 } do
        own["VISE::_WEATHER_SET_" .. name .. "_OVERRIDE"] = function(_, v)
            return finite(v) and v >= 0 and v <= 1 and keep(at, 4) and put32(at, v)
        end
        own["VISE::_WEATHER_CLEAR_" .. name .. "_OVERRIDE"] = function()
            hub.sky[at] = nil
            return put32(at, -0.01)
        end
    end
    own["VISE::_WEATHER_GET_SNOW_OVERRIDE"] = function()
        return f32(W + 0x588) or -0.01
    end
    own["VISE::_WEATHER_GET_WETNESS"] = function()
        return f32(W + 0x3A0) or 0
    end
    own["VISE::_WIND_SET_DIRECTION_OVERRIDE"] = function(_, x, y, z)
        if not (finite(x) and finite(y) and finite(z)) then
            return false
        end
        local n = math.sqrt(x * x + y * y + z * z)
        if n < 1e-6 or n == math.huge or not keep(WIND, 16) or not keep(WIND + 0x10, 1) then
            return false
        end
        local b = buffer.create(16)
        buffer.writef32(b, 0, x / n)
        buffer.writef32(b, 4, y / n)
        buffer.writef32(b, 8, z / n)
        return vm.poke(WIND, b) and put8(WIND + 0x10, 1)
    end
    own["VISE::_WIND_CLEAR_DIRECTION_OVERRIDE"] = function()
        hub.sky[WIND] = nil
        hub.sky[WIND + 0x10] = nil
        return put8(WIND + 0x10, 0)
    end
    local function minute()
        local b = vm.read(CLOCK, 4)
        return if b then buffer.readi32(b, 0) else 0
    end
    own["VISE::_CLOCK_GET_MS_PER_MINUTE"] = minute
    own["VISE::_CLOCK_SET_MS_PER_MINUTE"] = function(_, ms)
        if ms == 0 then
            return if hub.sky[CLOCK] then back(CLOCK) else true
        end
        if ms < 100 or ms > 600000 or minute() < 100 or minute() > 600000 then
            return false
        end -- a value that makes no sense: not the clock
        return keep(CLOCK, 4) and put_i32(CLOCK, ms)
    end

    -- money: the wallet and the bank account, booked by the game's own functions (way of OpenLeonidaMenu, MIT). The booking lands some frames later
    local PLACES = { [0x96F2DE61] = 0, [0x545AA73A] = 1 }
    local function money(account, n)
        local ok, h = try("PLAYER::PLAYER_PED_ID", "->h")
        local at, id = nil, nil
        if ok and h ~= NONE then
            at, id = vm.entity(h)
        end
        if not at then
            return nil
        end
        if n == 0 then
            return vm.money(account, 0, id)
        end
        local p = hub.paid[account]
        if n < 0 then
            local done = vm.money(account, n, id)
            if done and p then
                p.target += n
            end
            return done
        end
        local had = vm.money(account, 0, id)
        if not had or not vm.money(account, n, id) then
            return nil
        end
        if p then
            p.target += n
            p.booked += n
            p.till = api.clock() + 5000
        else
            hub.paid[account] =
                { had = had, last = had, since = 0, target = had + n, booked = n, tries = 0, till = api.clock() + 5000 }
        end
        return n
    end
    -- The game books some frames later, in exact dollars; what came is still looked at and put right to the dollar.
    hub.paid = hub.paid or {}
    each(function()
        for account, p in hub.paid do
            local now, have = api.clock(), money(account, 0)
            if not have or now > p.till then
                hub.paid[account] = nil
                continue
            end
            if have ~= p.last then
                p.last, p.since = have, now
            end
            if have == p.had or now - p.since < 150 then
                continue
            end
            local off = have - p.target
            hub.paid[account] = nil
            if off > 0 then
                money(account, -math.min(off, p.booked + 1))
            elseif off < 0 and p.tries < 4 then
                money(account, -off)
                local q = hub.paid[account]
                if q then
                    q.tries, q.booked = p.tries + 1, p.booked
                end
            end
        end
    end)
    local function book(account, n) -- the new amount, or -1
        local have = money(account, 0)
        if not have then
            return -1
        end
        if n == 0 then
            return have
        end
        if n < 0 then
            n = -math.min(-n, have)
        end
        if n == 0 then
            return have
        end
        local done = money(account, n)
        return if done then have + done else -1
    end
    own["VISE::_ADD_CASH"] = function(_, place, n)
        local a = PLACES[place]
        n = tonumber(n)
        return if a and finite(n) then book(a, math.floor(n)) else -1
    end
    own["VISE::_GET_BANK_BALANCE"] = function()
        local a, b = money(1, 0), money(2, 0)
        return if a then a + math.max(b or 0, 0) else -1
    end -- the game shows both as one
    own["VISE::_LX_BANK"] = own["VISE::_GET_BANK_BALANCE"]
    own["VISE::_BANK_ROOM"] = function()
        local have = money(1, 0)
        return if have then math.max(2000000 - have, 0) else -1
    end
    own["VISE::_BANK_CREDIT"] = function(_, n)
        n = tonumber(n)
        return if finite(n) and n >= 1 then money(1, math.floor(n)) or -1 else -1
    end
    own["VISE::_BANK_DEBIT"] = function(_, n)
        n = tonumber(n)
        return if finite(n) and n >= 1 then -(money(1, -math.floor(n)) or 1) else -1
    end

    -- the game's own words (menus, prompts, names of guns), lent by their label
    hub.labels = hub.labels or { at = 0, n = 0 }
    own["VISE::_GET_TEXT_LABEL"] = function(_, id, out, size)
        size = tonumber(size) or 0
        if type(out) ~= "buffer" or size < 1 then
            error("VISE::_GET_TEXT_LABEL: a buffer and its size expected", 3)
        end
        local t = vm.label(0, id)
        if not t or #t + 1 > math.min(size, buffer.len(out)) then
            return 0
        end
        buffer.writestring(out, 0, t)
        buffer.writeu8(out, #t, 0)
        return #t
    end
    own["VISE::_SET_TEXT_LABEL"] = function(_, id, w)
        local t = words(w)
        if t == "" or #t > 511 or string.find(t, "%c") or not utf8.len(t) then
            return false
        end
        local ok = vm.label(1, id, t)
        if ok then
            hub.labels.n += 1
        end
        return ok
    end
    own["VISE::_TEXT_SET"] = function(_, id, w) -- words for any label, also one the game does not have
        id = tonumber(id) or 0
        local t = words(w)
        if id < 1 or id > 4294967295 or t == "" or #t > 511 or string.find(t, "%c") or not utf8.len(t) then
            return 0
        end
        return if vm.label(1, id, t) or vm.newlabel(id, t) then 1 else 0
    end
    own["VISE::_LOAD_OUTFIT_COLLECTION"] = function(_, c)
        if type(c) ~= "number" or c ~= math.floor(c) or c < -2147483648 or c > 4294967295 then
            return false
        end
        return vm.outfit(0, c % 4294967296)
    end
    own["VISE::_REQUEST_MODEL_OUTFIT"] = function(_, model, fit) -- the clothes of a person's model, without that person in the world
        local none = string.rep("\0", 16)
        local h = if type(model) == "number"
            then string.format("0x%08X%08X", model // 4294967296, model % 4294967296)
            else model
        local d = if type(h) == "string" then string.match(h, "^0[xX](%x+)$") else nil
        if not d or #d > 16 or type(fit) ~= "number" or fit ~= math.floor(fit) or fit < 1 or fit > 4294967295 then
            return none
        end
        d = string.rep("0", 16 - #d) .. d
        local r = vm.outfit(1, tonumber(string.sub(d, 1, 8), 16), tonumber(string.sub(d, 9), 16), fit)
        return if r then r .. "\0\0\0\0" else none
    end
    own["VISE::_STORE_KIT_LOADED"] = function(_, item)
        local h = tonumber(item)
        if not h then
            return -1
        end
        local ok, there = try("MISC::_DOES_KIT_EXIST", "u8,u32->b", 0, h % 4294967296)
        return if not ok then -1 elseif there then 1 else 0
    end
    own["VISE::_GAME_IMAGE_BASE"] = function()
        return string.format("0x%016X", base)
    end
    own["VISE::_CLEAR_TEXT_LABEL"] = function(_, id)
        return vm.label(2, id)
    end
    -- vise.gameui.text_*: words under a number of the mod's choice (after VISE's plugin.cpp); the last writer keeps them, all are gone with the mod
    hub.text = hub.text or { by = {}, held = {} }
    local TX, mine, keys = hub.text, {}, {}
    local function number(v)
        return type(v) == "number" and v >= 1 and v <= 4294967295 and v == math.floor(v)
    end
    local function fits(t)
        return t ~= "" and #t <= 255 and not string.find(t, "[%c\127]") and utf8.len(t) ~= nil
    end
    local function unset(h)
        vm.label(2, h)
        vm.newlabel(h)
    end
    local function set(over)
        return function(h, t)
            if not number(h) then
                return false, "hash must be a non-zero u32"
            end
            if type(t) ~= "string" then
                error("string expected", 2)
            end
            if not fits(t) then
                return false, "invalid_arg"
            end
            if not over and TX.by[h] == nil and vm.label(0, h) ~= nil then
                return false, "invalid_arg"
            end -- the game has words there: text_override
            if not (vm.label(1, h, t) or vm.newlabel(h, t)) then
                return false, "unavailable"
            end
            mine[h] = true
            TX.by[h] = mine
            if vm.label(0, h) ~= nil then
                hub.labels.n += 1
            end
            return true
        end
    end
    rawset(vise.gameui, "text_set", set(false))
    rawset(vise.gameui, "text_override", set(true))
    rawset(vise.gameui, "text_clear", function(h)
        if not number(h) then
            return false, "hash must be a non-zero u32"
        end
        if not mine[h] then
            return false, "not_found"
        end
        mine[h] = nil
        if TX.by[h] ~= mine then
            return false, "not_found"
        end
        TX.by[h] = nil
        unset(h)
        return true
    end)
    local function let(h)
        local k = TX.held[h]
        if k then
            k[1] -= 1
            if k[1] < 1 then
                TX.held[h] = nil
                vm.newlabel(h)
            end
        end
    end
    rawset(vise.gameui, "text_key", function(t)
        if type(t) ~= "string" then
            error("string expected", 2)
        end
        if not fits(t) then
            return false, "invalid_arg"
        end
        local h = vm.joaat("visl_text:" .. t)
        for _ = 1, 16 do -- a number nobody else has
            local k = TX.held[h]
            if h ~= 0 and (if k then k[2] == t else vm.label(0, h) == nil and not TX.by[h]) then
                break
            end
            h = (h + 1) % 4294967296
        end
        if not TX.held[h] then
            if not vm.newlabel(h, t) then
                return false, "unavailable"
            end
            TX.held[h] = { 0, t }
        end
        TX.held[h][1] += 1
        keys[h] = (keys[h] or 0) + 1
        return h
    end)
    rawset(vise.gameui, "text_key_release", function(h)
        if not number(h) then
            return false, "hash must be a non-zero u32"
        end
        if not keys[h] then
            return false, "not_found"
        end
        keys[h] = if keys[h] > 1 then keys[h] - 1 else nil
        let(h)
        return true
    end)
    vise.on_unload(function()
        for h in mine do
            if TX.by[h] == mine then
                TX.by[h] = nil
                unset(h)
            end
        end
        for h, n in keys do
            for _ = 1, n do
                let(h)
            end
        end
        table.clear(mine)
        table.clear(keys)
    end)
    each(function()
        if hub.labels.n > 0 and api.clock() - hub.labels.at > 1000 then
            hub.labels.at = api.clock()
            vm.label(3)
        end
    end)

    -- the game's own screen: objective, hint box, button prompt, GPS (rules of VISE's objective_text, hud_hint, interaction_text, gps_route)
    hub.goal = hub.goal or { id = 0, last = 0, words = "", by = nil }
    local goal = hub.goal
    local function screen_text(b, what, empty)
        local t = words(b)
        if #t > 255 or (t == "" and not empty) or string.find(t, "%c") or not utf8.len(t) then
            error(what .. ": 1 to 255 bytes of text on one line expected", 3)
        end
        return t
    end
    own["VISE::_SHOW_OBJECTIVE"] = function(_, b, ms)
        local t = screen_text(b, "VISE::_SHOW_OBJECTIVE")
        if type(ms) ~= "number" or ms ~= math.floor(ms) or ms < 0 or ms > 60000 then
            error("VISE::_SHOW_OBJECTIVE: 0 to 60000 ms expected", 3)
        end
        if vm.hud(1, t, if goal.id ~= 0 then goal.words else "") == 0 then
            goal.id = 0
            return 0
        end
        native("UILOG::_UILOG_PRINT_CACHED_OBJECTIVE", "i32->", ms)
        goal.last += 1
        goal.id, goal.words, goal.by = goal.last, t, s
        return goal.id
    end
    local function goal_clear(id)
        if goal.id == 0 or (id ~= 0 and id ~= goal.id) then
            return false
        end
        local mine = vm.hud(1, goal.words, goal.words) ~= 0 -- the game may have put its own objective there since
        goal.id = 0
        if mine then
            native("UILOG::_CLEAR_CACHED_OBJECTIVE", "->")
        end
        return mine
    end
    own["VISE::_CLEAR_OBJECTIVE"] = function(_, id)
        return goal_clear(id or 0)
    end
    own["VISE::_SHOW_HINT"] = function(_, title, body, seconds, a, b, c, d)
        local t, w = screen_text(title, "VISE::_SHOW_HINT", true), screen_text(body, "VISE::_SHOW_HINT")
        if not finite(seconds) or seconds < 0 or seconds > 60 then
            error("VISE::_SHOW_HINT: 0 to 60 seconds expected", 3)
        end
        return vm.hud(3, t, w, if seconds == 0 then 5000 else seconds, a or 0, b or 0, c or 0, d or 0)
    end
    own["VISE::_SET_INTERACTION_PROMPT_TEXT"] = function(_, id, b)
        vm.hud(2, screen_text(b, "VISE::_SET_INTERACTION_PROMPT_TEXT", true), id % 2 ^ 32)
    end
    local function gps_slot(n)
        if type(n) ~= "number" or n < 0 or n > 255 or n ~= math.floor(n) then
            error("a GPS slot is 0 to 255", 3)
        end
        return n
    end
    own["VISE::_START_GPS_ROUTE"] = function(_, slot, colour, flags, x, y, z, who)
        return vm.hud(4, gps_slot(slot), colour, flags, x, y, z, handle(who))
    end
    own["VISE::_START_GPS_ROUTE_TO_BLIP"] = function(_, slot, colour, flags, blip)
        if blip == 0 then
            error("VISE::_START_GPS_ROUTE_TO_BLIP: no blip", 3)
        end
        return vm.hud(5, gps_slot(slot), colour, flags, blip % 2 ^ 32)
    end
    table.insert(s.unload, function()
        if goal.by == s then
            pcall(goal_clear, 0)
        end
    end)

    own["VISE::_GET_VEHICLE_HANDLING_FIELD_COUNT"] = function()
        return #FIELDS
    end
    own["VISE::_GET_VEHICLE_HANDLING_FIELD_AT"] = function(_, i)
        local f = FIELDS[i + 1]
        return if f then vm.joaat(f[1]) else 0
    end
    own["VISE::_GET_VEHICLE_HANDLING_FIELD_NAME_AT"] = function(_, i, out, size)
        local f = FIELDS[i + 1]
        if not f or type(out) ~= "buffer" then
            return 0
        end
        size = math.min(size or buffer.len(out), buffer.len(out))
        if #f[1] + 1 > size then
            return 0
        end
        buffer.writestring(out, 0, f[1])
        buffer.writeu8(out, #f[1], 0)
        return #f[1]
    end
    own["VISE::_GET_VEHICLE_HANDLING_F32"] = function(_, veh, field)
        local f = by_hash[field]
        if not f then
            return false, 0
        end
        local at, part = place_of(handle(veh), f)
        local v = if at then f32(at) else nil
        if v and type(f[6]) == "number" and u8(part + f[6]) == 0 then
            v = 1
        end
        return v ~= nil, v or 0
    end
    own["VISE::_SET_VEHICLE_HANDLING_F32"] = function(_, veh, field, v)
        local f = by_hash[field]
        if not f or not finite(v) then
            return false
        end
        local at, part = place_of(handle(veh), f)
        local old = if at then f32(at) else nil
        if not old then
            return false
        end
        if not hub.drive[at] then
            hub.drive[at] =
                { veh = veh, f = f, v = old, on = if type(f[6]) == "number" then u8(part + f[6]) else nil, owner = s }
        end
        if not put32(at, math.clamp(v, f[4], f[5])) then
            once("a car's data could not be written")
            hub.drive[at] = nil
            return false
        end
        if type(f[6]) == "number" then
            return put8(part + f[6], 1)
        end
        return true
    end
    own["VISE::_RESET_VEHICLE_HANDLING_FIELD"] = function(_, veh, field)
        local f = by_hash[field]
        local at = if f then place_of(handle(veh), f) else nil
        return at ~= nil and hub.drive[at] ~= nil and undo(at, hub.drive[at])
    end
    own["VISE::_RESET_VEHICLE_HANDLING"] = function(_, veh)
        local n = false
        for at, o in table.clone(hub.drive) do
            if o.veh == veh and undo(at, o) then
                n = true
            end
        end
        return n
    end
    table.insert(s.unload, function()
        for at, o in table.clone(hub.drive) do
            if o.owner == s then
                undo(at, o)
            end
        end
    end)

    -- text of a license plate. The way through the car's drawing is from OpenLeonidaMenu by James St-Pierre (MIT)
    local function plate(veh) -- all pieces that show the plate, and its letters
        local look = part_of(veh, 0x16)
        local owner = if look then u64(look + 8) else nil
        local drawing = if owner then u64(owner - owner % 16 + 0x28) else nil
        if not drawing then
            return nil
        end
        local groups, list, pieces, font = u32(drawing + 0x844), u64(drawing + 0x848), {}, nil
        if not groups or groups > 256 or not list then
            return nil
        end
        for i = 0, groups - 1 do
            local g = u64(list + i * 8)
            if not g or bit32.band(u8(g + 0x9B) or 0, 2) == 0 then
                continue
            end
            for j = 0, math.min(u32(g + 0x14) or 0, 256) - 1 do
                local p = u64(g + 0x18 + j * 8)
                if not p then
                    continue
                end
                table.insert(pieces, p)
                local class = if font then nil else u64(p)
                if class and u32(class - 0x14) == 9 then
                    local w = u64(p + 0x1D0)
                    local data = if w then u64(w + 0x10) else nil
                    font = if data then vm.read(data, 0x58) else nil
                    if font and buffer.readu16(font, 0x18) == 0 then
                        font = nil
                    end
                end
            end
        end
        if not font or #pieces == 0 then
            return nil
        end
        return pieces, buffer.readu8(font, 0x54), buffer.readu8(font, 0x55), buffer.readu8(font, 0x57)
    end
    local function text_of(v)
        if type(v) == "buffer" then
            v = buffer.tostring(v)
        end
        return if type(v) == "string" then string.match(v, "^[^%z]*") else nil
    end
    own["VISE::_SET_VEHICLE_PLATE_TEXT"] = function(_, veh, text)
        text = text_of(text)
        if not text or #text < 1 or #text > 8 or string.find(text, "[^ -~]") then
            return false
        end
        local pieces, digit, letter, space = plate(handle(veh))
        if not pieces then
            return false
        end
        text = string.rep(" ", (8 - #text) // 2) .. string.upper(text)
        local b = buffer.create(8)
        for i = 0, 7 do -- two numbers, the first letter on top
            local c = string.byte(text, i + 1) or 32
            buffer.writeu8(
                b,
                i // 4 * 4 + 3 - i % 4,
                if c >= 48 and c <= 57 then digit + c - 48 elseif c >= 65 and c <= 90 then letter + c - 65 else space
            )
        end
        local ok = true
        for _, p in pieces do
            ok = vm.poke(p + 0x1E8, b) and ok
        end
        return ok
    end
    own["VISE::_GET_VEHICLE_PLATE_TEXT"] = function(_, veh, out, size)
        local pieces, digit, letter = plate(handle(veh))
        local b = if pieces then vm.read(pieces[1] + 0x1E8, 8) else nil
        if not b or type(out) ~= "buffer" then
            return 0
        end
        local t = ""
        for i = 0, 7 do
            local c = buffer.readu8(b, i // 4 * 4 + 3 - i % 4)
            t ..= if c >= digit and c < digit + 10
                then string.char(48 + c - digit)
                elseif c >= letter and c < letter + 26 then string.char(65 + c - letter)
                else " "
        end
        t = string.match(t, "^%s*(.-)%s*$")
        if #t == 0 or #t + 1 > math.min(size or 9, buffer.len(out)) then
            return 0
        end
        buffer.writestring(out, 0, t)
        buffer.writeu8(out, #t, 0)
        return #t
    end

    vise.native.call = function(target, sig, ...)
        local f = own[target]
        if not f then
            return native(target, sig, ...)
        end
        local a, b, c, d = f(sig, ...)
        local first = string.match(sig or "", "%->%s*(%w*)")
        if first == "" then
            return
        end
        if first == "b" and type(a) == "number" then
            a = a ~= 0
        elseif first ~= "b" and type(a) == "boolean" then
            a = if a then 1 else 0
        end
        if c ~= nil then
            return a, b, c, d
        end
        if b ~= nil then
            return a, b
        end
        return a
    end
    local resolve = vm.resolve
    vise.native.resolve = function(name)
        return if own[name]
                or name == "VISE::_CREATE_PED"
                or name == "VISE::_CREATE_VEHICLE"
                or name == "VISE::_CREATE_OBJECT"
                or name == "VISE::_GIVE_ITEM_TO_PED"
            then vm.mm3_64(name)
            else resolve(name)
    end

    -- 5a. recorded animations, after VISE's anim_runtime.cpp ---------------------------------------------------------------------
    local FLAG = {
        LOOP = 1,
        HOLD_LAST_FRAME = 2,
        UPPER_BODY = 16,
        SECONDARY = 32,
        ADDITIVE = 2 ^ 17,
        UPPER_BODY_ONLY = 2 ^ 21,
        BLOCK_IK = 2 ^ 26,
    }
    local anim, owned, queue, D = vise.anim, {}, {}, "STREAMING::"
    local REQUEST, LOADED, REMOVE, EXISTS =
        "0xCDE06B4B579D5D52", "0xFF64BF35D8009017", "0xAC5CC2B9B89CEBAF", "0xF280EAF2AC80BB34"
    local PLAY, STOP, STOP_ALL, PLAYING =
        "0xB818030E885E113A", "0x2BF15FF56800C95E", "0x2DC73A2E11F7366D", "0x593B6EB7211B62A3"
    local function defa(k, fn)
        rawset(anim, k, fn)
    end
    local function request(d)
        local ok = try(REQUEST, "u32->", d)
        if ok then
            owned[d] = true
        end
        return ok
    end
    local function loaded(d)
        local ok, v = try(LOADED, "u32->b", d)
        return ok and v
    end
    local function blend(v)
        if not finite(v) then
            return 0.25
        end
        v = math.abs(v)
        return if v > 1 then 1 / math.min(v, 1000) else v
    end
    defa("flags", table.freeze(FLAG))
    defa(
        "ik_flags",
        table.freeze({
            DISABLE_LEG_IK = 1,
            DISABLE_ARM_IK = 2,
            DISABLE_HEAD_IK = 4,
            DISABLE_TORSO_IK = 8,
            DISABLE_ALL = 15,
        })
    )
    defa("hash", function(v)
        return hash(v)
    end)
    defa("dict_exists", function(d)
        local ok, v = try(EXISTS, "u32->b", hash(d))
        return ok and v
    end)
    defa("request_dict", function(d)
        return request(hash(d))
    end)
    defa("has_dict_loaded", function(d)
        return loaded(hash(d))
    end)
    defa("release_dict", function(d)
        d = hash(d)
        owned[d] = nil
        return (try(REMOVE, "u32->", d))
    end)
    -- clips, graphs and bone masks of mods (.zcd .mrf .zfd), as VISE's catalogue tells them. The payload has looked through every file before the game got it
    local KINDS, SIGNAL =
        { pcd = "clip_dict", mrf = "network_def", pfd = "frame_filter" },
        { [0] = "bool", [1] = "float", [2] = "int", [4] = "hash", [7] = "request" }
    local function own_clips(b)
        local top, list, seen = 0x50000000, {}, {}
        local function at(o)
            return if o + 24 <= buffer.len(b) then buffer.readu32(b, o + 16) else 0
        end -- 16: the head in front
        local function to(o)
            local v = at(o)
            return if v >= top then v - top else nil
        end
        local lists, n = to(0x48), at(0x50)
        for i = 0, (if lists then math.min(n, 4096) else 0) - 1 do
            local q, left = to(lists + i * 8), 20000
            while q and left > 0 do
                left -= 1
                local c = to(q + 8)
                if c and not seen[c] and c + 0xA0 <= buffer.len(b) then
                    seen[c] = true
                    local s_, name = to(c + 0x28), ""
                    if s_ and s_ + 16 < buffer.len(b) then
                        name = string.match(
                            buffer.readstring(b, s_ + 16, math.min(256, buffer.len(b) - s_ - 16)),
                            "^[^%z]*"
                        ) or ""
                    end
                    name = string.gsub(string.gsub(name, "^[pP][aA][cC][kK]:/", ""), "%.[cC][lL][iI][pP]$", "")
                    local d = buffer.readf32(b, c + 0x78 + 16)
                    table.insert(
                        list,
                        { name = name, hash32 = at(c + 0x58), duration = if finite(d) and d >= 0 then d else 0 }
                    )
                end
                q = to(q + 0x10)
            end
        end
        return list
    end
    local function own_anims()
        local c = hub.own_anims
        if not c then
            c = {}
            for i = 0, 4095 do
                local name, idx, len = vm.own_file(i)
                if name == nil and idx == nil then
                    break
                end
                local stem, kind = string.match(name or "", "^(.*)%.(%w+)$")
                kind = KINDS[kind]
                if kind then
                    local e = {
                        kind = kind,
                        name = stem,
                        hash32 = vm.joaat(stem),
                        str_index = idx,
                        addon = true,
                        path = "mods/stream/addon/" .. string.gsub(name, "%.p", ".z"),
                        clips = {},
                    }
                    if kind == "clip_dict" then
                        e.clips = own_clips(vm.own_file(i, 0, len))
                    elseif kind == "network_def" then
                        local b = vm.own_file(i, 0, len)
                        local o = 0x24 + buffer.readu32(b, 0x20) * 4
                        o += 8 + buffer.readu32(b, o) * 4 -- behind both lists of node numbers
                        local n = buffer.readu32(b, o)
                        e.version, e.name_hash, e.signal_count, e.signals =
                            buffer.readu32(b, 4), buffer.readu32(b, 0x14), n, {}
                        for k = 0, n - 1 do
                            local w = buffer.readu8(b, o + 8 + k * 5)
                            table.insert(
                                e.signals,
                                { hash = buffer.readu32(b, o + 4 + k * 5), kind = SIGNAL[w] or "type_" .. w }
                            )
                        end
                    end
                    table.insert(c, e)
                end
            end
            hub.own_anims = c
        end
        return c
    end
    local function own_copy(v)
        if type(v) ~= "table" then
            return v
        end
        local o = {}
        for k, x in v do
            o[k] = own_copy(x)
        end
        return o
    end
    local function own_plain(e)
        e = own_copy(e)
        e.version, e.name_hash, e.signal_count, e.signals = nil, nil, nil, nil
        return e
    end -- as VISE: the graph's own things only in graph.list
    local function own_graphs()
        local l = {}
        for _, e in own_anims() do
            if e.kind == "network_def" then
                table.insert(l, own_copy(e))
            end
        end
        return l
    end
    local function own_graph(v)
        local h = hash(v, "graph")
        for _, e in own_anims() do
            if
                e.kind == "network_def"
                and (e.hash32 == h or e.name_hash == h or (type(v) == "string" and string.lower(v) == e.name))
            then
                return own_copy(e)
            end
        end
        return nil
    end
    defa("list_custom", function()
        local l = {}
        for _, e in own_anims() do
            table.insert(l, own_plain(e))
        end
        return l
    end)
    -- "vise.vfs.anim_registered": on the PC the files come in while the scripts run. Here they are in before the first script starts, so whoever asks for the event gets it in the next frame
    local told, on_event = {}, vise.events.on
    vise.events.on = function(name, fn)
        local id = on_event(name, fn)
        local graphs = name == "vise.vfs.animgraph_registered"
        if (graphs or name == "vise.vfs.anim_registered") and type(fn) == "function" then
            for _, e in own_anims() do
                if not graphs or e.kind == "network_def" then
                    table.insert(told, { id = id, e = e })
                end
            end
        end
        return id
    end
    each(function()
        if #told == 0 then
            return
        end
        local l = told
        told = {}
        for _, q in l do
            for _, f in table.clone(s.listeners) do
                if f.id == q.id and not f.off then
                    local ok, why = pcall(f.fn, own_copy(q.e))
                    if not ok then
                        say(s, "event of an animation file: " .. tostring(why))
                    end
                end
            end
        end
    end)
    local function flags64(b, at, v)
        buffer.writeu32(b, at, v % 2 ^ 32)
        buffer.writeu32(b, at + 4, v // 2 ^ 32)
    end
    local function params(d, c, o)
        local function num(k, def, lo, hi)
            local v = o[k]
            if v == nil then
                return def
            end
            if type(v) ~= "number" then
                error("anim option '" .. k .. "' must be a number", 4)
            end
            return if finite(v) then math.clamp(v, lo, hi) else def
        end
        local b, f = buffer.create(0x90), 0
        for k, bit in { loop = 1, hold_last_frame = 2, upper_body = 16, additive = 2 ^ 17, block_ik = 2 ^ 26 } do
            if o[k] then
                f += bit
            end
        end
        if o.secondary or o.movable then
            f += 32
        end
        local extra = num("flags", 0, 0, 2 ^ 53)
        f = bit32.bor(f, extra % 2 ^ 32) + (extra // 2 ^ 32) * 2 ^ 32
        buffer.writeu32(b, 8, d)
        buffer.writeu32(b, 12, c)
        buffer.writef32(b, 0x10, num("start_phase", 0, 0, 1))
        buffer.writef32(b, 0x14, num("rate", 1, 0.05, 8))
        buffer.writef32(b, 0x18, num("weight", 1, 0, 1))
        if o.filter ~= nil then
            buffer.writeu32(b, 0x1C, hash(o.filter, "filter"))
        end
        buffer.writef32(b, 0x20, blend(if o.blend_in == nil then 4 else o.blend_in))
        buffer.writef32(b, 0x24, blend(if o.blend_out == nil then 4 else o.blend_out))
        buffer.writei32(b, 0x28, num("duration_ms", -1, -2147483648, 2147483647))
        flags64(b, 0x38, f)
        flags64(b, 0x40, num("secondary_flags", 0, 0, 2 ^ 53))
        flags64(b, 0x48, num("ik_flags", 0, 0, 2 ^ 53))
        buffer.writef32(b, 0x50, -1)
        for at, k in { [0x58] = "pos", [0x68] = "rot" } do
            local v = o[k]
            if type(v) == "table" then
                for i, n in { "x", "y", "z" } do
                    local q = v[n] or v[i] or 0
                    if finite(q) then
                        buffer.writef32(b, at + i * 4 - 4, q)
                    end
                end
            end
        end
        return b
    end
    local function there(h)
        local ok, v = try("ENTITY::DOES_ENTITY_EXIST", "h->b", h)
        return ok and v
    end
    defa("play", function(ent, d, c, o)
        ent, d, c, o = handle(ent), hash(d), hash(c), o or {}
        local r = { status = "unavailable", dict_hash = d, clip_hash = c }
        local p = params(d, c, o)
        if not there(ent) then
            return r
        end
        if loaded(d) then
            if try(PLAY, "h,buf->", ent, p) then
                r.status = "playing"
            end
            return r
        end
        if o.auto_request ~= false then
            request(d)
        end
        if #queue >= 64 then
            return r
        end
        local t = if finite(o.timeout) and o.timeout > 0 then math.clamp(o.timeout, 0.05, 120) else 5
        table.insert(queue, { ent = ent, d = d, p = p, till = api.clock() + t * 1000 })
        r.status = "queued"
        return r
    end)
    each(function()
        for i = #queue, 1, -1 do
            local q = queue[i]
            if loaded(q.d) then
                table.remove(queue, i)
                if there(q.ent) then
                    try(PLAY, "h,buf->", q.ent, q.p)
                end
            elseif api.clock() > q.till then
                table.remove(queue, i)
                once(string.format("animation set 0x%08X did not load", q.d))
            end
        end
    end)
    defa("stop", function(ent, d, c, out)
        handle(ent)
        for i = #queue, 1, -1 do
            if queue[i].ent == ent then
                table.remove(queue, i)
            end
        end
        if d ~= nil or c ~= nil then
            return (
                try(STOP, "h,u32,u32,f32->", ent, hash(d), hash(c), if finite(out) then math.clamp(out, 0.1, 32) else 4)
            )
        end
        local a, b = try(STOP_ALL, "h,u64,b->", ent, 0, false), try(STOP_ALL, "h,u64,b->", ent, 0, true)
        return a and b
    end)
    defa("is_playing", function(ent, d, c, flag)
        local ok, v = try(PLAYING, "h,u32,u32,i32->b", handle(ent), hash(d), hash(c), flag or 3)
        return ok and v
    end)
    vise.on_unload(function()
        for d in owned do
            try(REMOVE, "u32->", d)
        end
    end)
    local function give(id, sig, conv)
        return function(ped, key, v, scope)
            return (try(id, sig, handle(ped), hash(key), if conv then conv(v) else v, scope or 0))
        end
    end
    local function ask(id, ret)
        return function(ped, key)
            local ok, v = try(id, "h,u32->" .. ret, handle(ped), hash(key))
            return if ok then v else false
        end
    end
    defa("graph", {
        list = own_graphs,
        info = own_graph,
        has = function(v)
            return own_graph(v) ~= nil
        end, -- graphs of a mod's own
        send_signal = function(ped, k)
            return (try("0x78C7A7C05A6882F3", "h,u32->", handle(ped), hash(k)))
        end,
        trigger_event = function(ped, k)
            return (try("0xAEAA97FF9C8439D2", "h,u32->", handle(ped), hash(k)))
        end,
        set_bool = give("0xE734F08A346BFE06", "h,u32,b,i32->", function(v)
            return v == true
        end),
        set_float = give("0xB0141D42BC83F724", "h,u32,f32,i32->"),
        set_int = give("0xB3C09450A0ACFEF3", "h,u32,i32,i32->"),
        set_hash = give("0x30E9A1F2589D3629", "h,u32,u32,i32->", hash),
        get_bool = ask("0x67D296BAB670D188", "b"),
        get_float = ask("0xEE704BA1A91A72B2", "f32"),
        get_int = ask("0xEA39920003C072AF", "i32"),
        get_hash = ask("0x4406F5C340A186E4", "u32"),
        request_transition = function(ped, st, force)
            local ok, v = try("0x12066AC5987D965F", "h,u32,b->b", handle(ped), hash(st), force == true)
            return ok and v
        end,
    })

    -- 5b. weather colours: a mod's layers share the game's one script place, the highest priority is seen -----------------------------
    local TC = 0xD797100
    local function tc_ok()
        if hub.tc_ok == nil then
            local b = vm.read(base + TC + 0x70, 0x28)
            local n = if b then buffer.readu16(b, 8) else 0
            if n == 0 then
                return false
            end
            local list, by = u64(base + TC + 0x70), {}
            local t0 = vise.time.clock()
            local rows = if list then vm.rows(list, n, 0x60) else nil -- all at once: thousands of single reads take too long
            if not rows then
                hub.tc_ok = false
                return false
            end
            for i = 0, n - 1 do
                by[buffer.readu32(rows, i * 0x60 + 0x38)] = i
            end
            say(s, string.format("weather colours: %d looks read in %.1f ms", n, (vise.time.clock() - t0) * 1000))
            -- the game's own sorted list must know the same names, else the layout is not as expected
            local map, hits = u64(base + TC + 0x88), 0
            for i = 0, math.min(n, 16) - 1 do
                if map and by[u32(map + i * 16) or -1] then
                    hits += 1
                end
            end
            hub.tc_ok = hits >= math.min(n, 16)
            hub.tc_by, hub.tc_rows, hub.tc_n, hub.tc_at_list = by, rows, n, list
            if not hub.tc_ok then
                say(s, "weather colours: the game's list is not as expected, they stay off")
            end
        end
        return hub.tc_ok
    end
    local function tc_row(i)
        if not i or i < 0 or i >= hub.tc_n then
            return nil
        end
        local m, o = hub.tc_rows, i * 0x60
        return {
            name_hash = buffer.readu32(m, o + 0x38),
            index = i,
            var_count = buffer.readu32(m, o + 4),
            flags = buffer.readu32(m, o + 0x48),
            priority = buffer.readi32(m, o + 0x50),
            curve_index = buffer.readi32(m, o + 0x54),
            strength_scale = buffer.readf32(m, o + 0x58),
            child_count = buffer.readu16(m, o + 0x30),
        }
    end
    -- a look as it is in a list of all 4590: its fields are read when asked for (building them all in one frame used up the time of everybody)
    local TC_FIELD = {
        name_hash = function(m, o, i)
            return buffer.readu32(m, o + 0x38)
        end,
        index = function(m, o, i)
            return i
        end,
        var_count = function(m, o, i)
            return buffer.readu32(m, o + 4)
        end,
        flags = function(m, o, i)
            return buffer.readu32(m, o + 0x48)
        end,
        priority = function(m, o, i)
            return buffer.readi32(m, o + 0x50)
        end,
        curve_index = function(m, o, i)
            return buffer.readi32(m, o + 0x54)
        end,
        strength_scale = function(m, o, i)
            return buffer.readf32(m, o + 0x58)
        end,
        child_count = function(m, o, i)
            return buffer.readu16(m, o + 0x30)
        end,
    }
    local TC_LOOK = {
        __index = function(t, k)
            local f, i = TC_FIELD[k], rawget(t, 1)
            return if f then f(hub.tc_rows, i * 0x60, i) else nil
        end,
        __iter = function(t)
            return next, tc_row(rawget(t, 1))
        end,
    }
    local function tc_state()
        local b = if tc_ok() then vm.read(base + TC + 0x5244, 0x18) else nil
        if not b then
            return nil
        end
        local function name(i)
            local m = tc_row(i)
            return if m then m.name_hash else 0
        end
        local i, j = buffer.readi32(b, 0), buffer.readi32(b, 8)
        return {
            script_modifier_index = i,
            script_modifier_hash = name(i),
            script_modifier_strength = buffer.readf32(b, 4),
            transition_modifier_index = j,
            transition_modifier_hash = name(j),
            transition_strength = buffer.readf32(b, 12),
            transition_rate = buffer.readf32(b, 16),
            transitioning_out = buffer.readu8(b, 20) ~= 0,
            interior_blend = 0,
            global_modifier_scale = 1,
        }
    end
    if not hub.tc_step then
        function hub.tc_step(now) -- once a frame, whichever script comes first
            if hub.tc_at == now then
                return
            end
            local dt = math.min(now - (hub.tc_at or now), 250) / 1000
            hub.tc_at = now
            local top = nil
            for i = #hub.tc, 1, -1 do
                local l = hub.tc[i]
                if l.now ~= l.to then
                    local d = if l.fade > 0 then l.full * dt / l.fade else math.huge
                    l.now = if l.now < l.to then math.min(l.now + d, l.to) else math.max(l.now - d, l.to)
                end
                if l.gone and l.now <= 0 then
                    table.remove(hub.tc, i)
                elseif
                    not top
                    or l.priority > top.priority
                    or (
                        l.priority == top.priority and (l.order > top.order or (l.order == top.order and l.id > top.id))
                    )
                then
                    top = l
                end
            end
            local shown = hub.tc_shown
            if not top then
                if shown then
                    hub.tc_shown = nil
                    try("GRAPHICS::_SET_TIMECYCLE_MODIFIER_BY_HASH", "u32->", 0)
                end
                return
            end
            if not shown or shown.hash ~= top.hash or now - shown.at > 500 then
                local st = tc_state()
                if not shown or shown.hash ~= top.hash or (st and st.script_modifier_hash ~= top.hash) then
                    try("GRAPHICS::_SET_TIMECYCLE_MODIFIER_BY_HASH", "u32->", top.hash)
                    shown = nil
                end
                shown = { hash = top.hash, at = now, strength = if shown then shown.strength else nil }
                hub.tc_shown = shown
            end
            if shown.strength ~= top.now then
                shown.strength = top.now
                try("GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH", "f32->", top.now)
            end
        end
    end
    each(function()
        if #hub.tc > 0 or hub.tc_shown then
            hub.tc_step(api.clock())
        end
    end)
    local function fade_of(v)
        if v == nil then
            return 0
        end
        return if finite(v) and v >= 0 and v <= 3600 then v else nil
    end
    local function layer(id)
        for i, l in hub.tc do
            if l.owner == me and l.name == id and not l.gone then
                return l, i
            end
        end
        return nil
    end
    local function good_id(id)
        return type(id) == "string" and #id > 0 and #id < 64
    end
    local function tc_clear()
        local any = false
        for i = #hub.tc, 1, -1 do
            if hub.tc[i].owner == me then
                table.remove(hub.tc, i)
                any = true
            end
        end
        if any then
            hub.tc_at = nil
            hub.tc_step(api.clock())
        end
        return true
    end
    -- single values: the game has 1,407 by name. The seven places of a change only the TV set-up screen needs are lent to them (way of OpenLeonidaMenu, MIT)
    local ALIAS, LENT, ROOM = {}, 0x4D613FA2, 7
    for a, b in
        string.gmatch(
            "sun_col_r=light_dir_col_r sun_col_g=light_dir_col_g sun_col_b=light_dir_col_b light_dir_mult=light_dir_mult sun_intensity=light_dir_sun_mult moon_intensity=light_dir_moon_mult ambient_sky=ambient_sky_intensity sun_illuminance=sky_scattering_sun_illuminance sun_scatter_mult=sky_scattering_sun_intensity_multiplier moon_illuminance=sky_scattering_moon_illuminance sun_scatter_r=sky_scattering_sun_col_r sun_scatter_g=sky_scattering_sun_col_g sun_scatter_b=sky_scattering_sun_col_b sky_scatter_r=sky_scattering_sky_col_r sky_scatter_g=sky_scattering_sky_col_g sky_scatter_b=sky_scattering_sky_col_b sun_disc_size=sky_sun_disc_size fog_density=local_atmosphere_fog_density fog_height=local_atmosphere_fog_height fog_falloff=local_atmosphere_fog_falloff fog_density_layer_1=local_atmosphere_fog_density_layer_1 fog_volume_mult=local_atmosphere_fog_volume_global_density_mult sky_col_r=local_atmosphere_sky_col_r sky_col_g=local_atmosphere_sky_col_g sky_col_b=local_atmosphere_sky_col_b sky_intensity=local_atmosphere_sky_intensity haze=local_atmosphere_haze_intensity fog_shadow=local_atmosphere_fog_shadow_intensity light_pollution=local_atmosphere_light_pollution_intensity light_pollution_r=local_atmosphere_light_pollution_color_r light_pollution_g=local_atmosphere_light_pollution_color_g light_pollution_b=local_atmosphere_light_pollution_color_b bloom=postfx_intensity_bloom desaturation=postfx_desaturation film_grain=postfx_noise vignette=postfx_vignette_intensity exposure=postfx_exposure exposure_tweak=postfx_exposure_tweak chromatic_aberration=chrom_aberration_coeff contrast=postfx_contrast_amount wind_speed_mult=wind_speed_mult color_temp=color_temperature_target color_tint=color_temperature_tint wetness_max=maximum_wetness",
            "(%S+)=(%S+)"
        )
    do
        ALIAS[a] = b
    end
    local function var_of(k) -- its number in the game's list, its line there
        if type(k) == "string" then
            k = ALIAS[string.lower(k)] or k
        end
        local ok, h = pcall(hash, k)
        if not ok then
            return nil
        end
        if not hub.var_by then
            local by, n = {}, 0
            for i = 0, 1406, 128 do
                local m = math.min(128, 1407 - i)
                local b = vm.read(base + 0x9E48870 + i * 24, m * 24)
                for j = 0, if b then m - 1 else -1 do
                    if buffer.readu32(b, j * 24) == i + j then
                        n += 1
                        by[buffer.readu32(b, j * 24 + 4)] =
                            { i = i + j, default = buffer.readf32(b, j * 24 + 8), mix = buffer.readu32(b, j * 24 + 20) }
                    end
                end
            end
            hub.var_by = if n == 1407 then by else {}
            if n ~= 1407 then
                once("weather colours: the game's list of values is not as expected, set_var stays off")
            end
        end
        return hub.var_by[h], h
    end
    local function shown_value(i)
        return f32(base + TC + 0x2480 + i * 4)
    end
    local function lent() -- the change that is lent, and where its seven numbers are
        if not tc_ok() then
            return nil
        end
        local m = tc_row(hub.tc_by[LENT])
        local at = if m then u64(hub.tc_at_list + m.index * 8) else nil
        if not at or u32(at + 0x38) ~= LENT or u32(at + 4) ~= ROOM then
            return nil
        end
        return m, u64(at + 8)
    end
    hub.vars = hub.vars or {}
    hub.var_base = hub.var_base or {}
    if not hub.var_step then
        local function mixed(now, l)
            local a, v = l.now, l.value
            if l.blend == 1 then
                return now + v * a
            elseif l.blend == 2 then
                return now * (1 + (v - 1) * a)
            end
            if l.blend == 3 then
                v = math.min(now, v)
            elseif l.blend == 4 then
                v = math.max(now, v)
            end
            return now + (v - now) * a
        end
        local function light(m, on) -- shows the change or takes it away: its bit among 64, as the game's own function does it
            local b = vm.read(base + TC + 0x5298, 8)
            if not b then
                return
            end
            local free, found = nil, nil
            for i = 0, 63 do
                local w = i // 32 * 4
                if not bit32.btest(buffer.readu32(b, w), bit32.lshift(1, i % 32)) then
                    free = free or i
                elseif u32(base + TC + 0x52A0 + i * 4) == m.index then
                    found = i
                    break
                end
            end
            if on == (found ~= nil) then
                return
            end
            local i = found or free
            if not i then
                return
            end
            if on then
                put_i32(base + TC + 0x52A0 + i * 4, m.index)
                put32(base + TC + 0x53A0 + i * 4, 1)
            end
            local w = i // 32 * 4
            buffer.writeu32(b, w, bit32.bxor(buffer.readu32(b, w), bit32.lshift(1, i % 32)))
            vm.poke(base + TC + 0x5298, b)
        end
        function hub.var_step(now)
            if hub.var_at == now then
                return
            end
            local dt = math.min(now - (hub.var_at or now), 250) / 1000
            hub.var_at = now
            local m, at = lent()
            if not at then
                return
            end
            for i = #hub.vars, 1, -1 do
                local l = hub.vars[i]
                if l.now ~= l.to then
                    local d = if l.rate > 0 then l.rate * dt else math.huge
                    l.now = if l.now < l.to then math.min(l.now + d, l.to) else math.max(l.now - d, l.to)
                end
                if l.gone and l.now <= 0 then
                    table.remove(hub.vars, i)
                end
            end
            local want, order = {}, {}
            for _, l in hub.vars do
                if not want[l.i] then
                    if not hub.var_base[l.i] then
                        hub.var_base[l.i] = shown_value(l.i) or l.default
                    end
                    want[l.i] = { i = l.i, mix = l.mix, v = hub.var_base[l.i] }
                    table.insert(order, want[l.i])
                end
                want[l.i].v = mixed(want[l.i].v, l)
            end
            for i in hub.var_base do
                if not want[i] then
                    hub.var_base[i] = nil
                end
            end
            if #order == 0 then
                light(m, false)
                if hub.var_kept then
                    for i, b in hub.var_kept do
                        for k = 0, 2 do
                            vm.poke(at + (i - 1) * 12 + k * 4, b[k + 1])
                        end
                    end
                    hub.var_kept = nil
                end
                return
            end
            if not hub.var_kept then
                local kept = {}
                for i = 1, ROOM do
                    local b = {}
                    for k = 0, 2 do
                        b[k + 1] = vm.read(at + (i - 1) * 12 + k * 4, 4)
                        if not b[k + 1] then
                            return
                        end
                    end
                    kept[i] = b
                end
                hub.var_kept = kept
            end
            for i = 1, ROOM do
                local o, p = order[i] or order[1], at + (i - 1) * 12
                local third = if o.mix == 4 then o.v else 1
                if f32(p + 4) ~= o.v then
                    put32(p + 4, o.v)
                end
                if f32(p + 8) ~= third then
                    put32(p + 8, third)
                end
                if u32(p) ~= o.i then
                    put_i32(p, o.i)
                end
            end
            light(m, true)
        end
    end
    each(function()
        if #hub.vars > 0 or hub.var_kept then
            hub.var_step(api.clock())
        end
    end)
    local function var_set(id, k, v, alpha, blend, prio, fade)
        local e, h = var_of(k)
        if not e then
            return false, if h then "not_found" else "invalid_var"
        end
        if not select(2, lent()) then
            return false, "unavailable"
        end
        local l, seen, n = nil, {}, 0
        for _, q in hub.vars do
            if q.i == e.i and q.owner == me and q.name == id then
                l = q
            end
            if not seen[q.i] then
                seen[q.i] = true
                n += 1
            end
        end
        if not l then
            if not seen[e.i] and n >= ROOM then
                once("weather colours: seven single values at a time, the eighth is left out")
                return false, "out_of_memory"
            end
            hub.tc_n += 1
            l = { owner = me, name = id, i = e.i, h = h, mix = e.mix, default = e.default, now = 0, id = hub.tc_n }
            table.insert(hub.vars, l)
        end
        l.value, l.blend, l.priority, l.to, l.gone = v, blend, prio, alpha, false
        l.rate = if fade > 0 then math.abs(alpha - l.now) / fade else 0
        if fade <= 0 then
            l.now = alpha
        end
        table.sort(hub.vars, function(a, b)
            if a.priority ~= b.priority then
                return a.priority < b.priority
            end
            return a.id < b.id
        end)
        return true
    end
    local function var_reset(id, i, fade)
        local any = false
        for k = #hub.vars, 1, -1 do
            local l = hub.vars[k]
            if l.owner == me and (id == nil or l.name == id) and (i == nil or l.i == i) then
                any = true
                if fade <= 0 or l.now <= 0 then
                    table.remove(hub.vars, k)
                else
                    l.to, l.gone, l.rate = 0, true, l.now / fade
                end
            end
        end
        if any and fade <= 0 then
            hub.var_at = nil
            hub.var_step(api.clock())
        end
        return any
    end
    own["VISE::_SET_TIMECYCLE_VAR_OVERRIDE"] = function(_, h, v)
        return finite(v) and (var_set("#native", h, v, 1, 0, 2147483647, 0))
    end
    own["VISE::_CLEAR_TIMECYCLE_VAR_OVERRIDE"] = function(_, h)
        local e = var_of(h)
        return e ~= nil and var_reset("#native", e.i, 0)
    end
    own["VISE::_GET_TIMECYCLE_VAR"] = function(_, h)
        local e = var_of(h)
        return if e then hub.var_base[e.i] or shown_value(e.i) or 0 / 0 else 0 / 0
    end
    local function get_var(k)
        local e, h = var_of(k)
        local v = if e then shown_value(e.i) else nil
        return if v
            then {
                name_hash = h,
                index = e.i,
                blend_type = e.mix,
                default_value = e.default,
                game_value = hub.var_base[e.i] or v,
                effective_value = v,
                overridden = hub.var_base[e.i] ~= nil,
            }
            else nil
    end
    local function whole(v)
        return finite(v) and v == math.floor(v) and math.abs(v) <= 2147483647
    end
    local function set_var(o)
        if type(o) ~= "table" or not good_id(o.id) then
            return false, "invalid_id"
        end
        local fade, alpha, blend, prio =
            fade_of(o.fade_seconds),
            if o.alpha == nil then 1 else o.alpha,
            if o.blend ~= nil then o.blend elseif o.blend_mode ~= nil then o.blend_mode else 0,
            o.priority or 0
        if not fade then
            return false, "invalid_fade"
        end
        if not finite(o.value) then
            return false, "invalid_value"
        end
        if not finite(alpha) or alpha < 0 or alpha > 1 then
            return false, "invalid_alpha"
        end
        if not whole(blend) or blend < 0 or blend > 4 then
            return false, "invalid_blend"
        end
        if not whole(prio) then
            return false, "invalid_priority"
        end
        return var_set(o.id, if o.var ~= nil then o.var else o.name, o.value, alpha, blend, prio, fade)
    end
    local function reset_var(id, k, fade)
        if not good_id(id) then
            return false, "invalid_id"
        end
        local e = if k ~= nil then var_of(k) else nil
        if k ~= nil and not e then
            return false, "invalid_var"
        end
        fade = fade_of(fade)
        if not fade then
            return false, "invalid_fade"
        end
        if not var_reset(id, if e then e.i else nil, fade) then
            return false, "not_found"
        end
        return true
    end
    local BLEND =
        { replace = 0, lerp = 0, set = 0, add = 1, offset = 1, multiply = 2, mul = 2, scale = 2, min = 3, max = 4 }
    local function apply_preset(text, fade) -- all of it or nothing
        if type(text) ~= "string" or text == "" or #text > 65536 then
            return false, "invalid_json"
        end
        if fade ~= nil and not fade_of(fade) then
            return false, "invalid_fade"
        end
        local ok, p = pcall(api.json, text)
        if not ok or type(p) ~= "table" then
            return false, "invalid_json"
        end
        if p.schema ~= "vise.timecycle.v1" then
            return false, "unsupported schema"
        end
        if not good_id(p.id) then
            return false, "invalid preset id"
        end
        if p.enabled == false then
            return true
        end
        fade = fade_of(if fade ~= nil then fade else p.fade_in)
        if not fade then
            return false, "invalid fade duration"
        end
        local mods, vars, T = {}, {}, vise.timecycle
        for _, m in if type(p.modifiers) == "table" then p.modifiers else {} do
            if type(m) ~= "table" then
                return false, "modifier entry must be an object"
            end
            table.insert(
                mods,
                {
                    id = p.id,
                    modifier = m.hash or m.name,
                    strength = if m.strength == nil then 1 else m.strength,
                    priority = m.priority or -1,
                    layer_order = m.layer_order,
                    fade_seconds = fade,
                }
            )
        end
        for k, v in if type(p.vars) == "table" then p.vars else {} do
            if type(v) == "number" then
                v = { value = v }
            elseif type(v) ~= "table" then
                return false, "bad var entry"
            end
            local b = if v.blend == nil then 0 else BLEND[string.lower(tostring(v.blend))]
            if not b then
                return false, "var 'blend' must be one of replace|add|multiply|min|max"
            end
            table.insert(
                vars,
                {
                    id = p.id,
                    var = if type(k) == "string" then k else v.hash or v.name,
                    value = v.value,
                    alpha = v.alpha,
                    blend = b,
                    priority = v.priority or p.priority,
                    fade_seconds = fade,
                }
            )
        end
        if #mods + #vars == 0 then
            return false, "preset has no modifiers or vars"
        end
        if #mods > 1 then
            once("weather colours: of a preset's looks only the last one is shown")
        end
        for _, q in { { mods, T.push_modifier, T.remove_modifier }, { vars, set_var, reset_var } } do
            for _, o in q[1] do
                local good, why = q[2](o)
                if not good then
                    T.remove_modifier(p.id)
                    reset_var(p.id)
                    return false, why
                end
            end
        end
        return true
    end
    rawset(vise, "timecycle", {
        is_available = function()
            return tc_ok()
        end,
        status = function()
            return if tc_ok() then "ready" else "unbound"
        end,
        get_script_state = tc_state,
        find_modifier = function(k)
            if not tc_ok() then
                return nil
            end
            local ok, h = pcall(hash, k)
            return if ok then tc_row(hub.tc_by[h]) else nil
        end,
        list_modifiers = function()
            local r = {}
            if tc_ok() then
                r = table.create(hub.tc_n)
                for i = 0, hub.tc_n - 1 do
                    r[i + 1] = setmetatable({ i }, TC_LOOK)
                end
            end
            return r
        end,
        list_active_modifiers = function()
            local st, r = tc_state(), {}
            if st then
                for _, p in
                    {
                        { st.script_modifier_index, st.script_modifier_strength },
                        { st.transition_modifier_index, st.transition_strength },
                    }
                do
                    local m = tc_row(p[1])
                    if m then
                        table.insert(
                            r,
                            {
                                name_hash = m.name_hash,
                                modifier_index = m.index,
                                strength = p[2],
                                priority = m.priority,
                                flags = m.flags,
                                pass = 0,
                                is_vise_layer = hub.tc_shown ~= nil and hub.tc_shown.hash == m.name_hash,
                            }
                        )
                    end
                end
            end
            return r
        end,
        get_var = get_var,
        set_var = set_var,
        reset_var = reset_var,
        apply_preset = apply_preset,
        push_modifier = function(o)
            if type(o) ~= "table" or not good_id(o.id) then
                return false, "invalid_id"
            end
            local ok, h = pcall(hash, if o.modifier ~= nil then o.modifier else o.name)
            if not ok then
                return false, "invalid_modifier"
            end
            local fade, strength, prio, ord = fade_of(o.fade_seconds), o.strength, o.priority or -1, o.layer_order or 0
            if not fade then
                return false, "invalid_fade"
            end
            if not finite(strength) or strength < 0 or strength > 10 then
                return false, "invalid_strength"
            end
            if not finite(prio) or prio < -1 then
                return false, "invalid_priority"
            end
            if not finite(ord) then
                return false, "invalid_layer_order"
            end
            if not tc_ok() then
                return false, "unavailable"
            end
            local m = tc_row(hub.tc_by[h])
            if not m then
                return false, "not_found"
            end
            local l = layer(o.id)
            if not l then
                hub.tc_n += 1
                l = { owner = me, name = o.id, id = hub.tc_n, now = 0 }
                table.insert(hub.tc, l)
            elseif l.hash ~= h then
                l.now = 0
            end
            l.hash, l.to, l.fade, l.priority, l.order = h, strength, fade, if prio < 0 then m.priority else prio, ord
            l.full = math.max(math.abs(l.to - l.now), 0.0001)
            return true
        end,
        remove_modifier = function(id, fade)
            if not good_id(id) then
                return false, "invalid_id"
            end
            fade = fade_of(fade)
            if not fade then
                return false, "invalid_fade"
            end
            local l = layer(id)
            if not l then
                return false, "not_found"
            end
            l.gone, l.to, l.fade, l.full = true, 0, fade, math.max(l.now, 0.0001)
            return true
        end,
        clear = function()
            var_reset(nil, nil, 0)
            return tc_clear()
        end,
        stats = function()
            local n = 0
            for _, l in hub.tc do
                if not l.gone then
                    n += 1
                end
            end
            return {
                loaded_modifiers = if tc_ok() then hub.tc_n else 0,
                loaded_vars = if var_of(0) == nil and hub.var_by and next(hub.var_by) then 1407 else 0,
                active_game_modifiers = 0,
                active_vise_modifiers = n,
                active_var_overrides = #hub.vars,
                declarative_presets = 0,
                hook_installed = 0,
                frames_processed = vm.ticks(),
                modifiers_pushed = hub.tc_n,
                var_writes = 0,
                faults = 0,
            }
        end,
    })
    vise.on_unload(function()
        var_reset(nil, nil, 0)
        tc_clear()
    end)

    -- 2. the game's list of weapons (looking only) ----------------------------------------------------------------------------------
    local function weapons()
        if hub.guns then
            return hub.guns
        end
        local head, db = u64(base + 0xD827420), u64(base + 0xE67DAC0)
        local n, offs = if head then u32(head + 0x14) else nil, if head then u64(head + 0x18) else nil
        if not db or not n or n == 0 or n > 4096 or not offs then
            return nil
        end
        local r, by, odd, places = {}, {}, 0, {}
        for i = 0, n - 1 do
            local o = u32(offs + i * 4)
            local at = if o and o ~= 0 then db + o else nil
            local key, info = if at then u32(at + 0x1C) else nil, if at then u64(at + 0x28) else nil
            if key and key ~= 0 and info then
                local spec = u64(info + 0x10) -- as the game's own GET_WEAPONTYPE_GROUP reads it
                local group = if spec then u32(spec + 0x2C) else nil
                if group and group ~= 0 then
                    local w = { hash = key, group_hash = group, default_ammo = 0, ammo_slots = {} }
                    local kinds_, slots = u32(info + 0x110), u64(info + 0x108) -- what it can fire
                    for k = 0, math.min(if kinds_ and slots then kinds_ % 65536 else 0, 16) - 1 do
                        local slot = u64(slots + k * 8)
                        local ammo = if slot then u64(slot + 0x28) else nil
                        if ammo then
                            table.insert(
                                w.ammo_slots,
                                { slot_hash = u32(slot + 0x1C) or 0, ammo_hash = u32(ammo + 0x1C) or 0 }
                            )
                        end
                    end
                    if w.ammo_slots[1] then
                        w.default_ammo = w.ammo_slots[1].ammo_hash
                    end
                    places[key] = at
                    table.insert(r, w)
                    by[key] = w
                else
                    odd += 1
                end
            end
        end
        if #r < 8 or odd > #r then
            once(string.format("the game's weapon list is not as expected (%d good, %d odd)", #r, odd))
            return nil
        end
        hub.guns = { list = r, by = by, room = n, at = places }
        return hub.guns
    end
    -- one bone at a time (VISE's pose_weapon_natives.cpp): turn, place and size of a bone are kept together, the weight is the one given last
    local held = {}
    local function bone(what, ped, i, x, y, z, w)
        handle(ped)
        if type(i) ~= "number" or i < 0 or i ~= math.floor(i) then
            return false
        end
        for _, v in { x, y, z, w } do
            if not finite(v) then
                return false
            end
        end
        if w == nil or w < 0 or w > 1 then
            return false
        end
        held[ped] = held[ped] or {}
        local row = table.clone(held[ped][i] or {})
        if what == "rot" then
            local a, b, c = math.rad(x) / 2, math.rad(y) / 2, math.rad(z) / 2
            local sx, cx, sy, cy, sz, cz = math.sin(a), math.cos(a), math.sin(b), math.cos(b), math.sin(c), math.cos(c)
            row.rot = {
                x = sx * cy * cz - cx * sy * sz,
                y = cx * sy * cz + sx * cy * sz,
                z = cx * cy * sz - sx * sy * cz,
                w = cx * cy * cz + sx * sy * sz,
            }
        else
            row[what] = { x = x, y = y, z = z }
        end
        row.weight = w
        local ok, done = pcall(vise.anim.pose.set, ped, i, row)
        if ok and done then
            held[ped][i] = row
            return true
        end
        if next(held[ped]) == nil then
            held[ped] = nil
        end
        return false
    end
    own["VISE::_PED_BONE_SET_ROTATION"] = function(_, p, i, x, y, z, w)
        return bone("rot", p, i, x, y, z, w)
    end
    own["VISE::_PED_BONE_SET_OFFSET"] = function(_, p, i, x, y, z, w)
        return bone("pos", p, i, x, y, z, w)
    end
    own["VISE::_PED_BONE_SET_SCALE"] = function(_, p, i, x, y, z, w)
        return bone("scale", p, i, x, y, z, w)
    end
    own["VISE::_PED_BONE_CLEAR"] = function(_, p, i)
        handle(p)
        if type(i) ~= "number" or i < 0 then
            return false
        end
        if held[p] then
            held[p][i] = nil
            if next(held[p]) == nil then
                held[p] = nil
            end
        end
        return vise.anim.pose.clear(p, i) == true
    end
    own["VISE::_PED_BONE_CLEAR_ALL"] = function(_, p)
        held[handle(p)] = nil
        return vise.anim.pose.clear(p) == true
    end
    own["VISE::_PED_BONE_OVERRIDE_COUNT"] = function(_, p)
        local n = 0
        for _ in held[handle(p)] or {} do
            n += 1
        end
        return n
    end
    own["VISE::_PED_BONE_COUNT"] = function(_, p)
        return vm.bone_n(handle(p))
    end

    -- the police, through the game's own commands (VISE reads the same numbers out of the person)
    local function law(name, sig, ...)
        local ok, v = try(name, sig, ...)
        return if ok and type(v) == "number" then v else nil
    end
    own["VISE::_LAW_GET_PED_STATE"] = function(_, p)
        local score = law("LAW::GET_WANTED_SCORE", "h->i32", handle(p))
        if not score then
            return false, 0, 0, 0
        end
        local stars = law("PLAYER::GET_PLAYER_WANTED_LEVEL", "h->i32", p) -- takes any person, the player or not
        return true, stars or 0, score, law("LAW::_GET_NUM_LAW_PURSUERS", "h->i32", p) or 0
    end
    own["VISE::_LAW_GET_MAX_WANTED"] = function()
        local v = law("PLAYER::GET_MAX_WANTED_LEVEL", "->i32")
        return if v and v >= 0 and v <= 6 then v else -1
    end
    own["VISE::_LAW_GET_THREAT_STATE"] = function(_, p)
        return law("LAW::_GET_THREAT_STATE_OF_PED", "h->i32", handle(p)) or -1
    end
    own["VISE::_LAW_GET_PED_INCIDENT_ID"] = function(_, p)
        local v = law("LAW::_GET_WANTED_INCIDENT_FOR_PED", "h,u32->i32", handle(p), 0)
        return if v and v > 0 then v else 0
    end

    -- which of the person's police switches are on; each is turned with the game's own command for that bit
    local function law_at(p)
        local _, id = vm.entity(handle(p))
        if not id or bit32.band(id, 0x3E0000) ~= 0x60000 then
            return nil
        end -- as the game's 0x1637050
        local n, index, pool = u32(base + 0xDCECE4C), u64(base + 0xDCECE58), u64(base + 0xDCECE68)
        if not n or n == 0 or n > 4096 or not index or not pool then
            return nil
        end
        local b = vm.read(index + (bit32.band(id, 0x1FFFF) * n + 0x4A) * 2, 2)
        local row, first, size = if b then buffer.readu16(b, 0) else 0xFFFF, u64(pool + 0x4A0), u32(pool + 0x4A8)
        return if row ~= 0xFFFF and first and size then first + row * size + 0x10 else nil
    end
    local LAW_BIT = {
        [4] = "_SET_AMBIENT_LAW_IGNORE_PED",
        [5] = "_SET_CAN_LAW_ARREST_PED",
        [18] = "_SET_ALL_LAW_IGNORE_PED",
        [20] = "_SET_ALL_POLICE_IGNORE_PED",
        [22] = "_SUPPRESS_LAW_REACTIONS_TO_PED",
        [23] = "_SUPPRESS_LAW_DETECTION_FOR_PED",
        [24] = "_SUPPRESS_WITNESS_REPORTS_FOR_PED",
        [25] = "_SUPPRESS_WITNESSES_FOR_PED",
        [26] = "_SET_LAW_IGNORE_PED",
        [27] = "_SET_ALL_PEDS_IGNORE_PED_CRIMES",
    }
    own["VISE::_LAW_GET_PED_FLAGS"] = function(_, p)
        local at = law_at(p)
        local v = if at then u32(at) else nil
        return v ~= nil, v or 0
    end
    own["VISE::_LAW_SET_PED_FLAG"] = function(_, p, i, on)
        local name = LAW_BIT[i]
        if not name or not law_at(p) then
            return false
        end
        if i == 5 then
            on = not on
        end -- "can be arrested" is that bit turned round
        return (try("LAW::" .. name, "h,b->", p, on == true))
    end

    -- car paints, ready-made cars and light groups (looking only); a list is read once it is filled
    local shelves = {}
    local function shelf(rva)
        if shelves[rva] then
            return shelves[rva]
        end
        local head, db = u64(base + rva), u64(base + 0xE67DAC0)
        local n, offs = if head then u32(head + 0x14) else nil, if head then u64(head + 0x18) else nil
        if not db or not n or n > 65536 or (n > 0 and not offs) then
            return nil
        end
        local r = { list = {}, by = {} }
        for i = 0, n - 1 do
            local o = u32(offs + i * 4)
            if o and o ~= 0 then
                local b = vm.read(db + o, 0x20)
                local key = if b and buffer.readu8(b, 0x19) == 1 then buffer.readu32(b, 0x1C) else 0
                if key ~= 0 then
                    table.insert(r.list, key)
                    r.by[key] = db + o
                end
            end
        end
        if #r.list > 0 then
            shelves[rva] = r
        end
        return r
    end
    local PAINT, PRESET = 0xCC65210, 0xCC65208
    local function rgba(at)
        local m = u64(at + 0x10)
        return if m then u32(m + 0x14) or 0 else 0
    end
    own["VISE::_GET_PAINT_COUNT"] = function()
        local s = shelf(PAINT)
        return if s then #s.list else -1
    end
    own["VISE::_GET_PAINT_INFO_AT"] = function(_, i)
        local s = shelf(PAINT)
        local k = if s then s.list[i + 1] else nil
        return k or 0, if k then rgba(s.by[k]) else 0
    end
    own["VISE::_GET_PAINT_RGB"] = function(_, k)
        local s = shelf(PAINT)
        local at = if s then s.by[k] else nil
        return at ~= nil, if at then rgba(at) else 0
    end
    own["VISE::_GET_VEHICLE_PRESET_COUNT"] = function()
        local s = shelf(PRESET)
        return if s then #s.list else -1
    end
    own["VISE::_GET_VEHICLE_PRESET_AT"] = function(_, i)
        local s = shelf(PRESET)
        return if s then s.list[i + 1] or 0 else 0
    end
    -- the tuning kit a car carries, and what is in each kit (valid items only, as VISE counts them)
    local KIT = 0xDCECDD8
    own["VISE::_GET_VEHICLE_MOD_KIT_HASH"] = function(_, veh)
        local _, id = vm.entity(handle(veh))
        if not id or bit32.band(id, 0x3E0000) ~= 0x40000 then
            return 0
        end -- as the game's 0x69CB50
        local n, index, pool = u32(base + 0xDCDBC74), u64(base + 0xDCDBC80), u64(base + 0xDCDBC90)
        if not n or n == 0 or n > 4096 or not index or not pool then
            return 0
        end
        local b = vm.read(index + (bit32.band(id, 0x1FFFF) * n + 0x1E) * 2, 2)
        local row, first, size = if b then buffer.readu16(b, 0) else 0xFFFF, u64(pool + 0x1E0), u32(pool + 0x1E8)
        return if row ~= 0xFFFF and first and size then u32(first + row * size + 0x2E0) or 0 else 0
    end
    local function groups(k)
        local s = shelf(KIT)
        local at = if s then s.by[k] else nil
        local n = if at then u32(at + 0x4C) else nil
        if not n or n > 256 then
            return nil
        end
        return n, u64(at + 0x50)
    end
    local function items(k, g)
        local n, list = groups(k)
        if not n or not list or g < 0 or g >= n then
            return nil
        end
        local at = u64(list + g * 8)
        local many, first = if at then u32(at + 0x2C) else nil, if at then u64(at + 0x30) else nil
        if not many or many > 1024 or (many > 0 and not first) then
            return nil
        end
        local r = {}
        for i = 0, many - 1 do
            local item = u64(first + i * 8)
            local b = if item then vm.read(item, 0x20) else nil
            if b and buffer.readu8(b, 0x19) == 1 then
                table.insert(r, buffer.readu32(b, 0x1C))
            end
        end
        return r
    end
    own["VISE::_GET_VEHICLE_MOD_KIT_GROUP_COUNT"] = function(_, k)
        return (groups(k)) or -1
    end
    own["VISE::_GET_VEHICLE_MOD_KIT_ITEM_COUNT"] = function(_, k, g)
        local r = items(k, g)
        return if r then #r else -1
    end
    own["VISE::_GET_VEHICLE_MOD_KIT_ITEM_HASH"] = function(_, k, g, i)
        local r = items(k, g)
        return if r then r[i + 1] or 0 else 0
    end

    -- one piece of a set of clothes: 0x<variant><item>
    own["VISE::_GET_OUTFIT_COLLECTION_ITEM"] = function(_, c, i)
        c = c % 2 ^ 32
        local slot, turn = c % 65536, c // 65536
        local none, room = "0x0000000000000000", u32(base + 0xB10656C)
        if slot == 0xFFFF or i < 0 or not room or slot >= room then
            return none
        end
        local b = vm.read(base + 0xB106570 + slot * 128, 0x7A) -- as the game's 0x5C348D0
        if not b or buffer.readu16(b, 0x78) ~= turn then
            return none
        end
        local n, list = buffer.readu32(b, 0x4C), u64(base + 0xB106570 + slot * 128 + 0x50)
        local item = if list and n <= 1024 and i < n then vm.read(list + i * 8, 8) else nil
        return if item and buffer.readu32(item, 0) ~= 0
            then string.format("0x%08X%08X", buffer.readu32(item, 4), buffer.readu32(item, 0))
            else none
    end

    local function lights()
        local n, at = u32(base + 0xCC5652C), u64(base + 0xCC56540)
        return if n and n <= 64 and (n == 0 or at) then n else -1, at
    end
    own["VISE::_GET_VEHICLE_LIGHT_GROUP_COUNT"] = function()
        return (lights())
    end
    own["VISE::_GET_VEHICLE_LIGHT_GROUP_AT"] = function(_, i)
        local n, at = lights()
        return if at and i >= 0 and i < n then u32(at + i * 4) or 0 else 0
    end

    -- the phone's own notification and hang-up sounds; one at a time, let go at the next one or when the mod stops (ringing needs a call: not here yet)
    local chime = { bank = -1, sound = -1 }
    local function hush()
        if chime.sound >= 0 then
            try("AUDIO::_AUDIO_SOUNDBANK_SOUND_STOP", "i32,i32->", chime.sound, 0)
            try("AUDIO::_AUDIO_SOUNDBANK_SOUND_CLEANUP", "i32->", chime.sound)
        end
        if chime.bank >= 0 then
            try("AUDIO::_AUDIO_SOUNDBANK_CLEANUP", "i32->", chime.bank)
        end
        chime.bank, chime.sound = -1, -1
    end
    vise.on_unload(hush)
    own["VISE::_PHONE_PLAY_SOUND"] = function(_, cue)
        if cue ~= 0x175D347A and cue ~= 0xC45824E7 then
            return false
        end
        hush()
        local ok, v = try("AUDIO::_AUDIO_SOUNDBANK_CREATE", "u32,i32->i32", 0x028C8633, 0) -- Phone_SoundSet_Default
        if not ok or v < 0 then
            return false
        end
        chime.bank = v
        local there, yes = try("AUDIO::_AUDIO_SOUNDBANK_CHECK_SOUND_EXISTS", "i32,u32->i32", v, cue)
        local how = buffer.create(80)
        if there and yes ~= 0 then
            local made, id = try("AUDIO::_AUDIO_SOUNDBANK_SOUND_CREATE", "i32,u32,sbuf->i32", v, cue, how)
            if made and id >= 0 then
                chime.sound = id
                if
                    try("AUDIO::_AUDIO_SOUNDBANK_SOUND_PREPARE", "i32->", id)
                    and try("AUDIO::_AUDIO_SOUNDBANK_SOUND_PLAY", "i32,sbuf->", id, how)
                then
                    return true
                end
            end
        end
        hush()
        return false
    end

    -- may pieces break off? A thing's own switches and those of every part fitted to it (VISE's frag_breaking.cpp; PS5 places from 0x6C1CF90, 0x3987ED0, 0x6C8F220, 0x80BAF47)
    local scales = {}
    local function frag_of(h)
        local at, id, kind = vm.entity(h)
        if not at then
            return nil
        end
        if kind == 2 or kind == 3 then -- cars and people: by their block of data (0x11450)
            local t = base + 0xE76F6F0 + bit32.band(bit32.rshift(id, 17), 31) * 0x238
            local n, b, index, blocks = u32(t + 0x14), vm.read(t + 0x61, 1), u64(t + 0x20), u64(t + 0x30)
            local k = if b then buffer.readu8(b, 0) else 255
            if n and n > 0 and n <= 4096 and k ~= 255 and index and blocks then
                local r = vm.read(index + (bit32.band(id, 0x1FFFF) * n + k) * 2, 2)
                local row, first, size =
                    if r then buffer.readu16(r, 0) else 0xFFFF, u64(blocks + k * 16), u32(blocks + k * 16 + 8)
                return if row ~= 0xFFFF and first and size then u64(first + row * size + 0x18) else nil
            end
        end
        local b = vm.read(at + 0xB0, 1)
        return if b and bit32.btest(buffer.readu8(b, 0), 0x10) then u64(at + 0x38) else nil
    end
    local function set_frag(f, may)
        local old, s = u32(f + 0x1A8), vm.read(f + 0x1C4, 4)
        if not old or not s then
            return false
        end
        local scale, was = buffer.readf32(s, 0), bit32.btest(old, 0x10)
        if not finite(scale) then
            return false
        end
        local want = scale
        if not may then
            if not was then
                scales[f] = if scale ~= 1 then scale else nil
            elseif not scales[f] and scale ~= 0 and scale ~= 1 then
                scales[f] = scale
            end
            want = 0
        else
            if was then
                want = scales[f] or 1
            end
            scales[f] = nil
        end
        local b, w = buffer.create(4), buffer.create(4)
        buffer.writeu32(b, 0, bit32.bor(bit32.band(old, bit32.bnot(0xF0)), 0xA0, if may then 0 else 0x50))
        buffer.writef32(w, 0, want)
        return vm.poke(f + 0x1A8, b) and vm.poke(f + 0x1C4, w)
    end
    own["VISE::_SET_ENTITY_CAN_BREAK"] = function(_, h, may)
        local f = frag_of(handle(h))
        if not f then
            return 0
        end
        local n = if set_frag(f, may == true) then 1 else 0
        local cache = u64(f + 0x160)
        local part = if cache then u64(cache + 0x488) else nil
        for _ = 1, 256 do
            if not part then
                break
            end
            local own_ = u64(part + 0x100)
            if own_ and set_frag(own_, may == true) then
                n += 1
            end
            part = u64(part + 0x478)
        end
        return n
    end

    own["VISE::_WEAPON_INFO_COUNT"] = function()
        local g = weapons()
        return if g then #g.list else 0
    end
    own["VISE::_WEAPON_INFO_HASH_AT"] = function(_, i)
        local g = weapons()
        local w = if g then g.list[i + 1] else nil
        return if w then w.hash else 0
    end
    local weapon = vise.weapon
    rawset(weapon, "is_available", function()
        return weapons() ~= nil
    end)
    rawset(weapon, "catalog", function()
        local g = weapons()
        return {
            available = g ~= nil,
            count = if g then #g.list else 0,
            capacity = if g then g.room else 0,
            weapons = if g then table.clone(g.list) else {},
        }
    end)
    rawset(weapon, "find", function(k)
        local g = weapons()
        local ok, h = pcall(hash, k)
        return if g and ok then g.by[h] else nil
    end)
    rawset(weapon, "default_ammo", function(k)
        local g = weapons()
        local ok, h = pcall(hash, k)
        if not g or not ok or not g.by[h] then
            return nil
        end
        local fine, v = try("WEAPON::_GET_DEFAULT_AMMO_TYPE_FOR_WEAPON", "u32->u32", h)
        return if fine and v ~= 0 then v else nil
    end)

    -- 5c. story and clothes ---------------------------------------------------------------------------------------------------------
    rawset(vise.story, "is_mission_active", mission)
    rawset(vise.gameui, "mission_flag", mission)
    rawset(vise.wardrobe, "has", function(item, ped)
        if ped == nil then
            local ok, p = try("PLAYER::PLAYER_PED_ID", "->h")
            ped = if ok then p else NONE
        end
        local ok, inv = try("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED", "h->i32", handle(ped))
        if not ok then
            return nil, "unavailable"
        end
        if inv == -1 then
            return nil, "this person has no inventory"
        end
        local fine, n =
            try("INVENTORY::_INVENTORY_GET_ITEM_QUANTITY_WITH_ITEMID", "i32,u32,b->u64", inv, hash(item, "item"), false)
        if not fine then
            return nil, "unavailable"
        end
        return tonumber(string.sub(n, 3), 16) > 0
    end)

    -- 3. notices, prompts, choices and pages, drawn by VISL -----------------------------------------------------------------------------
    local g, live, gid = vise.gameui, {}, 0
    local WHITE, SOFT, DARK, PINK =
        { 255, 255, 255, 1 }, { 215, 215, 225, 1 }, { 12, 12, 18, 0.82 }, { 255, 92, 160, 1 }
    local PICK = { { "DPAD_RIGHT", "right" }, { "DPAD_DOWN", "down" }, { "DPAD_LEFT", "left" }, { "DPAD_UP", "up" } }
    local PAGE = { { "A", "Cross" }, { "B", "Circle" }, { "X", "Square" }, { "Y", "Triangle" }, { "R1", "R1" } }
    local KIND = { tip = 1, toast = 2, banner = 3, big = 4, card = 5, choice = 7 }
    local function strings(t, max)
        if t == nil then
            return {}
        end
        if type(t) ~= "table" or #t > max then
            return nil
        end
        for _, v in t do
            if type(v) ~= "string" then
                return nil
            end
        end
        return table.clone(t)
    end
    local show
    local function put(e)
        if #live >= 32 then
            return false, "out_of_memory"
        end
        gid += 1
        e.id, e.from = gid, api.clock()
        table.insert(live, e)
        paint(show)
        return gid
    end
    local function find(id, what)
        for i, e in live do
            if e.id == id and e.what == what then
                return e, i
            end
        end
        return nil
    end
    local function drop(id, what)
        local _, i = find(id, what)
        if not i then
            return false, "not_found"
        end
        table.remove(live, i)
        return true
    end
    local function lines(D, text, x, y, size, c, wrap, align)
        if text and text ~= "" then
            local _, h = D.text(text, x, y, { size = size, color = c, wrap = wrap, align = align })
            return y + math.max(h or 0, size * 1.25)
        end
        return y
    end
    local function buttons(D, list, keys, x, y, align)
        for i, t in list do
            lines(D, "[" .. keys[i][2] .. "]  " .. t, x, y, 24, WHITE, 700, align)
            y += 34
        end
        return y
    end
    function show(D)
        if #live == 0 then
            return false
        end
        local W, now, tip, toast, low = D.width(), api.clock(), 60, 200, 980
        for i = #live, 1, -1 do
            local e = live[i]
            if e.till and now >= e.till then
                table.remove(live, i)
            end
        end
        for _, e in live do
            if e.what == "prompt" then
                low -= 40
                D.round_rect(W - 470, low - 6, 420, 36, 6, DARK)
                buttons(D, { e.text }, PICK, W - 70, low, "right")
            elseif e.what == "group" then
                low -= 34 * #e.list + 48
                D.round_rect(W - 470, low - 8, 420, 34 * #e.list + 48, 8, DARK)
                buttons(D, e.list, PICK, W - 450, lines(D, e.text, W - 450, low, 24, PINK, 390) + 4)
            elseif e.what == "page" then
                D.rect(0, 0, W, 1080, { 8, 8, 14, 0.9 })
                D.rect(W / 2 - 60, 318, 120, 4, PINK)
                lines(D, e.title, W / 2, 250, 52, WHITE, W * 0.7, "center")
                buttons(
                    D,
                    e.list,
                    PAGE,
                    W / 2,
                    math.max(lines(D, e.text, W / 2, 360, 30, SOFT, W * 0.6, "center") + 40, 700),
                    "center"
                )
            elseif e.kind == 3 or e.kind == 4 then
                lines(
                    D,
                    e.text,
                    W / 2,
                    lines(D, e.title, W / 2, 300, if e.kind == 4 then 84 else 60, PINK, W * 0.8, "center") + 6,
                    32,
                    WHITE,
                    W * 0.6,
                    "center"
                )
            else
                local right = e.kind == 2 or e.kind == 5
                local x, y = if right then W - 470 else 50, if right then toast else tip
                local tall = (e.tall or 60) + 20
                D.round_rect(x, y, 420, tall, 8, DARK)
                D.rect(x, y + 6, 4, tall - 12, PINK)
                local at = lines(D, e.text, x + 20, lines(D, e.title, x + 20, y + 10, 26, WHITE, 380), 22, SOFT, 380)
                at = buttons(D, e.list, PICK, x + 20, at + 4)
                e.tall = at - y - 10
                if right then
                    toast += tall + 12
                else
                    tip += tall + 12
                end
            end
        end
        return true
    end
    local function press(list, keys)
        for i in list do
            if vise.input.pad_just_pressed(keys[i][1]) then
                return i
            end
        end
        return 0
    end
    local function notice(kind, title, text, _, secs, answers)
        local list = strings(answers, 4)
        if not list then
            return false, "answers must be an array of at most 4 strings"
        end
        if not KIND[kind] and type(kind) ~= "number" then
            return false, "bad notice kind"
        end
        local k = KIND[kind] or kind
        secs = if finite(secs) and secs > 0 then math.min(secs, 600) elseif #list > 0 then 600 else 5
        return put({
            what = "notice",
            kind = k,
            title = title and tostring(title),
            text = text and tostring(text),
            list = list,
            till = api.clock() + secs * 1000,
        })
    end
    local function defg(k, fn)
        rawset(g, k, fn)
    end
    defg("available", function()
        return true
    end)
    defg("status", function()
        return "ready"
    end)
    defg("generation", function()
        return 1
    end)
    defg("notice", notice)
    defg("hud", notice)
    defg("cancel", function(id)
        return drop(id, "notice")
    end)
    defg("hud_poll", function(id)
        local e = find(id, "notice")
        if not e then
            return false, "not_found"
        end
        local n = press(e.list, PICK)
        if n > 0 then
            drop(id, "notice")
        end
        return n
    end)
    defg("prompt", function(text)
        return put({ what = "prompt", text = tostring(text) })
    end)
    defg("prompt_pressed", function(id)
        if not find(id, "prompt") then
            return false, "not_found"
        end
        return vise.input.pad_just_pressed("DPAD_RIGHT")
    end)
    defg("prompt_hide", function(id)
        return drop(id, "prompt")
    end)
    defg("group", function(head, choices)
        local list = strings(choices, 4)
        if not list or #list == 0 then
            return false, "choices must be an array of 1 to 4 strings"
        end
        return put({ what = "group", text = head and tostring(head), list = list })
    end)
    defg("group_poll", function(id)
        local e = find(id, "group")
        if not e then
            return false, "not_found"
        end
        local n = press(e.list, PICK)
        if n > 0 then
            drop(id, "group")
        end
        return n
    end)
    defg("group_close", function(id)
        return drop(id, "group")
    end)
    local function page_id(h)
        return tonumber(h) or tonumber(string.match(tostring(h), "^0[xX](%x+)$") or "", 16) or 0
    end
    defg("page", function(title, text, list)
        local b = strings(list, 5)
        if not b then
            return false, "buttons must be an array of at most 5 strings"
        end
        local id, why = put({ what = "page", title = tostring(title), text = tostring(text), list = b })
        if not id then
            return false, why
        end
        return string.format("0x%016X", id)
    end)
    defg("page_update", function(h, title, text, list)
        local e, b = find(page_id(h), "page"), strings(list, 5)
        if not e then
            return false, "not_found"
        end
        if not b then
            return false, "buttons must be an array of at most 5 strings"
        end
        if title ~= nil then
            e.title = tostring(title)
        end
        e.text = tostring(text)
        if list ~= nil then
            e.list = b
        end
        return true
    end)
    defg("page_poll", function(h)
        local e = find(page_id(h), "page")
        if not e then
            return false, "not_found"
        end
        return press(e.list, PAGE)
    end)
    defg("page_close", function(h)
        return drop(page_id(h), "page")
    end)
    -- the big parts are loaded when a mod first asks for something in them: a command by the start of its name, a table of the API by its path
    local PARTS = {
        { "lib/visl_deep", { "WEAPON_INFO" }, { "weapon.tuning", "weapon.ammo_catalog" } },
        {
            "lib/visl_phone",
            { "PHONE_", "SMS_", "SOCIAL_", "ADD_TEXT_MESSAGE" },
            { "gameui.phone", "gameui.phone_contact_add", "gameui.phone_contact_remove", "gameui.phone_contact_poll" },
        },
        {
            "lib/visl_look",
            {},
            {
                "gameui.map",
                "gameui.picture_rgba",
                "gameui.raster_frame",
                "gameui.visl_letters",
                "gameui.texture_set",
                "gameui.texture_set_release",
                "gameui.sprite_budget",
                "gameui.need_text",
                "gameui.glyph_atlas",
                "gameui.game_atlas",
                "gameui.picture_bind",
                "gameui.picture_release",
            },
        },
        {
            "lib/visl_cars",
            { "GET_VEHICLE_PART_COUNT", "GET_VEHICLE_PART_ID_AT", "GAME_MEMORY", "STORY_SAVE_WRITE_COUNT" },
            { "audio.engine_bind", "audio.engine_unbind", "vehicle", "vehicle_addons.list", "vehicle_addons.has",
                "vehicle_addons.bike_status", "vehicle_addons.request_bike", "vehicle_addons.release_bike" },
        },
        {
            "lib/visl_story",
            { "FLOW_" },
            {
                "story.run_flow",
                "story.flow_status",
                "story.flow_pass_node",
                "story.list_missions",
                "story.mission_state",
                "story.script_code",
                "story.mission_replay",
                "story.mission_put_back",
                "story.inspect_script",
                "story.inspect_type",
                "story.list_script_types",
                "story.launch_with_args",
                "story.launch_script_status",
                "story.flow_refresh",
                "story.flow_is_running",
                "story.flow_active_count",
                "story.flow_active_node",
            },
        },
        { "lib/visl_rows", {}, { "gameui.pause.row_add", "gameui.pause.row_remove" } },
        { "lib/visl_kits", { "VEHICLE_KIT_ADD" }, {} },
        {
            "lib/visl_guns",
            {},
            {
                "weapon.can_register",
                "weapon.register",
                "weapon.is_registered",
                "weapon.registered_count",
                "weapon.list_registered",
            },
        },
        { "lib/visl_save", {}, { "gameui.save_get", "gameui.save_set", "gameui.save_reset" } },
        {
            "lib/visl_radio",
            {},
            { "gameui.radio.station_add", "gameui.radio.station_remove", "gameui.radio.tile_set" },
        },
        {
            "lib/visl_shop",
            { "ITEM_", "STORE_ITEM_", "STORE_OPEN_", "STORE_RACKS_", "STORE_COUNTER_", "WARDROBE_" },
            {
                "shop.is_available",
                "shop.add_item",
                "shop.remove_item",
                "shop.clear",
                "shop.observed_count",
                "shop.observed_collections",
                "item.is_available",
                "item.is_registered",
                "item.list_registered",
                "item.register_wheel_item",
                "wardrobe.count",
                "wardrobe.get",
                "wardrobe.add",
                "modshop.clear",
                "modshop.get_part_status",
                "modshop.get_price",
                "modshop.has_part",
                "modshop.is_available",
                "modshop.list_registered",
                "modshop.list_shop_items",
                "modshop.register_part",
                "modshop.remove_part",
                "modshop.set_price",
                "modshop.stats",
                "modshop.status",
                "modshop.visl_tables",
            },
        },
    }
    local shared = {
        own = own,
        try = try,
        hash = hash,
        handle = handle,
        once = once,
        u32 = u32,
        u64 = u64,
        hub = hub,
        weapons = weapons,
        each = each,
        native = native,
    }
    local function bring(p)
        if p.done then
            return
        end
        p.done = true
        local more = api.load(p[1], api.env)
        if more then
            more()(s, vise, api, paint, shared)
        end
    end
    setmetatable(own, {
        __index = function(_, name)
            local n = string.match(tostring(name), "^VISE::_(.+)$")
            if n then
                for _, p in PARTS do
                    if not p.done then
                        for _, start in p[2] do
                            if string.sub(n, 1, #start) == start then
                                bring(p)
                                return rawget(own, name)
                            end
                        end
                    end
                end
            end
            return nil
        end,
    })
    if s.store and s.store["visl.items"] then
        for _, p in PARTS do
            if p[1] == "lib/visl_shop" then
                bring(p)
            end
        end
    end -- the mod's own items, before the save asks for them
    local waits = {} -- table of the API -> name in it -> part
    for _, p in PARTS do
        for _, path in p[3] do
            local a, b = string.match("." .. path, "^(.*)%.([%w_]+)$")
            waits[a] = waits[a] or {}
            waits[a][b] = p
        end
    end
    for path, names in waits do
        local at = vise
        for k in string.gmatch(path, "[^.]+") do
            at = at[k]
        end
        for k in names do
            rawset(at, k, nil)
        end
        local mt = getmetatable(at)
        local old = mt and mt.__index
        setmetatable(at, {
            __call = mt and mt.__call,
            __index = function(t, k)
                local p = names[k]
                if p and not p.done then
                    bring(p)
                    local v = rawget(t, k)
                    if v ~= nil then
                        return v
                    end
                end
                if type(old) == "function" then
                    return old(t, k)
                end
                return if old then old[k] else nil
            end,
        })
    end
end
