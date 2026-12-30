-- VISL: items, prices, menu lists, clothes the player owns, the workshop's list (API of VISE v1.2.0 by letilav0, MIT; item and store natives by Clairikus). Loaded by visl_world.
return function(s, vise, api, paint, W)
    local vm, own, try, hub, base, once = api.vm, W.own, W.try, W.hub, W.base or api.vm.base, W.once
    local u32, u64 = W.u32, W.u64
    local MAX = 0xFFFFFFFF
    local function whole(v, max)
        return type(v) == "number" and v >= 0 and v <= (max or MAX) and v == math.floor(v)
    end
    local function low(v) -- VISE looks at the low 32 bits only
        if type(v) == "string" then
            local d = string.match(v, "^0[xX](%x+)$")
            v = if d then tonumber(string.sub(d, -8), 16) else tonumber(v)
        end
        return if type(v) == "number" and v == v and v >= 0 and v < 2 ^ 63 then math.floor(v) % 4294967296 else 0
    end
    local function u16(a)
        local b = vm.read(a, 2)
        return if b then buffer.readu16(b, 0) else nil
    end
    local function put64(b, at, v)
        buffer.writeu32(b, at, v % 4294967296)
        buffer.writeu32(b, at + 4, math.floor(v / 4294967296))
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
    local function block(b)
        return vm.block(b)
    end

    -- for the log: where the game keeps its big tables, and what the system says about that memory. Only reads
    rawset(vise.modshop, "visl_tables", function()
        local all, out = true, {}
        local function hex(a)
            return if a then string.format("%X", a) else "nothing"
        end
        for _, q in
            {
                { "items", 0xDCEDB10, 0x58 },
                { "prices", 0xDCF0030, 0x30 },
                { "shops", 0xDCEF3D0 },
                { "scripts", 0xD82F590 },
                { "missions", 0xC359120 },
                { "mission scripts", 0xC354778 },
            }
        do
            local a = u64(base + q[2])
            local line = q[1] .. ": " .. hex(a)
            if a and q[3] then
                line ..= " [" .. vm.why(a) .. "]"
                a = u64(a + q[3])
                line ..= " rows " .. hex(a)
            end
            local b = if a then vm.read(a, 48) else nil
            if a then
                line ..= " [" .. vm.why(a) .. "] "
            end
            if b then
                for i = 0, 47 do
                    line ..= string.format("%02x", buffer.readu8(b, i))
                end
            else
                all = false
            end
            table.insert(out, line)
        end
        return all, out
    end)

    -- 1. the game's sorted tables. All changes go in as rows of a changed copy (vm.table); what the game reads anew is put back once a second -------------
    local ITEM = { at = 0xDCEDB10, head = 0x58, row = 0x68 }
    local LOOK = { at = 0xDCEDB10, head = 0x110, row = 0x30 }
    local TINT = { at = 0xDCEDB10, head = 0xC8, row = 0x0C }
    local COST = { at = 0xDCF0030, head = 0x30, row = 0x28 }
    local GIVES = { at = 0xDCF0030, head = 0x18, row = 0x40 } -- what one gets for the price, and at which kind of sale
    local function table_of(t) -- where the pointer is, rows, how many | nil (not loaded)
        local m = u64(base + t.at)
        local head = if m and m ~= 0 then m + t.head else nil
        local rows, n = if head then u64(head) else nil, if head then u16(head + 8) else nil
        if not rows or rows == 0 or not n or n == 0 then
            return nil
        end
        return head, rows, n, m
    end
    local function find(t, key) -- the row's place | nil, and if the table is there
        local head, rows, n = table_of(t)
        if not head then
            return nil, false
        end
        local lo, hi = 0, n
        while lo < hi do
            local mid = (lo + hi) // 2
            local k = u32(rows + mid * t.row)
            if not k then
                return nil, false
            end
            if k < key then
                lo = mid + 1
            else
                hi = mid
            end
        end
        if lo < n and u32(rows + lo * t.row) == key then
            return rows + lo * t.row, true
        end
        return nil, true
    end
    local function insert(t, b)
        local head = table_of(t)
        if not head then
            return false
        end
        local ok, why = vm.table(head, t.row, b)
        if not ok then
            once(
                "the game's list at "
                    .. string.format("%X", t.at)
                    .. "+"
                    .. string.format("%X", t.head)
                    .. " was not changed: "
                    .. tostring(why)
            )
        end
        return ok
    end
    local function take(t, key)
        local b = buffer.create(t.row)
        buffer.writeu32(b, 0, key)
        local head = table_of(t)
        return head ~= nil and vm.table(head, t.row, b, true)
    end

    own["VISE::_ITEM_INFO_COUNT"] = function()
        local _, _, n = table_of(ITEM)
        return n or 0
    end
    own["VISE::_ITEM_INFO_FIND"] = function(_, item)
        local at = find(ITEM, low(item))
        return string.format("0x%016X", if at then at + 8 else 0)
    end
    own["VISE::_ITEM_INFO_HASH_AT"] = function(_, i)
        local _, rows, n = table_of(ITEM)
        return if rows and whole(i) and i < n then u32(rows + i * ITEM.row) or 0 else 0
    end

    -- the shops ask the game about every item (on the list, visible, unlocked, in stock, wearable); for these the core says yes (src/sell.h)
    local function tell()
        local all, b = {}, nil
        for id in hub.shop.items do
            table.insert(all, id)
        end
        b = buffer.create(#all * 8)
        for i, id in all do
            local e = hub.shop.shelf[id]
            buffer.writeu32(b, i * 8 - 8, id)
            buffer.writeu32(b, i * 8 - 4, if e and not e.hidden then 1 else 0)
        end
        return vm.own_items(b)
    end

    -- 2. an item of the mod's own: the record, looks and tint of a stock item under a new number ----------------------------------------------------------
    local S = hub.shop
    if not S then
        S = { items = {}, costs = {}, lists = {}, at = 0, parts = {}, order = {}, shelf = {} }
        hub.shop = S
    end
    local MANY = 512
    local NAMES = { [0x73186832] = true, [0x00DCA6E6] = true } -- its name, and its name in another place
    local MORE = 0x6BB4C3BC -- what the shop writes about it
    local BOX, SET = 0x7AFDA43C, "\x21\xab\x8d\xca\x57\x81\x06\x70" -- the picture in the shop's box: an entry of this kind, and the set most of them name
    local function looks_of(src, key, text, icon, desc, box) -- every list inside is a piece of its own, as the game wants when it empties the table
        local b = vm.read(src, LOOK.row)
        if not b then
            return nil
        end
        local old = buffer.readu32(b, 0)
        buffer.writeu32(b, 0, key)
        if buffer.readu32(b, 8) == old then
            buffer.writeu32(b, 8, key)
        end
        local n, labels = buffer.readu16(b, 0x18), u64(src + 0x10)
        local r, records = buffer.readu16(b, 0x28), u64(src + 0x20)
        if n > 64 or r > 64 then
            return nil
        end
        local extra = {} -- words the stock item has no place for
        if text or desc then
            local has = {}
            for i = 0, n - 1 do
                has[(if labels then u32(labels + i * 0x18) else nil) or 0] = true
            end
            if text and not has[0x73186832] then
                table.insert(extra, { 0x73186832, text })
            end
            if desc and not has[MORE] then
                table.insert(extra, { MORE, desc })
            end
        end
        if n + #extra > 0 then
            local l = buffer.create((n + #extra) * 0x18)
            if n > 0 then
                local all = if labels then vm.read(labels, n * 0x18) else nil
                if not all then
                    return nil
                end
                buffer.copy(l, 0, all)
            end
            for i = 0, n - 1 do
                local c, texts = buffer.readu16(l, i * 0x18 + 0x10), u64(labels + i * 0x18 + 8)
                if c > 64 then
                    return nil
                end
                local at = 0
                if c > 0 then
                    local w = if texts then vm.read(texts, c * 4) else nil
                    local kind = buffer.readu32(l, i * 0x18)
                    local put = if NAMES[kind] then text elseif kind == MORE then desc else nil
                    if w and put then
                        for k = 0, c - 1 do
                            buffer.writeu32(w, k * 4, put)
                        end
                    end
                    at = if w then block(w) else nil
                    if not at then
                        return nil
                    end
                end
                put64(l, i * 0x18 + 8, at)
                buffer.writeu16(l, i * 0x18 + 0x12, c)
            end
            for _, e in extra do
                local w = buffer.create(4)
                buffer.writeu32(w, 0, e[2])
                local at = block(w)
                if not at then
                    return nil
                end
                buffer.writeu32(l, n * 0x18, e[1])
                put64(l, n * 0x18 + 8, at)
                buffer.writeu32(l, n * 0x18 + 0x10, 0x00010001)
                n += 1
            end
            local at = block(l)
            if not at then
                return nil
            end
            put64(b, 0x10, at)
            buffer.writeu16(b, 0x18, n)
            buffer.writeu16(b, 0x1A, n)
        end
        if r > 0 or box then -- without one the box looks for a picture by the item's number, and a new number has none
            local d = if r == 0 then buffer.create(0) elseif records then vm.read(records, r * 0x18) else nil
            if d and box then
                local all, n = buffer.create((r + 1) * 0x18), 1
                buffer.writestring(all, 0, box)
                buffer.writestring(all, 8, SET)
                buffer.writeu32(all, 0x10, key)
                buffer.writeu32(all, 0x14, BOX)
                for i = 0, r - 1 do
                    if buffer.readu32(d, i * 0x18 + 0x14) ~= BOX then
                        buffer.copy(all, n * 0x18, d, i * 0x18, 0x18)
                        n += 1
                    end
                end
                d = buffer.create(n * 0x18)
                buffer.copy(d, 0, all, 0, n * 0x18)
                r = n
                buffer.writeu16(b, 0x28, r)
            end
            if d and icon then -- its own picture: every 64 bits that hold the stock item's picture get the new one
                icon.n = 0
                for i = 0, r * 3 - 1 do
                    if buffer.readstring(d, i * 8, 8) == icon.from then
                        buffer.writestring(d, i * 8, icon.to)
                        icon.n += 1
                    end
                end
            end
            local at = if d then block(d) else nil
            if not at then
                return nil
            end
            put64(b, 0x20, at)
            buffer.writeu16(b, 0x2A, r)
        end
        return b
    end
    local function add_item(key, e) -- 1 there now, -1 not loaded, -2 the stock item is unknown, 0 refused
        local at, loaded = find(ITEM, key)
        if at then
            return 1
        end
        if not loaded then
            return -1
        end
        local from = find(ITEM, e.from)
        local b = if from then vm.read(from, ITEM.row) else nil
        if not b then
            return -2
        end
        buffer.writeu32(b, 0, key)
        buffer.writeu32(b, 0x10, key)
        if e.kit and buffer.readu32(b, 0x30) ~= 0 then
            buffer.writeu32(b, 0x30, key)
        end
        local look = find(LOOK, e.from)
        if look and not find(LOOK, key) then
            local l = looks_of(look, key, e.text, e.icon, e.desc, e.box)
            if not l or not insert(LOOK, l) then
                return 0
            end
        end
        local tint = find(TINT, e.from)
        if tint and not find(TINT, key) then
            local t = vm.read(tint, TINT.row)
            if t then
                buffer.writeu32(t, 0, key)
                insert(TINT, t)
            end
        end
        return if insert(ITEM, b) then 1 else 0 -- last: from here on the game knows the item
    end
    own["VISE::_ITEM_INFO_ADD"] = function(_, item, from)
        item, from = low(item), low(from)
        if item == 0 or from == 0 then
            return 0
        end
        if find(ITEM, item) then
            return 1
        end
        local e = S.items[item]
        if not e then
            if S.n_items and S.n_items >= MANY then
                return 0
            end
            e = { from = from, kit = S.kits and S.kits[item] }
        end
        if add_item(item, e) ~= 1 then
            return 0
        end
        if not S.items[item] then
            S.items[item] = e
            S.n_items = (S.n_items or 0) + 1
            tell()
        end
        return 1
    end
    -- for the part with the weapons: a stock item under a new number, with a name and a picture of its own -> 1 there, below 1 not; the label of its name
    function W.shop_item(item, from, name, icon, about)
        local e = S.items[item]
        if not e then
            if find(ITEM, item) then
                return 0
            end -- the game's own
            if (S.n_items or 0) >= MANY then
                return 0
            end
            e = { from = from, icon = icon }
            if about and about ~= "" then
                e.desc = vise.joaat(string.format("vise_item_desc_%08x", item))
            end
            local r = add_item(item, e)
            if r ~= 1 then
                return r
            end
            S.items[item] = e
            S.n_items = (S.n_items or 0) + 1
        end
        if about then -- "" = what the stock item says
            local word = if about ~= "" then vise.joaat(string.format("vise_item_desc_%08x", item)) else nil
            if word and own["VISE::_TEXT_SET"]("", word, about) ~= 1 then
                return -4
            end
            if e.desc ~= word then
                e.desc = word
                local look = find(LOOK, e.from)
                local l = if look then looks_of(look, item, e.text, e.icon, word, e.box) else nil
                if l then
                    insert(LOOK, l)
                end
            end
        end
        if name and own["VISE::_ITEM_SET_NAME"]("", item, name) ~= 1 then
            return -4
        end
        return 1, e.text or 0, if e.icon then e.icon.n or 0 else 0
    end
    -- VISL's own: the picture in the shop's box for an item the mod has made; key = what vise.gameui.picture_rgba gives, or a picture of the game ("0x" and 16 digits) -> true | false, why
    rawset(vise.modshop, "item_picture", function(item, key)
        local e = S.items[low(item)]
        if not e then
            return false, "not_found"
        end
        if type(key) ~= "string" or not string.find(key, "^0[xX]%x+$") or #key > 18 then
            return false, "invalid_arg"
        end
        local t, b = string.sub(key, 3), buffer.create(8)
        t = string.rep("0", 16 - #t) .. t
        buffer.writeu32(b, 0, tonumber(string.sub(t, 9), 16) :: number)
        buffer.writeu32(b, 4, tonumber(string.sub(t, 1, 8), 16) :: number)
        e.box = buffer.tostring(b)
        vm.pict(0)
        local look = find(LOOK, e.from)
        local l = if look then looks_of(look, low(item), e.text, e.icon, e.desc, e.box) else nil
        if not l or not insert(LOOK, l) then
            return false, "unavailable"
        end
        return true
    end)
    own["VISE::_ITEM_SET_NAME"] = function(_, item, w) -- a name of its own; the game asks for it by a label only this item has
        item = low(item)
        local e = S.items[item]
        if not e then
            return -3
        end
        local text = vise.joaat(string.format("vise_item_%08x", item))
        if own["VISE::_TEXT_SET"]("", text, w) ~= 1 then
            return -4
        end
        e.text = text
        local row = find(LOOK, item)
        local labels, n = if row then u64(row + 0x10) else nil, if row then u16(row + 0x18) or 0 else 0
        for i = 0, math.min(n, 64) - 1 do
            local l = labels + i * 0x18
            if NAMES[u32(l) or 0] then
                local texts = u64(l + 8)
                for k = 0, math.min(u16(l + 0x10) or 0, 64) - 1 do
                    if u32(texts + k * 4) ~= text then
                        poke32(texts + k * 4, text)
                    end
                end
            end
        end
        return 1
    end
    own["VISE::_ITEM_OWN_KIT"] = function(_, item) -- it wears clothes of its own number, not the stock item's
        item = low(item)
        if item == 0 then
            return 0
        end
        S.kits = S.kits or {}
        S.kits[item] = true
        local e = S.items[item]
        local at = if e then find(ITEM, item) else nil
        if e then
            e.kit = true
        end
        if at and u32(at + 0x30) ~= 0 then
            poke32(at + 0x30, item)
        end
        return 1
    end
    own["VISE::_ITEM_INFO_PRELOAD"] = function(_, item, from) -- kept with the mod: the item is there again as soon as the mod starts
        item, from = low(item), low(from)
        if item == 0 then
            return -1
        end
        s.store["visl.items"] = s.store["visl.items"] or {}
        s.store["visl.items"][string.format("%08X", item)] = if from ~= 0 then from else nil
        s.dirty = true
        return 1
    end

    -- 3. prices ------------------------------------------------------------------------------------------------------------------------------------------
    local CASH = 0x7C407083
    local TOP = 10000000
    local function cash_only(row) -- its first way to pay asks for cash alone and nothing unlocked
        local v = if (u16(row + 0x20) or 0) > 0 then u64(row + 0x18) else nil
        if not v or u16(v + 0x18) ~= 1 or u16(v + 0x28) ~= 0 then
            return nil
        end
        local c = u64(v + 0x10)
        return if c and u32(c) == CASH then v else nil, c
    end
    -- A sale is "this price" and "these things". Without a row in the list of the things the game's check says 1AE73071, the menu "sold out" (0x56C7D40).
    -- The row every shop item of the game has: one of the item itself, at a shop's sale (E4DF46D5)
    local function gives(key)
        S.gives = S.gives or {}
        if find(GIVES, key) then
            return true
        end
        if not table_of(GIVES) then
            return false
        end
        local what, sale, r = buffer.create(0x18), buffer.create(8), buffer.create(GIVES.row)
        buffer.writeu32(what, 0, key)
        buffer.writeu32(what, 4, 0x00010001)
        buffer.writeu32(sale, 0, 0xE4DF46D5)
        local a, b = block(what), block(sale)
        if not a or not b then
            return false
        end
        buffer.writeu32(r, 0, key)
        buffer.writeu32(r, 8, key)
        put64(r, 0x20, a)
        buffer.writeu32(r, 0x28, 0x00010001)
        put64(r, 0x30, b)
        buffer.writeu32(r, 0x38, 0x00010001)
        if not insert(GIVES, r) then
            return false
        end
        S.gives[key] = a
        return true
    end
    local function ungive(key)
        local a, mine = S.gives and S.gives[key], find(GIVES, key)
        if a and mine and u64(mine + 0x20) == a then
            take(GIVES, key)
        end
        if S.gives then
            S.gives[key] = nil
        end
    end
    local function price(key, c) -- 1 done, 2 later, below 0 refused
        local head, rows, n = table_of(COST)
        if not head then
            return 2
        end
        if S.items[key] then
            gives(key)
        end
        local mine = find(COST, key)
        if mine and c.cash and u64(mine + 0x18) == c.way then
            if u32(c.cash + 4) ~= c.amount then
                poke32(c.cash + 4, c.amount)
            end
            return 1
        end
        local from = if c.from ~= 0 then find(COST, c.from) else nil
        local way = if from then cash_only(from) else nil
        if not way then
            for i = 0, math.min(n, 4096) - 1 do
                way = cash_only(rows + i * COST.row)
                if way then
                    from = rows + i * COST.row
                    break
                end
            end
        end
        if not way then
            return -4
        end
        local v, r, m = vm.read(way, 0x30), vm.read(from, COST.row), buffer.create(8)
        if not v or not r then
            return -3
        end
        buffer.writeu32(m, 0, CASH)
        buffer.writeu32(m, 4, c.amount)
        local cash = block(m)
        if not cash then
            return -5
        end
        put64(v, 0x10, cash)
        buffer.writeu32(v, 0x18, 0x00010001)
        buffer.fill(v, 0x20, 0, 0x10)
        local at = block(v)
        if not at then
            return -5
        end
        buffer.writeu32(r, 0, key)
        buffer.fill(r, 8, 0, 0x10)
        buffer.writeu32(r, 8, 0x0A522A90)
        buffer.writeu32(r, 0x10, key)
        put64(r, 0x18, at) -- +8, +10: as in every price row of the game buffer.writeu32(r, 0x20, 0x00010001)
        local was = if mine then vm.read(mine, COST.row) else nil
        if not insert(COST, r) then
            return -5
        end
        c.was, c.way, c.cash = was, at, cash
        return 1
    end
    -- the whole price of another item, every way to pay, with nothing to unlock. As VISE's copy_cost -> 1 there, 2 later, below 0 not
    function W.shop_price(key, from)
        local head = table_of(COST)
        if not head then
            return 2
        end
        if key == from or find(COST, key) then
            return if find(COST, key) then 1 else -4
        end
        local src = find(COST, from)
        local r = if src then vm.read(src, COST.row) else nil
        if not r then
            return -4
        end
        buffer.writeu32(r, 0, key)
        if buffer.readu32(r, 0x10) == from then
            buffer.writeu32(r, 0x10, key)
        end
        local n, at = buffer.readu16(r, 0x20), u64(src + 0x18)
        if n > 64 then
            return -5
        end
        if n > 0 then
            local v = if at then vm.read(at, n * 0x30) else nil
            if not v then
                return -5
            end
            for i = 0, n - 1 do
                local c, list = buffer.readu16(v, i * 0x30 + 0x18), u64(at + i * 0x30 + 0x10)
                if c > 64 then
                    return -5
                end
                local mine = 0
                if c > 0 then
                    local b = if list then vm.read(list, c * 8) else nil
                    mine = if b then block(b) else nil
                    if not mine then
                        return -5
                    end
                end
                put64(v, i * 0x30 + 0x10, mine)
                buffer.writeu16(v, i * 0x30 + 0x1A, c)
                buffer.fill(v, i * 0x30 + 0x20, 0, 0x10)
            end
            at = block(v)
            if not at then
                return -5
            end
            put64(r, 0x18, at)
        else
            put64(r, 0x18, 0)
        end
        buffer.writeu16(r, 0x22, n)
        if insert(COST, r) then
            gives(key)
            return 1
        end
        return -5
    end
    local function unprice(key, c)
        ungive(key)
        local mine = find(COST, key)
        if not mine or not c.way or u64(mine + 0x18) ~= c.way then
            return
        end
        if c.was then
            insert(COST, c.was)
        else
            take(COST, key)
        end
    end
    own["VISE::_ITEM_COST_SET"] = function(_, item, amount, from)
        item, amount = low(item), tonumber(amount)
        if item == 0 or not whole(amount, TOP) then
            return -1
        end
        local c = S.costs[item] or {}
        c.amount, c.from, c.set = amount, low(from), true
        local r = price(item, c)
        if r > 0 then
            S.costs[item] = c
        end
        return r
    end
    own["VISE::_ITEM_COST_CLEAR"] = function(_, item)
        item = low(item)
        if item == 0 then
            return -1
        end
        local c = S.costs[item]
        if not c or not c.set then
            return 0
        end
        c.set = nil
        if c.shelf then
            c.amount = c.shelf
            price(item, c)
            return 1
        end
        unprice(item, c)
        S.costs[item] = nil
        return 1
    end

    -- 4. the game's menu lists ---------------------------------------------------------------------------------------------------------------------------
    local function relist(head, b, n) -- a list's new contents: first where, then how many
        local at = block(b)
        return at ~= nil and poke64(head, at) and poke32(head + 8, n + n * 65536)
    end
    local function holds(head, item)
        local at, n = u64(head), u16(head + 8)
        local b = if at and n and n > 0 and n < 4096 then vm.read(at, n * 0x18) else nil
        if not b then
            return nil, nil, 0
        end
        for i = 0, n - 1 do
            if buffer.readu32(b, i * 0x18) == item then
                return i, b, n
            end
        end
        return nil, b, n
    end
    local function shut() -- the racks show their own lists again
        local o = S.open
        S.open = nil
        if not o then
            return
        end
        for _, l in o.lists do
            if u64(l.head) == l.mine then
                poke64(l.head, l.at)
                poke32(l.head + 8, l.n)
            end
        end
        for _, k in o.words do
            vm.label(2, k)
        end
    end
    local function place(head, item, after) -- after a stock item, or at the end
        shut()
        local has, b, n = holds(head, item)
        if has or (after and not b) then
            return false
        end
        local i, tag = n, 0xD3B360C4
        if after then
            i = holds(head, after)
            if not i then
                return false
            end
            tag = buffer.readu32(b, i * 0x18 + 4)
            i += 1
        elseif b then
            tag = buffer.readu32(b, 4)
        end
        local new = buffer.create((n + 1) * 0x18)
        if i > 0 then
            buffer.copy(new, 0, b, 0, i * 0x18)
        end
        buffer.writeu32(new, i * 0x18, item)
        buffer.writeu32(new, i * 0x18 + 4, tag)
        if i < n then
            buffer.copy(new, (i + 1) * 0x18, b, i * 0x18, (n - i) * 0x18)
        end
        return relist(head, new, n + 1)
    end
    local function unplace(item) -- out of every list that holds it
        shut()
        local heads = vm.sets(0, item)
        if not heads then
            return -1
        end
        local c = 0
        for _, head in heads do
            local i, b, n = holds(head, item)
            if i and n > 1 then
                local new = buffer.create((n - 1) * 0x18)
                buffer.copy(new, 0, b, 0, i * 0x18)
                buffer.copy(new, i * 0x18, b, (i + 1) * 0x18, (n - 1 - i) * 0x18)
                if relist(head, new, n - 1) then
                    c += 1
                end
            elseif i and poke32(head + 8, 0) then
                c += 1
            end
        end
        return c
    end
    local function like(item, from)
        local heads = vm.sets(0, from)
        if not heads then
            return -1
        end
        local c = 0
        for _, h in heads do
            if place(h, item, from) then
                c += 1
            end
        end
        return c
    end
    local function to_node(key, item)
        local nodes = vm.sets(1, key)
        if not nodes then
            return -1
        end
        local c = 0
        for _, at in nodes do
            if place(at + 0x28, item) then
                c += 1
            end
        end
        return c
    end
    local function section(parent, key, from, item)
        shut()
        local parents, sets = vm.sets(1, parent)
        if not parents then
            return -1
        end
        local there, seen = {}, {}
        local _, old = vm.sets(1, key)
        for _, set in old do
            there[set] = true
        end
        local c = 0
        for i, at in parents do
            if there[sets[i]] or seen[sets[i]] then
                continue
            end
            seen[sets[i]] = true -- the first such page of each set, as VISE
            local kids, n = u64(at + 0x18), u16(at + 0x20)
            if not kids or not n or n == 0 or n >= 4096 then
                continue
            end
            local list, page = vm.read(kids, n * 8), nil
            for k = 0, n - 1 do
                local p = u64(kids + k * 8)
                if p and u32(p) == from then
                    page = p
                    break
                end
            end
            local b = if page and list then vm.read(page, 0x38) else nil
            if not b then
                continue
            end
            local first = u64(page + 0x28)
            local e = buffer.create(0x18)
            buffer.writeu32(e, 0, item)
            buffer.writeu32(e, 4, if first and (u16(page + 0x30) or 0) > 0 then u32(first + 4) or 0 else 0)
            local ea = block(e)
            if not ea then
                continue
            end
            buffer.writeu32(b, 0, key)
            buffer.fill(b, 0x18, 0, 0xC)
            put64(b, 0x28, ea)
            buffer.writeu32(b, 0x30, 0x00010001)
            local pa = block(b)
            local new = buffer.create((n + 1) * 8)
            buffer.copy(new, 0, list, 0, n * 8)
            if pa then
                put64(new, n * 8, pa)
            end
            if pa and relist(at + 0x18, new, n + 1) then
                c += 1
            end
        end
        return c
    end
    local function remember(kind, item, ...) -- done again when the game reads its lists anew
        local k = table.concat({ kind, item, ... }, ":")
        if not S.lists[k] then
            S.lists[k] = { kind = kind, item = item, ... }
            table.insert(S.order, k)
        end
    end
    local DO = {
        like = like,
        node = function(item, key)
            return to_node(key, item)
        end,
        page = function(item, a, b, c)
            return section(a, b, c, item)
        end,
    }
    own["VISE::_ITEM_SET_ADD_LIKE"] = function(_, item, from)
        item, from = low(item), low(from)
        if item == 0 or from == 0 then
            return 0
        end
        remember("like", item, from)
        return like(item, from)
    end
    own["VISE::_ITEM_SET_ADD_TO_NODE"] = function(_, key, item)
        key, item = low(key), low(item)
        if item == 0 or key == 0 then
            return 0
        end
        remember("node", item, key)
        return to_node(key, item)
    end
    own["VISE::_ITEM_SET_ADD_SECTION"] = function(_, parent, key, from, item)
        parent, key, from, item = low(parent), low(key), low(from), low(item)
        if parent == 0 or key == 0 or from == 0 or item == 0 then
            return 0
        end
        remember("page", item, parent, key, from)
        return section(parent, key, from, item)
    end

    -- 5. the store: a price, and in or out of the lists ----------------------------------------------------------------------------------------------------
    own["VISE::_STORE_ITEM_ADD"] = function(_, item, amount, from)
        item, amount = low(item), tonumber(amount)
        if item == 0 or not whole(amount, TOP) or not S.items[item] then
            return -1
        end
        local c = S.costs[item] or { from = low(from) }
        c.shelf = amount
        if not c.set then
            c.amount = amount
            c.from = low(from)
        end
        local r = price(item, c)
        if r > 0 then
            S.costs[item] = c
            S.shelf[item] = S.shelf[item] or {}
            tell()
        end
        return r
    end
    own["VISE::_STORE_ITEM_SHOW"] = function(_, item, on)
        item = low(item)
        local e = S.shelf[item]
        if not e then
            return 0
        end
        if low(on) == 0 then
            e.hidden = true
            unplace(item)
        elseif e.hidden then
            e.hidden = nil
            for _, k in S.order do
                local l = S.lists[k]
                if l and l.item == item then
                    DO[l.kind](item, table.unpack(l))
                end
            end
        end
        tell()
        return 1
    end
    -- a section of the store on every rack for a while. VISE adds the section's items to the racks' lists and answers "not here" for all others while it
    -- runs; here the racks get a list of only the section's items and their own back afterwards, which shows the same.
    own["VISE::_STORE_OPEN_SECTION"] = function(_, key, seconds)
        key, seconds = low(key), tonumber(seconds) or 0
        shut()
        if key == 0 or seconds <= 0 then
            return 0
        end
        local roots = vm.sets(1, 0x44C6B5A1)
        if not roots then
            return -1
        end
        local ITEM_TAG, o = 0xD3B360C4, { lists = {}, words = {}, till = api.clock() + math.min(seconds, 900) * 1000 }
        local title = vm.label(0, key)
        for _, root in roots do
            local kids, n = u64(root + 0x18), u16(root + 0x20)
            if not kids or not n or n == 0 or n >= 4096 then
                continue
            end
            local pages, from = {}, nil
            for k = 0, n - 1 do
                local p = u64(kids + k * 8)
                if p then
                    table.insert(pages, p)
                    if not from and u32(p) == key then
                        from = p
                    end
                end
            end
            local at, m = if from then u64(from + 0x28) else nil, if from then u16(from + 0x30) else nil
            local b = if at and m and m > 0 and m < 4096 then vm.read(at, m * 0x18) else nil
            if not b then
                continue
            end
            local items, seen = {}, {}
            for i = 0, m - 1 do
                local id = buffer.readu32(b, i * 0x18)
                local e = S.shelf[id]
                if e and not e.hidden and not seen[id] and #items < 256 then
                    seen[id] = true
                    table.insert(items, id)
                end
            end
            if #items == 0 then
                continue
            end
            local list = buffer.create(#items * 0x18)
            for i, id in items do
                buffer.writeu32(list, i * 0x18 - 0x18, id)
                buffer.writeu32(list, i * 0x18 - 0x14, ITEM_TAG)
            end
            local mine = block(list)
            if not mine then
                continue
            end
            for _, p in pages do
                local first, many, head = u64(p + 0x28), u32(p + 0x30), p + 0x28
                local id = u32(p)
                if
                    not id
                    or id == 0
                    or (u16(p + 0x20) or 1) ~= 0
                    or not first
                    or not many
                    or many % 65536 == 0
                    or u32(first + 4) ~= ITEM_TAG
                then
                    continue
                end
                if p ~= from then
                    if not (poke64(head, mine) and poke32(head + 8, #items * 65537)) then
                        poke64(head, first)
                        poke32(head + 8, many)
                        continue
                    end
                    table.insert(o.lists, { head = head, at = first, n = many, mine = mine, key = id })
                    if title and not table.find(o.words, id) and vm.label(1, id, title) then
                        table.insert(o.words, id)
                    end
                end
                o.count = (o.count or 0) + 1
            end
        end
        if not o.count then
            return -3
        end
        S.open = o
        return o.count
    end
    W.each(function()
        if S.open and api.clock() > S.open.till then
            shut()
        end
    end)
    vise.on_unload(shut)
    -- the shelves of the store the player is in, and opening the running section from the counter (native_counter.cpp)
    local function shelves()
        local state, b = vm.racks()
        if state ~= 1 then
            return nil
        end
        local out = {}
        for i = 0, buffer.len(b) - 24, 24 do
            table.insert(
                out,
                {
                    x = buffer.readf32(b, i + 8),
                    y = buffer.readf32(b, i + 12),
                    z = buffer.readf32(b, i + 16),
                    words = buffer.readu32(b, i + 20),
                    at = i + 8,
                    from = b,
                }
            )
        end
        return out
    end
    own["VISE::_STORE_RACKS_WATCH"] = function()
        local r = shelves()
        return if r then #r else -1
    end
    own["VISE::_STORE_COUNTER_OPEN"] = function(_, x, y, z, reach, wanted)
        x, y, z, reach, wanted =
            tonumber(x) or 0 / 0, tonumber(y) or 0 / 0, tonumber(z) or 0 / 0, tonumber(reach) or 0, low(wanted)
        local list = shelves()
        if not list then
            return -1
        end
        if x ~= x or y ~= y or z ~= z or reach ~= reach or reach < 0 or reach == math.huge then
            return -1
        end
        if reach == 0 then
            reach = 15
        end
        local near = {}
        for _, r in list do
            r.d = math.sqrt((r.x - x) ^ 2 + (r.y - y) ^ 2 + (r.z - z) ^ 2)
            if r.d <= reach and (wanted == 0 or r.words == wanted) then
                table.insert(near, r)
            end
        end
        if #near == 0 then
            return 0
        end
        table.sort(near, function(a, b)
            return a.d < b.d
        end)
        for _, r in near do
            local hit = S.open ~= nil and r.words == 0
            if S.open then
                for _, l in S.open.lists do
                    if l.key == r.words then
                        hit = true
                        break
                    end
                end
            end
            if hit then
                local b = buffer.create(12)
                buffer.copy(b, 0, r.from, r.at, 12)
                return if vm.racks(b) then 1 else -2
            end
        end
        return -4
    end
    own["VISE::_STORE_ITEM_INFO"] = function(_, item)
        item = low(item)
        if not S.shelf[item] then
            return -1
        end
        local row = find(COST, item)
        local _, cash = if row then cash_only(row) else nil
        vise.log(
            string.format(
                "item %08X: $%d, price row %s",
                item,
                S.costs[item].amount,
                if cash then "there ($" .. (u32(cash + 4) or 0) .. ")" elseif row then "the game's own" else "missing"
            )
        )
        return 0
    end

    -- once a second: did the game read a table anew? -----------------------------------------------------------------------------------------------------
    W.each(function()
        if api.clock() - S.at < 1000 or (not next(S.items) and not next(S.costs) and #S.order == 0) then
            return
        end
        S.at = api.clock()
        local _, irows = table_of(ITEM)
        if irows and irows ~= S.irows then
            for k, e in S.items do
                add_item(k, e)
            end
            _, irows = table_of(ITEM)
            S.irows = irows
        end
        local _, crows = table_of(COST)
        local _, grows = table_of(GIVES)
        if grows and grows ~= S.grows then
            for k in S.gives or {} do
                gives(k)
            end
            _, grows = table_of(GIVES)
            S.grows = grows
        end
        if crows and crows ~= S.crows then
            for k, c in S.costs do
                price(k, c)
            end
            _, crows = table_of(COST)
            S.crows = crows
        end
        local db = u64(base + 0xDCEF3D0)
        local sets = if db and db ~= 0 then u64(db + 0x10) else nil
        if sets and S.sets and sets ~= S.sets then
            for _, k in S.order do
                local l = S.lists[k]
                if l and not (S.shelf[l.item] and S.shelf[l.item].hidden) then
                    DO[l.kind](l.item, table.unpack(l))
                end
            end
        end
        S.sets = sets or S.sets
    end)
    for k, from in (s.store["visl.items"] or {}) do
        own["VISE::_ITEM_INFO_ADD"]("", tonumber(k, 16), from)
    end

    -- 6. what the player owns: clothes are the items that carry a set of clothes ------------------------------------------------------------------------------
    local NONE = string.rep("\0", 16)
    local function player(ped) -- the number the game knows a person by; nothing or 0 = the player
        if type(ped) == "number" or ped == nil then
            ped = nil
        end
        if not ped then
            local ok, h = try("PLAYER::PLAYER_PED_ID", "->h")
            ped = if ok then h else NONE
        end
        if ped == NONE then
            return nil
        end
        local at, id = vm.entity(ped)
        return if at then id else nil
    end
    local function row_of(item)
        return find(ITEM, item)
    end
    local function clothes(ped)
        local id = player(ped)
        local all = if id then vm.items(id) else nil
        local r = {}
        for _, item in all or {} do
            local row = row_of(item)
            if row and (u32(row + 0x30) or 0) ~= 0 then
                table.insert(r, item)
            end
        end
        return r, id
    end
    local function owner(sig, ...) -- a handle, or a number (0 = the player), comes first
        local a = { ... }
        return if type(a[1]) == "string" and #a[1] == 16 then a[1] else nil, table.unpack(a, 2)
    end
    local function wear(ped, item) -- given the way the game itself books an item
        if item == 0 then
            return false
        end
        local r, id = clothes(ped)
        if not id then
            return false
        end
        if table.find(r, item) then
            return true
        end
        if not row_of(item) then
            return false
        end
        if S.tick ~= vm.ticks() then
            S.tick, S.gave = vm.ticks(), 0
        end
        if S.gave >= 6 then
            return false
        end -- six a frame, as VISE
        S.gave += 1
        return vm.give(id, item)
    end
    own["VISE::_WARDROBE_ITEM_COUNT"] = function(sig, ...)
        return #clothes((owner(sig, ...)))
    end
    own["VISE::_WARDROBE_GET_ITEM"] = function(sig, ...)
        local p, i = owner(sig, ...)
        return clothes(p)[(tonumber(i) or -1) + 1] or 0
    end
    own["VISE::_WARDROBE_HAS_ITEM"] = function(sig, ...)
        local p, item = owner(sig, ...)
        return item ~= 0 and table.find(clothes(p), item) ~= nil
    end
    own["VISE::_WARDROBE_ADD_ITEM"] = function(sig, ...)
        local p, item = owner(sig, ...)
        return wear(p, low(item))
    end
    own["VISE::_WARDROBE_SLOT_OF"] = function(_, item) -- the kind of clothes it is; the PS5 finds the place from it
        local row = row_of(low(item))
        return if row and (u32(row + 0x30) or 0) ~= 0 then u32(row + 0x14) or 0 else 0
    end
    own["VISE::_WARDROBE_GRANT"] = function(_, item, slot)
        item = low(item)
        if low(slot) == 0 then
            return -7
        end
        if not S.items[item] then
            return -3
        end
        local r, id = clothes()
        if not id then
            return -2
        end
        if table.find(r, item) then
            return 1
        end
        return if wear(nil, item) then 0 else -5
    end
    own["VISE::_WARDROBE_GRANT_V"] = function(_, item, slot, mode)
        return own["VISE::_WARDROBE_GRANT"]("", item, slot, mode)
    end

    -- a mod's item is bought: the shop's script asks the game to do it. When he still has not got it 1.5 s later, it is paid and handed over here, the way VISE's own shop library does it --------
    local WALLET = 0x96F2DE61
    W.each(function()
        if S.paid_at == vm.ticks() or not next(S.shelf) then
            return
        end -- one script does it for all
        S.paid_at = vm.ticks()
        local b = vm.own_pays(S.paid or 0)
        for o = 0, buffer.len(b) - 0x118, 0x118 do
            local kind, item, r = buffer.readu32(b, o + 4), buffer.readu32(b, o + 8), buffer.readu32(b, o + 16)
            S.paid = buffer.readu32(b, o)
            S.pay_told = (S.pay_told or 0) + 1
            if S.pay_told <= 40 then
                local t = {}
                for i = 0, 0x3C do
                    table.insert(t, string.format("%08X", buffer.readu32(b, o + 24 + i * 4)))
                end
                vise.log(
                    string.format(
                        "shop: %s, item %08X, answer %08X | %s",
                        if kind == 9 then "may it be bought" else "BUY",
                        item,
                        r,
                        table.concat(t, " ")
                    )
                )
            end
            if kind == 9 then
                S.pay_ask = { item, api.clock(), r }
            else
                if item == 0 and S.pay_ask and api.clock() - S.pay_ask[2] < 300 then
                    item = S.pay_ask[1]
                end
                if S.shelf[item] and not S.pay_wait then
                    S.pay_wait = { item, api.clock() + 1500 }
                end
            end
        end
        local w = S.pay_wait
        if not w or api.clock() < w[2] then
            return
        end
        S.pay_wait = nil
        local item, _, id = w[1], clothes()
        if not id or not S.shelf[item] then
            return
        end
        if table.find((clothes()), item) then
            vise.log(string.format("shop: %08X is his, the game did it", item))
            return
        end
        local cost = math.max(0, S.costs[item] and tonumber(S.costs[item].amount) or 0)
        local ok, have = pcall(own["VISE::_ADD_CASH"], "", WALLET, 0)
        if cost > 0 and (not ok or type(have) ~= "number" or have < cost) then
            vise.log("shop: not enough money for it")
            return
        end
        if not vm.give(id, item) then
            vise.log(string.format("shop: %08X could not be handed over, nothing was paid", item))
            return
        end
        if cost > 0 then
            own["VISE::_ADD_CASH"]("", WALLET, -cost)
        end
        vise.log(string.format("shop: %08X handed over for $%d", item, cost))
    end)

    local wardrobe = vise.wardrobe
    local BAD = "ped must be a u32, a hex string, or a 16-byte handle"
    local function person(p)
        if p == nil or whole(p) then
            return true, nil
        end
        if type(p) == "string" then
            if #p == 16 then
                return true, p
            end
            local d = string.match(p, "^0[xX](%x+)$")
            if d and tonumber(d, 16) <= MAX then
                return true, nil
            end
        end
        return false
    end
    rawset(wardrobe, "count", function(p)
        local ok, h = person(p)
        if not ok then
            return nil, BAD
        end
        return #clothes(h)
    end)
    rawset(wardrobe, "get", function(...)
        local n = select("#", ...)
        if n == 0 then
            return nil, "expected an item index"
        end
        local p, i = ...
        if n < 2 then
            p, i = nil, p
        end
        local ok, h = person(p)
        if not ok then
            return nil, BAD
        end
        if type(i) ~= "number" then
            error("number expected", 2)
        end
        if not whole(i) then
            return nil, "expected a uint32 item index"
        end
        return clothes(h)[i + 1] or 0
    end)
    rawset(wardrobe, "add", function(item, slot, p)
        if type(item) ~= "number" then
            error("number expected", 2)
        end
        if not whole(item) then
            return nil, "expected a uint32 item hash"
        end
        if slot ~= nil and not whole(slot) then
            return nil, "expected a uint32 slot hash"
        end
        local ok, h = person(p)
        if not ok then
            return nil, BAD
        end
        return wear(h, item)
    end)

    -- a mod's own item for the wheel: a stock item's record, looks, tint and price row under a new number. Its picture and name stay the stock item's --------------------
    local wheel = vise.item
    S.wheel = S.wheel or {}
    local function known(id)
        for _, e in S.wheel do
            if e.item_id == id then
                return e
            end
        end
        return nil
    end
    local function id_of(v)
        if whole(v) and v ~= 0 then
            return v
        end
        if type(v) == "string" and v ~= "" then
            return vise.joaat(v)
        end
        return nil
    end
    rawset(wheel, "is_available", function()
        return true
    end)
    rawset(wheel, "is_registered", function(v)
        local id = id_of(v)
        return id ~= nil and known(id) ~= nil
    end)
    rawset(wheel, "list_registered", function()
        local r = {}
        for _, e in S.wheel do
            table.insert(r, table.clone(e))
        end
        return r
    end)
    rawset(wheel, "register_wheel_item", function(o)
        if type(o) ~= "table" then
            return false, "options must be a table"
        end
        local id = id_of(o.item_id)
        if not id then
            return false, "invalid item_id"
        end
        local e = { item_id = id, template_id = 0xA6023444, icon_hash = 0, model_hash = 0, name_label = 0 }
        for _, f in { { "template_id" }, { "icon_hash", "icon" }, { "model_hash", "model" } } do
            local v = o[f[1]]
            if v == nil and f[2] then
                v = o[f[2]]
            end
            if v ~= nil and v ~= 0 then
                v = id_of(v)
                if not v then
                    return false, "invalid " .. f[1]
                end
                e[f[1]] = v
            end
        end
        if o.name ~= nil then
            if type(o.name) ~= "string" then
                return false, "invalid name"
            end
            if o.name ~= "" then
                e.name = o.name
            end
        end
        if known(id) then
            return true
        end
        if #S.wheel >= 64 then
            return false, "out_of_memory"
        end
        if own["VISE::_ITEM_INFO_ADD"]("", id, e.template_id) ~= 1 then
            return false, if find(ITEM, e.template_id) then "unavailable" else "not_found"
        end
        if e.icon_hash ~= 0 or e.model_hash ~= 0 then
            once("a wheel item's own picture and model are not possible on the PS5 yet: it looks like the stock item")
        end
        if e.name then
            own["VISE::_ITEM_SET_NAME"]("", id, e.name)
        end
        table.insert(S.wheel, e)
        return true
    end)

    -- 6b. the gun shop's lists: a mod's items are put behind what the game found (the core does that, vm.shop_items). On; off with its word in /data/visl/off.txt (vm.may(1)) --------------
    local shop = vise.shop or {}
    if not vise.shop then
        rawset(vise, "shop", shop)
    end
    local R = hub.shop_reg
    if not R then
        R = { list = {} }
        hub.shop_reg = R
    end -- list: { s, hash, mask, price, unlock, category }
    local function shop_send()
        local b = buffer.create(#R.list * 12)
        for i, e in R.list do
            buffer.writeu32(b, i * 12 - 12, e.hash)
            buffer.writeu32(b, i * 12 - 8, e.mask)
            buffer.writeu32(b, i * 12 - 4, if e.unlock then 1 else 0)
        end
        vm.shop_items(b)
    end
    local function shop_price(item) -- the newest entry with a price decides, as in VISE; without one the game's price comes back
        local want
        for _, e in R.list do
            if e.hash == item and e.price >= 0 then
                want = e.price
            end
        end
        local c = S.costs[item]
        if c and (c.set or c.shelf or not c.gun) then
            return
        end -- the item's own price functions were used on it: theirs stays
        if want then
            c = c or { from = 0, gun = true }
            c.amount = want
            if price(item, c) > 0 then
                S.costs[item] = c
            end
        elseif c then
            unprice(item, c)
            S.costs[item] = nil
        end
    end
    local function shop_num(v, zero)
        if type(v) == "string" and v ~= "" then
            v = vise.joaat(v)
        end
        return if whole(v) and (zero or v ~= 0) then v else nil
    end
    rawset(shop, "is_available", function()
        return vm.may(1) and vm.shop_items ~= nil and select(2, vm.shop_seen()) ~= 2
    end)
    rawset(shop, "add_item", function(item, o)
        if not vm.may(1) then
            return false, "shop catalog unavailable"
        end
        if type(item) == "table" then
            o = item
            item = o.item_hash
        elseif o ~= nil and type(o) ~= "table" then
            return false, "options must be a table"
        end
        o = o or {}
        local h = shop_num(item)
        if not h then
            return false, "invalid item hash"
        end
        local mask, cost, cat =
            if o.filter_mask ~= nil then o.filter_mask else o.filter_mask_match,
            if o.price ~= nil then o.price else o.price_override,
            if o.category ~= nil then o.category else o.category_hash
        if mask ~= nil then
            mask = shop_num(mask, true)
            if not mask then
                return false, "invalid filter_mask"
            end
        end
        if cost ~= nil and (type(cost) ~= "number" or cost ~= math.floor(cost) or cost < -2 ^ 31 or cost >= 2 ^ 31) then
            return false, "invalid price"
        end
        if o.force_unlock ~= nil and type(o.force_unlock) ~= "boolean" then
            return false, "force_unlock must be a boolean"
        end
        if cat ~= nil then
            cat = shop_num(cat, true)
            if not cat then
                return false, "invalid category"
            end
        end
        local e
        for _, x in R.list do
            if x.s == s and x.hash == h then
                e = x
            end
        end
        if not e then
            if #R.list >= 256 then
                return false, "out_of_memory"
            end
            e = { s = s, hash = h }
            table.insert(R.list, e)
        end
        e.mask, e.price, e.unlock, e.category = mask or 0, cost or -1, o.force_unlock ~= false, cat or 0
        shop_send()
        shop_price(h)
        return true
    end)
    local function shop_drop(only)
        local gone = {}
        for i = #R.list, 1, -1 do
            local e = R.list[i]
            if e.s == s and (not only or e.hash == only) then
                table.remove(R.list, i)
                table.insert(gone, e.hash)
            end
        end
        if #gone > 0 then
            shop_send()
            for _, h in gone do
                shop_price(h)
            end
        end
        return #gone > 0
    end
    rawset(shop, "remove_item", function(item)
        if not vm.may(1) then
            return false, "shop catalog unavailable"
        end
        local h = shop_num(item)
        if not h then
            return false, "invalid item hash"
        end
        if shop_drop(h) then
            return true
        end
        return false, "not_found"
    end)
    rawset(shop, "clear", function()
        if not vm.may(1) then
            return false, "shop catalog unavailable"
        end
        shop_drop()
        return true
    end)
    rawset(shop, "observed_count", function()
        return buffer.len((vm.shop_seen())) // 128
    end)
    rawset(shop, "observed_collections", function()
        local b, out = (vm.shop_seen()), {}
        for o = 0, buffer.len(b) - 128, 128 do
            local e = {
                sequence = buffer.readu32(b, o),
                collection_id = buffer.readu32(b, o + 4),
                filter_hash = buffer.readu32(b, o + 8),
                item_count = buffer.readu16(b, o + 12),
                filter_bytes = {},
                sample_hashes = {},
            }
            for i = 0, 47 do
                e.filter_bytes[i + 1] = buffer.readu8(b, o + 16 + i)
            end
            for i = 0, buffer.readu16(b, o + 14) - 1 do
                e.sample_hashes[i + 1] = buffer.readu32(b, o + 64 + i * 4)
            end
            table.insert(out, e)
        end
        return out
    end)
    vise.on_unload(function()
        shop_drop()
    end)

    -- 7. the workshop's list: prices are real, parts a mod names are kept here, as VISE keeps them ---------------------------------------------------------------
    local M = vise.modshop
    local CARS, DEAR = 0x497F3BBE, 100000000
    local function no(why)
        return false, why
    end
    local function num(v)
        if whole(v) and v ~= 0 then
            return v
        end
        if type(v) == "string" and v ~= "" then
            return vise.joaat(v)
        end
        return nil
    end
    local function row(p)
        return {
            id = p.id,
            mod_id = p.mod_id,
            source = "runtime",
            installed = false,
            available = true,
            item_hash = p.item,
            part_hash = p.part,
            slot_hash = p.slot,
            shop_hash = p.shop,
            list_hash = p.list,
            price = p.price,
            strength = p.strength,
            coverage = p.coverage,
            dent_scale = p.dent,
            reason = "runtime_only",
        }
    end
    local function cost_of(item)
        local r = find(COST, item)
        local v, c = if r then cash_only(r) else nil
        if v then
            local _, at = cash_only(r)
            c = at
        end
        return if v and c then u32(c + 4) else nil
    end
    rawset(M, "is_available", function()
        return true
    end)
    rawset(M, "status", function()
        return "ready"
    end)
    rawset(M, "get_price", function(item)
        local h = num(item)
        if not h then
            return nil
        end
        local c = cost_of(h)
        if c then
            return c
        end
        for i = #S.parts, 1, -1 do
            if S.parts[i].item == h and S.parts[i].price then
                return S.parts[i].price
            end
        end
        return nil
    end)
    rawset(M, "set_price", function(item, amount)
        local h = num(item)
        if not h then
            return no("invalid_item")
        end
        if not whole(amount, DEAR) then
            return no("invalid_price")
        end
        if not cost_of(h) or own["VISE::_ITEM_COST_SET"]("", h, math.min(amount, TOP), h) ~= 1 then
            return no("not_found")
        end
        for _, p in S.parts do
            if p.item == h then
                p.price = amount
            end
        end
        return true
    end)
    rawset(M, "has_part", function(part)
        local h = num(part)
        if not h then
            return false
        end
        for _, p in S.parts do
            if p.part == h or p.item == h then
                return true
            end
        end
        return find(ITEM, h) ~= nil
    end)
    rawset(M, "register_part", function(o)
        if type(o) ~= "table" then
            return no("options must be a table")
        end
        if type(o.id) ~= "string" or o.id == "" or #o.id > 63 then
            return no("invalid_id")
        end
        local p = { id = o.id, s = s, mod_id = o.mod_id or s.name }
        for _, f in
            {
                { "item", "invalid_item", true },
                { "part", "invalid_part" },
                { "slot", "invalid_slot" },
                { "shop", "invalid_shop" },
                { "list", "invalid_list" },
            }
        do
            local v = o[f[1]]
            if v == nil then
                v = o[f[1] .. "_hash"]
            end
            if v == nil then
                if f[3] then
                    return no(f[2])
                end
            else
                v = num(v)
                if not v then
                    return no(f[2])
                end
            end
            p[f[1]] = v or 0
        end
        if p.shop == 0 then
            p.shop = CARS
        end
        if type(p.mod_id) ~= "string" then
            return no("invalid_mod_id")
        end
        if o.label ~= nil and type(o.label) ~= "string" then
            return no("invalid_label")
        end
        local function f(k, bad, least, most, open)
            local v = o[k]
            if v == nil then
                return true
            end
            if type(v) ~= "number" or v ~= v or v > most or v < least or (open and v == least) then
                return false, bad
            end
            return true
        end
        if o.price ~= nil and not whole(o.price, DEAR) then
            return no("invalid_price")
        end
        for _, x in
            {
                { "strength", "invalid_strength", 0, 10, true },
                { "coverage", "invalid_coverage", 0, 1 },
                { "dent_scale", "invalid_dent_scale", 0, 4 },
            }
        do
            local ok, why = f(table.unpack(x))
            if not ok then
                return no(why)
            end
        end
        p.price, p.strength, p.coverage, p.dent = o.price, o.strength, o.coverage or 0, o.dent_scale or 0
        for i, q in S.parts do
            if q.id == p.id then
                if q.s ~= s then
                    return no("id_in_use")
                end
                S.parts[i] = p
                return true
            end
        end
        table.insert(S.parts, p)
        return true
    end)
    rawset(M, "remove_part", function(id)
        if type(id) ~= "string" or id == "" then
            return no("invalid_id")
        end
        for i, p in S.parts do
            if p.id == id and p.s == s then
                table.remove(S.parts, i)
                return true
            end
        end
        return no("not_found")
    end)
    rawset(M, "clear", function()
        local n = 0
        for i = #S.parts, 1, -1 do
            if S.parts[i].s == s then
                table.remove(S.parts, i)
                n += 1
            end
        end
        return n
    end)
    rawset(M, "list_registered", function()
        local r = {}
        for _, p in S.parts do
            table.insert(r, row(p))
        end
        return r
    end)
    rawset(M, "list_shop_items", function(shop)
        local h = if shop == nil or shop == 0 then 0 else num(shop)
        if not h then
            return no("invalid_shop")
        end
        local r = {}
        for _, p in S.parts do
            if h == 0 or p.shop == h then
                table.insert(r, row(p))
            end
        end
        return r
    end)
    rawset(M, "get_part_status", function(id)
        if type(id) ~= "string" or id == "" then
            return nil
        end
        for _, p in S.parts do
            if p.id == id then
                return row(p)
            end
        end
        return {
            id = id,
            mod_id = "",
            source = "declarative",
            installed = false,
            available = true,
            item_hash = 0,
            part_hash = 0,
            slot_hash = 0,
            shop_hash = 0,
            list_hash = 0,
            coverage = 0,
            dent_scale = 0,
            reason = "missing",
        }
    end)
    rawset(M, "stats", function()
        local n = 0
        for _ in S.costs do
            n += 1
        end
        return {
            mods_queued = 0,
            parts_registered = #S.parts,
            files_edited = 0,
            files_skipped = 0,
            files_rejected = 0,
            duplicate_rows = 0,
            live_price_sites = n,
            reader_calls = 0,
            edited_mask = 0,
        }
    end)
    vise.on_unload(function()
        M.clear()
    end) -- items, prices and lists stay until the game closes, as in VISE: the save may hold them
end
