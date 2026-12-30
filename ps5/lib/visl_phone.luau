-- VISL: the phone: apps, contacts, texts, calls, the social feed (API of VISE v1.2.0 by letilav0, MIT). Loaded by visl_world.
-- What a mod adds is on the phone itself: real icons, and pages inside the phone, by FruitBasket's host (hadobedo, GPL-3.0; payload/phone.hpp). The panel beside the phone
-- is only for when that host is not there.
return function(s, vise, api, paint, W)
    local vm, finite, own, base = api.vm, api.finite, W.own, api.vm.base
    local try, u32, u64, hub, each = W.try, W.u32, W.u64, W.hub, W.each
    local phone = vise.gameui.phone
    local function def(k, fn)
        rawset(phone, k, fn)
    end
    local function whole(v, max)
        return type(v) == "number" and v >= 0 and v <= (max or 0xFFFFFFFF) and v == math.floor(v)
    end
    local function words(b)
        if b == nil then
            return ""
        end
        local t = if type(b) == "buffer" then buffer.readstring(b, 0, buffer.len(b)) else tostring(b)
        return (string.match(t, "^[^%z]*"))
    end
    local function plain(t, max, empty, lines) -- readable text of at most so many bytes
        if #t > max then
            return false
        end
        if t == "" then
            return empty == true
        end
        if string.find(t, if lines then "[%z\1-\9\11-\31\127]" else "[%z\1-\31\127]") then
            return false
        end
        return utf8.len(t) ~= nil
    end
    local function key(v) -- a 64-bit number as "0x1F"; nil when it is none
        if v == nil or v == 0 then
            return "0x0"
        end
        if type(v) == "number" then
            return if whole(v, 2 ^ 53) then string.format("0x%X", v) else nil
        end
        local h = string.match(tostring(v), "^0[xX](%x+)$")
        if not h then
            return nil
        end
        h = string.upper((string.gsub(h, "^0+", "")))
        return if #h > 16 then nil elseif h == "" then "0x0" else "0x" .. h
    end
    local function bad()
        return false, "invalid_arg"
    end
    local function str(v, empty)
        return type(v) == "string" and not string.find(v, "%z") and (empty or v ~= "")
    end
    local P = hub.phone
    if not P then
        P = {
            apps = {},
            next_app = 0x4C415001,
            contacts = {},
            next_contact = 0x56430001,
            call = nil,
            next_call = 1,
            rect = { 0.775, 0.445, 0.175, 0.485 },
            watch = {},
            focus = 0,
            host = 0,
            doc = "",
            acts = {},
            gen = { 0, 0, 0 },
            token = 0,
            notes = {},
            threads = {},
            next_id = 1,
            ring = { phase = 0, id = 0, contact = 0 },
            texts = {},
            page = { what = "home", at = 1 },
            home = nil,
            frame = -1,
        }
        hub.phone = P
    end

    -- 1. the game's home screen, read ---------------------------------------------------------------------------------------------------
    local NAMES, HOME = base + 0xC31F960, 0x5AF9E133 -- the screen objects by name: groups, then the storage
    local function mix(h)
        h = math.floor(h)
        local function mul(a, b)
            local lo, hi = a % 65536, math.floor(a / 65536)
            return (lo * b + (hi * b % 65536) * 65536) % 4294967296
        end
        h = mul(bit32.bxor(h, bit32.rshift(h, 16)), 0x85EBCA6B)
        h = mul(bit32.bxor(h, bit32.rshift(h, 13)), 0xC2B2AE35)
        return bit32.bxor(h, bit32.rshift(h, 16))
    end
    local function class_of(obj)
        local b = vm.read(obj, 8)
        if not b then
            return nil
        end
        local k = buffer.readu32(b, 0) + buffer.readu32(b, 4) % 0x1000000 * 4294967296
        return u32(k + 0x18)
    end
    local function screen(name, class) -- a registered screen object: its fields | nil
        local groups, at = u32(NAMES), u64(NAMES + 8)
        if
            not groups
            or groups == 0
            or groups > 4096
            or bit32.band(groups, groups - 1) ~= 0
            or not at
            or at < 65536
        then
            return nil
        end
        local h = mix(name)
        local want = h % 128
        for probe = 0, math.min(groups, 64) - 1 do
            local g = vm.read(at + bit32.band(bit32.rshift(h, 7) + probe, groups - 1) * 0x190, 0x190)
            if not g then
                return nil
            end
            local free = false
            for i = 0, 15 do
                local c = buffer.readu8(g, i)
                free = free or c == 0x80
                if c == want and buffer.readu32(g, 0x10 + i * 0x18) == name then
                    local e = 0x18 + i * 0x18
                    local bind = vm.read(buffer.readu32(g, e) + buffer.readu32(g, e + 4) * 4294967296 + 0x4C0, 12)
                    if not bind or buffer.readu32(bind, 8) ~= class then
                        return nil
                    end
                    local obj = vm.vmobj(buffer.readu32(bind, 0))
                    return if obj and class_of(obj) == class then obj + 8 else nil
                end
            end
            if free then
                return nil
            end
        end
        return nil
    end
    local function look() -- once a frame: the tiles of the home screen
        local now = api.clock()
        if P.frame == now then
            return P.home
        end
        P.frame = now
        local home, was = nil, P.home
        local at = screen(HOME, 0x910D6A0F)
        if at then
            local f, list = vm.read(at, 0xA0), nil
            if f then
                home = {
                    at = at,
                    rows = {},
                    inputs = buffer.readu8(f, 0x40) == 1,
                    label = buffer.readu32(f, 0x44),
                    name = buffer.readu8(f, 0x90) == 1,
                    room = 0,
                    ok = false,
                }
                list = buffer.readu32(f, 0x28) + buffer.readu32(f, 0x2C) * 4294967296
            end
            local l = if list and list > 65536 then vm.read(list, 0x18) else nil
            local store = if l then buffer.readu32(l, 8) + buffer.readu32(l, 12) * 4294967296 else 0
            local n, room = if l then buffer.readu32(l, 16) else 0, if store > 65536 then u32(store + 0xC) else nil
            if home and l and room and n > 0 and n <= room and room <= 64 then
                home.room, home.changes, home.ok = room, buffer.readu32(l, 20), true
                for i = 0, n - 1 do
                    local wrap = u64(store + 0x28 + i * 8)
                    local item = if wrap and wrap > 65536 and class_of(wrap) == 0x3300F2B0 then u64(wrap + 8) else nil
                    local t = if item
                            and item > 65536
                            and class_of(item) == 0x5E564F80
                        then vm.read(item + 8, 0x14)
                        else nil
                    if not t then
                        home.ok = false
                        break
                    end
                    local id, label = buffer.readu32(t, 0), buffer.readu32(t, 4)
                    if id >= 0x1000 and id < 0x2000 then
                        continue
                    end -- icons of the phone host: ours are listed from P.apps
                    local w = vm.label(0, label)
                    home.rows[#home.rows + 1] = {
                        id = id,
                        tile_id = id,
                        label_hash = label,
                        slot = i,
                        locked = buffer.readu8(t, 0x11) == 0,
                        custom = false,
                        display_name = if w and w ~= "" then w else nil,
                    }
                end
                if not home.ok then
                    home.rows = {}
                end
            end
        end
        if home and not was then
            P.gen[1] += 1
            P.token, P.tag = 0, nil
        elseif was and not home then
            P.gen[2] += 1
            P.token, P.tag = 0, nil
            if P.host ~= 1 then
                P.open, P.page = nil, { what = "home", at = 1 }
            end
        elseif home and was and home.changes ~= was.changes then
            P.gen[3] += 1
        end
        P.home = home
        return home
    end
    local KIND = { ["3656CF6A2E116706"] = 1, ["7F9823C73700F193"] = 2, ["0000000000000000"] = 3 } -- a text, the social app, news
    local function from(obj, program) -- is it a thing of that script? The number of its kind inside the script may move with an update of the game
        local b = vm.read(obj, 8)
        local k = if b then buffer.readu32(b, 0) + buffer.readu32(b, 4) % 0x1000000 * 4294967296 else 0
        local p = if k > 65536 then u64(k + 0x50) else nil
        return p ~= nil and p > 65536 and u32(p + 0x10) == program
    end
    local function cards() -- the reminders card of the home screen: its list lies right behind the one of the tiles. Seen whole, or not at all
        local at = screen(HOME, 0x910D6A0F)
        local p = if at then u64(at + 0x30) else nil
        local l = if p and p > 65536 then vm.read(p, 0x18) else nil
        if not l then
            return nil
        end
        local store, n, room = buffer.readu32(l, 8) + buffer.readu32(l, 12) * 4294967296, buffer.readu32(l, 16), nil
        if store > 65536 then
            room = u32(store + 0xC)
        end
        if not room or n > room or n > 32 or not from(p, 0xE435BF6C) then
            return nil
        end
        local r = {}
        for i = 0, n - 1 do
            local wrap = u64(store + 0x28 + i * 8)
            local item = if wrap and wrap > 65536 and from(wrap, 0xE435BF6C) then u64(wrap + 8) else nil
            local b = if item and item > 65536 and from(item, 0x17CA1D94) then vm.read(item + 8, 0x30) else nil
            if not b then
                return nil
            end
            r[i + 1] = {
                buffer.readu32(b, 0),
                buffer.readu32(b, 8),
                buffer.readu32(b, 0x18),
                KIND[string.format("%08X%08X", buffer.readu32(b, 0x2C), buffer.readu32(b, 0x28))] or 0,
            }
        end
        local again = vm.read(p, 0x18)
        return if again and buffer.tostring(again) == buffer.tostring(l) and u64(at + 0x30) == p then r else nil
    end
    P.look_cards = function() -- each frame, once somebody asked: the last whole one stays
        local now = api.clock()
        if P.cards_at ~= now then
            P.cards_at = now
            P.cards = cards() or P.cards
        end
        return P.cards
    end
    local function out() -- the phone is in the hand
        if look() then
            return true
        end
        local ok, me = try("PLAYER::PLAYER_PED_ID", "->h")
        if not ok then
            return false
        end
        local good, on = try("PED::IS_PED_RUNNING_MOBILE_PHONE_TASK", "h->b", me)
        return good and on == true
    end
    local function rows(open)
        local home = look()
        if not home or not home.ok then
            return nil
        end
        local r = {}
        for _, v in home.rows do
            if not open or not v.locked then
                table.insert(r, table.clone(v))
            end
        end
        for i, a in P.apps do
            if not open or not a.locked then
                table.insert(
                    r,
                    {
                        id = a.id,
                        tile_id = a.id,
                        label_hash = vise.joaat(a.label),
                        slot = #home.rows + i - 1,
                        locked = a.locked,
                        custom = true,
                        display_name = a.label,
                    }
                )
            end
        end
        return r
    end
    def("home_apps", function()
        local r = rows(false)
        if not r then
            return false, "unavailable"
        end
        return r
    end)
    def("unlocked_apps", function()
        local r = rows(true)
        if not r then
            return false, "unavailable"
        end
        return r
    end)
    def("home_status", function()
        local home = look()
        if not home or not home.ok then
            return false, "unavailable"
        end
        return { free_slots = home.room - #home.rows, page_index = 0, page_count = 1, overflow_mode = "none" }
    end)
    local function focused()
        local home, hit = look(), nil
        if not home or not home.ok or not home.inputs or not home.name or home.label == 0 then
            return nil
        end
        for _, r in home.rows do
            if r.label_hash == home.label then
                if hit then
                    return nil
                end
                hit = r
            end
        end
        return hit
    end
    def("selected_app", function()
        local home = look()
        if not home or not home.ok then
            return false, "unavailable"
        end
        local r = focused()
        if not r then
            return false, "not_found"
        end
        return table.clone(r)
    end)
    def("is_open", function()
        return out()
    end)
    def("screen_rect", function()
        return table.unpack(P.rect)
    end)
    def("set_screen_rect", function(x, y, w, h)
        if
            not (finite(x) and finite(y) and finite(w) and finite(h))
            or x < 0
            or y < 0
            or w <= 0
            or h <= 0
            or x + w > 1.0001
            or y + h > 1.0001
        then
            return bad()
        end
        P.rect = { x, y, w, h }
        return true
    end)
    def("screen_state", function()
        local home, f = look(), focused()
        local mine = P.open
        return {
            home_active = home ~= nil,
            home_fill_active = false,
            native_overlay_busy = false,
            focused_app_id = if mine then mine elseif f then f.id else 0,
            focused_app_kind = if mine
                then "vise_app"
                elseif P.token ~= 0 then "native_overlay"
                elseif f then "stock_app"
                else "none",
            focused_tile_id = if f then f.tile_id else 0,
            focused_slot = if f then f.slot else 0,
            home_fill_generation = P.gen[1],
            home_clear_generation = P.gen[2],
            home_change_generation = P.gen[3],
            overlay_token = P.token,
            overlay_label = P.tag,
        }
    end)
    def("overlay_set", function(token, active, label)
        if
            not whole(token)
            or type(active) ~= "boolean"
            or (active and token == 0)
            or (label ~= nil and not (str(label, true) and #label <= 63))
        then
            return bad()
        end
        if active then
            P.token, P.tag, P.who = token, label, s
        elseif token == 0 or token == P.token then
            P.token, P.tag = 0, nil
        end
        return true
    end)

    -- 2. what mods add: apps and contacts --------------------------------------------------------------------------------------------------
    local show
    local function wake()
        paint(show)
    end
    local function mine(list, id)
        for i, e in list do
            if e.id == id and e.s == s then
                return e, i
            end
        end
        return nil
    end
    local MOD = string.match(s.name, "^[^/]+") or s.name
    local function art(v) -- a picture of the mod: "icon.png"
        if
            type(v) ~= "string"
            or #v > 100
            or not string.find(v, "%.png$")
            or string.find(v, "[%c|\\]")
            or string.find(v, "..", 1, true)
            or string.sub(v, 1, 1) == "/"
        then
            return nil
        end
        return MOD .. "|" .. v
    end
    local function line(t, max)
        t = string.gsub(tostring(t), "[%c]+", " ")
        return if #t > max then string.sub(t, 1, (utf8.offset(t, 0, max + 1) or max + 1) - 1) else t
    end
    def("app_add", function(name, label, icon, stock)
        local pic, st = art(icon) or key(icon), stock or 0
        if not str(name) or (label ~= nil and not str(label, true)) or not pic or not whole(st) then
            return bad()
        end
        for _, a in P.apps do
            if a.name == name then
                if a.s ~= s then
                    return false, "unavailable"
                end
                a.label, a.icon = label or name, pic
                wake()
                return a.id
            end
            if st ~= 0 and a.stock == st then
                return false, "unavailable"
            end
        end
        if #P.apps >= 32 then
            return false, "out_of_memory"
        end
        local a = {
            id = P.next_app,
            name = name,
            label = if label and label ~= "" then label else name,
            icon = pic,
            stock = st,
            slug = string.format("visl_%08x", vise.joaat(MOD .. "|" .. name)),
            opened = 0,
            words = "",
            list = {},
            pic = "",
            taps = {},
            dot = false,
            locked = false,
            s = s,
        }
        P.next_app += 1
        table.insert(P.apps, a)
        wake()
        return a.id
    end)
    def("app_remove", function(id)
        if not whole(id) or id == 0 then
            return bad()
        end
        local _, i = mine(P.apps, id)
        if not i then
            return false, "not_found"
        end
        table.remove(P.apps, i)
        return true
    end)
    local function flag(k)
        return function(id, on)
            if not whole(id) or id == 0 or type(on) ~= "boolean" then
                return bad()
            end
            local a = mine(P.apps, id)
            if not a then
                return false, "not_found"
            end
            a[k] = on
            return true
        end
    end
    def("app_dot", flag("dot"))
    def("app_lock", flag("locked"))
    def("app_poll", function(id)
        if not whole(id) or id == 0 then
            return bad()
        end
        local a = mine(P.apps, id)
        if not a then
            return false, "not_found"
        end
        if a.opened == 0 then
            return 0
        end
        a.opened -= 1
        return id
    end)
    -- VISL's own: what is inside the app. page = { text = "...", picture = "map.png", rows = { "Row", { "Row", "second line", icon 0-4 }, ... } }, up to 24 rows
    def("app_page", function(id, page)
        local a = if whole(id) then mine(P.apps, id) else nil
        if not a then
            return false, "not_found"
        end
        if
            type(page) ~= "table"
            or (page.text ~= nil and type(page.text) ~= "string")
            or (page.rows ~= nil and (type(page.rows) ~= "table" or #page.rows > 24))
        then
            return bad()
        end
        local pic, list = "", {}
        if page.picture ~= nil then
            local f = art(page.picture)
            if not f then
                return bad()
            end
            pic = f
        end
        for i, v in page.rows or {} do
            local e = if type(v) == "table" then v else { v }
            if
                type(i) ~= "number"
                or (type(e[1]) ~= "string" and type(e[1]) ~= "number")
                or (e[2] ~= nil and type(e[2]) ~= "string" and type(e[2]) ~= "number")
                or (e[3] ~= nil and not whole(e[3], 4))
            then
                return bad()
            end
            list[i] = { line(e[1], 200), line(e[2] or "", 200), e[3] or 0 }
        end
        a.words, a.list, a.pic = line(page.text or "", 400), list, pic
        return true
    end)
    def("app_row_poll", function(id) -- the row that was pressed, 0 none
        local a = if whole(id) then mine(P.apps, id) else nil
        if not a then
            return false, "not_found"
        end
        return table.remove(a.taps, 1) or 0
    end)
    def("app_visible", function(id)
        local a = if whole(id) then mine(P.apps, id) else nil
        if not a then
            return false, "not_found"
        end
        return P.open == a.id
    end)
    def("open_app", function(id)
        if not (str(id) or (whole(id) and id ~= 0)) then
            return bad()
        end
        if not out() then
            return false, "unavailable"
        end
        for _, a in P.apps do
            if a.id == id or a.name == id then
                if a.stock ~= 0 then
                    return false, "not_supported"
                end
                if a.locked then
                    return false, "unavailable"
                end
                a.opened += 1
                P.open = a.id
                return true
            end
        end
        local home = look()
        if home then
            for _, r in home.rows do
                if r.id == id then
                    return false, "not_supported"
                end
            end
        end
        return false, "not_found"
    end)
    local function contact(name, sub, pic, list, arm, id)
        local e
        if id then
            e = mine(P.contacts, id)
            if not e then
                return false, "not_found"
            end
        else
            if #P.contacts >= 64 then
                return false, "out_of_memory"
            end
            e = { id = P.next_contact, s = s }
            P.next_contact += 1
            table.insert(P.contacts, e)
        end
        e.name, e.sub, e.icon, e.list, e.arm, e.events, e.called = name, sub or "", pic, list, arm, {}, 0
        wake()
        return e.id
    end
    local function close(e)
        if e.call and P.call and P.call.id == e.call then
            P.call = nil
        end
        e.call = nil
    end
    local function forget(id)
        local e, i = mine(P.contacts, id)
        if not e then
            return false, "not_found"
        end
        close(e)
        table.remove(P.contacts, i)
        return true
    end
    def("contact_add", function(name, sub, icon, list, arm, id)
        local pic, c = key(icon), {}
        if
            type(name) ~= "string"
            or not plain(name, 255)
            or (sub ~= nil and not (type(sub) == "string" and plain(sub, 255, true)))
            or not pic
            or (arm ~= nil and type(arm) ~= "boolean")
            or (id ~= nil and not (whole(id) and id ~= 0))
        then
            return bad()
        end
        if list ~= nil then
            if type(list) ~= "table" or #list > 8 then
                return bad()
            end
            for i, v in ipairs(list) do
                if type(v) ~= "string" or not plain(v, 63) then
                    return bad()
                end
                c[i] = v
            end
        end
        return contact(name, sub, pic, c, arm ~= false, id)
    end)
    def("contact_remove", function(id)
        if not whole(id) or id == 0 then
            return bad()
        end
        return forget(id)
    end)
    def("contact_clear", function()
        for i = #P.contacts, 1, -1 do
            local e = P.contacts[i]
            if e.s == s then
                close(e)
                table.remove(P.contacts, i)
            end
        end
        return true
    end)
    local function event(e, kind, choice)
        if #e.events >= 4 then
            table.remove(e.events, 1)
        end
        table.insert(e.events, { kind = kind, contact_id = e.id, choice = choice or -1, call_id = e.call or 0 })
    end
    def("contact_poll", function(id)
        if not whole(id) or id == 0 then
            return bad()
        end
        local e = mine(P.contacts, id)
        if not e then
            return false, "not_found"
        end
        return table.remove(e.events, 1) or { kind = "none", contact_id = id, choice = -1, call_id = 0 }
    end)
    def("contact_choose", function(id, i)
        if not whole(id) or id == 0 or not whole(i) then
            return bad()
        end
        local e = mine(P.contacts, id)
        if not e then
            return false, "not_found"
        end
        if i >= #e.list then
            return bad()
        end
        event(e, "choice", i)
        return true
    end)
    -- the older, simple contacts
    rawset(vise.gameui, "phone_contact_add", function(name, sub, icon, id)
        local pic = key(icon)
        if not str(name) or (sub ~= nil and not str(sub, true)) or not pic or (id ~= nil and not whole(id)) then
            return bad()
        end
        return contact(name, sub, pic, {}, false, id)
    end)
    rawset(vise.gameui, "phone_contact_remove", function(id)
        if not whole(id) or id == 0 then
            return bad()
        end
        return forget(id)
    end)
    rawset(vise.gameui, "phone_contact_poll", function(id)
        if not whole(id) or id == 0 then
            return bad()
        end
        local e = mine(P.contacts, id)
        if not e then
            return false, "not_found"
        end
        if e.called == 0 then
            return 0
        end
        e.called -= 1
        return id
    end)

    -- 3. the call screen ---------------------------------------------------------------------------------------------------------------------
    local STATE = { ringing = 1, connected = 2 }
    local function call(who, caller, status, icon, bg, state)
        P.call =
            { id = P.next_call, caller = caller, status = status or "", icon = icon, bg = bg, state = state, s = who }
        P.next_call += 1
        return P.call.id
    end
    def("call_show", function(caller, status, icon, bg, state)
        local a, b = key(icon), key(bg)
        if
            not str(caller)
            or (status ~= nil and not str(status, true))
            or not a
            or not b
            or (state ~= nil and not STATE[state])
        then
            return bad()
        end
        for _, e in P.contacts do
            e.call = nil
        end
        wake()
        return call(s, caller, status, a, b, state or "ringing")
    end)
    def("call_update", function(id, caller, status, icon, bg, state)
        local a, b = key(icon), key(bg)
        if
            not whole(id)
            or id == 0
            or (caller ~= nil and not str(caller))
            or (status ~= nil and not str(status, true))
            or not a
            or not b
            or (state ~= nil and not STATE[state])
        then
            return bad()
        end
        local c = P.call
        if not c or c.id ~= id or c.s ~= s then
            return false, "not_found"
        end
        c.caller, c.status, c.state = caller or c.caller, status or c.status, state or c.state
        if icon ~= nil then
            c.icon = a
        end
        if bg ~= nil then
            c.bg = b
        end
        return true
    end)
    def("call_end", function(id)
        if id ~= nil and not (whole(id) and id ~= 0) then
            return bad()
        end
        local c = P.call
        if c and c.s == s and (id == nil or id == c.id) then
            P.call = nil
            P.last = "ended"
            return true
        end
        if id == nil then
            return true
        end
        return false, "not_found"
    end)
    def("call_state", function()
        local c = P.call
        return {
            state = if c then c.state else P.last or "idle",
            active_id = if c then c.id else 0,
            screen_registered = screen(0xDD4396C6, 0x15D17818) ~= nil,
            applied = c ~= nil,
            is_on_call = c ~= nil and c.state == "connected",
            can_launch = false,
        }
    end)

    -- 4. words on the game's own screens ----------------------------------------------------------------------------------------------------------
    local held = {}
    local function hashed(v)
        if whole(v) and v ~= 0 then
            return v
        end
        if str(v) then
            return tonumber(string.match(v, "^0[xX](%x+)$") or "", 16) or vise.joaat(v)
        end
        return nil
    end
    local function watch(kind)
        return function(v, on)
            local h = hashed(v)
            if not h or (on ~= nil and type(on) ~= "boolean") then
                return bad()
            end
            local k = kind .. h
            local w = P.watch[k]
            if on == false then
                if held[k] then
                    held[k] = nil
                    w.n -= 1
                    if w.n == 0 then
                        P.watch[k] = nil
                        if kind == "l" then
                            vm.phrows(1, h)
                        end
                    end
                end
            elseif not held[k] then
                held[k] = true
                if w then
                    w.n += 1
                else
                    P.watch[k] = { n = 1, hits = 0, hash = h }
                    if kind == "l" then
                        vm.phrows(0, h)
                    end
                end
            end
            return true
        end
    end
    def("label_watch", watch("l"))
    def("select_watch", watch("s"))
    def("select_poll", function(v)
        local h = hashed(v)
        if not h then
            return bad()
        end
        local w = P.watch["s" .. h]
        if not w or not held["s" .. h] then
            return false, "not_found"
        end
        local n = w.hits
        w.hits = 0
        return n
    end)
    local lent = {}
    def(
        "label_show",
        function(v, other) -- the words of one label on the place of another (lent; given back when the mod stops)
            local a, b = hashed(v), hashed(other)
            if not a or not b then
                return bad()
            end
            if not held["l" .. a] then
                return false, "not_found"
            end
            if a == b then
                if lent[a] then
                    vm.label(2, a)
                    lent[a] = nil
                end
                return true
            end
            local w = vm.label(0, b)
            if not w or w == "" or not vm.label(1, a, w) then
                return false, "unavailable"
            end
            lent[a] = true
            return true
        end
    )
    def(
        "label_rows",
        function(v, on, header) -- the section and the first row of the Settings screen, which only some saves have: two yes / no fields before the watched label (src/prow.h)
            local h = hashed(v)
            if not h or (on ~= nil and type(on) ~= "boolean") or (header ~= nil and type(header) ~= "boolean") then
                return bad()
            end
            if not held["l" .. h] then
                return false, "not_found"
            end
            local r = if on ~= false then vm.phrows(2, h, header ~= false) else vm.phrows(3, h)
            if r ~= 0 then
                return false, if r == 1 then "not_found" else "not_supported"
            end
            return true
        end
    )

    -- 5. what VISE does not have either: the same answers -----------------------------------------------------------------------------------------------
    def("reminder_add", function(t, b)
        if not str(t) or not str(b) then
            return bad()
        end
        return false, "not_supported"
    end)
    def("message_send", function(t, b)
        if not str(t) or not str(b) then
            return bad()
        end
        return false, "not_supported"
    end)
    def("feed_post", function(t, b, i)
        if not str(t) or (b ~= nil and not str(b, true)) or not key(i) then
            return bad()
        end
        return false, "not_supported"
    end)
    def("reminders", function()
        return false, "not_supported"
    end)
    def("picture_set", function(k)
        local v = key(k)
        if not v or v == "0x0" then
            error("picture must be a non-zero 64-bit key", 2)
        end
        return false, "not_supported"
    end)
    def("wallpaper_set", function(k)
        local v = key(k)
        if not v then
            return bad()
        end
        P.wall = v
        return true
    end)

    -- 6. texts --------------------------------------------------------------------------------------------------------------------------------------------
    local function id_()
        local n = P.next_id
        P.next_id = if n >= 0xFFFFFFFF then 1 else n + 1
        return n
    end
    local function notify(contact_, sender, title, body, flags, pic, ms)
        local who, head, text = words(sender), words(title), words(body)
        if
            not whole(contact_)
            or not whole(flags, 15)
            or not plain(who, 63, true)
            or not plain(head, 255, true)
            or not plain(text, 255)
        then
            return 0
        end
        if contact_ == 0 then
            if who == "" then
                return 0
            end
            contact_ = vise.joaat(who)
        end
        local timed = ms ~= nil
        if timed and (not whole(ms, 60000) or not key(pic)) then
            return 0
        end
        if not timed then
            if #P.notes >= 32 then
                return 0
            end
        end
        local n = {
            id = id_(),
            contact = contact_,
            title = if head ~= "" then head elseif who ~= "" then who else "Phone",
            body = text,
        }
        if not timed then
            table.insert(P.notes, n)
        end
        if bit32.btest(flags, 8) then
            try("VISE::_SET_TEXT_LABEL", "u32,buf->b", contact_, buffer.fromstring(text .. "\0"))
        end
        if not bit32.btest(flags, 4) then
            vise.gameui.notice("toast", n.title, text, nil, if timed and ms > 0 then ms / 1000 else 4)
        end
        return n.id
    end
    own["VISE::_PHONE_NOTIFY"] = function(_, c, a, t, b, f, pic, ms)
        return notify(c, a, t, b, f, pic, ms)
    end
    local function thread(c)
        for i, t in P.threads do
            if t.contact == c then
                return t, i
            end
        end
        return nil
    end
    local function open_thread(c)
        local t = thread(c)
        if not t and #P.threads < 32 then
            t = { contact = c, list = {}, replies = {}, queue = {}, unread = 0, picks = {}, s = s }
            table.insert(P.threads, t)
        end
        return t
    end
    own["VISE::_SMS_SEND"] = function(_, c, b, way, stock)
        local text = words(b)
        if not whole(c) or c == 0 or not plain(text, 255) or (way ~= 0 and way ~= 1) then
            return 0
        end
        local t = open_thread(c)
        if not t or #t.list >= 64 then
            return 0
        end
        if whole(stock) and stock ~= 0 then
            try("VISE::_SET_TEXT_LABEL", "u32,buf->b", stock, buffer.fromstring(text .. "\0"))
        end
        local m = { id = id_(), out = way == 1, text = text }
        table.insert(t.list, m)
        if way == 0 then
            t.unread += 1
        end
        wake()
        return m.id
    end
    own["VISE::_SMS_SET_REPLIES"] = function(_, c, b)
        local text, list = words(b), {}
        if not whole(c) or c == 0 or not plain(text, 519, true, true) then
            return -1
        end
        if text ~= "" then
            for _, l in string.split(text, "\n") do
                if #list >= 8 or not plain(l, 63) then
                    return -1
                end
                table.insert(list, l)
            end
        end
        local t = thread(c)
        if not t then
            if #list == 0 then
                return 0
            end
            t = open_thread(c)
            if not t then
                return -1
            end
        end
        t.replies, t.queue = list, {}
        wake()
        return #list
    end
    local function answer(t, i)
        if i >= #t.replies or #t.list >= 64 or #t.queue >= 8 then
            return false
        end
        table.insert(t.list, { id = id_(), out = true, text = t.replies[i + 1] })
        table.insert(t.queue, i)
        return true
    end
    own["VISE::_SMS_POLL_REPLY"] = function(_, c, choice)
        if not whole(c) or c == 0 or type(choice) ~= "number" then
            return -1, 0
        end
        local t = thread(c)
        if choice == -2 then
            if not t then
                return 0, 0
            end
            local n = t.unread
            if t.opened then
                t.opened = nil
                t.unread = 0
                return 1, n
            end
            return 0, n
        elseif choice == -3 then
            return if t then table.remove(t.picks, 1) or -1 else -1, if t then t.unread else 0
        end
        if not t then
            return -1, 0
        end
        if choice >= 0 then
            return if answer(t, choice) then choice else -1, t.unread
        end
        local n = t.unread
        t.unread = 0
        return table.remove(t.queue, 1) or -1, n
    end
    own["VISE::_SMS_CLEAR_THREAD"] = function(_, c)
        if c == 0 then
            table.clear(P.threads)
            return true
        end
        local _, i = thread(c)
        if i then
            table.remove(P.threads, i)
        end
        return i ~= nil
    end
    -- one of the game's own messages. VISE writes it into the player's save; here it goes in VISL's list and the save stays as it is
    local TABLES = base + 0xC3137E8
    local function stock_thread(h)
        local root = u64(TABLES)
        local n, at =
            if root and root > 65536 then u32(root + 0x20) else nil,
            if root and root > 65536 then u64(root + 0x28) else nil
        if not n or n == 0 or n > 0x10000 or bit32.band(n, n - 1) ~= 0 or not at or at < 65536 then
            return nil
        end
        for probe = 0, math.min(n, 64) - 1 do
            local g, free = vm.read(at + bit32.band(bit32.rshift(h, 7) + probe, n - 1) * 0x390, 0x390), false
            if not g then
                return nil
            end
            for i = 0, 15 do
                local c, r = buffer.readu8(g, i), 0x10 + i * 0x38
                free = free or c >= 128
                if c == h % 128 and buffer.readu32(g, r) == h and buffer.readu32(g, r + 0x10) == h then
                    return buffer.readu32(g, r + 0x14)
                end
            end
            if free then
                return nil
            end
        end
        return nil
    end
    own["VISE::_ADD_TEXT_MESSAGE"] = function(_, h)
        local t = if whole(h) and h ~= 0 then stock_thread(h) else nil
        if not t or t == 0 or #P.texts >= 256 then
            return false
        end
        for _, m in P.texts do
            if m.message_hash == h then
                return false
            end
        end
        table.insert(P.texts, { thread_hash = t, slot = #P.texts, message_hash = h, state = 1 })
        local w = vm.label(0, h)
        vise.gameui.notice("toast", "New message", if w and w ~= "" then w else "Text message", nil, 5)
        return true
    end
    def("messages", function()
        local r = {}
        for i, m in P.texts do
            r[i] = table.clone(m)
        end
        return r
    end)

    -- 7. a call that comes in -----------------------------------------------------------------------------------------------------------------------------------
    own["VISE::_PHONE_INCOMING_CALL"] = function(_, c, a, b, flags)
        local who, status, r = words(a), words(b), P.ring
        if
            flags ~= 0
            or not whole(c)
            or not plain(who, 63)
            or not plain(status, 63, true)
            or r.phase == 1
            or r.phase == 2
        then
            return 0
        end
        P.ring = {
            phase = 1,
            id = id_(),
            contact = if c == 0 then vise.joaat(who) else c,
            who = who,
            status = if status == "" then "Incoming" else status,
            s = s,
        }
        wake()
        return P.ring.id
    end
    own["VISE::_PHONE_CALL_STATE"] = function(_, act)
        local r = P.ring
        if act ~= 0 and act ~= 1 then
            return 0, 0, 0
        end
        if act == 1 and r.phase == 1 then
            r.phase, r.status = 2, "Connected"
        end
        return r.phase, r.id, r.contact
    end
    own["VISE::_PHONE_END_CALL"] = function(_, why)
        local r = P.ring
        if why == 2 then
            if r.phase == 3 then
                P.ring = { phase = 0, id = 0, contact = 0 }
                return true
            end
            why = if r.phase == 1 then 1 else 0
        end
        if (why == 0 and r.phase == 2) or (why == 1 and r.phase == 1) then
            r.phase = 3
            return true
        end
        return false
    end

    -- 8. the social feed ----------------------------------------------------------------------------------------------------------------------------------------------
    local F = hub.social
    if not F then
        F = { profiles = {}, posts = {}, comments = {}, events = {}, next = { 1, 1, 1 }, likes = {}, said = {} }
        hub.social = F
    end
    local MAX = 1000000000
    local function find(list, id)
        for i, e in list do
            if e.id == id then
                return e, i
            end
        end
        return nil
    end
    local function emit(...)
        if #F.events >= 64 then
            table.remove(F.events, 1)
        end
        table.insert(F.events, { ... })
    end
    local function named(t)
        t = string.gsub(t, "^@", "", 1)
        return if #t >= 2 and #t <= 24 and not string.find(t, "[^%w_]") then t else nil
    end
    local function keyed(t)
        return #t <= 24 and not string.find(t, "[^%w_%-]")
    end
    local function count(v)
        return math.min(if whole(v) then v else 0, MAX)
    end
    local function of(post, all)
        local r = {}
        for _, c in F.comments do
            if c.post_id == post then
                table.insert(r, c)
            end
        end
        return r
    end
    local function comment(c)
        if #F.comments >= 256 or #of(c.post_id) >= 32 then
            return nil
        end
        c.id = F.next[3]
        F.next[3] += 1
        c.likes, c.liked = 0, false
        table.insert(F.comments, c)
        emit(5, c.id, c.post_id)
        return c.id
    end
    local SAVE = "@social" -- what the player liked and said, kept with this mod's settings
    local function keep()
        local likes, said = {}, {}
        for _, p in F.posts do
            local who = find(F.profiles, p.profile_id)
            if p.s == s and who and p.key ~= "" then
                local k = string.lower(who.handle .. "/" .. p.key)
                if p.persist and p.liked then
                    table.insert(likes, k)
                end
                for _, c in of(p.id) do
                    if c.player and (p.persist or c.persist) then
                        table.insert(said, { k, c.body, c.stamp })
                    end
                end
            end
        end
        if #likes + #said > 0 or s.store[SAVE] then
            s.store[SAVE] = { likes = likes, said = said }
            s.dirty = true
        end
    end
    do
        local was = s.store[SAVE]
        if type(was) == "table" then
            for _, k in was.likes or {} do
                F.likes[k] = true
            end
            for _, c in was.said or {} do
                table.insert(F.said, c)
            end
        end
    end
    own["VISE::_SOCIAL_REGISTER_PROFILE"] = function(_, h, d, b, pic, followers, following, cid, chash, flags)
        local handle, show_, bio, img = named(words(h)), words(d), words(b), key(pic)
        if
            not handle
            or not plain(show_, 48)
            or not plain(bio, 160, true)
            or not img
            or not whole(flags, 3)
            or #F.profiles >= 64
        then
            return 0
        end
        for _, p in F.profiles do
            if
                string.lower(p.handle) == string.lower(handle)
                or (cid ~= 0 and p.cid == cid)
                or (chash ~= 0 and p.chash == chash)
            then
                return 0
            end
        end
        local p = {
            id = F.next[1],
            handle = handle,
            name = show_,
            bio = bio,
            pic = img,
            verified = bit32.btest(flags, 1),
            persist = bit32.btest(flags, 2),
            followers = count(followers),
            following = count(following),
            cid = cid,
            chash = chash,
            s = s,
        }
        F.next[1] += 1
        table.insert(F.profiles, p)
        emit(1, p.id, 0)
        wake()
        return p.id
    end
    own["VISE::_SOCIAL_ADD_POST"] = function(_, who, img, cap, loc, stamp, likes, flags, k)
        local p, pic, c, l, t, kk = find(F.profiles, who), key(img), words(cap), words(loc), words(stamp), words(k)
        if
            not p
            or not pic
            or (pic == "0x0" and c == "")
            or not plain(c, 280, true)
            or not plain(l, 48, true)
            or not plain(t, 32, true)
            or not keyed(kk)
            or not whole(flags, 7)
            or #F.posts >= 128
        then
            return 0
        end
        if kk ~= "" then
            for _, q in F.posts do
                if q.profile_id == who and string.lower(q.key) == string.lower(kk) then
                    return 0
                end
            end
        end
        local q = {
            id = F.next[2],
            profile_id = who,
            pic = pic,
            caption = c,
            location = l,
            stamp = t,
            likes = count(likes),
            liked = bit32.btest(flags, 1),
            open = not bit32.btest(flags, 2),
            persist = bit32.btest(flags, 4),
            key = kk,
            act = "",
            s = s,
        }
        F.next[2] += 1
        table.insert(F.posts, q)
        emit(3, q.id, who)
        if kk ~= "" then
            local mark = string.lower(p.handle .. "/" .. kk)
            if F.likes[mark] then
                F.likes[mark] = nil
                if not q.liked then
                    q.liked = true
                    q.likes = math.min(q.likes + 1, MAX)
                end
            end
            for i = #F.said, 1, -1 do
                if F.said[i][1] == mark then
                    local o = table.remove(F.said, i)
                    comment({
                        post_id = q.id,
                        author = 0,
                        handle = "player",
                        player = true,
                        body = o[2],
                        stamp = o[3] or "",
                        persist = true,
                    })
                end
            end
        end
        return q.id
    end
    own["VISE::_SOCIAL_ADD_COMMENT"] = function(_, post, author, h, b, stamp, flags)
        local p, who, body, t = find(F.posts, post), words(h), words(b), words(stamp)
        if not p or not p.open or not plain(body, 240) or not plain(t, 32, true) or not whole(flags, 7) then
            return 0
        end
        local player, handle = bit32.btest(flags, 2), nil
        if author ~= 0 then
            local a = find(F.profiles, author)
            if not a then
                return 0
            end
            handle = if who == "" then a.handle else named(who)
            if not handle or string.lower(handle) ~= string.lower(a.handle) then
                return 0
            end
        elseif who ~= "" then
            handle = named(who)
            if not handle then
                return 0
            end
        elseif player then
            handle = "player"
        else
            return 0
        end
        local id = comment({
            post_id = post,
            author = author,
            handle = handle,
            player = player,
            body = body,
            stamp = t,
            persist = bit32.btest(flags, 4),
        })
        if id and player then
            keep()
        end
        return id or 0
    end
    local function like(kind, id, on)
        local e = if kind == 2 then find(F.posts, id) elseif kind == 3 then find(F.comments, id) else nil
        if not e then
            return -1
        end
        if e.liked ~= on then
            e.liked, e.likes = on, math.clamp(e.likes + (if on then 1 else -1), 0, MAX)
            emit(if kind == 2 then 6 else 7, id, e.likes)
            if kind == 2 then
                keep()
            end
        end
        return e.likes
    end
    own["VISE::_SOCIAL_SET_LIKE"] = function(_, kind, id, on)
        return like(kind, id, on == true or on == 1)
    end
    own["VISE::_SOCIAL_POLL_EVENT"] = function()
        local e = table.remove(F.events, 1)
        if not e then
            return 0, 0, 0
        end
        return e[1], e[2], e[3]
    end
    own["VISE::_SOCIAL_CLEAR"] = function()
        table.clear(F.profiles)
        table.clear(F.posts)
        table.clear(F.comments)
        table.clear(F.events)
        F.next = { 1, 1, 1 }
        emit(9, 0, 0)
        return true
    end
    local function drop_post(id)
        local _, i = find(F.posts, id)
        if not i then
            return false
        end
        for n = #F.comments, 1, -1 do
            if F.comments[n].post_id == id then
                table.remove(F.comments, n)
            end
        end
        table.remove(F.posts, i)
        emit(4, id, 0)
        return true
    end
    local function drop_profile(id)
        local _, i = find(F.profiles, id)
        if not i then
            return false
        end
        for n = #F.posts, 1, -1 do
            local q = F.posts[n]
            if q and q.profile_id == id then
                drop_post(q.id)
            end
        end
        table.remove(F.profiles, i)
        emit(2, id, 0)
        return true
    end
    own["VISE::_SOCIAL_REMOVE"] = function(_, kind, id)
        if kind == 1 then
            return drop_profile(id)
        elseif kind == 2 then
            return drop_post(id)
        elseif kind == 3 then
            local _, i = find(F.comments, id)
            if i then
                table.remove(F.comments, i)
            end
            return i ~= nil
        end
        return false
    end
    own["VISE::_SOCIAL_SET_IMAGE"] = function(_, id, img, u, v, w, h)
        local p, pic = find(F.posts, id), key(img)
        if not p or not pic or not (finite(u) and finite(v) and finite(w) and finite(h)) then
            return false
        end
        local none = w == 0 and h == 0
        if not none and (u < 0 or u > 1 or v < 0 or v > 1 or w <= 0 or w > 1 or h <= 0 or h > 1) then
            return false
        end
        p.pic, p.uv = pic, if none then nil else { u, v, w, h }
        return true
    end
    own["VISE::_SOCIAL_SET_INTERACT"] = function(_, id, b)
        local p, t = find(F.posts, id), words(b)
        if not p or not plain(t, 64, true) then
            return false
        end
        p.act = t
        return true
    end
    local function q(t)
        return '"' .. string.gsub(string.gsub(t, "\\", "\\\\"), '"', '\\"') .. '"'
    end
    own["VISE::_SOCIAL_SNAPSHOT"] = function(_, out_, room)
        if type(room) ~= "number" or room < 0 then
            return -1
        end
        local a, b = {}, {}
        for i, p in F.profiles do
            a[i] = string.format(
                '{"id":%d,"handle":%s,"display_name":%s,"bio":%s,"avatar_key":"%s","verified":%s,"followers":%d,"following":%d,"contact_id":%d,"contact_hash":"%s","persist":%s}',
                p.id,
                q(p.handle),
                q(p.name),
                q(p.bio),
                p.pic,
                tostring(p.verified),
                p.followers,
                p.following,
                p.cid or 0,
                key(p.chash) or "0x0",
                tostring(p.persist)
            )
        end
        for i = #F.posts, 1, -1 do
            local p, c = F.posts[i], {}
            for n, m in of(p.id) do
                c[n] = string.format(
                    '{"id":%d,"post_id":%d,"author_profile_id":%d,"author_handle":%s,"is_player":%s,"body":%s,"likes":%d,"liked_by_player":%s,"timestamp_label":%s,"persist":%s}',
                    m.id,
                    m.post_id,
                    m.author,
                    q(m.handle),
                    tostring(m.player),
                    q(m.body),
                    m.likes,
                    tostring(m.liked),
                    q(m.stamp),
                    tostring(m.persist)
                )
            end
            local uv = p.uv or { 0, 0, 0, 0 }
            table.insert(
                b,
                string.format(
                    '{"id":%d,"profile_id":%d,"image_key":"%s","caption":%s,"location":%s,"timestamp_label":%s,"likes":%d,"liked_by_player":%s,"allow_comments":%s,"persist":%s,"key":%s,"on_interact":%s,"has_uv":%s,"uv":[%.6g,%.6g,%.6g,%.6g],"comments":[',
                    p.id,
                    p.profile_id,
                    p.pic,
                    q(p.caption),
                    q(p.location),
                    q(p.stamp),
                    p.likes,
                    tostring(p.liked),
                    tostring(p.open),
                    tostring(p.persist),
                    q(p.key),
                    q(p.act),
                    tostring(p.uv ~= nil),
                    uv[1],
                    uv[2],
                    uv[3],
                    uv[4]
                )
                    .. table.concat(c, ",")
                    .. "]}"
            )
        end
        local text = '{"ok":true,"closed":false,"profiles":['
            .. table.concat(a, ",")
            .. '],"posts":['
            .. table.concat(b, ",")
            .. '],"game":{"catalog_matched":false,"feed_writer":false,"ui_lock_rva":"0x0","push_disabled":false}}'
        if type(out_) == "buffer" and #text < room and #text < buffer.len(out_) then
            buffer.writestring(out_, 0, text)
            buffer.writeu8(out_, #text, 0)
        end
        return #text + 1
    end

    -- 9. the panel beside the phone: L1 / R1 choose, R3 opens, L3 goes back -------------------------------------------------------------------------------------------
    local WHITE, SOFT, DARK, PINK, LINE, GREEN, RED =
        { 255, 255, 255, 1 },
        { 190, 190, 205, 1 },
        { 14, 12, 22, 0.94 },
        { 255, 92, 160, 1 },
        { 255, 92, 160, 0.28 },
        { 90, 220, 130, 1 },
        { 255, 90, 90, 1 }
    local function who(c)
        for _, e in P.contacts do
            if e.id == c or vise.joaat(e.name) == c then
                return e.name
            end
        end
        return vm.label(0, c) or string.format("%08X", c)
    end
    local function items(inside) -- what the page shows: words, small words, dot, what R3 does
        local r, pg = {}, P.page
        local function add(t, sub, dot, act, off)
            table.insert(r, { t = t, sub = sub, dot = dot, act = act, off = off })
        end
        if pg.what == "contact" then
            local e = find(P.contacts, pg.id)
            if not e then
                P.page = { what = "home", at = 1 }
                return items(inside)
            end
            if e.arm then
                add("Call", "", false, function()
                    for _, o in P.contacts do
                        o.call = nil
                    end
                    e.call = call(e.s, e.name, "Calling", e.icon, "0x0", "ringing")
                    event(e, "call")
                end)
            end
            for i, c in e.list do
                add(c, "", false, function()
                    event(e, "choice", i - 1)
                end)
            end
            return r, e.name
        elseif pg.what == "thread" then
            local t = thread(pg.id)
            if not t then
                P.page = { what = "home", at = 1 }
                return items(inside)
            end
            for i = math.max(1, #t.list - 5), #t.list do
                local m = t.list[i]
                add(m.text, if m.out then "You" else who(t.contact), false, nil)
            end
            for i, c in t.replies do
                add("> " .. c, "", false, function()
                    if answer(t, i - 1) then
                        table.insert(t.picks, i - 1)
                        if #t.picks > 8 then
                            table.remove(t.picks, 1)
                        end
                    end
                end)
            end
            return r, who(t.contact)
        elseif pg.what == "feed" then
            for i = #F.posts, 1, -1 do
                local p = F.posts[i]
                local a = find(F.profiles, p.profile_id)
                add(
                    (if a then "@" .. a.handle else "?") .. "  " .. p.caption,
                    p.likes
                        .. (if p.liked then " likes, you too" else " likes")
                        .. (if p.location ~= "" then " - " .. p.location else ""),
                    p.liked,
                    function()
                        like(2, p.id, not p.liked)
                        if p.act ~= "" then
                            emit(8, p.id, p.profile_id)
                        end
                    end
                )
            end
            return r, "Feed"
        end
        if not inside then
            for _, a in P.apps do
                add(a.label, "App", a.dot, function()
                    a.opened += 1
                    P.open = a.id
                end, a.locked)
            end
        end
        for _, e in P.contacts do
            add(e.name, if e.sub ~= "" then e.sub else "Contact", false, function()
                e.called += 1
                event(e, "select")
                if e.arm or #e.list > 0 then
                    P.page = { what = "contact", id = e.id, at = 1 }
                end
            end)
        end
        for _, t in P.threads do
            add(who(t.contact), if t.unread > 0 then t.unread .. " new" else "Messages", t.unread > 0, function()
                t.opened = true
                P.page = { what = "thread", id = t.contact, at = 99 }
            end)
        end
        if #F.posts > 0 then
            add("Feed", #F.posts .. " posts", false, function()
                P.page = { what = "feed", at = 1 }
            end)
        end
        return r, "Mods"
    end
    local function press(n)
        return vise.input.pad_just_pressed(n)
    end
    local function card(D, x, y, name, status, on, hint)
        D.round_rect(x, y, 380, if hint then 150 else 112, 12, DARK)
        D.rect(x, y + 14, 4, 84, if on then GREEN else PINK)
        D.text(name, x + 24, y + 16, { size = 32, color = WHITE, wrap = 340 })
        D.text(status, x + 24, y + 62, { size = 22, color = SOFT, wrap = 340 })
        if hint then
            D.text(hint, x + 24, y + 108, { size = 20, color = PINK, wrap = 340 })
        end
    end
    function show(D)
        if P.painter ~= s then
            return #P.apps + #P.contacts + #P.threads + #F.posts > 0
                or P.call ~= nil
                or P.ring.phase == 1
                or P.ring.phase == 2
        end
        local wide, c, r = D.width(), P.call, P.ring
        local x, y = P.rect[1] * wide - 410, P.rect[2] * 1080
        if c then
            card(D, x, y - 170, c.caller, c.status, c.state == "connected")
        elseif r.phase == 1 or r.phase == 2 then
            card(
                D,
                x,
                y - 170,
                r.who,
                r.status,
                r.phase == 2,
                if r.phase == 1 then "[right] Answer    [left] Decline" else "[left] Hang up"
            )
            if press("DPAD_RIGHT") and r.phase == 1 then
                r.phase, r.status = 2, "Connected"
            elseif press("DPAD_LEFT") then
                r.phase = 3
            end
        end
        local busy = c ~= nil or r.phase == 1 or r.phase == 2
        if #P.apps + #P.contacts + #P.threads + #F.posts == 0 then
            return busy
        end
        if P.host == 1 then
            return busy
        end -- all of it is inside the phone
        if P.token ~= 0 or not out() then
            return true
        end
        local list, head = items()
        local pg = P.page
        pg.at = math.clamp(pg.at, 1, math.max(#list, 1))
        if #list > 0 then
            if press("R1") then
                pg.at = pg.at % #list + 1
            elseif press("L1") then
                pg.at = (pg.at - 2) % #list + 1
            end
        end
        local top = math.clamp(pg.at - 3, 1, math.max(1, #list - 6))
        D.round_rect(x, y, 380, 520, 14, DARK)
        D.text(head, x + 24, y + 16, { size = 30, color = PINK, wrap = 330 })
        D.rect(x + 24, y + 58, 332, 2, LINE)
        for i = top, math.min(#list, top + 6) do
            local e, ey = list[i], y + 68 + (i - top) * 56
            if i == pg.at then
                D.round_rect(x + 12, ey, 356, 52, 8, LINE)
            end
            local t = if #e.t > 34 then string.sub(e.t, 1, (utf8.offset(e.t, 0, 32) or 32) - 1) .. "..." else e.t
            D.text(t, x + 24, ey + 4, { size = 22, color = if e.off then SOFT else WHITE })
            D.text(e.sub, x + 24, ey + 30, { size = 16, color = SOFT })
            if e.dot then
                D.round_rect(x + 340, ey + 20, 12, 12, 6, PINK)
            end
        end
        D.text(
            if pg.what == "home" then "L1 / R1 choose    R3 open" else "L1 / R1 choose    R3 pick    L3 back",
            x + 24,
            y + 480,
            { size = 18, color = SOFT }
        )
        local e = list[pg.at]
        if press("R3") and e and e.act and not e.off then
            e.act()
        elseif press("L3") and pg.what ~= "home" then
            P.page = { what = "home", at = 1 }
        end
        return true
    end
    -- 10. inside the phone: the apps of mods, and one app "Mods" with the contacts, texts and the feed ------------------------------------------------------------------
    local MODS = 1
    local function app_line(id, slug, dot, lock, icon, label, words_, pic)
        return table.concat(
            { "A", id, slug, if dot then 1 else 0, if lock then 1 else 0, icon, line(label, 47), words_, pic },
            "\t"
        )
    end
    local function tell()
        local d = {}
        if #P.contacts + #P.threads + #F.posts > 0 then
            local list, head = items(true)
            local home, new = P.page.what == "home", false
            P.acts = {}
            if not home then
                table.insert(list, 1, {
                    t = "< Back",
                    sub = "",
                    act = function()
                        P.page = { what = "home", at = 1 }
                    end,
                })
            end
            local from = P.page.from or 1
            if from > #list then
                from = 1
            end
            local rows_ = {}
            for i = from, #list do
                if #rows_ == 23 and i < #list then
                    table.insert(P.acts, function()
                        P.page.from = i
                    end)
                    table.insert(rows_, "R\t0\tMore...\t")
                    break
                end
                local e = list[i]
                table.insert(P.acts, if e.act and not e.off then e.act else false)
                table.insert(
                    rows_,
                    "R\t"
                        .. (if e.sub == "Contact" then 1 elseif e.dot or e.sub == "Messages" then 2 else 0)
                        .. "\t"
                        .. line(e.t, 200)
                        .. "\t"
                        .. line(e.sub, 200)
                )
            end
            if from > 1 then
                table.insert(P.acts, function()
                    P.page.from = nil
                end)
                table.insert(rows_, "R\t0\tFirst ones\t")
            end
            for _, t in P.threads do
                new = new or t.unread > 0
            end
            table.insert(
                d,
                app_line(MODS, "visl_mods", new, false, "0x0", "Mods", if home then "" else line(head, 200), "")
            )
            for i = 1, math.min(#rows_, 24) do
                table.insert(d, rows_[i])
            end
        end
        for _, a in P.apps do
            if a.stock == 0 then
                table.insert(d, app_line(a.id, a.slug, a.dot, a.locked, a.icon, a.label, a.words, a.pic))
                for _, v in a.list do
                    table.insert(d, "R\t" .. v[3] .. "\t" .. v[1] .. "\t" .. v[2])
                end
            end
        end
        local doc = table.concat(d, "\n")
        if doc ~= P.doc and vm.out("@phone", doc) then
            P.doc = doc
        end
    end
    local function host()
        for _ = 1, 32 do
            local on, id, what, row = vm.tel()
            P.host = on
            if not id then
                break
            end
            local a = find(P.apps, id)
            if what == 1 and id == MODS then
                local act = P.acts[row + 1]
                if act then
                    act()
                end
            elseif what == 1 and a then
                if #a.taps < 16 then
                    table.insert(a.taps, row + 1)
                end
            elseif what == 2 and not (a and a.locked) then
                P.open = id
                if a then
                    a.opened += 1
                end
            elseif what == 3 and P.open == id then
                P.open = nil
                if id == MODS then
                    P.page = { what = "home", at = 1 }
                end
            end
        end
        if (P.told or 0) <= api.clock() then
            P.told = api.clock() + 100
            tell()
        end
    end
    local function shared_(fn)
        local old = api.mark("VISL/phone")
        fn()
        api.mark(old)
    end -- one script does it for the apps of all mods: not that mod's time
    each(function()
        if P.painter == s then
            shared_(host)
        end
    end)
    each(function()
        if not P.painter and (#P.apps + #P.contacts + #P.threads + #F.posts > 0 or P.call or P.ring.phase == 1) then
            P.painter = s
            wake()
        end
        if P.painter == s then
            shared_(look)
        end
    end)
    vise.on_unload(function()
        for _, list in { P.apps, P.contacts, P.threads } do
            for i = #list, 1, -1 do
                if list[i].s == s then
                    table.remove(list, i)
                end
            end
        end
        for i = #F.profiles, 1, -1 do
            local p = F.profiles[i]
            if p and p.s == s then
                drop_profile(p.id)
            end
        end
        for k in held do
            local w = P.watch[k]
            if w then
                w.n -= 1
                if w.n == 0 then
                    P.watch[k] = nil
                    if string.sub(k, 1, 1) == "l" then
                        vm.phrows(1, w.hash)
                    end
                end
            end
        end
        for h in lent do
            vm.label(2, h)
        end
        if P.call and P.call.s == s then
            P.call = nil
        end
        if P.ring.s == s then
            P.ring = { phase = 0, id = 0, contact = 0 }
        end
        if P.token ~= 0 and P.who == s then
            P.token, P.tag = 0, nil
        end
        if P.painter == s then
            P.painter = nil
        end
        P.page = { what = "home", at = 1 }
    end)
end
