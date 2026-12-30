-- VISL: the deeper VISE commands: weapon values, phone, map, shops, story (API of VISE v1.2.0 by letilav0, MIT). Loaded by visl_world.
return function(s, vise, api, paint, W)
    local vm, finite, own, base = api.vm, api.finite, W.own, api.vm.base
    local try, hash, handle, once, u32, u64, hub, weapons =
        W.try, W.hash, W.handle, W.once, W.u32, W.u64, W.hub, W.weapons
    local function u16(a)
        local b = vm.read(a, 2)
        return if b then buffer.readu16(b, 0) else nil
    end
    local function put(at, v)
        local b = buffer.create(4)
        buffer.writeu32(b, 0, v)
        return vm.poke(at, b)
    end
    local function whole(v, max)
        return type(v) == "number" and v >= 0 and v <= (max or 0xFFFFFFFF) and v == math.floor(v)
    end
    local W2 = {}

    -- 1. weapon values (VISE's weapon_tuning.cpp). What each value was is kept in hub.tune until nobody changes it any more -------------
    -- name, block, place in it, kind (0 number, 1 whole, 2 whole with sign), least, most, flags. Blocks: 0 weapon, 1 its data, 2 accuracy, 3 clip, 4 ammo, 5 ballistics, 6 range, 7 force
    local FIELDS = {
        { "damage", 4, 0x18, 0, 0, 100000, 2 },
        { "damage_falloff_range_scale", 0, -1, 0, 0.01, 100, 0 },
        { "clip_size", 3, 0x10, 2, 0, 10000, 2 },
        { "bullets_in_batch", 5, 0x4C, 1, 1, 64, 2 },
        { "max_penetrations", 5, 0x48, 1, 0, 32, 2 },
        { "batch_spread", 1, 0x130, 0, 0, 45, 0 },
        { "time_between_shots", 1, 0x170, 0, 0, 30, 0 },
        { "cooldown_time", 1, 0x174, 0, 0, 30, 0 },
        { "lock_on_range", 6, 0, 0, 0, 5000, 0 },
        { "lock_on_range_in_vehicle", 6, 4, 0, 0, 5000, 0 },
        { "weapon_range", 6, 0x10, 0, 0, 10000, 0 },
        { "vehicle_weapon_range", 6, 0x1C, 0, 0, 10000, 0 },
        { "accuracy_spread", 2, 0x24, 0, 0, 90, 2 },
        { "run_and_gun_accuracy_modifier", 2, 0x3C, 0, 0, 20, 2 },
        { "accuracy_falloff_range_start", 2, 0x74, 0, 0, 5000, 2 },
        { "accuracy_falloff_range_end", 2, 0x78, 0, 0, 5000, 2 },
        { "accuracy_falloff_min", 2, 0x7C, 0, 0, 10, 2 },
        { "recoil_accuracy_min", 2, 0x4C, 0, 0, 90, 2 },
        { "recoil_accuracy_max", 2, 0x50, 0, 0, 90, 2 },
        { "recoil_error_time", 2, 0x54, 0, 0, 60, 2 },
        { "recoil_recovery_rate", 2, 0x58, 0, 0, 100, 2 },
        { "recoil_accuracy_headshot_ai", 2, 0x60, 0, 0, 100, 2 },
        { "recoil_accuracy_headshot_player", 2, 0x64, 0, 0, 100, 2 },
        { "force", 7, 4, 0, 0, 100000, 0 },
        { "force_falloff_range_start", 7, 0x24, 0, 0, 5000, 0 },
        { "force_falloff_range_end", 7, 0x28, 0, 0, 5000, 0 },
        { "force_falloff_min", 7, 0x2C, 0, 0, 1, 0 },
        { "force_max_strength_mult", 7, 0x30, 0, 0, 10000, 0 },
        { "ammo_force_modifier", 4, 0x8C, 0, -1, 100, 2 },
        { "ballistics_force_modifier", 5, 0x24, 0, 0, 100, 2 },
        { "vehicle_impact_force", 1, 0x114, 0, 0, 100000, 0 },
        { "fire_type", 4, 0x1C, 1, 0, 4, 2 },
        { "weapon_flags", 1, 0x348, 1, 0, 0xFFFFFFFF, 1 },
    }
    local KIND = { [0] = "f32", "u32", "i32" }
    local names = {
        range = 11,
        spread = 13,
        pellets = 4,
        penetration = 5,
        fire_delay = 7,
        impulse = 24,
        recoil_accuracy_to_allow_headshot_ai = 22,
        recoil_accuracy_to_allow_headshot_player = 23,
        accuracyspread = 13,
        lockonrange = 9,
        batchspread = 6,
    }
    for i, f in FIELDS do
        names[f[1]] = i
    end
    hub.tune = hub.tune or { n = 0, reads = 0, writes = 0, restores = 0, faults = 0, slots = {} }
    local T = hub.tune
    local function field_of(k)
        if type(k) == "string" then
            return names[string.lower(k)]
        end
        return if whole(k, #FIELDS) and k > 0 then k else nil
    end
    local function info_of(h) -- the weapon in the game's list, looked at again every time
        local g = weapons()
        local at = if g then g.at[h] else nil
        return if at and u32(at + 0x1C) == h then u64(at + 0x28) else nil
    end
    local function place(h, i) -- where a value of a weapon is: address, or nil and why
        local f = FIELDS[i]
        if not weapons() then
            return nil, "unavailable"
        end
        local info = info_of(h)
        if not info then
            return nil, "not_found"
        end
        if f[3] < 0 then
            return nil, "not_supported"
        end -- its place on PS5 is not proven
        local block, spec = f[2], u64(info + 0x10)
        local slots = if (u16(info + 0x110) or 0) > 0 then u64(info + 0x108) else nil
        local slot = if slots then u64(slots) else nil
        local ammo = if slot then u64(slot + 0x10) else nil
        local at
        if block == 1 then
            at = spec
        elseif block == 2 then
            at = u64(info + 0x60)
        elseif block == 3 then
            local clip = u64(info + 0xE0)
            at = if clip and (u16(clip + 8) or 0) > 0 then u64(clip) else nil
        elseif block == 4 then
            at = ammo
        elseif block == 5 then
            local b = if slot then u64(slot + 0x30) else nil
            at = if b then u64(b + 0x10) else nil
        elseif block == 6 then
            at = (if ammo then u64(ammo + 0xE8) else nil) or (if spec then spec + 0x194 else nil)
        else
            at = (if ammo then u64(ammo + 0x100) else nil) or (if spec then spec + 0xD0 else nil)
        end
        if not at or at % 4 ~= 0 then
            return nil, "not_supported"
        end
        return at + f[3]
    end
    local tmp = buffer.create(4)
    local function value_of(kind, bits)
        buffer.writeu32(tmp, 0, bits)
        return if kind == 0 then buffer.readf32(tmp, 0) elseif kind == 2 then buffer.readi32(tmp, 0) else bits
    end
    local function encode(i, v, clamp)
        local f = FIELDS[i]
        if not finite(v) then
            return nil, "invalid_value"
        end
        if
            f[4] ~= 0
            and (
                v ~= math.floor(v)
                or v > 0xFFFFFFFF
                or (f[4] == 1 and v < 0)
                or math.abs(v) > 0xFFFFFFFF
                or (f[4] == 2 and (v < -0x80000000 or v > 0x7FFFFFFF))
            )
        then
            return nil, "invalid_value"
        end
        if v < f[5] or v > f[6] then
            if not clamp then
                return nil, "invalid_arg"
            end
            v = math.clamp(v, f[5], f[6])
        end
        if f[4] == 0 then
            buffer.writef32(tmp, 0, v)
        elseif f[4] == 2 then
            buffer.writei32(tmp, 0, v)
        else
            buffer.writeu32(tmp, 0, v)
        end
        return buffer.readu32(tmp, 0)
    end
    local function sane(i, bits) -- does what is there look like this value? A game that is not the one VISL knows is left alone
        local f, v = FIELDS[i], value_of(FIELDS[i][4], bits)
        return v == v and (i == #FIELDS or (v >= math.min(f[5], -1) and v <= f[6] * 10 + 1000))
    end
    local function peek(h, i)
        local at, why = place(h, i)
        if not at then
            return nil, why
        end
        local bits = u32(at)
        if not bits or not sane(i, bits) then
            T.faults += 1
            return nil, "unavailable"
        end
        T.reads += 1
        return bits, at
    end
    local function change(h, i, v, clamp)
        local bits, why = encode(i, v, clamp)
        if not bits then
            return false, why
        end
        local now, at = peek(h, i)
        if not now then
            return false, at
        end
        local key = h * 64 + i
        if not put(at, bits) then
            T.faults += 1
            return false, "unavailable"
        end
        T.writes += 1
        local r = T.slots[key]
        if not r then
            r = { h = h, i = i, was = now, by = {} }
            T.slots[key] = r
        end
        for k, o in r.by do
            if o.s == s then
                table.remove(r.by, k)
                break
            end
        end
        table.insert(r.by, { s = s, v = bits })
        return true
    end
    local function drop(key, r) -- this script lets a value go: the one before it, or the game's own, comes back
        for k, o in r.by do
            if o.s == s then
                local top = k == #r.by
                table.remove(r.by, k)
                if #r.by == 0 then
                    T.slots[key] = nil
                end
                if top then
                    local at = place(r.h, r.i)
                    if at and put(at, if #r.by == 0 then r.was else r.by[#r.by].v) then
                        T.restores += 1
                    end
                end
                return true
            end
        end
        return false
    end
    local function drop_all()
        local n = 0
        for key, r in table.clone(T.slots) do
            if drop(key, r) then
                n += 1
            end
        end
        return n
    end
    local function told(i)
        local f = FIELDS[i]
        return {
            field_id = i,
            scalar = KIND[f[4]],
            scalar_type = f[4],
            target_block = f[2],
            byte_offset = math.max(f[3], 0),
            flags = f[7],
            min_value = f[5],
            max_value = f[6],
            name = f[1],
        }
    end
    local function shown(i, bits)
        return { scalar = KIND[FIELDS[i][4]], scalar_type = FIELDS[i][4], value = value_of(FIELDS[i][4], bits) }
    end
    local function gun(v)
        local ok, h = pcall(hash, v)
        return if ok and h ~= 0 then h else nil
    end
    for k, fn in
        {
            is_available = function()
                return weapons() ~= nil
            end,
            list_fields = function()
                local r = {}
                for i in FIELDS do
                    r[i] = told(i)
                end
                return r
            end,
            find_field = function(k)
                local i = if type(k) == "string" then field_of(k) else nil
                return if i then told(i) else nil
            end,
            list_weapons = function()
                local g, r = weapons(), {}
                for i, w in if g then g.list else {} do
                    r[i] = w.hash
                end
                return r
            end,
            get_field = function(w, k)
                local h, i = gun(w), field_of(k)
                local bits = if h and i then peek(h, i) else nil
                return if bits then shown(i, bits) else nil
            end,
            get_original_field = function(w, k)
                local h, i = gun(w), field_of(k)
                if not h or not i then
                    return nil
                end
                local r = T.slots[h * 64 + i]
                local bits = if r then r.was else peek(h, i)
                return if bits then shown(i, bits) else nil
            end,
            set_field = function(w, k, v, clamp)
                local h, i = gun(w), field_of(k)
                if not h then
                    return false, "invalid_weapon"
                end
                if not i then
                    return false, "invalid_field"
                end
                if type(v) ~= "number" then
                    return false, "invalid_value"
                end
                if clamp ~= nil and type(clamp) ~= "boolean" then
                    return false, "invalid_flags"
                end
                local ok, why = change(h, i, v, clamp)
                if ok then
                    return true
                end
                return false, why
            end,
            reset_field = function(w, k)
                local h, i = gun(w), field_of(k)
                if not h then
                    return false, "invalid_weapon"
                end
                if not i then
                    return false, "invalid_field"
                end
                local r = T.slots[h * 64 + i]
                if not r or not drop(h * 64 + i, r) then
                    return false, "not_found"
                end
                return true
            end,
            clear = function()
                drop_all()
                return true
            end,
            stats = function()
                local g, n, slots, who, owners = weapons(), 0, 0, {}, 0
                for _, r in T.slots do
                    slots += 1
                    for _, o in r.by do
                        n += 1
                        if not who[o.s] then
                            who[o.s] = true
                            owners += 1
                        end
                    end
                end
                return {
                    available = g ~= nil,
                    weapons_discovered = if g then #g.list else 0,
                    active_overrides = n,
                    tracked_slots = slots,
                    active_owners = owners,
                    reads = T.reads,
                    writes = T.writes,
                    restores = T.restores,
                    faults = T.faults,
                }
            end,
        }
    do
        rawset(vise.weapon.tuning, k, fn)
    end
    -- the plain commands: a few fields by name, one record for everybody
    local J = vm.joaat
    local INFO = {
        [J("group_hash")] = { 0x2C },
        [J("carry_class")] = { 0x30, 1, 3 },
        [J("infinite_ammo_flag")] = { 0x208 },
        [J("weapon_flags")] = { 0x348 },
        [J("sublethal")] = { 0x362, 0, 1 },
    }
    local SUB, AMMO, COUNT = J("sublethal"), J("default_ammo"), J("ammo_slot_count")
    hub.gun_info = hub.gun_info or {}
    local G = hub.gun_info
    local function info_get(h, field)
        local info = info_of(h)
        if not info then
            return nil
        end
        if field == COUNT then
            return u16(info + 0x110)
        end
        if field == AMMO then
            if (u16(info + 0x110) or 0) == 0 then
                return 0
            end
            local slots = u64(info + 0x108)
            local slot = if slots then u64(slots) else nil
            local ammo = if slot then u64(slot + 0x28) else nil
            return if ammo then u32(ammo + 0x1C) else 0
        end
        local f, spec = INFO[field], u64(info + 0x10)
        if not f or not spec then
            return nil
        end
        if field == SUB then
            local b = vm.read(spec + f[1], 1)
            return if b then bit32.extract(buffer.readu8(b, 0), 5) else nil, spec + f[1]
        end
        return u32(spec + f[1]), spec + f[1]
    end
    local function info_put(field, at, v)
        if field ~= SUB then
            return put(at, v)
        end
        local b = vm.read(at, 1)
        if not b then
            return false
        end
        buffer.writeu8(b, 0, bit32.replace(buffer.readu8(b, 0), v, 5))
        return vm.poke(at, b)
    end
    local function info_reset(key)
        local r = G[key]
        if not r then
            return false
        end
        G[key] = nil
        local now, at = info_get(r.h, r.f)
        return now ~= nil and info_put(r.f, at, r.was) == true
    end
    own["VISE::_WEAPON_INFO_GET_U32"] = function(sig, h, field)
        local v = info_get(h, field)
        if string.find(sig, "%->%s*b") then
            return v ~= nil, v or 0
        end
        return v or 0
    end
    own["VISE::_WEAPON_INFO_SET_U32"] = function(_, h, field, v)
        local f = INFO[field]
        if not f or not whole(v) or (f[2] and (v < f[2] or v > f[3])) then
            return false
        end
        local now, at = info_get(h, field)
        if not now or not at then
            return false
        end
        local key = h * 2 ^ 20 + field % 2 ^ 20
        if not info_put(field, at, v) then
            return false
        end
        if not G[key] then
            G[key] = { h = h, f = field, was = now, s = s }
        end
        return true
    end
    own["VISE::_WEAPON_INFO_RESET"] = function(_, h, field)
        return info_reset(h * 2 ^ 20 + field % 2 ^ 20)
    end
    own["VISE::_WEAPON_INFO_RESET_ALL"] = function(_, h)
        local n = 0
        for key, r in table.clone(G) do
            if (h == 0 or r.h == h) and info_reset(key) then
                n += 1
            end
        end
        return n > 0
    end
    vise.on_unload(function()
        drop_all()
        for key, r in table.clone(G) do
            if r.s == s then
                info_reset(key)
            end
        end
    end)
    rawset(vise.weapon, "ammo_catalog", function() -- the game's list of ammunition; laid out as the weapon list
        local head, db = u64(base + 0xD827218), u64(base + 0xE67DAC0)
        local n, offs = if head then u32(head + 0x14) else nil, if head then u64(head + 0x18) else nil
        if not db or not offs or not n or n == 0 or n > 4096 then
            return { available = false, count = 0, capacity = 0, ammo = {} }
        end
        local r = {}
        for i = 0, n - 1 do
            local o = u32(offs + i * 4)
            local at = if o and o ~= 0 then db + o else nil
            local key, inner = if at then u32(at + 0x1C) else nil, if at then u64(at + 0x10) else nil
            if key and key ~= 0 then
                local b = if inner then vm.read(inner + 0x20, 1) else nil
                table.insert(r, { hash = key, kind = if b then buffer.readu8(b, 0) else nil })
            end
        end
        return { available = #r > 0, count = #r, capacity = u32(head + 0x10) or n, ammo = r }
    end)
    return W2
end
