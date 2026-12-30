-- VISL: a mod's own Full Kit in the car workshops (VISE::_VEHICLE_KIT_ADD of VISE v1.2.0 by letilav0, MIT, vehicle_kits.cpp). Loaded by visl_world.
-- A kit is one row of the list of car parts (0x80 bytes, [CC65280]) and a place in the car's own list ([DCECDD8], +0x68 room, +0x6C count, +0x70 -> parts).
-- The row is a copy of a kit the shop sells for that car, with its own number, shops, parts and thing to buy. Everything new is in memory of the game's own
-- allocator, both lists are changed as longer copies; the game's own rows stay as they are. A kit stays until the game is closed, as in VISE.
return function(s, vise, api, paint, W)
    local vm, hub, own = api.vm, W.hub, W.own
    local u32, u64 = W.u32, W.u64
    local base = api.vm.base
    local PARTS, CARS, DB = 0xCC65280, 0xDCECDD8, 0xE67DAC0
    local KIT, CHILDREN = 0x9BBFB64C, 0x1B -- the slot "body_kit"; the piece of a part that lists other parts
    local SHOPS, MOST = 48, 256
    local M = hub.kits_made
    if not M then
        M = { by = {}, n = 0, at = 0 }
        hub.kits_made = M
    end -- number of the kit -> { key, car, buy, from, shops, parts, name, about, model }
    local function put64(b, at, v)
        buffer.writeu32(b, at, v % 4294967296)
        buffer.writeu32(b, at + 4, math.floor(v / 4294967296))
    end
    local function catalog(rva) -- { at, db, n, places } when it can be searched and added to
        local c, db = u64(base + rva), u64(base + DB)
        local h = if c and c ~= 0 and c % 8 == 0 then vm.read(c + 0x10, 0x18) else nil
        if not h or not db or db == 0 then
            return nil
        end
        local room, n, at = buffer.readu32(h, 0), buffer.readu32(h, 4), u64(c + 0x18)
        if
            buffer.readu8(h, 0x10) ~= 1
            or buffer.readu8(h, 0x11) == 1
            or n == 0
            or n > room
            or n >= 2 ^ 20
            or not at
            or at == 0
        then
            return nil
        end
        return { at = c, db = db, n = n, places = at }
    end
    local function find(c, key) -- the row with this number, if it counts
        local lo, hi = 0, c.n
        while lo < hi do
            local mid = (lo + hi) // 2
            local o = u32(c.places + mid * 4)
            local k = if o and o ~= 0 then u32(c.db + o + 0x1C) else nil
            if not k then
                return nil
            end
            if k == key then
                local b = vm.read(c.db + o + 0x19, 1)
                return if b and buffer.readu8(b, 0) == 1 then c.db + o else nil
            end
            if k < key then
                lo = mid + 1
            else
                hi = mid
            end
        end
        return nil
    end
    local function list_of(car) -- the car's own parts: where, how many
        local h = vm.read(car + 0x68, 8)
        local room, n, at =
            if h then buffer.readu32(h, 0) else 0, if h then buffer.readu32(h, 4) else 0, u64(car + 0x70)
        if n > room or n >= 4096 or (n > 0 and (not at or at == 0)) then
            return nil
        end
        return at or 0, n
    end
    local function each_of(at, n, f) -- f(i, part) until it says something
        for i = 0, n - 1, 512 do
            local m = math.min(512, n - i)
            local b = vm.read(at + i * 8, m * 8)
            if not b then
                return nil
            end
            for k = 0, m - 1 do
                local r = f(i + k, buffer.readu32(b, k * 8) + buffer.readu32(b, k * 8 + 4) * 2 ^ 32)
                if r ~= nil then
                    return r
                end
            end
        end
        return nil
    end
    local function children(part) -- of a part that has nothing but the list of its parts: the piece, its object
        local n, b = u32(part + 0x2C), vm.read(part + 0x70, 2)
        if n ~= 1 or not b or buffer.readu16(b, 0) ~= 0 then
            return nil
        end
        local pieces, kinds = u64(part + 0x30), u64(part + 0x50)
        if not pieces or not kinds or u32(kinds) ~= CHILDREN then
            return nil
        end
        local piece = u64(pieces)
        local o = if piece and piece ~= 0 then u64(piece + 0x10) else nil
        if not o or o == 0 or not u32(o + 0x14) then
            return nil
        end
        return piece, o
    end
    local function buys(part)
        local m = if part then u64(part + 0x10) else nil
        return if m and m ~= 0 then u32(m + 0x10) or 0 else 0
    end
    local function stock_kit(car, shop, but) -- a kit the shop sells for the car
        local at, n = list_of(car)
        if not at then
            return nil
        end
        return each_of(at, n, function(_, p)
            if p == 0 then
                return nil
            end
            local m = u64(p + 0x10)
            if not m or m == 0 or u32(m + 0xC) ~= KIT then
                return nil
            end
            local v, bits = vm.read(p + 0x19, 1), vm.read(m + 0x40 + shop // 8, 1)
            if
                not v
                or buffer.readu8(v, 0) ~= 1
                or u32(p + 0x1C) == but
                or not bits
                or not bit32.btest(buffer.readu8(bits, 0), bit32.lshift(1, shop % 8))
            then
                return nil
            end
            return if buys(p) ~= 0 and children(p) then p else nil
        end)
    end
    local function model_kit(car, e) -- the first shop's, if every shop has one
        local first = nil
        for _, shop in e.shops do
            local p = stock_kit(car, shop, e.key)
            if not p then
                return nil
            end
            first = first or p
        end
        return first
    end
    local function bits_of(e)
        local b = buffer.create(6)
        for _, shop in e.shops do
            buffer.writeu8(b, shop // 8, bit32.bor(buffer.readu8(b, shop // 8), bit32.lshift(1, shop % 8)))
        end
        return b
    end
    local function build(e, model, db) -- the row and all it points at, the last piece first
        local piece, object = children(model)
        local item, meta = vm.read(model, 0x80), vm.read(u64(model + 0x10) or 0, 0x48)
        local p, o = vm.read(piece, 0x40), vm.read(object, 0x20)
        if not item or not meta or not p or not o then
            return nil
        end
        local list = buffer.create(#e.parts * 4)
        for i, k in e.parts do
            buffer.writeu32(list, i * 4 - 4, k)
        end
        local at = vm.block(list)
        if not at then
            return nil
        end
        buffer.writeu32(o, 0x10, #e.parts)
        buffer.writeu32(o, 0x14, #e.parts)
        put64(o, 0x18, at)
        at = vm.block(o)
        if not at then
            return nil
        end
        put64(p, 0x10, at)
        at = vm.block(p)
        if not at then
            return nil
        end
        local two = buffer.create(16) -- the list of its one piece, and of that piece's kind
        put64(two, 0, at)
        buffer.writeu32(two, 8, CHILDREN)
        local twos = vm.block(two)
        buffer.writeu32(meta, 8, e.key)
        buffer.writeu32(meta, 0x10, e.buy)
        buffer.copy(meta, 0x40, bits_of(e))
        local record = vm.block(meta)
        if not twos or not record then
            return nil
        end
        put64(item, 0x10, record)
        buffer.writeu32(item, 0x1C, e.key)
        put64(item, 0x30, twos)
        put64(item, 0x50, twos + 8)
        local r = vm.block(item)
        return if r and r > db and r - db + 0x80 < 2 ^ 32 then r else nil
    end
    local function same(part, e)
        local _, o = children(part)
        if not o or u32(o + 0x14) ~= #e.parts then
            return false
        end
        local b, m = vm.read(u64(o + 0x18) or 0, #e.parts * 4), u64(part + 0x10)
        local bits = if m then vm.read(m + 0x40, 6) else nil
        if not b or not bits then
            return false
        end
        for i, k in e.parts do
            if buffer.readu32(b, i * 4 - 4) ~= k then
                return false
            end
        end
        return buffer.tostring(bits) == buffer.tostring(bits_of(e))
    end
    local function swap(at, room, n, first) -- a list { room u32, count u32, -> } gets another array: where, then how many
        local p, c = buffer.create(8), buffer.create(4)
        put64(p, 0, at)
        if not vm.poke(first + 8, p) then
            return false
        end
        buffer.writeu32(c, 0, n)
        local ok = vm.poke(first + 4, c)
        buffer.writeu32(c, 0, room)
        return ok and vm.poke(first, c)
    end
    local function enlist(car, part, old) -- into the car's list, in place of its old row where that is
        local at, n = list_of(car)
        if not at then
            return false
        end
        local there, was = nil, nil
        each_of(at, n, function(i, p)
            if p == part then
                there = i
                return true
            end
            if p == old then
                was = i
            end
            return nil
        end)
        if there then
            return true
        end
        local b = buffer.create(8)
        put64(b, 0, part)
        if was then
            return vm.poke(at + was * 8, b)
        end
        local all = buffer.create((n + 1) * 8)
        for i = 0, n - 1, 512 do
            local m = math.min(512, n - i)
            local x = vm.read(at + i * 8, m * 8)
            if not x then
                return false
            end
            buffer.copy(all, i * 8, x)
        end
        put64(all, n * 8, part)
        local mine = vm.block(all)
        return mine ~= nil and swap(mine, n + 1, n + 1, car + 0x68)
    end
    local function unlist(car, part) -- off the list of a car it is no longer for
        local at, n = list_of(car)
        if not at then
            return
        end
        local all, k = buffer.create(math.max(n, 1) * 8), 0
        each_of(at, n, function(_, p)
            if p ~= part then
                put64(all, k * 8, p)
                k += 1
            end
            return nil
        end)
        if k == n - 1 then
            local c, mine = buffer.create(4), if k > 0 then vm.block(all) else nil
            buffer.writeu32(c, 0, k)
            if not vm.poke(car + 0x6C, c) or k == 0 then
                return
            end -- fewer first
            if mine then
                swap(mine, n, k, car + 0x68)
            end
        end
    end
    -- puts whatever is missing of the kit into the lists -> 1 | why not
    local function put(e, before)
        local parts, cars = catalog(PARTS), catalog(CARS)
        if not parts or not cars then
            return -1
        end
        local car = find(cars, e.car)
        if not car or not list_of(car) then
            return -2
        end
        local old = find(parts, e.key)
        local mine = old
        if old then
            local b = buys(old)
            if b ~= e.buy and not (before and b == before.buy) then
                return -6
            end
        end
        if not old or buys(old) ~= e.buy or not same(old, e) then
            local model = model_kit(car, e)
            if not model then
                return -3
            end
            mine = build(e, model, parts.db)
            if not mine then
                return -5
            end
            local row = buffer.create(8)
            buffer.writeu32(row, 0, e.key)
            buffer.writeu32(row, 4, mine - parts.db)
            local ok, why = vm.places(parts.at, row)
            if not ok then
                W.once("the list of car parts was not changed: " .. tostring(why))
                return -5
            end
        end
        if not enlist(car, mine, old) then
            return -5
        end
        if old and before and before.car ~= e.car then
            local c = find(cars, before.car)
            if c then
                unlist(c, old)
            end
        end
        return 1
    end
    local waiting = nil
    local function wait(what, e)
        if waiting ~= what then
            waiting = what
            vise.log(string.format("VISE::_VEHICLE_KIT_ADD %08X: waiting for %s", e.key, what))
        end
        return -1
    end
    local function price(buy, from, e)
        local r = W.shop_price(buy, from)
        return if r == 1 then 1 elseif r == 2 or r == -1 then wait("the game's prices", e) else -8
    end

    local function add(e)
        local known = M.by[e.key]
        local parts, cars = catalog(PARTS), catalog(CARS)
        if not parts or not cars then
            return wait("the game's vehicle items", e)
        end
        local car = find(cars, e.car)
        if not car then
            return -2
        end
        local model = model_kit(car, e)
        if not model then
            return -3
        end
        e.from = buys(model)
        local there = find(parts, e.key)
        if not known and there and buys(there) ~= e.buy then
            return -6
        end
        local keep, out = {}, {}
        for _, k in e.parts do
            if k ~= e.key and not M.by[k] and find(parts, k) then
                table.insert(keep, k)
            else
                table.insert(out, k)
            end
        end
        e.parts = keep
        if #keep == 0 then
            return -4
        end
        if not known and M.n >= 1024 then
            return -5
        end
        local moved = known ~= nil and known.buy ~= e.buy
        local _ = own["VISE::_ITEM_INFO_ADD"] -- brings the part with the items and prices
        if not W.shop_item then
            return -7
        end
        local r = price(if not known or moved then e.from else e.buy, e.from, e)
        if r ~= 1 then
            return r
        end
        if not known or moved or known.name ~= e.name or known.about ~= e.about then
            local i = W.shop_item(e.buy, e.from, e.name, nil, e.about)
            if i == 0 and there then
                i = 1
                own["VISE::_TEXT_SET"]("", vise.joaat(string.format("vise_item_%08x", e.buy)), e.name)
            end -- from before VISL was started again
            if i == -1 or i == -2 then
                return wait("the game's item info", e)
            end
            if i ~= 1 then
                return -7
            end
        end
        r = price(e.buy, e.from, e)
        if r ~= 1 then
            return r
        end
        r = put(e, if moved then known else nil)
        if r ~= 1 then
            return r
        end
        for _, k in out do
            vise.log(
                string.format(
                    "VISE::_VEHICLE_KIT_ADD %08X: part %08X left out: the game has no such item, or it is an added kit",
                    e.key,
                    k
                )
            )
        end
        if not known then
            M.n += 1
        end
        M.by[e.key] = e
        vise.log(
            string.format(
                'VISE::_VEHICLE_KIT_ADD: %s "%s" (%08X) for %s: %d parts, shop types [%s]',
                if known then "changed" else "added",
                e.name,
                e.key,
                e.model,
                #keep,
                table.concat(e.shops, ", ")
            )
        )
        return 1
    end
    local function text(v, what)
        if type(v) == "buffer" then
            v = buffer.tostring(v)
        end
        v = if type(v) == "string" then string.match(v, "^[^%z]*") else nil
        if not v or #v > 255 or string.find(v, "%c") then
            error("VISE::_VEHICLE_KIT_ADD: bad " .. what, 0)
        end
        return v
    end
    local function numbers(b, n, most, what)
        if
            type(n) ~= "number"
            or n ~= math.floor(n)
            or n < 1
            or n > most
            or type(b) ~= "buffer"
            or buffer.len(b) < n * 4
        then
            error("VISE::_VEHICLE_KIT_ADD: bad " .. what, 0)
        end
        local r = {}
        for i = 0, n - 1 do
            table.insert(r, buffer.readu32(b, i * 4))
        end
        return r
    end
    own["VISE::_VEHICLE_KIT_ADD"] = function(_, key, model, shops, shop_n, name, about, parts, part_n)
        key = tonumber(key) or 0
        if key < 1 or key > 4294967295 or key ~= math.floor(key) then
            error("VISE::_VEHICLE_KIT_ADD: bad kit", 0)
        end
        local e = {
            key = key,
            model = text(model, "vehicle"),
            shops = numbers(shops, shop_n, SHOPS, "shop types"),
            name = text(name, "name"),
            about = if about == nil then "" else text(about, "description"),
            parts = numbers(parts, part_n, MOST, "parts"),
        }
        if e.model == "" or e.name == "" then
            error("VISE::_VEHICLE_KIT_ADD: no vehicle or no name", 0)
        end
        for _, k in e.shops do
            if k >= SHOPS then
                error("VISE::_VEHICLE_KIT_ADD: bad shop types", 0)
            end
        end
        e.car = vise.joaat(e.model .. "_base_spec")
        e.buy = vise.joaat(string.format("vise_kit_%08x_%08x_%u", key, e.car, e.shops[1]))
        if not vm.may(4) then
            return -1
        end
        local r = add(e)
        if r < -1 then
            vise.log(
                string.format('VISE::_VEHICLE_KIT_ADD: refused "%s" (%08X) for %s: result %d', e.name, key, e.model, r)
            )
        end
        return r
    end
    W.each(function() -- once a second: did the game read its lists anew?
        if M.n == 0 or api.clock() - M.at < 1000 then
            return
        end
        M.at = api.clock()
        local parts, cars = u64(base + PARTS), u64(base + CARS)
        local a, b, c =
            if parts then u64(parts + 0x18) else nil, if cars then u64(cars + 0x18) else nil, u64(base + 0xDCF0030)
        c = if c and c ~= 0 then u64(c + 0x30) else nil
        if a == M.a and b == M.b and c == M.c then
            return
        end
        local fine = true
        for _, e in M.by do
            local r = W.shop_price and W.shop_price(e.buy, e.from)
            if r == 1 then
                r = put(e)
            end
            if r ~= 1 then
                fine = false
                if not e.told then
                    e.told = true
                    vise.log(string.format("the kit %08X cannot be put back yet (%s)", e.key, tostring(r)))
                end
            else
                e.told = nil
            end
        end
        if fine then
            c = u64(base + 0xDCF0030)
            M.a, M.b, M.c = u64(parts + 0x18), u64(cars + 0x18), if c then u64(c + 0x30) else nil
        end
    end)
end
