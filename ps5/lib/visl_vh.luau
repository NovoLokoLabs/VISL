-- VISL: the Luau side of ViceHook.dll (win/vh.h). One hidden script for each ViceHook mod, called by it through vm.door: a name and what was given -> what comes back,
-- then what goes into the places the mod handed over (packed as ViceHook's main.h has it). Rules after VISE's ViceHook bridge by letilav0, MIT; the work is done by VISL's vise commands.
local vise = vise
local vm, order, MOD, from_json, to_json, now = table.unpack(vise.inside)
local F, NONE = {}, string.rep("\0", 16)
local H = vm.vicehook or { id = 0, owner = {}, owners = {}, claims = {}, tags = {}, wheel = {} } -- what all ViceHook mods share
vm.vicehook = H
local ME, pack = {}, string.pack
local function next_id()
    H.id += 1
    return H.id
end
local function has(k)
    return vise.native.resolve(k) ~= nil
end
local function N(name, sig, ...)
    local r = table.pack(pcall(vise.native.call, name, sig, ...))
    if not r[1] then
        return nil
    end
    return table.unpack(r, 2, r.n)
end
local function ask(f, ...)
    local ok, a, b, c, d = pcall(f, ...)
    if not ok then
        return nil
    end
    return a, b, c, d
end
local function fin(v)
    return type(v) == "number" and v == v and v > -1e30 and v < 1e30
end
local function yes(v)
    return if v == true or (type(v) == "number" and v ~= 0) then 1 else 0
end
local function text(t, most, none, lines)
    return type(t) == "string"
        and #t <= most
        and (none or t ~= "")
        and not string.find(if lines then string.gsub(t, "[\r\n]", "") else t, "[%c\127]")
        and utf8.len(t) ~= nil
end
local function T(t)
    return #t, t
end
local function valid(e)
    return e ~= nil and e ~= NONE
end
local function v3(p)
    if not p then
        return nil
    end
    local x, y, z = string.unpack("<fff", p)
    if fin(x) and fin(y) and fin(z) then
        return x, y, z
    end
    return nil
end
local function u32s(t, cap)
    local r = table.create(cap)
    for i = 1, math.min(#t, cap) do
        r[i] = pack("<I4", t[i] % 4294967296)
    end
    return table.concat(r)
end
local function rows(t, cap)
    return #t, table.concat(t, "", 1, math.min(#t, math.max(cap, 0)))
end
local function label(h)
    return ask(vm.label, 0, h) or ""
end
local function there(e)
    return valid(e) and N("ENTITY::DOES_ENTITY_EXIST", "h->b", e) == true
end
local function car(e)
    return there(e) and N("ENTITY::IS_ENTITY_A_VEHICLE", "h->b", e) == true
end
local function ped(e)
    return there(e) and N("ENTITY::IS_ENTITY_A_PED", "h->b", e) == true
end
local function me()
    local p = N("PLAYER::PLAYER_PED_ID", "->h")
    return if valid(p) then p else nil
end
local every, away = {}, {} -- each frame; when the mod goes
vise.on_tick(function()
    for _, f in every do
        f()
    end
end)
vise.on_unload(function()
    for _, f in away do
        pcall(f)
    end
end)
local told = {}
local function once(t)
    if not told[t] then
        told[t] = true
        vise.log(t)
    end
end

-- what takes longer than a frame: the answer "wait" and a number, and the doorway asks again with it in the next one ---------------------------------------------
local waits = {}
local function later(f, ms, own)
    local id = next_id()
    waits[id] = { f = f, till = now() + ms, own = own }
    return "wait", id
end
function F.again(id)
    local w = waits[id]
    if not w then
        return 0
    end
    local r = table.pack(w.f())
    if r[1] == nil and now() < w.till then
        return "wait", id
    end
    waits[id] = nil
    if r[1] == nil then
        return 0
    end
    return table.unpack(r, 1, r.n)
end
local late = {} -- goes on although nobody waits for it: the mod has its number already
function F.drop(id)
    local w = waits[id]
    waits[id] = nil
    if not w or not w.own then
        return 0
    end
    table.insert(late, w)
    return w.own
end
table.insert(every, function()
    for i = #late, 1, -1 do
        local w = late[i]
        if w.f() ~= nil or now() > w.till then
            table.remove(late, i)
        end
    end
end)

-- calls into the mod (rows the player picked): the doorway fetches them once a frame ---------------------------------------------------------------------------------
local calls, asked = {}, 0
function F.next_call()
    local c = table.remove(calls, 1)
    if not c then
        return 0
    end
    return c[1], c[2], c[3]
end
function F.menu_asked()
    local p = asked
    asked = 0
    return p
end

-- buttons kept from the game: by the game's names of what they do, frame by frame ----------------------------------------------------------------------------------
local DOES = {} -- as text: the numbers are names, not places in the game
for b, l in
    {
        [0x1000] = "43DBF61F 37933367 C7B5340A 8FFC75D6",
        [0x2000] = "308588E6 22A3B800 156F7119 E30CD707 B2F377E8 06052D11",
        [0x4000] = "FBD7B3E6 A4DB0458 6DB8C62F D9D0E1C0",
        [0x8000] = "D596CFB0 771D6E13 7C0162C0 CEFD9220 FEFAB9B4",
        [0x100] = "CBD5B26E E624C062 E885EF16 AC4BD4F1 9469BE68",
        [0x200] = "110AD1D2 91E9231C 17BEC168 DE794E3E 65D24C98",
        [0x40] = "DB096B85 63A0D258",
        [0x80] = "9959A6F0 F8982F00 CEE12B50",
        [0x20] = "7F8D09B8",
        [1] = "4CF871D0",
        [2] = "0F39B3D4 4403F97F B1DA5574 05CA7C52 972F8D1E",
        [4] = "AD7FCC5B 1AF81D9E A65EBAB4 22E0F7E7 9785CE13",
        [8] = "65F9EC5B 82A9B758 DEB34313 F6BB7378 424BD2D2 7DCA9C75 B73BCA77 F19BE385",
        [0x10000] = "F84FA74F",
        [0x20000] = "07CE1E61 889A626F",
        [0x40000] = "4D8FB4C1 FDA83190",
        [0x80000] = "A987235F D2047988",
    }
do
    DOES[b] = {}
    for h in string.gmatch(l, "%x+") do
        table.insert(DOES[b], tonumber(h, 16))
    end
end
local kept = {}
local function keep(mask, ms)
    for b in DOES do
        if bit32.btest(mask, b) then
            kept[b] = now() + ms
        end
    end
end
local function block()
    local t = now()
    for b, till in kept do
        if till < t then
            kept[b] = nil
        else
            for _, h in DOES[b] do
                N("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, h, false)
            end
        end
    end
end
table.insert(every, block)
function F.blockGameInput(what)
    if bit32.btest(what, 2) then
        keep(0xF00F, 60)
        block()
    end
end
function F.holdGamePad(_, mask)
    if bit32.band(mask, bit32.bnot(255 * 4096 + 0x3FF)) ~= 0 then
        return 0
    end
    mask = bit32.band(mask, bit32.bnot(0x10))
    if mask == 0 then
        return 0
    end
    keep(mask, 60)
    block()
    return 1
end
local menu_on = false
function F.menu_held(on)
    menu_on = on == 1
    if menu_on then
        keep(0xF00F, 100)
    else
        for b in kept do
            kept[b] = math.min(kept[b], now() + 200)
        end
    end
    return 1
end

-- about the game and VISL ---------------------------------------------------------------------------------------------------------------------------------------------
function F.getHookBuild()
    return T("0.34.0 VISL (PS5)")
end
function F.gameStoryKnown()
    return yes(ask(vise.story.flow_is_running) ~= nil)
end
function F.getGameBuildName()
    return T("PS5")
end
function F.getNativeCount()
    return vm.resolve()
end
function F.getLayerName()
    return T("PS5")
end
function F.getLogPath()
    return T("")
end
function F.getPatterns()
    return T("VISE engine pattern inventory unavailable")
end
function F.gameInView()
    return 1
end
function F.nativeExists(id)
    return yes(has(id))
end
function F.by_name(h) -- for ScriptHook VI: hash of a command's name -> its id. The list (win/names.py) has 12 bytes each, sorted: hash, id
    if H.names == nil then
        local f = vm.load("lib/visl_names", {})
        local ok, t = pcall(f)
        H.names = if ok and type(t) == "string" then buffer.fromstring(t) else false
    end
    local t = H.names
    if not t then
        return 0
    end
    local a, b = 0, buffer.len(t) // 12
    while a < b do
        local m = (a + b) // 2
        if buffer.readu32(t, m * 12) < h then
            a = m + 1
        else
            b = m
        end
    end
    if a * 12 < buffer.len(t) and buffer.readu32(t, a * 12) == h then
        return 1, buffer.readstring(t, a * 12 + 4, 8)
    end
    return 0
end
function F.json(t)
    if utf8.len(t) == nil then
        return "null"
    end
    if pcall(from_json, t) then
        return t
    end
    return to_json(t, 0)
end
function F.poke(at, bytes)
    local ok, done = pcall(vm.poke, at, buffer.fromstring(bytes))
    return yes(ok and done ~= false and done ~= nil)
end
function F.showNotification(t)
    if t and t ~= "" then
        ask(vise.gameui.notice, "toast", nil, string.sub(t, 1, 500), nil, 5)
    end
end

-- making and giving -----------------------------------------------------------------------------------------------------------------------------------------------------
local function spawn(kind, model, p, heading, and_then)
    local x, y, z = v3(p)
    if not x or not fin(heading) or tonumber(string.sub(model, 3), 16) == 0 then
        return 0
    end
    local id
    if kind == "OBJECT" then
        id = N("VISE::_CREATE_OBJECT_TRACKED", "u64,v3,b->u32", model, x, y, z, false)
    else
        id = N("VISE::_CREATE_" .. kind .. "_TRACKED", "u64,v3,f32->u32", model, x, y, z, heading)
    end
    if type(id) ~= "number" or id == 0 then
        return 0
    end
    return later(function()
        local st, h = N("VISE::_CREATE_RESULT", "u32->i32,h", id)
        if st == 1 then
            return nil
        end
        N("VISE::_CREATE_RELEASE", "u32->b", id)
        if st ~= 2 or not valid(h) then
            return 0
        end
        return if and_then then and_then(h) else 1, h
    end, 12500)
end
function F.spawnObject(m, p)
    return spawn("OBJECT", m, p, 0)
end
function F.spawnVehicle(m, p, h)
    return spawn("VEHICLE", m, p, h)
end
function F.spawnPed(m, p, h)
    return spawn("PED", m, p, h)
end
function F.spawnPedOutfit(m, p, h, outfit)
    return spawn("PED", m, p, h, function(e)
        return F.outfitApply(e, outfit)
    end)
end
function F.giveWeapon(p, w) -- through the inventory, then the 250 rounds the game's weapon cheats come with
    if not valid(p) or w == 0 or yes(N("VISE::_GIVE_ITEM_TO_PED", "h,u32,i32->i32", p, w, 1)) == 0 then
        return 0
    end
    return later(function()
        if N("WEAPON::HAS_PED_GOT_WEAPON", "h,u32,i32,b->b", p, w, 0, false) ~= true then
            return nil
        end
        local kind = N("WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON", "h,u32->u32", p, w) or 0
        if kind ~= 0 and (N("WEAPON::GET_PED_AMMO_BY_TYPE", "h,u32->i32", p, kind) or 250) < 250 then
            N("WEAPON::SET_PED_AMMO_BY_TYPE", "h,u32,i32->", p, kind, 250)
        end
        return 1
    end, 2000)
end
function F.giveItem(p, key, n)
    if not valid(p) or key == 0 or n < 1 or n > 65535 then
        return 0
    end
    return yes(N("VISE::_GIVE_ITEM_TO_PED", "h,u32,i32->i32", p, key, n))
end
function F.itemCount(p, key)
    if not valid(p) or key == 0 then
        return -1
    end
    local inv = N("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED", "h->i32", p)
    if not inv or inv <= 0 then
        return -1
    end
    local n = N("INVENTORY::_INVENTORY_GET_ITEM_QUANTITY_WITH_ITEMID", "i32,u32,b->i32", inv, key, false)
    if not n then
        return -1
    end
    if n == 0 and N("VISE::_WARDROBE_HAS_ITEM", "h,u32->b", p, key) == true then
        n = 1
    end
    return math.max(n, 0)
end

-- money ------------------------------------------------------------------------------------------------------------------------------------------------------------------
local WALLET, STASH = 0x96F2DE61, 0xA1768710
local function cash(place, n)
    local v = N("VISE::_ADD_CASH", "u32,i64->i64", place, n)
    return tonumber(v) or -1
end
function F.addStoryCash()
    return yes(cash(WALLET, 250000) >= 0)
end
function F.moneyGet(w)
    if w == 0 then
        return cash(WALLET, 0)
    elseif w == 1 then
        return cash(STASH, 0)
    elseif w == 2 then
        return tonumber(N("VISE::_GET_BANK_BALANCE", "->i64")) or -1
    end
    return -1
end
function F.moneyAdd(w, n)
    if n == 0 or n < -999999999 or n > 999999999 then
        return 0
    end
    if w == 0 then
        return yes(cash(WALLET, n) >= 0)
    elseif w == 1 then
        return if n < 1 then 0 else yes(cash(STASH, n) >= 0)
    end
    if w ~= 2 or n < 1 or n > 16777216 then
        return 0
    end
    return yes((tonumber(N("VISE::_BANK_CREDIT", "i64->i64", n)) or 0) > 0)
end

-- the story --------------------------------------------------------------------------------------------------------------------------------------------------------------
local function busy()
    local st = ask(vise.story.flow_status)
    return st == "queued" or st == "running", st
end
function F.flowRun(line)
    local w = {}
    for x in string.gmatch(line or "", "%S+") do
        table.insert(w, x)
    end
    local function bad(t)
        t = "error: " .. t
        return 0, t
    end
    local c = w[1]
    if c == "jump" then
        local node = tonumber(string.match(w[2] or "", "^0?[xX]?(%x+)$") or "", 16)
        if not node or node == 0 or node > 4294967295 then
            return bad("usage: jump NODE")
        end
        if w[3] then
            return bad("VISE story flow accepts one node and the default jump settings")
        end
        local ok, why = ask(vise.story.run_flow, node)
        if not ok then
            return bad(tostring(why or "VISE story flow refused the node"))
        end
        return 1, string.format("Queued story flow jump 0x%08X", node)
    elseif
        c == "start"
        or c == "stop"
        or c == "post"
        or c == "pass"
        or c == "arm"
        or c == "node"
        or c == "guid"
        or c == "finished"
    then
        return bad("story graph runner unavailable in VISE")
    elseif c == "launch" then
        return bad(
            if not w[2] or w[4] then "usage: launch SCRIPT [STAGE_HASH]" else "unknown or unsafe mission replay script"
        )
    elseif c and c ~= "status" and c ~= "ctl" and c ~= "active" then
        return bad("unknown flow command")
    end
    if w[3] or (w[2] and (c ~= "active" or not tonumber(w[2]))) then
        return bad("usage: active [COUNT]")
    end
    local st, node = ask(vise.story.flow_status)
    if not st then
        return bad("VISE mission flag or script thread iterator unavailable")
    end
    local t = string.format(
        "VISE story flow: %s%s\nVISE mission replay: %s",
        st,
        if node and node ~= 0 then string.format(" 0x%08X", node) else "",
        if ask(vise.story.is_mission_active) then "mission active" else "free roam"
    )
    if c == "active" then
        local all = {}
        for i = 0, math.min(ask(vise.story.flow_active_count) or 0, tonumber(w[2]) or 300) - 1 do
            table.insert(all, string.format("\n0x%08X", ask(vise.story.flow_active_node, i) or 0))
        end
        t ..= table.concat(all)
    end
    return 1, t
end
function F.getFlowState(out)
    if not out then
        return 0
    end
    local on, n = ask(vise.story.flow_is_running), ask(vise.story.flow_active_count)
    if on == nil or on == false and n == nil then
        return 0, pack("<i4i4i4i4", 0, 0, 0, 0)
    end
    local b, mission = busy(), ask(vise.story.is_mission_active)
    return 1, pack("<i4i4i4i4", yes(on), yes(on), yes(b or mission), tonumber(n) or 0)
end
function F.setFlowRunning(want)
    want = want ~= 0
    local on, hub = ask(vise.story.flow_is_running), vm.hub
    if on == nil or not hub.flow_set or busy() then
        return 0
    end
    if want and not on and not hub.flow_mine() then
        return 0
    end -- as ViceHook: only what a mod stopped is started
    if not hub.flow_set(want, ME) then
        return 0
    end
    return later(function()
        local ok = hub.flow_done()
        if ok ~= nil then
            return yes(ok)
        end
    end, 6000)
end
table.insert(away, function()
    if vm.hub and vm.hub.flow_leave then
        vm.hub.flow_leave(ME)
    end
end)
function F.getFlowActiveNodes(cap)
    local n = ask(vise.story.flow_active_count)
    if type(n) ~= "number" then
        return -1
    end
    local t = {}
    for i = 0, math.min(n, cap) - 1 do
        t[i + 1] = ask(vise.story.flow_active_node, i) or 0
    end
    return n, u32s(t, cap)
end

-- cars -------------------------------------------------------------------------------------------------------------------------------------------------------------------
local function parts(v)
    local n = N("VISE::_GET_VEHICLE_PART_COUNT", "h->i32", v)
    if not n or n < 0 then
        return nil
    end
    local t = {}
    for i = 1, n do
        t[i] = N("VISE::_GET_VEHICLE_PART_ID_AT", "h,i32->u32", v, i - 1) or 0
    end
    return t
end
function F.getVehicleParts(v, cap)
    if not car(v) then
        return -1
    end
    local t = parts(v)
    if not t then
        return -1
    end
    return #t, u32s(t, cap)
end
local function part(v, p, on)
    if p == 0 or not car(v) then
        return 0
    end
    local slot = N("VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT", "u32->u32", p)
    if not slot or slot == 0 or slot == 4294967295 then
        return 0
    end
    local ok = if on
        then pcall(vise.native.call, "VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE", "h,u32,u32->", v, p, 0)
        else pcall(vise.native.call, "VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE", "h,u32->", v, p)
    return yes(ok)
end
function F.addVehiclePart(v, p)
    return part(v, p, true)
end
function F.removeVehiclePart(v, p)
    return part(v, p, false)
end
function F.vehicleModFits(v, p) -- from the car's own list of parts the shops offer; a part that is not in it cannot be told
    if p == 0 or not car(v) then
        return -1
    end
    local kit = N("VISE::_GET_VEHICLE_MOD_KIT_HASH", "h->u32", v)
    if not kit or kit == 0 then
        return -1
    end
    local n = N("VISE::_GET_VEHICLE_MOD_KIT_GROUP_COUNT", "u32->i32", kit) or -1
    if n < 0 then
        return -1
    end
    for g = 0, n - 1 do
        for i = 0, (N("VISE::_GET_VEHICLE_MOD_KIT_ITEM_COUNT", "u32,i32->i32", kit, g) or 0) - 1 do
            if N("VISE::_GET_VEHICLE_MOD_KIT_ITEM_HASH", "u32,i32,i32->u32", kit, g, i) == p then
                return 1
            end
        end
    end
    return if (N("VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT", "u32->u32", p) or 0) ~= 0 then 0 else -1
end
local TOP, handled = 0xB52D7A76, {}
local function field(f)
    return if f == TOP then 0xF4AD9F47 else f
end
function F.vehicleHandlingSet(v, f, x)
    if not valid(v) or f == 0 or not fin(x) then
        return 0
    end
    local ok = yes(N("VISE::_SET_VEHICLE_HANDLING_F32", "h,u32,f32->b", v, field(f), x))
    if ok == 1 then
        handled[v] = true
    end
    return ok
end
function F.vehicleHandlingGet(v, f)
    if not valid(v) or f == 0 then
        return 0, "\0\0\0\0"
    end
    local ok, x = N("VISE::_GET_VEHICLE_HANDLING_F32", "h,u32->b,f32", v, field(f))
    if yes(ok) == 0 or not fin(x) then
        return 0, "\0\0\0\0"
    end
    return 1, pack("<f", x)
end
function F.vehicleHandlingReset(v)
    if valid(v) then
        N("VISE::_RESET_VEHICLE_HANDLING", "h->b", v)
        handled[v] = nil
        return
    end
    for h in handled do
        N("VISE::_RESET_VEHICLE_HANDLING", "h->b", h)
    end
    table.clear(handled)
end
table.insert(away, function()
    F.vehicleHandlingReset()
end)
function F.vehiclePlateGet(v)
    if not valid(v) then
        return 0, ""
    end
    local b = buffer.create(16)
    local n = N("VISE::_GET_VEHICLE_PLATE_TEXT", "h,buf,i32->i32", v, b, 16)
    if not n or n < 1 then
        return 0, ""
    end
    return 1, buffer.readstring(b, 0, n)
end
function F.vehiclePlateSet(v, t)
    if not valid(v) or not t or #t > 8 then
        return 0
    end
    t = string.upper(t)
    if string.find(t, "[^A-Z0-9 ]") then
        return 0
    end
    return yes(N("VISE::_SET_VEHICLE_PLATE_TEXT", "h,str->b", v, t .. string.rep(" ", 8 - #t)))
end
local SLOT =
    { [0xFDB508CB] = 1, [0x96853611] = 2, [0x5A3D8325] = 3, [0xE2A9482F] = 4, [0x32A87BF6] = 4, [0xCA4430C4] = 5 }
local function paints()
    if H.paints then
        return H.paints
    end
    local n, r = N("VISE::_GET_PAINT_COUNT", "->i32"), { {}, {}, {}, {}, {} }
    if not n or n < 1 then
        return nil
    end
    for i = 0, n - 1 do
        local key, c = N("VISE::_GET_PAINT_INFO_AT", "i32->u32,u32", i)
        if key and key ~= 0 then
            local h = N("VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT", "u32->u32", key)
            local s = if h and h ~= 0 and h ~= 4294967295 then SLOT[h] else 1
            if s then
                table.insert(
                    r[s],
                    {
                        key,
                        bit32.bor(
                            bit32.lshift(bit32.band(c or 0, 255), 16),
                            bit32.band(c or 0, 0xFF00),
                            bit32.band(bit32.rshift(c or 0, 16), 255)
                        ),
                    }
                )
            end
        end
    end
    H.paints = r
    return r
end
local function lab(c)
    local function lin(v)
        v /= 255
        return if v <= 0.04045 then v / 12.92 else ((v + 0.055) / 1.055) ^ 2.4
    end
    local r, g, b = lin(c // 65536 % 256), lin(c // 256 % 256), lin(c % 256)
    local function f(t)
        return if t > 0.008856451679 then t ^ (1 / 3) else t * 7.787037037 + 4 / 29
    end
    local x, y, z =
        f((0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047),
        f(0.2126729 * r + 0.7151522 * g + 0.0721750 * b),
        f((0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883)
    return 116 * y - 16, 500 * (x - y), 200 * (y - z)
end
local function nearest(slot, rgb)
    local all = if slot >= 1 and slot <= 5 then paints() else nil
    if not all then
        return nil
    end
    rgb %= 0x1000000
    local L, A, B = lab(rgb)
    local best, dist = nil, math.huge
    for _, p in all[slot] do
        local d = 0
        if p[2] ~= rgb then
            local l, a, b = lab(p[2])
            d = math.sqrt((l - L) ^ 2 + (a - A) ^ 2 + (b - B) ^ 2)
        end
        if d < dist or (d == dist and best and p[1] < best[1]) then
            best, dist = p, d
        end
    end
    return best, dist
end
function F.paintNearest(slot, rgb)
    local p, d = nearest(slot, rgb)
    if not p then
        return 0
    end
    return 1, pack("<I4", p[1]), pack("<I4", p[2]), pack("<f", d)
end
function F.vehiclePaintNearest(v, slot, rgb)
    local p, d = nearest(slot, rgb)
    if not p then
        return 0
    end
    return part(v, p[1], true), pack("<I4", p[1]), pack("<I4", p[2]), pack("<f", d)
end
local PEDAL, pedals = { [0] = 0xEA0151DC, tonumber("E83633C", 16) }, {}
local function press(v, k, x)
    return (pcall(vise.native.call, "VEHICLE::_SET_VEHICLE_CONTROL_INPUT_FLOAT", "h,u32,f32,i32->", v, k, x, 0))
end
function F.vehiclePedal(v, which, x, ms)
    local k = PEDAL[which]
    if not k or not fin(x) or x < 0 or x > 1 or ms < 1 or ms > 200 or not car(v) or not press(v, k, x) then
        return 0
    end
    pedals[v .. which] = { v, k, x, now() + ms }
    return 1
end
table.insert(every, function()
    for i, p in pedals do
        if now() > p[4] or not press(p[1], p[2], p[3]) then
            pedals[i] = nil
        end
    end
end)
function F.vehiclePartValue(p, param) -- the part's own value of a setting, read from the player's car when it wears that part
    if p == 0 or param == 0 then
        return 0
    end
    local who = me()
    local v = if who then N("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", who, false) else nil
    if not valid(v) or not table.find(parts(v) or {}, p) then
        return 0
    end
    local ok, x = N("VISE::_GET_VEHICLE_PART_PARAM_F32", "h,u32,u32->b,f32", v, p, param)
    if yes(ok) == 0 or not fin(x) then
        return 0
    end
    return 1, pack("<f", x)
end
function F.vehicleSirenTraffic(v, on)
    if not car(v) then
        return 0
    end
    return yes((pcall(vise.native.call, "VEHICLE::_SET_VEHICLE_AI_CAN_USE_SIREN", "h,b->", v, on ~= 0)))
end
function F.vehicleWheels(v, cap)
    if not car(v) then
        return -1
    end
    local n, t = N("VEHICLE::_GET_VEHICLE_WHEEL_COUNT", "h->i32", v), {}
    if not n or n < 1 then
        return 0
    end
    for i = 1, math.min(n, 32) do
        t[i] = pack("<ffffI4", 0, 0, 0, 0, 0)
    end -- how big a wheel is stays unknown: the game's command for it is one of its animation scripts' own and takes addresses, not a handle (0x460B5E0)
    return rows(t, cap)
end

-- saves: the game's own ones held back (src/hold.h), and copies of them (made by the payload, payload/copies.hpp: it tells what there is in "@copies") ---------------------
H.holder = H.holder or {} -- whose hold it is: 0 the game's saves, 3 the pause menu's Save. The last one who asks
local NO = 4294967295
local function hold(op, ms, yes_, no) -- the first time the payload needs a moment to change the game's code
    local st, bits = vm.hold(op, ms)
    H.holder[op] = if ms > 0 and st ~= 2 then ME else nil
    if st == 1 then
        return if yes_ then yes_ else bits
    end
    if st == 2 then
        once("the game's saves cannot be held back here, it is told so")
        return no
    end
    local till = now() + 2000
    return later(function()
        local s2, b2 = vm.hold(op, ms)
        if s2 == 0 and now() < till then
            return nil
        end
        return if s2 ~= 1 then no elseif yes_ then yes_ else b2
    end, 4000, no)
end
table.insert(away, function()
    for _, op in { 0, 3 } do
        if H.holder[op] == ME then
            vm.hold(op, 0)
            H.holder[op] = nil
        end
    end
end)
function F.holdGameSaves(ms)
    return hold(0, ms, nil, NO)
end
function F.dropHeldSaves(bits)
    vm.hold(1, bits)
end
function F.autosaveRunning()
    return vm.hold(2)
end
local why_line, line_on = "", false
local function cut(t, most)
    if #t > most then
        t = string.sub(t, 1, most)
        while t ~= "" and utf8.len(t) == nil do
            t = string.sub(t, 1, -2)
        end
    end
    return t
end
function F.holdPauseSave(ms, why)
    why_line =
        cut(string.gsub(if why == nil or why == "" then "Not saved: a mod holds saves now" else why, "%c", " "), 191)
    if ms > 0 and not line_on then -- one line at the bottom left, for 8 s of the time the scripts run, or until the mod ends the hold
        line_on = true
        vise.ui.on_hud(function()
            local n, ago = vm.hold(4)
            if H.holder[3] == ME and n > 0 and ago < 8000 then
                vise.ui.draw_text_px(40, 1020, why_line, 26, 1, 1, 1, 1)
            end
        end)
    end
    return hold(3, ms, 1, 0)
end
function F.pauseSavesRefused()
    return (vm.hold(4))
end

local C = H.copies -- n: orders so far, done: the last one the payload is through with
if not C then
    C = { n = 0, done = -1, state = -1, queue = {}, folder = "", id = "", last = "", list = "" }
    H.copies = C
end
local function look()
    local t = vm.text("@copies")
    if not t or t == C.raw then
        return
    end
    C.raw = t
    local p, at = {}, 1
    for i = 1, 5 do
        local e = string.find(t, "\n", at, true)
        if not e then
            return
        end
        p[i] = string.sub(t, at, e - 1)
        at = e + 1
    end
    C.done, C.state, C.folder, C.id, C.last, C.list =
        tonumber(p[1]) or -1, tonumber(p[2]) or -1, p[3], p[4], p[5], string.sub(t, at)
    if C.done >= C.n then
        C.why = nil
    end
end
local function tell(what)
    C.n += 1
    table.insert(C.queue, C.n .. "\n" .. what)
end
table.insert(every, function()
    if C.n == 0 then
        return
    end
    look()
    while C.queue[1] and vm.out("@copies", C.queue[1]) do
        table.remove(C.queue, 1)
    end
end)
local function copies(f, own) -- the answer once the payload has told what there is; a copy of this start is made then, as ViceHook makes one at its own
    if not vm.may(10) then
        C.last = "switched off in off.txt"
        return f()
    end
    if C.n == 0 then
        tell("look")
    end
    look()
    if C.raw then
        return f()
    end
    local till = now() + 3000
    return later(function()
        if C.raw then
            return f()
        end
        return if now() > till then own or 0 else nil
    end, 4000, own)
end
function F.savesState()
    return copies(function()
        return if C.n > C.done and C.state >= 0 then 1 else C.state
    end, -1)
end
function F.savesInfo()
    return copies(function()
        return T(C.folder .. "\n" .. C.id .. "\n" .. (C.why or C.last))
    end)
end
function F.savesList()
    return copies(function()
        return T(string.gsub(C.list, "\n$", ""))
    end)
end
local function start(what, check)
    return copies(function()
        local no = if C.state < 0
            then (if C.last ~= "" then C.last else "save folder is not known")
            elseif C.n > C.done then "busy with the last order"
            elseif check then check()
            else nil
        if no then
            C.why = no
            return 0
        end
        C.why = nil
        tell(what)
        return 1
    end)
end
function F.savesBackup()
    return start("backup")
end
function F.savesCancel()
    return start("cancel", function()
        return if C.state ~= 2 and C.state ~= 4
            then (if C.state == 3 then "too late: the copy is being put in already" else "no copy is waiting")
            else nil
    end)
end
function F.savesRestore(id)
    if
        not text(id, 64)
        or not (
            string.match(id, "^%d%d%d%d%d%d%d%d%-%d%d%d%d%d%d$")
            or string.match(id, "^before%-%d%d%d%d%d%d%d%d%-%d%d%d%d%d%d$")
        )
    then
        C.why = "invalid backup id"
        return 0
    end
    return start("restore " .. id, function()
        return if not string.find(C.list, '"id":"' .. id .. '"', 1, true)
            then "there is no such copy"
            elseif C.state == 3 then "a copy is being put in already"
            else nil
    end)
end

-- the phone --------------------------------------------------------------------------------------------------------------------------------------------------------------
local apps, homes, home_on = {}, 0, false
local function phone(k, ...)
    local a, b = ask(vise.gameui.phone[k], ...)
    return if a == false then nil else a, b
end
function F.phoneAppAdd(id, icon)
    if id == 0 then
        return 0
    end
    local a = apps[id]
    if not a then
        local n = 0
        for _ in apps do
            n += 1
        end
        if n >= 6 then
            return 0
        end
    end
    local t = label(id)
    local own = phone(
        "app_add",
        string.format("vh_app_%08X", id),
        if t ~= "" then t else string.format("vh_app_%08X", id),
        if tonumber(string.sub(icon, 3), 16) ~= 0 then icon else nil
    )
    if type(own) ~= "number" then
        return 0
    end
    apps[id] = a or { own = own, shown = if home_on then 1 else 0 }
    return 1
end
function F.phoneAppRemove(id)
    local a = apps[id]
    if not a then
        return 0
    end
    phone("app_remove", a.own)
    apps[id] = nil
    return 1
end
function F.phoneAppShown(id)
    local a = apps[id]
    return if a then a.shown else -1
end
function F.phoneAppBadge(id, on)
    local a = apps[id]
    return if a and phone("app_dot", a.own, on ~= 0) then 1 else 0
end
local see_cards = false
function F.phoneReminders(cap) -- the home screen shows them only while it is there, so from the first question on it is looked at each frame. 0 also when it has not been seen yet, as in VISE
    local P = vise.gameui.phone and vm.hub.phone -- the first look at it loads VISL's phone part
    if cap < 0 or not P or not P.look_cards then
        return -1
    end
    see_cards = true
    local t = {}
    for i, c in ask(P.look_cards) or {} do
        t[i] = pack("<I4I4I4i4", c[1], c[2], c[3], c[4])
    end
    return rows(t, cap)
end
table.insert(every, function()
    if see_cards then
        ask(vm.hub.phone.look_cards)
    end
end)
function F.phoneScreenOpen()
    return yes(ask(vise.gameui.phone.is_open))
end
local watch_home, sum = false, ""
local function home() -- the game's own tiles; which of them has the red dot cannot be read here
    watch_home = true
    local all, r = phone("home_apps"), {}
    for _, e in all or {} do
        if not e.custom then
            table.insert(r, e)
        end
    end
    return if all then r else nil
end
table.insert(every, function()
    if not watch_home and not next(apps) then
        return
    end
    local on = ask(vise.gameui.phone.is_open) == true
    if on and not home_on then
        homes += 1
        for _, a in apps do
            a.shown += 1
        end
    end
    home_on = on
    if on and watch_home then
        local t = {}
        for _, r in phone("home_apps") or {} do
            table.insert(t, tostring(r.id))
        end
        t = table.concat(t, " ")
        if t ~= sum then
            sum = t
            homes += 1
        end
    end
end)
function F.phoneHomeApps(cap)
    local h, t = home(), {}
    if not h then
        return if F.phoneScreenOpen() == 1 then -1 else 0
    end
    for i, r in h do
        t[i] = r.id
    end
    return #t, u32s(t, cap)
end
function F.phoneFocusedApp()
    local st = phone("screen_state")
    return if st then st.focused_app_id else 0
end
function F.phoneHomeStatus(_, cap)
    local h, t, f = home(), {}, {}
    if not h then
        return if F.phoneScreenOpen() == 1 then -1 else 0
    end
    for i, r in h do
        t[i], f[i] = r.id, 0
    end
    return #t, u32s(t, cap), u32s(f, cap)
end
function F.phoneHomeGeneration()
    home()
    return homes
end
function F.phoneThreads(cap)
    local all = phone("messages")
    if not all then
        return -1
    end
    local by, t = {}, {}
    for _, m in all do
        if (m.thread_hash or 0) == 0 or (m.message_hash or 0) == 0 then
            continue
        end
        local e = by[m.thread_hash]
        if not e then
            e = { id = m.thread_hash, n = 0, slot = -1, new = 0, unread = 0 }
            by[e.id] = e
            table.insert(t, e)
        end
        e.n += 1
        if m.slot >= e.slot then
            e.slot, e.new = m.slot, m.message_hash
        end
        if bit32.band(m.state, 255 * 4096) == 0x1000 then
            e.unread += 1
        end
    end
    table.sort(t, function(a, b)
        if a.slot ~= b.slot then
            return a.slot > b.slot
        end
        return a.id < b.id
    end)
    for i, e in t do
        t[i] = pack("<I4i4I4i4", e.id, e.n, e.new, e.unread)
    end
    return rows(t, cap)
end
function F.phoneMessages(id, cap)
    local all, t = if id ~= 0 then phone("messages") else nil, {}
    for _, m in all or {} do
        if m.thread_hash == id and m.message_hash ~= 0 then
            table.insert(t, m)
        end
    end
    if #t == 0 then
        return -1
    end
    table.sort(t, function(a, b)
        return a.slot < b.slot
    end)
    for i, m in t do
        t[i] = m.message_hash
    end
    return #t, u32s(t, cap)
end
function F.phoneMessageState(id)
    for _, m in (if id ~= 0 then phone("messages") else nil) or {} do
        if m.message_hash == id then
            return m.state
        end
    end
    return -1
end
local function none()
    return -1
end
F.phoneContacts, F.phoneSims, F.phoneSimThreads = none, none, none
local last_call = nil
function F.phoneCall()
    local c = phone("call_state")
    if not c then
        return -1
    end
    local r = { state = 0, dir = 0, over = 0, id = 0, phase = -1, flags = 0 }
    if c.state == "ringing" then
        r = { state = 2, dir = 1, over = 0, id = c.active_id, phase = 2, flags = 0 }
    elseif c.state == "connected" then
        r = { state = 3, dir = 1, over = 0, id = c.active_id, phase = 4, flags = 2 }
    elseif c.state == "ended" then
        r = { state = 4, dir = 0, over = 1, id = c.active_id, phase = 7, flags = 8 }
    end
    if r.state ~= 0 then
        last_call = r
    elseif last_call then
        if last_call.state ~= 4 then
            last_call = {
                state = 4,
                dir = last_call.dir,
                over = if last_call.flags == 2 then 1 else 3,
                id = last_call.id,
                phase = 7,
                flags = bit32.bor(last_call.flags, 8),
            }
        end
        r = last_call
    end
    return if r.state == 2 or r.state == 3 then 1 else 0,
        pack("<i4I4i4i4I4I4i4i4I4i4i4i4i4", r.state, 0, r.dir, r.over, 0, 0, r.id, r.phase, r.flags, 0, 0, 0, 0)
end
function F.phoneScreenShow(n)
    H.screen = if n ~= 0 then ME elseif H.screen == ME then nil else H.screen
    ask(vise.gameui.phone.overlay_set, 0x5648, n ~= 0, "ViceHook")
    return 1
end
function F.phone_rect()
    if H.screen ~= ME or F.phoneScreenOpen() == 0 then
        return false
    end
    return ask(vise.gameui.phone.screen_rect)
end
table.insert(away, function()
    if H.screen == ME then
        F.phoneScreenShow(0)
    end
end)

-- marks on the map ---------------------------------------------------------------------------------------------------------------------------------------------------------
local marks = {}
local function blip(style, x, y, z, e)
    local id = N("MAP::BLIP_ADD_FOR_COORDS", "u32,v3->i32", if style ~= 0 then style else 0x85C4987B, x, y, z)
    if not id or id == 0 then
        return 0
    end
    marks[id] = { e = e, colour = 0 }
    return id
end
function F.mapMarkerAdd(p, style)
    local x, y, z = v3(p)
    return if x then blip(style, x, y, z) else 0
end
local function place(e)
    local x, y, z = N("ENTITY::GET_ENTITY_COORDS", "h,b->v3", e, false)
    if fin(x) and fin(y) and fin(z) then
        return x, y, z
    end
    return nil
end
function F.mapMarkerAddForEntity(e, style)
    if not there(e) then
        return 0
    end
    local x, y, z = place(e)
    return if x then blip(style, x, y, z, e) else 0
end
function F.mapMarkerMove(id, p)
    local m, x, y, z = marks[id], v3(p)
    if not m or not x then
        return 0
    end
    m.e = nil
    return yes(N("MAP::SET_BLIP_COORDS", "i32,v3->b", id, x, y, z) ~= nil)
end
function F.mapMarkerRemove(id)
    if not marks[id] then
        return 0
    end
    local b = buffer.create(8)
    buffer.writei32(b, 0, id)
    if not pcall(vise.native.call, "MAP::REMOVE_BLIP", "buf->", b) then
        return 0
    end
    marks[id] = nil
    return 1
end
function F.mapMarkerName(id, h)
    return if marks[id] then yes((pcall(vise.native.call, "MAP::_BLIP_SET_TEXT_BY_HASH", "i32,u32->", id, h))) else 0
end
function F.mapMarkerColour(id, c)
    local m = marks[id]
    if not m then
        return 0
    end
    if m.colour == c then
        return 1
    end
    if m.colour ~= 0 and not N("MAP::BLIP_REMOVE_MODIFIER", "i32,u32->b", id, m.colour) then
        return 0
    end
    if c ~= 0 and not N("MAP::BLIP_ADD_MODIFIER", "i32,u32->b", id, c) then
        if m.colour ~= 0 then
            N("MAP::BLIP_ADD_MODIFIER", "i32,u32->b", id, m.colour)
        end
        return 0
    end
    m.colour = c
    return 1
end
function F.mapMarkerSprite(id, sprite)
    return if marks[id]
        then yes((pcall(vise.native.call, "MAP::SET_BLIP_SPRITE", "i32,u32,b->", id, sprite, true)))
        else 0
end
function F.mapMarkerScale(id, k)
    return if marks[id] and fin(k) and k > 0 and k <= 10 then yes(N("HUD::SET_BLIP_SCALE", "i32,f32->b", id, k)) else 0
end
function F.mapMarkerInfo()
    return 0, string.rep("\0", 16)
end
table.insert(every, function()
    for id, m in marks do
        if m.e then
            local x, y, z
            if there(m.e) then
                x, y, z = place(m.e)
            end
            if x then
                N("MAP::SET_BLIP_COORDS", "i32,v3->b", id, x, y, z)
            else
                F.mapMarkerRemove(id)
            end
        end
    end
end)
table.insert(away, function()
    for id in table.clone(marks) do
        F.mapMarkerRemove(id)
    end
end)

-- the game's words and messages ----------------------------------------------------------------------------------------------------------------------------------------------
local words, n_words = {}, 0
function F.textLabelSet(h, t)
    if
        h == 0
        or not text(t, 511)
        or (not words[h] and n_words >= 256)
        or N("VISE::_TEXT_SET", "u32,str->i32", h, t) ~= 1
    then
        return 0
    end
    if not words[h] then
        n_words += 1
        words[h] = true
    end
    return 1
end
function F.textLabelClear(h)
    if words[h] then
        words[h] = nil
        n_words -= 1
        N("VISE::_CLEAR_TEXT_LABEL", "u32->b", h)
        ask(vm.newlabel, h)
    end
end
function F.textLabelGet(h)
    return T(label(h))
end
table.insert(away, function()
    for h in table.clone(words) do
        F.textLabelClear(h)
    end
end)
local prompts = {}
function F.hudPromptFor(t, action)
    if action == 0 or not text(t, 255) then
        return 0
    end
    if action ~= 0x5181713D then
        once("its prompt wants another button: VISL's prompts use D-pad right")
    end
    local id = ask(vise.gameui.prompt, t)
    if type(id) ~= "number" then
        return 0
    end
    prompts[id] = true
    return id
end
function F.hudPrompt(t)
    return F.hudPromptFor(t, 0x5181713D)
end
function F.hudPromptPressed(id)
    return if prompts[id] then yes(ask(vise.gameui.prompt_pressed, id)) else 0
end
function F.hudPromptShown(id)
    return yes(prompts[id])
end
function F.hudPromptDelete(id)
    if prompts[id] then
        ask(vise.gameui.prompt_hide, id)
        prompts[id] = nil
    end
end
local goal, goal_text = 0, ""
function F.hudObjective(t, ms)
    if not text(t, 255) or ms < 0 or ms > 60000 then
        return 0
    end
    local id = N("VISE::_SHOW_OBJECTIVE", "str,i32->u32", t, ms)
    if not id or id == 0 then
        return 0
    end
    goal, goal_text = id, t
    return 1
end
function F.hudObjectiveClear()
    if goal == 0 or yes(N("VISE::_CLEAR_OBJECTIVE", "u32->b", goal)) == 0 then
        return 0
    end
    goal, goal_text = 0, ""
    return 1
end
function F.hudObjectiveGet()
    return T(goal_text)
end
function F.hudHint(title, t, secs)
    if not text(title or "", 255, true) or not text(t, 255) or not fin(secs) or secs <= 0 or secs > 60 then
        return 0
    end
    return tonumber(N("VISE::_SHOW_HINT", "str,str,f32->i32", title or "", t, secs)) or 0
end
function F.hudHintClear(id)
    if id ~= 0 then
        N("HUD::_CLEAR_MESSAGE_REQUEST", "i32,i32->", 7, id)
    end
end
function F.hudMessageStatus(id)
    return N("HUD::_GET_MESSAGE_REQUEST_STATUS", "i32,i32->i32", 7, id) or -1
end
local subs = {}
function F.hudSubtitle(t, ms)
    if not text(t, 511) or ms < 1 or ms > 30000 then
        return 0
    end
    local id = ask(vise.subtitle.show, t, ms)
    if type(id) ~= "number" then
        return 0
    end
    subs[id] = now() + ms
    return id
end
function F.hudSubtitleClear(id)
    subs[id] = nil
    return if id ~= 0 then yes(ask(vise.subtitle.clear, id)) else 0
end
function F.hudSubtitleCount()
    local n = 0
    for id, till in subs do
        if now() < till then
            n += 1
        else
            subs[id] = nil
        end
    end
    return n
end
local cards, opens, was_out, card_layer = {}, {}, false, 0
local card
local function notice(kind, title, t, pic, secs, layer)
    local id = ask(vise.gameui.notice, kind, title, t, pic, secs)
    if type(id) ~= "number" then
        return 0
    end
    cards[id] = now() + secs * 1000
    return id
end
function F.hudNotice(kind, t, secs)
    local k = if kind == 4 then "tip" elseif kind == 11 then "toast" else nil
    if not k or not text(t, 255) or not fin(secs) or secs <= 0 or secs > 60 then
        return 0
    end
    return notice(k, nil, t, nil, secs)
end
function F.hudNoticeClear(kind, id)
    if cards[id] and (kind == 4 or kind == 11) then
        cards[id] = nil
        ask(vise.gameui.cancel, id)
    end
end
function F.hudTextCard(who, t, pic, secs, layer)
    local id = card(who, t, pic, secs)
    if id ~= 0 then
        table.insert(opens, { id = id, layer = layer or 0 })
        if #opens > 64 then
            table.remove(opens, 1)
        end
        was_out = F.phoneScreenOpen() == 1
    end
    return id
end
function card(who, t, pic, secs)
    if not text(who, 255) or not text(t, 255) or not fin(secs) or secs <= 0 or secs > 60 then
        return 0
    end
    return notice("card", who, t, if tonumber(string.sub(pic, 3), 16) ~= 0 then pic else nil, secs)
end
function F.hudTextCardStatus(id)
    local till = cards[id]
    return if not till then -1 elseif now() < till then 1 else 0
end
function F.hudTextCardOpened(id)
    for _, c in opens do
        if c.id == id then
            return yes(c.opened)
        end
    end
    return 0
end
table.insert(
    every,
    function() -- as in VISE: who takes the phone out while a card is there has opened it, the newest one. Its drawing is on the phone until that is put away
        if #opens == 0 then
            return
        end
        local out = F.phoneScreenOpen() == 1
        if out and not was_out then
            for i = #opens, 1, -1 do
                local c = opens[i]
                if c.opened or not cards[c.id] or now() >= cards[c.id] then
                    continue
                end
                c.opened, card_layer = true, c.layer
                table.insert(calls, { 1, c.id, c.layer }) -- 1: no function of the mod, the doorway tells it (win/vhdraw.h)
                break
            end
        elseif was_out and not out and card_layer > 0 then
            table.insert(calls, { 2, 0, card_layer })
            card_layer = 0
        end
        was_out = out
    end
)
function F.hudTextCardClear(id)
    if cards[id] then
        cards[id] = nil
        ask(vise.gameui.cancel, id)
    end
end
table.insert(away, function()
    for id in cards do
        ask(vise.gameui.cancel, id)
    end
    for id in prompts do
        ask(vise.gameui.prompt_hide, id)
    end
    F.hudObjectiveClear()
end)

-- sound: .wav files of the mod's folder ----------------------------------------------------------------------------------------------------------------------------------------
local sounds, trouble = {}, ""
local function play(file, x, y, z, range, vol, loop)
    trouble = "invalid sound arguments"
    if not fin(vol) or vol < 0 or vol > 1 or (range and (not fin(range) or range <= 0 or not x)) then
        return 0
    end
    trouble = "sound file cannot be decoded"
    if not file or string.lower(string.sub(file, -4)) ~= ".wav" then
        return 0
    end
    trouble = "audio device unavailable"
    local id = vm.snd(
        if loop ~= 0 then 6 else 1,
        0,
        x,
        y,
        z,
        vol,
        if range then math.min(1, range / 4) else nil,
        range,
        MOD .. "|" .. file
    )
    if not id then
        return 0
    end
    trouble = ""
    sounds[id] = { vol = vol, at = now(), x = x, y = y, z = z }
    return id
end
function F.audioPlay(f, vol, loop)
    return play(f, nil, nil, nil, nil, vol, loop)
end
function F.audioPlayAt(f, p, range, vol, loop)
    local x, y, z = v3(p)
    return play(f, x, y, z, range, vol, loop)
end
function F.audioError()
    return T(trouble)
end
function F.audioStop(id)
    if not sounds[id] then
        return 0
    end
    sounds[id] = nil
    vm.snd(3, id)
    return 1
end
local function tune(id, s)
    return vm.snd(7, id, s.x, s.y, s.z, s.vol, 0, 0, nil, 1) ~= nil
end
function F.audioVolume(id, vol)
    local s = sounds[id]
    if not s or not fin(vol) or vol < 0 or vol > 1 then
        return 0
    end
    s.vol = vol
    return yes(tune(id, s))
end
function F.audioPlaying(id)
    return if not sounds[id] then -1 else yes(vm.snd_on(id))
end
function F.audioState(id)
    local s = sounds[id]
    if not s then
        return 0
    end
    return 1, pack("<I8", math.max(0, math.floor((now() - s.at) * 48))), pack("<f", s.vol)
end
function F.audioMove(id, p)
    local s, x, y, z = sounds[id], v3(p)
    if not s or not x or not s.x then
        return 0
    end
    s.x, s.y, s.z = x, y, z
    return yes(tune(id, s))
end
table.insert(away, function()
    for id in sounds do
        vm.snd(3, id)
    end
end)

-- looking at the world ---------------------------------------------------------------------------------------------------------------------------------------------------------
local function pool(kind)
    if kind < 0 or kind > 2 then
        return nil
    end
    local n = N("VISE::_POOL_SNAPSHOT", "i32->i32", kind)
    if not n or n < 0 then
        return nil
    end
    return n
end
local function at(kind, i)
    return N("VISE::_POOL_SNAPSHOT_AT", "i32,i32->h", kind, i) or NONE
end
function F.worldGetAll(kind, cap)
    local n = pool(kind)
    if not n then
        return -1
    end
    local t = {}
    for i = 1, math.min(n, cap) do
        t[i] = at(kind, i - 1)
    end
    return n, table.concat(t)
end
function F.worldGetNear(kind, p, r, cap)
    local x, y, z = v3(p)
    if not x or not fin(r) or r < 0 or kind < 0 or kind > 2 then
        return -1
    end
    local n, b = vm.near(kind, x, y, z, math.min(r, 1e6), math.min(cap, 256))
    if not n or n < 0 then
        return -1
    end
    return n, if b and cap > 0 then buffer.tostring(b) else ""
end
function F.poolCapacity(kind)
    if kind < 0 or kind > 2 then
        return 0, "\0\0\0\0", "\0\0\0\0"
    end
    local most, n =
        N("VISE::_POOL_GET_CAPACITY", "i32->i32", kind) or 0, N("VISE::_POOL_GET_COUNT", "i32->i32", kind) or 0
    return yes(most > 0), pack("<i4", n), pack("<i4", most)
end
local function maker(e)
    return N("ENTITY::GET_ENTITY_SCRIPT", "h->u32", e) or 0
end
function F.scriptSpawnCount(kind)
    local n, mine = pool(kind), 0
    if not n then
        return 0, "\0\0\0\0", "\0\0\0\0"
    end
    for i = 0, n - 1 do
        if N("ENTITY::DOES_ENTITY_BELONG_TO_THIS_SCRIPT", "h->b", at(kind, i)) == true then
            mine += 1
        end
    end
    return 1, pack("<i4", mine), pack("<i4", ({ [0] = 120, 98, 0 })[kind])
end
function F.scriptSpawnCounts(cap)
    if not has("ENTITY::GET_ENTITY_SCRIPT") then
        return -1
    end
    local by, t = {}, {}
    for kind = 0, 2 do
        for i = 0, (pool(kind) or 0) - 1 do
            local id = maker(at(kind, i))
            if id ~= 0 then
                local e = by[id]
                if not e then
                    e = { [0] = 0, 0, 0, id = id }
                    by[id] = e
                    table.insert(t, e)
                end
                e[kind] += 1
            end
        end
    end
    table.sort(t, function(a, b)
        return a.id < b.id
    end)
    for i, e in t do
        t[i] = pack("<I4I4i4i4i4", e.id, 0, e[1], e[0], e[2])
    end
    return rows(t, cap)
end
function F.worldToScreen(p)
    local off, x, y, z = pack("<f", -1), v3(p)
    if not x then
        return 0, off, off
    end
    local a, b = buffer.create(8), buffer.create(8)
    if N("GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD", "v3,buf,buf->b", x, y, z, a, b) ~= true then
        return 0, off, off
    end
    local u, v = buffer.readf32(a, 0), buffer.readf32(b, 0)
    if not (u >= 0 and u <= 1 and v >= 0 and v <= 1) then
        return 0, off, off
    end
    return 1, pack("<f", u), pack("<f", v)
end
function F.raycast(from, to, flags, not_this, options)
    local empty, x, y, z = string.rep("\0", 48), v3(from)
    local u, v, w = v3(to)
    if not x or not u then
        return -1, empty
    end
    local id = N(
        "SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE",
        "v3,v3,i32,h,i32->i32",
        x,
        y,
        z,
        u,
        v,
        w,
        flags,
        not_this or NONE,
        options
    )
    if not id or id == 0 then
        return -1, empty
    end
    local hit, pos, normal, e = buffer.create(8), buffer.create(16), buffer.create(16), buffer.create(16)
    if N("SHAPETEST::GET_SHAPE_TEST_RESULT", "i32,buf,buf,buf,buf,b->u32", id, hit, pos, normal, e, false) ~= 2 then
        return -1, empty
    end
    if buffer.readu32(hit, 0) == 0 then
        return 0, empty
    end
    buffer.writef32(pos, 12, 0)
    buffer.writef32(normal, 12, 0)
    return 1, buffer.tostring(pos) .. buffer.tostring(normal) .. buffer.tostring(e)
end
function F.gameState()
    local bits, known = 0, 0x80000800
    local function look(bit, name)
        local v = N(name, "->b")
        if v ~= nil then
            known = bit32.bor(known, bit)
            if v then
                bits = bit32.bor(bits, bit)
            end
        end
    end
    look(1, "DLC::GET_IS_LOADING_SCREEN_ACTIVE")
    look(2, "CAMERA::IS_SCREEN_FADED_OUT")
    look(4, "CAMERA::IS_SCREEN_FADING_OUT")
    look(4, "CAMERA::IS_SCREEN_FADING_IN")
    look(64, "STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS")
    look(128, "ANIMSCENE::_IS_CUTSCENE_PLAYING")
    local p = me()
    if p then
        local v = N("ENTITY::IS_ENTITY_DEAD", "h->b", p)
        if v ~= nil then
            known = bit32.bor(known, 256)
            if v then
                bits = bit32.bor(bits, 256)
            end
        end
    end
    local open = ask(vise.gameui.phone.is_open)
    if open ~= nil then
        known = bit32.bor(known, 1024)
        if open then
            bits = bit32.bor(bits, 1024)
        end
    end
    if #H.owners > 0 then
        bits = bit32.bor(bits, 2048)
    end
    return bits, pack("<I4", known)
end
-- the view on foot: 0 behind the player, 2 through the player's eyes, -2 not known. The command for it is one the game's own scripts use
local VIEW, SEE = "CAMERA::_SET_VIEW_MODE_FIRST_PERSON", "CAMERA::_IS_IN_FULL_FIRST_PERSON_MODE"
local view, view_was, view_at = nil, nil, 0
function F.cameraViewMode()
    if not has(VIEW) then
        return -2
    end
    local on = N(SEE, "->b")
    return if on == nil then -2 elseif on then 2 else 0
end
local function look_so(mode)
    view_at = now()
    N(VIEW, "b->", mode == 2)
end
function F.cameraViewModeSet(mode)
    local is = F.cameraViewMode()
    if is == -2 or (mode ~= -1 and mode ~= 0 and mode ~= 2) then
        return 0
    end
    if mode == -1 then
        if view == nil then
            return 1
        end
        view = nil
        if is ~= view_was then
            look_so(view_was)
        end
        return 1
    end
    if view == nil then
        view_was = is
    end
    view = mode
    if is ~= mode then
        look_so(mode)
    end
    return 1
end
table.insert(every, function()
    if view and now() - view_at > 500 and F.cameraViewMode() ~= view then
        look_so(view)
    end
end) -- the player's button and the game's scripts change it too: held until -1
table.insert(away, function()
    F.cameraViewModeSet(-1)
end)

-- clothes ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
local function good(c)
    return type(c) == "number" and c ~= 0 and c % 65536 ~= 65535
end
local outfits = {}
function F.outfitSave(p)
    if not valid(p) then
        return 0
    end
    local c = N("MISC::_REQUEST_OUTFIT_COLLECTION", "->u32")
    if not good(c) then
        return 0
    end
    if N("MISC::_COPY_PED_OUTFIT_TO_COLLECTION", "h,u32->b", p, c) ~= true then
        N("MISC::_RELEASE_OUTFIT_COLLECTION", "u32->", c)
        return 0
    end
    outfits[c] = true
    return c
end
function F.outfitApply(p, c)
    if not valid(p) or not good(c) then
        return 0
    end
    N("VISE::_LOAD_OUTFIT_COLLECTION", "u32->b", c)
    return yes(
        (pcall(vise.native.call, "MISC::_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED", "u32,u32,h,i32->b", c, 0, p, 0))
    )
end
function F.outfitRelease(c)
    if good(c) then
        outfits[c] = nil
        N("MISC::_RELEASE_OUTFIT_COLLECTION", "u32->", c)
    end
end
table.insert(away, function()
    for c in table.clone(outfits) do
        F.outfitRelease(c)
    end
end)
local function worn(p)
    if not ped(p) then
        return nil
    end
    local c = N("MISC::_REQUEST_OUTFIT_COLLECTION", "->u32")
    if not good(c) then
        return nil
    end
    local t = nil
    if N("MISC::_COPY_PED_OUTFIT_TO_COLLECTION", "h,u32->b", p, c) == true then
        t = {}
        for i = 0, 255 do
            local v = N("VISE::_GET_OUTFIT_COLLECTION_ITEM", "i32,i32->u64", c, i)
            local item, kind =
                if type(v) == "string" then tonumber(string.sub(v, 11), 16) else 0,
                if type(v) == "string" then tonumber(string.sub(v, 3, 10), 16) else 0
            if not item or item == 0 then
                break
            end
            table.insert(t, { item, kind or 0, tonumber(N("VISE::_WARDROBE_SLOT_OF", "u32->u32", item)) or 0 })
        end
    end
    N("MISC::_RELEASE_OUTFIT_COLLECTION", "u32->", c)
    return t
end
local function wears(p, set)
    for _, e in worn(p) or {} do
        if set[e[1]] then
            return true
        end
    end
    return false
end
function F.pedWorn(p, cap)
    local t = worn(p)
    if not t then
        return -1
    end
    for i, e in t do
        t[i] = pack("<I4I4", e[1], e[3])
    end
    return rows(t, cap)
end
function F.pedWornKeys(p, cap)
    local t = worn(p)
    if not t then
        return -1
    end
    for i, e in t do
        t[i] = pack("<I4I4I4I4I4I4", e[1], e[3], e[1], e[2], 0xFF000000, 1)
    end
    return rows(t, cap)
end
local function take(p, set)
    if not next(set) then
        return 0
    end
    for item in set do
        N("PED::_REMOVE_OUTFIT_KIT_FROM_PED", "h,u32->", p, item)
    end
    return later(function()
        if not wears(p, set) then
            return 1
        end
        return nil
    end, 1000)
end
function F.pedWornRemove(p, item)
    if item == 0 or not ped(p) or not wears(p, { [item] = true }) then
        return 0
    end
    return take(p, { [item] = true })
end
function F.pedWornRemoveCategories(p, list)
    if not list or #list < 4 or #list > 256 or not ped(p) then
        return 0
    end
    local set, want = {}, {}
    for i = 1, #list - 3, 4 do
        want[string.unpack("<I4", list, i)] = true
    end
    for _, e in worn(p) or {} do
        if e[3] ~= 0 and want[e[3]] then
            set[e[1]] = true
        end
    end
    return take(p, set)
end
function F.pedWornEquip(p, key)
    if not key or not ped(p) then
        return 0
    end
    local item, kind, _, mark = string.unpack("<I4I4I3B", key)
    if mark ~= 255 or item == 0 then
        return 0
    end
    if wears(p, { [item] = true }) then
        return 1
    end
    local c = N("MISC::_REQUEST_OUTFIT_COLLECTION", "->u32")
    if not good(c) then
        return 0
    end
    local ok = N("MISC::_COPY_PED_OUTFIT_TO_COLLECTION", "h,u32->b", p, c) == true
        and N("MISC::_INSERT_OUTFIT_COLLECTION_ITEM", "u32,u64->b", c, string.format("0x%08X%08X", kind, item)) == true
        and F.outfitApply(p, c) == 1
    N("MISC::_RELEASE_OUTFIT_COLLECTION", "u32->", c)
    if not ok then
        return 0
    end
    return later(function()
        if wears(p, { [item] = true }) then
            return 1
        end
        return nil
    end, 1000)
end
F.pedBody = none
function F.awardHas(key)
    if key == 0 then
        return 0
    end
    return yes(
        N("ITEMDATABASE::_ITEMDATABASE_IS_AWARD_VALID", "u32->b", key) == true
            or N("ITEMDATABASE::ITEMDATABASE_IS_BUYABLE_AWARD_VALID", "u32->b", key) == true
    )
end
local looks, dressed, turn = nil, {}, 0 -- what each person wore when last looked at. The first question only starts the watch; reading clothes is slow, so four people a frame take turns
local function wearing(p)
    local r = { tostring(N("PED::_GET_EQUIPPED_OUTFIT_FOR_PED", "h->u32", p) or 0) }
    for _, e in worn(p) or {} do
        table.insert(r, e[1] .. ":" .. e[2])
    end
    return table.concat(r, " ")
end
function F.pedsDressed(cap)
    if looks == nil then
        looks = {}
        return 0
    end
    local t = {}
    for p in dressed do
        table.insert(t, p)
    end
    return rows(t, cap)
end
table.insert(every, function() -- a change is told for one frame, as in VISE
    if looks == nil then
        return
    end
    table.clear(dressed)
    local n = pool(0)
    if not n or n < 1 then
        return
    end
    for _ = 1, math.min(4, n) do
        turn = (turn + 1) % n
        local p = at(0, turn)
        if not valid(p) then
            continue
        end
        local w = wearing(p)
        if looks[p] and looks[p] ~= w then
            dressed[p] = true
        end
        looks[p] = w
    end
    if turn < 4 then
        for p in looks do
            if N("ENTITY::DOES_ENTITY_EXIST", "h->b", p) ~= true then
                looks[p] = nil
            end
        end
    end
end)
function F.pedBodySet()
    return 0
end
function F.wardrobeItems(p, cap)
    if not valid(p) or p ~= me() then
        return -1
    end
    local n = ask(vise.wardrobe.count, p)
    if type(n) ~= "number" then
        return -1
    end
    local t = {}
    for i = 1, math.min(n, cap) do
        t[i] = ask(vise.wardrobe.get, p, i - 1) or 0
    end
    return n, u32s(t, cap)
end

-- light and bones ------------------------------------------------------------------------------------------------------------------------------------------------------------------------
local tinted, vars = false, {}
function F.timecycleSet(h, k)
    if
        h == 0
        or not fin(k)
        or not pcall(vise.native.call, "GRAPHICS::_SET_TIMECYCLE_MODIFIER_BY_HASH", "u32->", h)
        or not pcall(vise.native.call, "GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH", "f32->", k)
    then
        return 0
    end
    tinted = true
    return 1
end
function F.timecycleClear()
    tinted = false
    N("GRAPHICS::CLEAR_TIMECYCLE_MODIFIER", "->")
end
function F.timecycleVarGet(h)
    local v = if h ~= 0 then N("VISE::_GET_TIMECYCLE_VAR", "u32->f32", h) else nil
    if not fin(v) then
        return 0
    end
    return 1, pack("<f", v)
end
function F.timecycleVarSet(h, v)
    if h == 0 or not fin(v) or yes(N("VISE::_SET_TIMECYCLE_VAR_OVERRIDE", "u32,f32->b", h, v)) == 0 then
        return 0
    end
    vars[h] = true
    return 1
end
function F.timecycleVarClear(h)
    if h == 0 then
        for k in table.clone(vars) do
            F.timecycleVarClear(k)
        end
        return
    end
    vars[h] = nil
    N("VISE::_CLEAR_TIMECYCLE_VAR_OVERRIDE", "u32->b", h)
end
table.insert(away, function()
    if tinted then
        F.timecycleClear()
    end
    F.timecycleVarClear(0)
end)
local bones = {}
local function set_bone(p, tag, rot, pos, scale)
    if not valid(p) or tag <= 0 then
        return 0
    end
    local i = N("PED::GET_PED_BONE_INDEX", "h,i32->i32", p, tag)
    if not i or i < 0 then
        return 0
    end
    bones[p] = bones[p] or {}
    local e = bones[p][tag] or { i = i }
    e.i, e.rot, e.pos, e.scale = i, rot or e.rot, pos or e.pos, scale or e.scale
    local ok = true
    if rot then
        ok = yes(N("VISE::_PED_BONE_SET_ROTATION", "h,i32,f32,f32,f32,f32->b", p, i, rot[1], rot[2], rot[3], 1)) == 1
    end
    if ok and pos then
        ok = yes(N("VISE::_PED_BONE_SET_OFFSET", "h,i32,f32,f32,f32,f32->b", p, i, pos[1], pos[2], pos[3], 1)) == 1
    end
    if ok and scale then
        ok = yes(N("VISE::_PED_BONE_SET_SCALE", "h,i32,f32,f32,f32,f32->b", p, i, scale[1], scale[2], scale[3], 1)) == 1
    end
    if ok then
        bones[p][tag] = e
    end
    return yes(ok)
end
local function clear_bones(p, tag, a, b, c)
    if not valid(p) or tag < 0 then
        return
    end
    for k, e in table.clone(bones[p] or {}) do
        if tag ~= 0 and k ~= tag then
            continue
        end
        if a then
            e.rot = nil
        end
        if b then
            e.pos = nil
        end
        if c then
            e.scale = nil
        end
        N("VISE::_PED_BONE_CLEAR", "h,i32->b", p, e.i)
        bones[p][k] = nil
        if e.rot or e.pos or e.scale then
            set_bone(p, k, e.rot, e.pos, e.scale)
        end
    end
end
function F.pedBoneRotationSet(p, tag, x, y, z)
    if not (fin(x) and fin(y) and fin(z)) then
        return 0
    end
    return set_bone(p, tag, { x, y, z })
end
function F.pedBoneRotationClear(p, tag)
    clear_bones(p, tag, true)
end
local function shift_ok(x, y, z)
    return fin(x) and fin(y) and fin(z) and math.abs(x) <= 1 and math.abs(y) <= 1 and math.abs(z) <= 1
end
local function size_ok(x, y, z)
    return fin(x) and fin(y) and fin(z) and math.min(x, y, z) >= 0.1 and math.max(x, y, z) <= 4
end
function F.pedBoneTransformSet(p, tag, x, y, z, a, b, c)
    if not shift_ok(x, y, z) or not size_ok(a, b, c) then
        return 0
    end
    return set_bone(p, tag, nil, { x, y, z }, { a, b, c })
end
function F.pedBoneTransformClear(p, tag)
    clear_bones(p, tag, false, true, true)
end
function F.bone(p, b) -- one VhBonePose: tag, which of the three (1 turn, 2 place, 4 size), the values
    local tag, how, rx, ry, rz, x, y, z, a, c, d = string.unpack("<i4i4fffffffff", b)
    local r, s, k = bit32.btest(how, 1), bit32.btest(how, 2), bit32.btest(how, 4)
    if
        how < 1
        or how > 7
        or (r and not (fin(rx) and fin(ry) and fin(rz)))
        or (s and not shift_ok(x, y, z))
        or (k and not size_ok(a, c, d))
    then
        return 0
    end
    return set_bone(
        p,
        tag,
        if r then { rx, ry, rz } else nil,
        if s then { x, y, z } else nil,
        if k then { a, c, d } else nil
    )
end
table.insert(away, function()
    for p in table.clone(bones) do
        clear_bones(p, 0, true, true, true)
    end
end)

-- what VISE's bridge has no way to do either: its answers -----------------------------------------------------------------------------------------------------------------------------------
local function zero()
    return 0
end
for _, k in
    {
        "rpfModInstall",
        "rpfModUninstall",
        "rpfModList",
        "gameAtlas",
        "gameAtlasIcon",
        "gameAtlasGlyph",
        "gameAtlasAt",
        "gameAtlasAtGlyph",
        "gameAtlasAtIcon",
        "gameAtlasSdf",
        "gameAtlasSdfGlyph",
        "mapSpriteAdd",
        "mapSpriteSwap",
        "mapSpriteRestore",
        "itemAwardGrant",
        "shopItemAdd",
        "shopItemRemove",
        "scriptStatics",
        "scriptFunctionCall",
        "scriptNativeAs",
        "gameFieldGet",
        "gameFieldSet",
        "awardAdd",
        "awardRemove",
    }
do
    F[k] = zero
end
for _, k in { "gameAtlas", "gameAtlasAt", "gameAtlasSdf" } do
    F[k] = none
end
for _, k in { "shopItems", "streamFiles", "scriptList" } do
    F[k] = none
end
function F.rpfModJobState()
    return -2
end
function F.rpfModJobOutput()
    return -1, ""
end
function F.rpfModInfo()
    return T("vicerpf backend unavailable")
end
function F.gameAtlasError()
    return T("game atlas overlay backend unavailable")
end
function F.gameAtlasAtError(_, em)
    return T(
        if not fin(em)
                or em < 8
                or em > 512
            then "em size out of range (8..512)"
            else "game atlas overlay backend unavailable"
    )
end
function F.gameAtlasSdfError()
    return T("game SDF atlas overlay backend unavailable")
end
function F.gameAtlasFont()
    return -1, ""
end
function F.gameAtlasIconName()
    return -1, ""
end
function F.gameFieldInfo()
    return -1, ""
end

-- anim scenes of the game (src/scene.h) and own pixels for its textures (src/tex.h) ------------------------------------------------------------------------------------------------------------
H.scenes, H.swaps = H.scenes or {}, H.swaps or {}
local function sc(id, what, ...)
    local c = H.scenes[id]
    if not c then
        return nil
    end
    return ask(vm.scene, what, c.at, ...)
end -- a scene that is over answers nil
local function told_yes(r)
    return r ~= nil and string.byte(r) ~= 0
end
function F.animSceneMake(scene, origin)
    local at = if scene ~= 0 then ask(vm.scene, 0, scene) else nil
    if not at then
        return 0
    end
    if origin then
        local x, y, z, h = string.unpack("<ffff", origin)
        if
            not (fin(x) and fin(y) and fin(z) and fin(h))
            or ask(vm.scene, 2, at, 5, pack("<fffI4I8fI4I8", x, y, z, 0, 0, h, 0, 2)) == nil
        then
            ask(vm.scene, 1, at)
            return 0
        end
    end
    local id = next_id()
    H.scenes[id] = { at = at, by = ME }
    return id
end
function F.animSceneRelease(id)
    local c = H.scenes[id]
    if not c then
        return 0
    end
    H.scenes[id] = nil
    ask(vm.scene, 1, c.at)
    return 1
end
function F.animSceneBind(id, entry, e)
    local r = if e then sc(id, 2, 6, pack("<I8", entry) .. e) else nil
    return yes(r ~= nil and string.byte(r) == 0)
end
function F.animSceneStart(id)
    return yes(sc(id, 2, 0) ~= nil)
end
function F.animSceneEnter(id, p, entry)
    return if valid(p) then yes(sc(id, 3, p, entry)) else 0
end
function F.animSceneState(id, want)
    local ready, begun, plays, hash = sc(id, 2, 1), sc(id, 2, 2), sc(id, 2, 3), sc(id, 2, 4)
    if not ready or not begun or not plays or not hash then
        return -1, pack("<I4", 0)
    end
    return yes(told_yes(ready)) + (if told_yes(plays) then 6 elseif told_yes(begun) then 2 else 0),
        string.sub(hash, 1, 4)
end
function F.animSceneSet(id, var, kind, v)
    if v ~= v or math.abs(v) == math.huge then
        return 0
    end
    local b
    if kind == 1 then
        b = yes(v)
    elseif kind == 2 and v >= -2147483648 and v <= 2147483647 then
        b = math.modf(v) % 4294967296
    elseif kind == 3 and math.abs(v) < 3.4028235e38 then
        b = string.unpack("<I4", pack("<f", v))
    elseif kind == 4 and v >= -2147483648 and v <= 4294967295 then
        b = math.modf(v) % 4294967296
    end
    return if b then yes(sc(id, 2, 7 + kind, pack("<I8I8", var, b)) ~= nil) else 0
end
function F.animSceneGet(id, var, kind, want)
    local r = if want and kind >= 1 and kind <= 4 then sc(id, 2, 11 + kind, pack("<I8", var)) else nil
    if not r then
        return 0, pack("<d", 0)
    end
    return 1,
        pack(
            "<d",
            if kind == 1
                then yes(told_yes(r))
                else (string.unpack(if kind == 2 then "<i4" elseif kind == 3 then "<f" else "<I4", r))
        )
end
function F.animSceneList(cap)
    if cap < 0 then
        return -1, ""
    end
    local t = {}
    for id in H.scenes do
        table.insert(t, id)
    end
    table.sort(t)
    return #t, u32s(t, cap)
end
table.insert(away, function()
    for id, c in table.clone(H.scenes) do
        if c.by == ME then
            F.animSceneRelease(id)
        end
    end
end)
local NO_SWAP = {
    [-1] = "there is no such store",
    [-3] = "that texture is not in the store",
    [-4] = "its format cannot be written",
    [-5] = "the picture cannot be read",
    [-6] = "the picture must be as big as the texture",
    [-8] = "no texture of that size begins there (the PS5's stores differ from the Xbox's)",
    [-20] = "32 are changed already",
    [-22] = "it is changed already",
}
local function swap(kind, store, key, file, off, size, at, own)
    if vm.texswap() == 2 then
        once("own pixels for the game's textures are off")
        return 0
    end
    local id, order = next_id(), nil
    return later(function()
        if not order then
            local on, free = vm.texswap()
            if on == 2 then
                return 0
            end
            if not free then
                return nil
            end
            order = vm.texswap(kind, store, key, file, off, size, at)
            if not order then
                return 0
            end
        end
        local spot, why = vm.texswap(3, order)
        if not spot then
            if why then
                once(string.format("own pixels for %s: %s", store, NO_SWAP[why] or "not possible (" .. why .. ")"))
                return 0
            end
            return nil
        end
        H.swaps[id] = { at = spot, by = ME }
        return id
    end, 60000, if own then id else nil)
end
function F.textureReplace(store, key, file, size, at) -- outside a script it cannot wait: the mod gets the number at once, and the log says when nothing came of it
    if not text(store, 95) or not file or tonumber(string.sub(key, 3), 16) == 0 then
        return 0
    end
    return swap(1, store, key, MOD .. "|" .. file, 0, size, at, true)
end
function F.textureSwapAdd(store, off, stored, size, at) -- the bytes as they lie in a store of the PS5: not packed, so both sizes are the same
    off = tonumber(string.sub(off, 3), 16)
    if not text(store, 95) or at == 0 or size == 0 or size > 67108864 or off > 2 ^ 50 then
        return 0
    end
    if stored ~= size then
        once("textureSwapAdd: these pixels are packed for another machine, the PS5's stores are not packed")
        return 0
    end
    return swap(2, store, "", "", off, size, at)
end
function F.textureSwapRemove(id)
    local c = H.swaps[id]
    if not c then
        return 0
    end
    H.swaps[id] = nil
    return yes(vm.texswap(4, c.at))
end
function F.textureSwapReads(id)
    local c = H.swaps[id]
    return if c then vm.texswap(5, c.at) or -1 else -1
end
table.insert(away, function()
    for id, c in table.clone(H.swaps) do
        if c.by == ME then
            F.textureSwapRemove(id)
        end
    end
end)

-- pictures of the game's own menus --------------------------------------------------------------------------------------------------------------------------------------------------------------
local swaps, dicts = {}, {}
function F.pictureDictionaryLoad(d)
    if not text(d, 255) then
        return -1
    end
    local k = vise.mm3_64(d)
    local on, bad = ask(vise.gameui.texture_set, k)
    if on == nil or (on == false and bad) then
        return -1
    end
    dicts[k] = true
    return yes(on)
end
function F.uiPictureSwap(key, d, t)
    if
        tonumber(string.sub(key, 3), 16) == 0
        or not text(d, 255)
        or not text(t, 255)
        or ask(vise.gameui.picture_bind, key, vise.mm3_64(t)) ~= true
    then
        return 0
    end
    swaps[key] = true
    return 1
end
function F.uiPictureRestore(key)
    if tonumber(string.sub(key, 3), 16) == 0 then
        for k in table.clone(swaps) do
            F.uiPictureRestore(k)
        end
        return
    end
    swaps[key] = nil
    ask(vise.gameui.picture_bind, key)
end
table.insert(away, function()
    F.uiPictureRestore("0x0")
    for k in dicts do
        ask(vise.gameui.texture_set_release, k)
    end
end)

-- who uses which keys, who is on top, whose thing it is ------------------------------------------------------------------------------------------------------------------------------------------------
local PADK = {
    [0xC3] = "A",
    [0xC4] = "B",
    [0xC5] = "X",
    [0xC6] = "Y",
    [0xC7] = "RB",
    [0xC8] = "LB",
    [0xC9] = "LT",
    [0xCA] = "RT",
}
local function combo(k)
    local t = {}
    for i, v in k do
        t[i] = if (v >= 48 and v <= 57) or (v >= 65 and v <= 90)
            then string.lower(string.char(v))
            else PADK[v] or string.format("0x%X", v)
    end
    return table.concat(t, "+")
end
local function clash(c)
    local t = {}
    for _, o in H.claims do
        if o ~= c and table.concat(o.keys, ",") == table.concat(c.keys, ",") then
            table.insert(t, o.owner .. " (" .. o.label .. ")")
        end
    end
    return #t, table.concat(t, ", ")
end
function F.inputClaim(owner, keys, name)
    if
        not keys
        or #keys < 4
        or #keys > 12
        or not text(name, 128)
        or (owner and owner ~= "" and not text(owner, 128))
        or #H.claims >= 1024
    then
        return 0
    end
    local k = {}
    for i = 1, #keys, 4 do
        local v = string.unpack("<i4", keys, i)
        if v == 0xA0 or v == 0xA1 then
            v = 16
        elseif v == 0xA2 or v == 0xA3 then
            v = 17
        elseif v == 0xA4 or v == 0xA5 then
            v = 18
        end
        if v <= 0 or v >= 256 or table.find(k, v) then
            return 0
        end
        table.insert(k, v)
    end
    table.sort(k)
    local c = { id = next_id(), by = ME, owner = if owner and owner ~= "" then owner else MOD, label = name, keys = k }
    table.insert(H.claims, c)
    local n, who = clash(c)
    if n > 0 then
        vise.log("input conflict for " .. combo(k) .. ": " .. c.owner .. " (" .. name .. ") conflicts with " .. who)
    end
    return c.id
end
function F.inputRelease(id)
    for i, c in H.claims do
        if c.id == id then
            table.remove(H.claims, i)
            return
        end
    end
end
function F.inputConflicts(id)
    for _, c in H.claims do
        if c.id == id then
            return clash(c)
        end
    end
    return -1, ""
end
function F.inputClaimsText()
    local t = {}
    for _, c in H.claims do
        table.insert(t, combo(c.keys) .. ": " .. c.owner .. " - " .. c.label .. "\n")
    end
    return T(table.concat(t) .. "--\n")
end
function F.inputOwnerPush(name, what)
    if not text(name, 100) or #H.owners >= 64 then
        return 0
    end
    local o = { id = next_id(), by = ME, name = name, block = what }
    table.insert(H.owners, o)
    if what ~= 0 then
        F.blockGameInput(what)
    end
    return o.id
end
function F.inputOwnerPop(id)
    for i, o in H.owners do
        if o.id == id then
            table.remove(H.owners, i)
            return 1
        end
    end
    return 0
end
function F.inputOwnerIsTop(id)
    local o = H.owners[#H.owners]
    return yes(o ~= nil and o.id == id)
end
function F.inputOwnerTop()
    local o = H.owners[#H.owners]
    if o then
        return o.id, o.name
    end
    return 0, ""
end
-- load all mods of this kind again: the payload does it (new files are read), a moment later. Asked twice at once is once
function F.requestPluginReload()
    if not H.again then
        H.again = ME
    end
end
table.insert(every, function()
    if H.again == ME and vm.out("@reload", "1") then
        H.again = nil
    end
end)
table.insert(away, function()
    if H.again == ME then
        H.again = nil
    end
end)
function F.pad_blocked()
    local n = #H.owners
    if n == 0 or H.owners[n].by == ME then
        return 0
    end
    for _, o in H.owners do
        if o.by == ME then
            return 1
        end
    end
    return 0
end -- another mod's menu lies above one of ours
table.insert(every, function()
    local o = H.owners[#H.owners]
    if o and o.by == ME and bit32.btest(o.block, 2) then
        F.blockGameInput(o.block)
    end
end)
table.insert(away, function()
    for _, l in { H.claims, H.owners } do
        for i = #l, 1, -1 do
            if l[i].by == ME then
                table.remove(l, i)
            end
        end
    end
end)
function F.entityOwnerSet(e, who)
    if not valid(e) then
        return 0
    end
    if not who or who == "" then
        if not H.tags[e] then
            return 0
        end
        H.tags[e] = nil
        return 1
    end
    if not text(who, 64) or not there(e) then
        return 0
    end
    if not H.tags[e] then
        local n = 0
        for k in H.tags do
            if there(k) then
                n += 1
            else
                H.tags[k] = nil
            end
        end
        if n >= 4096 then
            return 0
        end
    end
    H.tags[e] = who
    return 1
end
function F.entityOwnerGet(e)
    return T(H.tags[e or ""] or "")
end
function F.entitiesOwnedBy(who, cap)
    local t = {}
    for e, w in H.tags do
        if not who or who == "" or w == who then
            table.insert(t, e)
        end
    end
    return rows(t, cap)
end

-- radio: a station in the wheel, its music is the .wav files of a folder, one after the other ------------------------------------------------------------------------------------------------------
local stations = {}
local function my_car()
    local p = me()
    local v = if p then N("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", p, false) else nil
    return if valid(v) then v else nil
end
function F.radioStationAdd(id, name, files)
    if not text(id, 127) or not text(name, 100) then
        return 0
    end
    local h = vise.joaat(id)
    if h == 0 or stations[h] then
        return 0
    end
    local own = ask(vise.gameui.radio.station_add, name)
    if type(own) ~= "number" then
        return 0
    end
    local tracks = {}
    for f in string.gmatch(files or "", "[^\n]+") do
        table.insert(tracks, f)
    end
    table.sort(tracks)
    stations[h] = { own = own, key = vise.joaat("visl radio " .. name), tracks = tracks, at = 0 }
    return h
end
local function hush(s)
    if s.id then
        F.audioStop(s.id)
        s.id = nil
    end
end
function F.radioStationRemove(h)
    local s = stations[h]
    if not s then
        return 0
    end
    hush(s)
    stations[h] = nil
    ask(vise.gameui.radio.station_remove, s.own)
    return 1
end
function F.radioStationIcon(h, icon)
    local s = stations[h]
    return if s and ask(vise.gameui.radio.tile_set, s.own, icon) == true then 1 else 0
end
function F.radioStationTune(h)
    local v = my_car()
    if not v then
        return 0
    end
    if h == 0 then
        return yes(N("AUDIO::_REMOVE_ENTITY_RADIO_OVERRIDE", "h->b", v))
    end
    return yes(
        N(
            "AUDIO::_CHANGE_ENTITY_RADIO_STATION",
            "h,u32,b,b->b",
            v,
            if stations[h] then stations[h].key else h,
            true,
            false
        )
    )
end
function F.radioStationNow()
    local k = N("AUDIO::_GET_PLAYER_RADIO_STATION_HASH", "->u32") or 0
    if k ~= 0 then
        for h, s in stations do
            if s.key == k then
                return h
            end
        end
    end
    return k
end
table.insert(every, function()
    if not next(stations) then
        return
    end
    local on = if my_car() then F.radioStationNow() else 0
    for h, s in stations do
        if h ~= on then
            hush(s)
        elseif #s.tracks > 0 and (not s.id or F.audioPlaying(s.id) ~= 1) then
            hush(s)
            s.at = s.at % #s.tracks + 1
            local id = play(s.tracks[s.at], nil, nil, nil, nil, 0.8, 0)
            s.id = if id ~= 0 then id else nil
        end
    end
end)
table.insert(away, function()
    for h in table.clone(stations) do
        F.radioStationRemove(h)
    end
end)

-- rows in the pause menu and the settings, pages of words ------------------------------------------------------------------------------------------------------------------------------------------------------
local rowlist = {}
function F.pauseRowAdd(name, t, fn, ctx)
    if not text(name, 127) or (t and not text(t, 511, true)) then
        return 0
    end
    local own = ask(vise.gameui.pause.row_add, name)
    if type(own) ~= "number" then
        return 0
    end
    local id = next_id()
    rowlist[id] = { own = own, fn = fn, ctx = ctx, opened = 0 }
    return id
end
function F.pauseRowRemove(id)
    local r = rowlist[id]
    if not r then
        return 0
    end
    ask(vise.gameui.pause.row_remove, r.own)
    rowlist[id] = nil
    return 1
end
function F.pauseRowInfo(id) -- which row has the light and whether its page is still open is not known here: 0
    local r = rowlist[id]
    if not r then
        return 0, string.rep("\0", 20)
    end
    local on, made = ask(vm.prows)
    return 1, pack("<i4i4i4i4i4", yes(on == 1), yes((tonumber(made) or 0) > 0), 0, r.opened, 0)
end
local opened = nil
table.insert(every, function() -- a row was picked: the core counts them and keeps the words of the last one
    if not next(rowlist) then
        return
    end
    local all = table.pack(pcall(vm.prows))
    local n, key = all[7], all[8]
    if not all[1] or n == opened then
        return
    end
    if opened then
        for _, e in (vm.hub.pause_rows or { list = {} }).list do
            if vise.joaat("visl_row_" .. e.slot + 1) ~= key then
                continue
            end
            for id, r in rowlist do
                if r.own == e.id then
                    r.opened += 1
                    if r.fn ~= 0 then
                        table.insert(calls, { r.fn, id, r.ctx })
                    end
                end
            end
        end
    end
    opened = n
end)
function F.pauseRowPass(id, on) -- the mod still hears of the press; the page of the row stays away and the game does what the copied row does (Settings)
    local r, P = rowlist[id], vm.hub.pause_rows
    return yes(r ~= nil and P and P.pass and P.pass(r.own, on ~= 0))
end
function F.pauseRowCloses(id) -- a press closes the pause menu, then the mod hears of it (our frames stand while it is open)
    local r, P = rowlist[id], vm.hub.pause_rows
    return yes(r ~= nil and P and P.pass and P.pass(r.own, 2))
end
local alerts = {}
local function buttons(t)
    if not t or t == "" then
        return { "Back" }
    end
    local r = {}
    for l in string.gmatch(t .. "\n", "(.-)\r?\n") do
        if not text(l, 63) or #r >= 4 then
            return nil
        end
        table.insert(r, l)
    end
    return r
end
local function watch_alert(a)
    if not a.on then
        return
    end
    local n = ask(vise.gameui.page_poll, a.on)
    if type(n) == "number" and n > 0 then
        ask(vise.gameui.page_close, a.on)
        a.on, a.pressed = nil, n
    end
end
function F.alertOpen(head, body, list)
    local b, n = buttons(list), 0
    for _ in alerts do
        n += 1
    end
    if not b or n >= 8 or not text(head, 127) or not text(body, 4095, false, true) then
        return 0
    end
    local on = ask(vise.gameui.page, head, body, b)
    if type(on) ~= "string" then
        return 0
    end
    local id = next_id()
    alerts[id] = { on = on, head = head, list = b, pressed = 0 }
    return id
end
function F.alertUpdate(id, head, body, list)
    local a, b = alerts[id], if list then buttons(list) else nil
    if not a or not text(body, 4095, false, true) or (head and not text(head, 127)) or (list and not b) then
        return 0
    end
    a.head, a.list = head or a.head, b or a.list
    if a.on then
        return yes(ask(vise.gameui.page_update, a.on, a.head, body, a.list) == true)
    end
    local on = ask(vise.gameui.page, a.head, body, a.list)
    if type(on) ~= "string" then
        return 0
    end
    a.on = on
    return 1
end
table.insert(every, function()
    for _, a in alerts do
        watch_alert(a)
        if a.on then
            keep(0xF00F, 60)
        end
    end
end)
function F.alertPoll(id)
    local a = alerts[id]
    if not a then
        return -1
    end
    watch_alert(a)
    local n = a.pressed
    a.pressed = 0
    return n
end
function F.alertState(id)
    local a = alerts[id]
    if not a then
        return -1
    end
    watch_alert(a)
    return (if a.on then 1 else 0) + (if a.pressed ~= 0 then 2 else 0)
end
function F.alertClose(id)
    local a = alerts[id]
    if not a then
        return 0
    end
    if a.on then
        ask(vise.gameui.page_close, a.on)
    end
    alerts[id] = nil
    return 1
end
local sections, set_rows, all_menus = {}, {}, nil
local function count(t)
    local n = 0
    for _ in t do
        n += 1
    end
    return n
end
function F.settingsSectionAdd(name)
    if not text(name, 63) or count(sections) >= 4 then
        return 0
    end
    local own = ask(vise.gameui.settings.section_add, name)
    if type(own) ~= "number" then
        return 0
    end
    local id = next_id()
    sections[id] = own
    return id
end
function F.settingsSectionRemove(id)
    local own = sections[id]
    if not own then
        return 0
    end
    sections[id] = nil
    for k, r in table.clone(set_rows) do
        if r.of == id then
            set_rows[k] = nil
        end
    end
    ask(vise.gameui.settings.section_remove, own)
    return 1
end
function F.settingsRowAdd(section, name, fn, ctx)
    if not sections[section] or not text(name, 63) or count(set_rows) >= 16 then
        return 0
    end
    local id = next_id()
    local own = ask(vise.gameui.settings.row_add, sections[section], name, "bool", false, function()
        if set_rows[id] and fn ~= 0 and #calls < 64 then
            table.insert(calls, { fn, id, ctx })
        end
    end)
    if type(own) ~= "number" then
        return 0
    end
    set_rows[id] = { own = own, of = section }
    return id
end
function F.settingsRowRemove(id)
    local r = set_rows[id]
    if not r then
        return 0
    end
    set_rows[id] = nil
    ask(vise.gameui.settings.row_remove, r.own)
    return 1
end
function F.menu_row(page, title) -- a page of the mod's menu: a switch in the settings opens it
    all_menus = all_menus or ask(vise.gameui.settings.section_add, "ViceHook menus")
    if type(all_menus) == "number" then
        ask(vise.gameui.settings.row_add, all_menus, string.sub(title, 1, 63), "bool", false, function()
            asked = page
        end)
    end
    return 1
end
table.insert(away, function()
    for id in table.clone(rowlist) do
        F.pauseRowRemove(id)
    end
    for id in table.clone(alerts) do
        F.alertClose(id)
    end
    for id in table.clone(sections) do
        F.settingsSectionRemove(id)
    end
end)

-- items, prices, guns --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
local mine_items, mine_prices = {}, {}
function F.itemInfoAdd(new, from)
    if new == 0 or from == 0 or N("VISE::_ITEM_INFO_ADD", "u32,u32->i32", new, from) ~= 1 then
        return 0
    end
    mine_items[new] = true
    return 1
end
function F.itemInfoRemove()
    return 0
end -- an item stays until the game ends
function F.itemInfoHas(key)
    local v = if key ~= 0 then N("VISE::_ITEM_INFO_FIND", "u32->u64", key) else nil
    return yes(type(v) == "string" and (tonumber(string.sub(v, 3), 16) or 0) ~= 0)
end
function F.itemPriceAdd(item, like)
    if item == 0 or like == 0 then
        return 0
    end
    local v = ask(vise.modshop.get_price, like)
    if type(v) ~= "number" or N("VISE::_ITEM_COST_SET", "u32,i32,u32->i32", item, v, like) ~= 1 then
        return 0
    end
    mine_prices[item] = true
    return 1
end
function F.itemPriceRemove(item)
    if not mine_prices[item] then
        return 0
    end
    mine_prices[item] = nil
    return yes(N("VISE::_ITEM_COST_CLEAR", "u32->i32", item) == 1)
end
function F.itemPriceHas(item)
    return if item ~= 0 then yes(ask(vise.modshop.get_price, item) ~= nil) else 0
end
table.insert(away, function()
    for i in table.clone(mine_prices) do
        F.itemPriceRemove(i)
    end
end)
local function armed(p, key)
    return N("WEAPON::HAS_PED_GOT_WEAPON", "h,u32,i32,b->b", p, key, 0, false) == true
end
local wheel, wheel_at = {}, 0
local function arm(p, key)
    N("VISE::_GIVE_ITEM_TO_PED", "h,u32,i32->i32", p, key, 1)
    return armed(p, key)
end
local function disarm(p, key)
    local inv = N("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED", "h->i32", p)
    local id = if inv and inv > 0 then N("INVENTORY::_INVENTORY_FIND_GUID_FROM_ITEMID", "i32,u32->h", inv, key) else nil
    if valid(id) then
        N("WEAPON::_REMOVE_WEAPON_FROM_PED_BY_GUID", "h,buf,b->b", p, buffer.fromstring(id), false)
        if armed(p, key) then
            N("INVENTORY::_REMOVE_INVENTORY_ITEM_BY_GUID", "i32,buf->b", inv, buffer.fromstring(id))
        end
    end
end
function F.wheelItemAdd(key)
    local p = me()
    if key == 0 or not p then
        return 0
    end
    local had = armed(p, key)
    if not had and not arm(p, key) then
        return 0
    end
    wheel[key] = wheel[key] or { had = had }
    return 1
end
function F.wheelItemRemove(key)
    local e, p = wheel[key], me()
    if not e then
        return 0
    end
    wheel[key] = nil
    if e.had or not p then
        return 1
    end
    disarm(p, key)
    return if armed(p, key) then 0 else 1
end
function F.wheelItemHas(key)
    local p = me()
    return if key ~= 0 and p then yes(armed(p, key)) else 0
end
table.insert(every, function()
    if next(wheel) and now() > wheel_at then
        wheel_at = now() + 2000
        local p = me()
        if p then
            for key in wheel do
                if not armed(p, key) then
                    arm(p, key)
                end
            end
        end
    end
end)
table.insert(away, function()
    for key in table.clone(wheel) do
        F.wheelItemRemove(key)
    end
end)
local STAT =
    { accuracy_spread = true, recoil_accuracy_max = true, recoil_error_time = true, recoil_recovery_rate = true }
local stats, wait_fields = {}, nil
local function tuning(stat)
    if not STAT[stat or ""] then
        return nil
    end
    if not wait_fields then
        wait_fields = {}
        for _, f in ask(vise.weapon.tuning.list_fields) or {} do
            wait_fields[f.name] = f.field_id
        end
    end
    if wait_fields[stat] then
        return wait_fields[stat]
    end
    for name, id in wait_fields do
        if string.find(string.lower(name), string.gsub(stat, "_", ".?"), 1) then
            return id
        end
    end
    return nil
end
function F.weaponStatGet(w, stat)
    local f = tuning(stat)
    local v = if w ~= 0 and f then ask(vise.weapon.tuning.get_field, w, f) else nil
    if type(v) ~= "table" or not fin(v.value) then
        return 0
    end
    return 1, pack("<f", v.value)
end
function F.weaponStatSet(w, stat, x)
    local f = tuning(stat)
    if w == 0 or not f or not fin(x) or x < 0 or x > 100 or ask(vise.weapon.tuning.set_field, w, f, x) ~= true then
        return 0
    end
    stats[w .. "|" .. stat] = { w, stat, f }
    return 1
end
function F.weaponStatClear(w, stat)
    if stat and not STAT[stat] then
        return 0
    end
    local n = 0
    for k, e in table.clone(stats) do
        if (w == 0 or e[1] == w) and (not stat or e[2] == stat) then
            stats[k] = nil
            if ask(vise.weapon.tuning.reset_field, e[1], e[3]) == true then
                n += 1
            end
        end
    end
    return yes(n > 0)
end
table.insert(away, function()
    F.weaponStatClear(0)
end)
local function ammo(p)
    if not ped(p) then
        return nil
    end
    local r, seen = {}, {}
    for _, spot in { 0, 1, 2, 3, 9, 10 } do
        local b = buffer.create(16)
        if N("WEAPON::GET_CURRENT_PED_WEAPON", "h,buf,i32,b->b", p, b, spot, false) ~= true then
            continue
        end
        local w = buffer.readu32(b, 0)
        if w == 0 or w == 0xA2719263 or seen[w] then
            continue
        end
        seen[w] = true
        local e = { w = w, size = N("WEAPON::GET_MAX_AMMO_IN_CLIP", "h,u32,b->i32", p, w, true) or 0, n = 0, all = 0 }
        local id = buffer.create(16)
        if
            spot == 0
            and N("WEAPON::_GET_CURRENT_PED_WEAPON_GUID", "h,buf->b", p, id) == true
            and buffer.tostring(id) ~= NONE
        then
            e.id = id
        else
            local inv = N("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED", "h->i32", p)
            local h = if inv then N("INVENTORY::_INVENTORY_FIND_GUID_FROM_ITEMID", "i32,u32->h", inv, w) else nil
            if valid(h) then
                e.id = buffer.fromstring(h)
            end
        end
        if e.id then
            local got = buffer.create(16)
            if N("WEAPON::GET_AMMO_IN_CLIP_BY_INVENTORY_UID", "h,buf,buf->b", p, got, e.id) then
                e.n = buffer.readi32(got, 0)
            end
        end
        e.kind = N("WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON", "h,u32->u32", p, w) or 0
        if e.kind ~= 0 then
            e.all = e.n + math.max(N("WEAPON::GET_PED_AMMO_BY_TYPE", "h,u32->i32", p, e.kind) or 0, 0)
        end
        e.all = math.max(e.all, e.n)
        table.insert(r, e)
    end
    return r
end
function F.pedAmmo(p, cap)
    local t = ammo(p)
    if not t then
        return -1
    end
    for i, e in t do
        t[i] = pack("<I4i4i4i4", e.w, e.size, e.n, e.all)
    end
    return rows(t, cap)
end
function F.pedAmmoSet(p, w, n, all)
    if w == 0 or n < 0 or all < n or all > 100000 then
        return 0
    end
    local e
    for _, q in ammo(p) or {} do
        if q.w == w then
            e = q
        end
    end
    if
        not e
        or not e.id
        or n > math.max(e.size, e.n)
        or N("WEAPON::SET_AMMO_IN_CLIP", "h,buf,i32->b", p, e.id, n) ~= true
    then
        return 0
    end
    if
        e.kind ~= 0 and not pcall(vise.native.call, "WEAPON::SET_PED_AMMO_BY_TYPE", "h,u32,i32->", p, e.kind, all - n)
    then
        return 0
    end
    for _, q in ammo(p) or {} do
        if q.w == w then
            return yes(q.n == n and q.all == all)
        end
    end
    return 0
end

-- lists ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
local list_why = ""
local KINDS = {
    weapon = true,
    vehicle = true,
    ped = true,
    clothing = true,
    kit = true,
    part = true,
    paint = true,
    shopitem = true,
}
local function js(t)
    return '"' .. string.gsub(string.gsub(t, '[\\"]', "\\%0"), "%c", " ") .. '"'
end
function F.catalogGet(kind)
    if not KINDS[kind or ""] then
        return -1, ""
    end
    local t = {}
    if kind == "weapon" then
        for _, w in (ask(vise.weapon.catalog) or {}).weapons or {} do
            table.insert(
                t,
                string.format('{"kind":"weapon","key":"%08x","id":"","label":"","name":%s}', w.hash, js(label(w.hash)))
            )
        end
    elseif kind == "paint" then
        local all = paints()
        for s, list in all or {} do
            for _, p in list do
                table.insert(
                    t,
                    string.format(
                        '{"kind":"paint","key":"%08x","id":"","label":"","name":%s,"slot":%d,"rgb":"%06x"}',
                        p[1],
                        js(label(p[1])),
                        s,
                        p[2]
                    )
                )
            end
        end
    end
    if #t == 0 then
        list_why = "catalog unavailable"
        return -1, ""
    end
    list_why = ""
    return T("[" .. table.concat(t, ",") .. "]")
end
function F.catalogGetError()
    return T(list_why)
end
local up = { status = 0, list = {} } -- no net is used for this, as in VISE: only what is here is listed
function F.updatesState()
    local v = vise.storage.get("updates")
    return if v == true then 1 elseif v == false then 0 else -1
end
function F.updatesAnswer(on)
    vise.storage.set("updates", on ~= 0)
end
function F.updatesCheck()
    if F.updatesState() ~= 1 or (up.at and now() - up.at < 60000) then
        return 0
    end
    local function row(name, v)
        return pack("<c64c24c24i4i4c128c65c200", string.sub(name, 1, 63), v, "", 0, 0, "", "", "") .. "\0\0\0"
    end
    up = { status = 2, at = now(), list = { row("ViceHook", "0.34.0") } }
    for _, s in order do
        local m = string.match(s.name, "^(.*)/~vh%d+$")
        if m then
            table.insert(up.list, row(m, ""))
        end
    end
    return 1
end
function F.updatesStatus()
    return up.status, pack("<i4", 0)
end
function F.updatesList(cap)
    return rows(table.clone(up.list), cap)
end

-- what getHookFeature says when it depends on the game that runs -------------------------------------------------------------------------------------------------------------------------------------------------
local NEEDS = {
    cameraViewMode = VIEW,
    cameraViewModeSet = VIEW,
    animSceneMake = "ANIMSCENE::CREATE_ANIM_SCENE",
    vehiclePedal = "VEHICLE::_SET_VEHICLE_CONTROL_INPUT_FLOAT",
    vehicleSirenTraffic = "VEHICLE::_SET_VEHICLE_AI_CAN_USE_SIREN",
    vehicleWheels = "VEHICLE::_GET_VEHICLE_WHEEL_COUNT",
    scriptSpawnCount = "ENTITY::DOES_ENTITY_BELONG_TO_THIS_SCRIPT",
    scriptSpawnCounts = "ENTITY::GET_ENTITY_SCRIPT",
    radioStationTune = "AUDIO::_CHANGE_ENTITY_RADIO_STATION",
    radioStationNow = "AUDIO::_GET_PLAYER_RADIO_STATION_HASH",
    wheelItemAdd = "WEAPON::HAS_PED_GOT_WEAPON",
    wheelItemRemove = "WEAPON::HAS_PED_GOT_WEAPON",
    wheelItemHas = "WEAPON::HAS_PED_GOT_WEAPON",
}
local SAVES = { holdGameSaves = 0, dropHeldSaves = 0, autosaveRunning = 0, holdPauseSave = 3, pauseSavesRefused = 3 }
function F.feature(name)
    if SAVES[name] then
        return yes(vm.may(10) and vm.hold(5, SAVES[name]) ~= 2)
    end
    if string.sub(name, 1, 5) == "saves" then
        return yes(vm.may(10))
    end
    if name == "nativeWatch" then
        return yes(vm.may(11))
    end
    if NEEDS[name] then
        return yes(has(NEEDS[name]))
    end
    if string.sub(name, 1, 7) == "texture" then
        return yes(vm.texswap() ~= 2)
    end
    if string.sub(name, 1, 10) == "weaponStat" then
        return yes(tuning("accuracy_spread") ~= nil)
    end
    if string.sub(name, 1, 4) == "item" then
        return yes((N("VISE::_ITEM_INFO_COUNT", "->i32") or 0) > 0)
    end
    return 1
end

vm.door(function(name, ...)
    local f = F[name]
    if not f then
        error("no such function")
    end
    return f(...)
end)
