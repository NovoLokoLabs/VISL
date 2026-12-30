-- VISL: weapons of a mod's own (vise.weapon.register of VISE v1.2.0 by letilav0, MIT, weapon_register.cpp). Loaded by visl_world.
-- A weapon is two rows: the weapon (0xA0 bytes, list at D827420) and the weapon item (0x40 bytes, list at D827428, +0x28 -> its weapon). A list is
-- { +0x10 room u32, +0x14 count u32, +0x18 -> count places u32, counted from [E67DAC0] }, in the order of the keys at +0x1C. Both rows of a stock weapon are
-- copied under the new numbers, then both lists get a longer copy: first where, then how many. The game's own rows are never changed.
-- The rows stay until the game is closed, also when the mod or VISL stops: somebody may be holding the weapon. Whoever registers it again finds them.
return function(s, vise, api, paint, W)
    local vm, hub, hash = api.vm, W.hub, W.hash
    local u32, u64 = W.u32, W.u64
    local base = api.vm.base
    local GUN, ITEM = { at = 0xD827420, size = 0xA0 }, { at = 0xD827428, size = 0x40 }
    local MANY = 32
    local M = hub.guns_made
    if not M then
        M = { list = {} }
        hub.guns_made = M
    end
    local function put64(b, at, v)
        buffer.writeu32(b, at, v % 4294967296)
        buffer.writeu32(b, at + 4, math.floor(v / 4294967296))
    end
    local function rows_of(t) -- the list: { head, db, n, { place, ... }, { key, ... } } | nil
        local head, db = u64(base + t.at), u64(base + 0xE67DAC0)
        if not head or head == 0 or not db or db == 0 or head % 8 ~= 0 then
            return nil
        end
        local h = vm.read(head + 0x10, 0x10)
        local room, n = if h then buffer.readu32(h, 0) else nil, if h then buffer.readu32(h, 4) else nil
        local at = u64(head + 0x18)
        if not n or n == 0 or n > 4096 or room < n or room > 8192 or not at or at % 4 ~= 0 then
            return nil
        end
        local l = { head = head, db = db, n = n, off = {}, key = {}, by = {} }
        for i = 0, n - 1, 1024 do
            local m = math.min(1024, n - i)
            local b = vm.read(at + i * 4, m * 4)
            if not b then
                return nil
            end
            for k = 0, m - 1 do
                local o = buffer.readu32(b, k * 4)
                local key = if o ~= 0 then u32(db + o + 0x1C) else nil
                if not key then
                    return nil
                end
                table.insert(l.off, o)
                table.insert(l.key, key)
                l.by[key] = db + o
            end
        end
        return l
    end
    local function ready()
        return base ~= nil and rows_of(GUN) ~= nil and rows_of(ITEM) ~= nil
    end
    local function good(at)
        local b = if at then vm.read(at + 0x19, 1) else nil
        return b ~= nil and buffer.readu8(b, 0) == 1
    end
    local function copied(from, size, key, weapon) -- a row of the game's under a new number -> where, or nothing
        local b = vm.read(from, size)
        if not b then
            return nil
        end
        buffer.writeu32(b, 0x1C, key)
        buffer.writeu8(b, 0x19, 1)
        buffer.writeu8(b, 0x1A, 0)
        if weapon then
            put64(b, 0x28, weapon)
        end
        return vm.block(b)
    end
    local function longer(l, at, key) -- the list with one more row, in order -> where, or nothing
        local mine = at - l.db
        if mine <= 0 or mine >= 2 ^ 32 then
            return nil
        end
        local all = {}
        for i, o in l.off do
            table.insert(all, { l.key[i], i, o })
        end
        table.insert(all, { key, 0, mine })
        table.sort(all, function(a, b)
            if a[1] ~= b[1] then
                return a[1] < b[1]
            end
            return a[2] < b[2]
        end)
        local b = buffer.create(#all * 4)
        for i, r in all do
            buffer.writeu32(b, i * 4 - 4, r[3])
        end
        return vm.block(b)
    end
    local function show(l, at) -- where first, then how many: who reads in between sees the old number of rows in the new list
        local b, c = buffer.create(8), buffer.create(4)
        put64(b, 0, at)
        if not vm.poke(l.head + 0x18, b) then
            return false
        end
        buffer.writeu32(c, 0, l.n + 1)
        return vm.poke(l.head + 0x14, c) and vm.poke(l.head + 0x10, c)
    end
    local function key8(v)
        local b = buffer.create(8)
        buffer.writeu32(b, 4, tonumber(string.sub(v, 3, 10), 16) :: number)
        buffer.writeu32(b, 0, tonumber(string.sub(v, 11, 18), 16) :: number)
        return buffer.tostring(b)
    end -- "0x" and 16 digits -> as it is in memory
    -- nothing or false: none; "0x..." or a number: the key itself; any other words: a name -> name, key "0x" + 16 digits, or false and why
    local function picture(v)
        if v == nil or type(v) == "boolean" then
            return nil, nil
        end
        if type(v) == "number" then
            if v ~= v or v < 0 or v > 9007199254740991 or v ~= math.floor(v) then
                return false, "invalid icon"
            end
            return nil, if v == 0 then nil else string.format("0x%08X%08X", v // 2 ^ 32, v % 2 ^ 32)
        end
        if type(v) ~= "string" then
            return false, "invalid icon"
        end
        if #v >= 3 and string.match(v, "^0[xX]") then
            local h = string.match(v, "^0[xX](%x+)$")
            h = if h then string.gsub(h, "^0+", "") else nil
            if not h or #v > 18 or #h == 0 then
                return false, "invalid icon key"
            end
            return nil, "0x" .. string.rep("0", 16 - #h) .. string.upper(h)
        end
        if #v < 1 or #v > 255 then
            return false, "invalid icon"
        end
        return v, vm.mm3_64(v)
    end
    local function number_of(v)
        if type(v) ~= "string" and type(v) ~= "number" then
            return nil
        end
        local ok, h = pcall(hash, v)
        return if ok and h and h ~= 0 then h else nil
    end
    local function first(o, a, b)
        local v = o[a]
        if v == nil and b then
            v = o[b]
        end
        return v
    end
    local function told(e)
        return table.clone(e)
    end

    local function register(o)
        if type(o) ~= "table" then
            return false, "options must be a table"
        end
        local gun = number_of(first(o, "name", "weapon"))
        if not gun then
            return false, "invalid name"
        end
        local item = first(o, "spec", "spec_name")
        if item ~= nil then
            item = number_of(item)
            if not item then
                return false, "invalid spec"
            end
        end
        item = item or gun
        local model = first(o, "template", "template_hash")
        if type(model) == "string" and (#model < 1 or #model > 255) then
            return false, "invalid template"
        end
        local like = number_of(model)
        if not like then
            return false, "invalid template"
        end
        local label = o.label
        if label ~= nil and (type(label) ~= "string" or #label > 255) then
            return false, "invalid label"
        end
        if label == "" then
            label = nil
        end
        if label and (string.find(label, "%c") or not utf8.len(label)) then
            return false, "invalid_arg"
        end
        local icon, key = picture(o.icon)
        if icon == false then
            return false, key
        end
        local old = o.template_icon
        if old == nil and type(model) == "string" then
            old = model
        end
        local old_name, old_key = picture(old)
        if old_name == false then
            return false, old_key
        end
        if key == old_key then
            key = nil
        end
        if o.droppable ~= nil and type(o.droppable) ~= "boolean" then
            return false, "invalid droppable"
        end
        if o.droppable == false then
            return false, "droppable=false is not supported; weapons drop natively"
        end

        local guns, items = rows_of(GUN), rows_of(ITEM)
        if not guns or not items or not vm.may(1) then
            return false, "unavailable"
        end
        local from_item, from_gun = items.by[like], nil
        if from_item then
            from_gun = u64(from_item + 0x28)
        elseif guns.by[like] then
            from_gun = guns.by[like]
            for _, off in items.off do
                local at = items.db + off
                if u64(at + 0x28) == from_gun and good(at) then
                    from_item = at
                    break
                end
            end
        end
        if not from_item or not from_gun or not good(from_gun) or guns.by[u32(from_gun + 0x1C) or 0] ~= from_gun then
            return false, "not_found"
        end
        local like_gun, like_item = u32(from_gun + 0x1C), u32(from_item + 0x1C)

        for _, e in M.list do
            if e.weapon_hash == gun then
                if e.spec_hash ~= item or e.template_weapon_hash ~= like_gun or e.template_spec_hash ~= like_item then
                    return false, "already_registered"
                end
                return true, told(e)
            end
            if e.spec_hash == item then
                return false, "already_registered"
            end
        end
        -- rows from before VISL was started again: the game's rows carry the number of what they were made from (+0x10, +8), ours the stock weapon's
        local there, there_item = guns.by[gun], items.by[item]
        local again = there ~= nil
            and there_item ~= nil
            and u64(there_item + 0x28) == there
            and u64(there + 0x10) == u64(from_gun + 0x10)
            and u64(there_item + 0x10) == u64(from_item + 0x10)
            and u32((u64(there + 0x10) or 0) + 8) == like_gun
            and like_gun ~= gun
        if not again and (there or there_item) then
            return false, "already_registered"
        end
        if #M.list >= MANY then
            return false, "out_of_memory"
        end

        -- the item with its looks, name and picture: under the item's number, and under the weapon's where that is another
        local _ = W.own["VISE::_ITEM_INFO_ADD"] -- brings the part with the items
        if not W.shop_item then
            return false, "unavailable"
        end
        local function swap()
            return if key and old_key then { from = key8(old_key), to = key8(key) } else nil
        end
        local stock = like_item
        local r, text, n = W.shop_item(item, stock, label, swap())
        if r == -2 and like_gun ~= like_item then
            stock = like_gun
            r, text, n = W.shop_item(item, stock, label, swap())
        end
        if again and r == 0 then
            r, text, n = 1, if label then vise.joaat(string.format("vise_item_%08x", item)) else 0, 0
            if label then
                W.own["VISE::_TEXT_SET"]("", text, label)
            end
        end
        if r ~= 1 then
            return false, if r == -2 then "not_found" elseif r == -4 then "invalid_arg" else "unavailable"
        end
        if gun ~= item then
            W.shop_item(gun, stock, label, swap())
        end
        if label then
            for _, h in { item, gun } do
                W.own["VISE::_TEXT_SET"]("", h, label)
            end
        end

        if not again then
            local a = copied(from_gun, GUN.size, gun)
            local b = if a then copied(from_item, ITEM.size, item, a) else nil
            local la, lb = if a then longer(guns, a, gun) else nil, if b then longer(items, b, item) else nil
            if not la or not lb then
                return false, "out_of_memory"
            end
            if not show(guns, la) or not show(items, lb) then
                return false, "unavailable"
            end
        end
        hub.guns = nil -- weapon.catalog and find read the list anew
        local e = {
            weapon_hash = gun,
            spec_hash = item,
            item_hash = item,
            template_weapon_hash = like_gun,
            template_spec_hash = like_item,
            label = label,
            label_text = text,
            icon = icon,
            icon_key = key,
            template_icon_key = old_key,
            icon_swapped = n,
            droppable = true,
        }
        table.insert(M.list, e)
        vise.log(
            string.format(
                "weapon %08X (item %08X) made from %08X / %08X%s",
                gun,
                item,
                like_gun,
                like_item,
                if key then ", picture changed in " .. n .. " places" else ""
            )
        )
        return true, told(e)
    end
    local weapon = vise.weapon
    rawset(weapon, "can_register", ready)
    rawset(weapon, "register", register)
    rawset(weapon, "is_registered", function(k)
        local h = number_of(k)
        for _, e in M.list do
            if h and (e.weapon_hash == h or e.spec_hash == h) then
                return true
            end
        end
        return false
    end)
    rawset(weapon, "registered_count", function()
        return #M.list
    end)
    rawset(weapon, "list_registered", function()
        local r = {}
        for _, e in M.list do
            table.insert(r, told(e))
        end
        return r
    end)
end
