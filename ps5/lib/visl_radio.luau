-- VISL: radio stations of mods (API of VISE v1.2.0 by letilav0, MIT; layout of the station list after its docs/ui/radio.md, which credits ViceRadio). Loaded by visl_world.
-- A station is a copy of an idle one with an empty player and no songs. It stands behind the game's own on the wheel, with its name and picture, and is silent: a mod plays its own sound.
return function(s, vise, api, paint, W)
    local vm, hub, base = api.vm, W.hub, W.base or api.vm.base
    local u32, u64 = W.u32, W.u64
    -- the wheel only takes words that live in the game's own text table, so a station borrows a text the PS5 never shows: a hidden station's name, four options for a mouse
    local WORDS = { 0x6C6E7C4A, 0x1CEB2258, 0xA3E80DA6, 0x28D06033, 0x7CE2D397 }
    local SIZE, SONGS, STEP, TOP = 0x670, 0x680, 0x900, #WORDS
    local R = hub.radio
    if not R then
        R = { list = {}, at = 0, seen = nil, since = 0, hash = {} }
        hub.radio = R
    end
    local function bad()
        return false, "invalid_arg"
    end
    local function u16(a)
        local b = vm.read(a, 2)
        return if b then buffer.readu16(b, 0) else nil
    end
    local function put64(b, at, v)
        buffer.writeu32(b, at, v % 4294967296)
        buffer.writeu32(b, at + 4, v // 4294967296)
    end
    local function get64(b, at)
        return buffer.readu32(b, at) + buffer.readu32(b, at + 4) * 4294967296
    end
    local function poke32(at, v)
        local b = buffer.create(4)
        buffer.writeu32(b, 0, v)
        return vm.poke(at, b)
    end
    local function poke64(at, v)
        local b = buffer.create(8)
        put64(b, 0, v)
        return vm.poke(at, b)
    end
    local function whole(at, b) -- 16 bytes at a time: the memory is ours and nobody looks at it yet
        for i = 0, buffer.len(b) - 1, 16 do
            local n = math.min(16, buffer.len(b) - i)
            local part = buffer.create(n)
            buffer.copy(part, 0, b, i, n)
            if not vm.poke(at + i, part) then
                return false
            end
        end
        return true
    end
    -- the station as the game's own constructor (0x44CE060) leaves it, the rest from an idle one
    local function build(e, list, wheel, now)
        local st, from
        local last, patch = 0, {} -- stations of another payload stay the last ones (its random button counts on it), and are never copied
        for i = 0, wheel - 1 do
            local as = u64(get64(list, i * 8) + 0x368)
            local hash = as and u32(as + 8)
            if hash == 0xFD094486 or hash == 0xF60CF1EA then
                patch[i] = true
            elseif hash and not R.hash[hash] then
                last = math.max(last, u32(as + 0xC) or 0)
            end
        end
        for i = 1, wheel - 1 do
            local a = get64(list, i * 8)
            if patch[i] or a >= R.mem and a < R.mem + TOP * STEP then
                continue
            end
            local b = if a ~= now and a ~= 0 then vm.read(a, SIZE) else nil
            if
                b
                and get64(b, 0) == a
                and get64(b, 0x18) == a + 0x20
                and get64(b, 0x198) == a + 0x1A0
                and get64(b, 0x270) == a + 0x278
            then
                st, from = b, get64(b, 0x368)
                break
            end
        end
        local songs = if from then vm.read(from, 0x3C) else nil
        if not songs or buffer.readu8(songs, 0) ~= 0x10 then
            return false
        end
        if last == 0 or last > 0x7FFFFFFF then
            return false
        end
        local at = e.at
        put64(st, 0, at)
        put64(st, 0x18, at + 0x20)
        put64(st, 0x198, at + 0x1A0)
        put64(st, 0x270, at + 0x278)
        put64(st, 0x368, at + SONGS)
        for _, z in
            {
                { 0x14, 4 },
                { 0x20, 0x100 },
                { 0x124, 12 },
                { 0x160, 0x30 },
                { 0x338, 12 },
                { 0x358, 0x10 },
                { 0x370, 0x38 },
                { 0x3EF, 0x612 - 0x3EF },
            }
        do
            buffer.fill(st, z[1], 0, z[2])
        end
        buffer.writeu32(st, 0x120, 10)
        buffer.fill(st, 0x168, 0xFF, 8)
        buffer.writeu32(st, 0x170, 0x7F)
        buffer.writeu32(st, 0x17C, 0x3E8)
        buffer.writeu32(st, 0x338, 0xFFFFFFFF)
        buffer.writeu32(st, 0x348, 0x7F)
        buffer.writeu32(st, 0x34C, 0)
        buffer.writeu32(st, 0x350, 0x7F)
        buffer.writeu32(st, 0x354, 0)
        buffer.writeu32(st, 0x3A8, 0)
        buffer.writeu32(st, 0x3AC, 0xBFF00000)
        local as = buffer.create(0x200)
        buffer.copy(as, 0, songs, 0, 0x3C)
        buffer.writeu32(as, 8, e.hash)
        buffer.writeu32(as, 0xC, last + 100 * e.slot)
        buffer.writeu32(as, 0x38, 0) -- no songs, no spoken parts
        return whole(at + SONGS, as) and whole(at, st)
    end
    -- name and picture: the game's table of them, longer by our rows
    local function named(obj)
        local at, n = u64(obj + 8), u16(obj + 0x10)
        if not at or at == 0 or not n or n < 10 or n > 200 then
            return false
        end
        local b = vm.read(at, n * 0x18)
        if not b then
            return false
        end
        local where, more = {}, {}
        for i = 0, n - 1 do
            where[buffer.readu32(b, i * 0x18)] = at + i * 0x18
        end
        for _, e in R.list do
            local row = buffer.create(0x18)
            buffer.writeu32(row, 0, e.hash)
            buffer.writeu32(row, 4, WORDS[e.slot])
            if e.set then
                buffer.writeu32(row, 8, tonumber(string.sub(e.set, 11), 16))
                buffer.writeu32(row, 12, tonumber(string.sub(e.set, 3, 10), 16))
            end -- one picture by its key, as in every row of the game: src/pict.h answers for it
            local old = where[e.hash]
            if old then
                if e.fresh then
                    local key = buffer.create(8)
                    buffer.copy(key, 0, row, 8, 8)
                    vm.poke(old + 8, key)
                end
            else
                table.insert(more, row)
            end
            e.fresh = nil
        end
        if #more == 0 then
            return true
        end
        local all = buffer.create((n + #more) * 0x18)
        buffer.copy(all, 0, b)
        for i, row in more do
            buffer.copy(all, (n + i - 1) * 0x18, row)
        end
        local mine = vm.block(all)
        return mine ~= nil and poke64(obj + 8, mine) and poke32(obj + 0x10, (n + #more) * 65537)
    end
    local function away(e, obj) -- off the wheel -> done? (not while it is the one that is on)
        local n = u32(obj + 0x840) or 0
        local list = if n >= 1 and n <= 255 then vm.read(obj + 0x40, n * 8) else nil
        if not list then
            return false
        end
        for i = 0, n - 1 do
            if get64(list, i * 8) == e.at then
                if u64(obj + 0xF68) == e.at then
                    return false
                end
                poke64(obj + 0x40 + i * 8, get64(list, (n - 1) * 8))
                poke32(obj + 0x840, n - 1)
                vm.poke(obj + 0x978, buffer.fromstring("\1"))
                return true
            end
        end
        return true
    end
    local function whole_key(key) -- "0x" and 16 digits
        if type(key) == "number" then
            return string.format("0x%08X%08X", key // 4294967296, key % 4294967296)
        end
        local t = string.sub(key, 3)
        return "0x" .. string.rep("0", 16 - #t) .. t
    end
    local function try_picture(e) -- a picture a script has just made is not with the game yet: asked for again each second
        local state = vm.pict(0)
        if state ~= 2 and vm.pict(4, e.want) then
            e.set, e.fresh, e.want = whole_key(e.want), true, nil
            return
        end
        e.tries += 1
        if state == 2 or e.tries > 20 then
            e.want = nil
            api.say(
                s,
                "radio: no picture for "
                    .. e.name
                    .. " ("
                    .. (if state == 2 then "not_supported" else "not_found")
                    .. ")"
            )
        end
    end
    local function look()
        if R.at > api.clock() then
            return
        end
        R.at = api.clock() + 1000
        local obj = u64(base + 0xDCEC6C0)
        if not obj or obj == 0 then
            R.seen = nil
            return
        end
        for i = #R.list, 1, -1 do
            local e = R.list[i]
            if e.gone and away(e, obj) then
                table.remove(R.list, i)
                vm.label(2, WORDS[e.slot])
            end
        end
        if #R.list == 0 then
            return
        end
        for _, e in R.list do
            if e.want and not e.gone then
                try_picture(e)
            end
        end
        local n, wheel = u32(obj + 0x840) or 0, u32(obj + 0x964) or 0
        if n < 100 or n > 240 or wheel < 5 or wheel > 100 or wheel > n then
            R.seen = nil
            return
        end
        if R.seen ~= obj then
            R.seen, R.since = obj, api.clock()
        end
        -- the list has to be there for a while. another payload waits for the untouched list before its own station goes in: it goes first
        local wait = if n == 141 and u32(base + 0x9ECA058) == 0xF2C8EDFE then 60000 else 5000
        if api.clock() - R.since < wait then
            return
        end
        local state = vm.quiet()
        if state ~= 1 then
            if state == 2 and not R.said then
                R.said = true
                api.say(s, "radio stations: this game's code is not as expected, none are added")
            end
            return
        end
        local list, now = vm.read(obj + 0x40, n * 8), u64(obj + 0xF68)
        if not list then
            return
        end
        local there = {}
        for i = 0, n - 1 do
            there[get64(list, i * 8)] = true
        end
        for _, e in R.list do
            if e.gone or there[e.at] then
                continue
            end
            if not vm.label(1, WORDS[e.slot], e.name) then
                continue
            end
            if not build(e, list, wheel, now) or not named(obj) then
                continue
            end
            if poke64(obj + 0x40 + n * 8, e.at) and poke32(obj + 0x840, n + 1) then
                vm.poke(obj + 0x978, buffer.fromstring("\1"))
                api.say(s, "radio: " .. e.name .. " is on the wheel")
            end
            return -- one a second: the game sorts its list in between
        end
        for _, e in R.list do
            if e.fresh then
                named(obj)
                break
            end
        end
    end
    W.each(look)
    local function picture(e, key)
        if type(key) == "number" then
            if key <= 0 or key ~= math.floor(key) then
                return bad()
            end
        elseif type(key) ~= "string" or not string.find(key, "^0[xX]%x+$") or #key > 18 then
            return bad()
        end
        e.want, e.tries = key, 0
        try_picture(e)
        return true
    end
    local function of(id)
        for _, e in R.list do
            if e.id == id and not e.gone and e.by[s] then
                return e
            end
        end
        return nil
    end
    local radio = vise.gameui.radio
    rawset(radio, "station_add", function(name, key)
        if type(name) ~= "string" then
            error("string expected", 2)
        end
        if name == "" or #name > 100 or string.find(name, "%c") or not utf8.len(name) then
            return false, "invalid_arg"
        end
        local e
        for _, q in R.list do
            if q.name == name then
                e = q
            end
        end
        if not e then
            local used = {}
            for _, q in R.list do
                used[q.slot] = true
            end
            local slot = 1
            while used[slot] do
                slot += 1
            end
            if slot > TOP then
                return false, "out_of_memory"
            end
            if not R.mem then
                local m = vm.block(buffer.create(TOP * STEP + 16))
                if not m then
                    return false, "out_of_memory"
                end
                R.mem = m + (16 - m % 16) % 16
            end
            vm.quiet(R.mem, TOP * STEP)
            e = {
                id = slot,
                slot = slot,
                name = name,
                hash = vise.joaat("visl radio " .. name),
                at = R.mem + (slot - 1) * STEP,
                by = {},
            }
            table.insert(R.list, e)
            R.hash[e.hash] = true
        end
        e.gone, e.by[s] = nil, true
        if key ~= nil and key ~= 0 and not e.set and not e.want then
            local ok, why = picture(e, key)
            if not ok then
                api.say(s, "radio: no picture for " .. name .. " (" .. tostring(why) .. ")")
            end
        end
        return e.id
    end)
    local function let_go(e)
        e.by[s] = nil
        if not next(e.by) then
            e.gone = true
            R.at = 0
        end
    end
    rawset(radio, "station_remove", function(id)
        local e = of(id)
        if not e then
            return false, "not_found"
        end
        let_go(e)
        return true
    end)
    rawset(radio, "tile_set", function(id, key)
        local e = of(id)
        if not e then
            return false, "not_found"
        end
        return picture(e, key)
    end)
    vise.on_unload(function()
        for _, e in table.clone(R.list) do
            if e.by[s] then
                let_go(e)
            end
        end
        look()
    end)
end
