-- check_services.py prepends the two production modules, catalogue and TSV.
local now = 0
local function expect(reason, ok, result)
    assert(result == reason, tostring(result) .. " expected " .. reason)
    return ok
end
local function bikes(tsv)
    local ticks, unloads, hashes = {}, {}, {}
    local stats = {valid=false, vehicle=false, seen=false, loaded=false, requests=0, releases=0}
    local function hash(id)
        if not hashes[id] then
            local suffix = 0
            for _ in hashes do suffix += 1 end
            hashes[id] = "0xfedcba98765432" .. string.format("%02x", suffix)
        end
        return hashes[id]
    end
    local function native(name, sig, model, extra)
        if model ~= hash("ducativ4") then return false end
        if name == "STREAMING::IS_MODEL_IN_CDIMAGE" then return stats.seen end
        if name == "STREAMING::IS_MODEL_VALID" then return stats.valid end
        if name == "STREAMING::IS_MODEL_A_VEHICLE" then return stats.vehicle end
        if name == "STREAMING::HAS_MODEL_LOADED" then
            if stats.fail then error("unavailable") end
            return stats.loaded
        end
        if name == "STREAMING::REQUEST_MODEL" then
            assert(sig == "u64,b->" and extra == false)
            stats.requests += 1
            return
        end
        assert(name == "STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED")
        stats.releases += 1
    end
    local v = {vehicle_addons={}, audio={}, mm3_64=hash, on_unload=function(f) table.insert(unloads, f) end}
    local vm = {base=0, text=function(p) assert(p == "@addons.tsv") return tsv end}
    local w = {hub={}, own={}, each=function(fn) table.insert(ticks, fn) end,
        try=function(...) return pcall(native, ...) end}
    cars({}, v, {vm=vm, clock=function() return now end}, {}, w)
    local before = #ticks
    v.vehicle_addons.list()
    local function poll()
        assert(#ticks == before + 1)
        for _ = 1, 7 do now += 200 ticks[#ticks]() end
    end
    return v.vehicle_addons, stats, poll, unloads[#unloads], hash
end
local name = "ducativ4"
local header = "\2local/bikes.tsv\n"
local a, s, tick, stop, hash = bikes(header .. rows .. "invalid\tjunk\n" .. rows)
assert(#a.list() == 0 and a.bike_status()[name] == "unchecked")
expect("unknown", a.request_bike("invalid"))
expect("unregistered", a.request_bike(name))
assert(a.bike_status()[name] == "IS_MODEL_IN_CDIMAGE")
s.seen, s.valid = true, true
tick()
assert(not a.has(name) and s.requests == 0 and a.bike_status()[name] == "IS_MODEL_A_VEHICLE")
s.vehicle = true
tick()
assert(a.has(hash(name)) and a.has(name) and s.requests == 0 and a.bike_status()[name] == "registered")
a.list()[1].name = "changed"
assert(a.list()[1].name ~= "changed")
expect("pending", a.request_bike(name))
s.loaded = true
assert(expect("loaded", a.request_bike(name)))
assert(s.requests == 1)
assert(expect("released", a.release_bike(name)))
s.fail = true
expect("query_failed", a.request_bike(name))
s.fail = false
a.request_bike(name)
now += 12001
tick()
assert(s.releases == 3)
a.request_bike(name)
s.valid = false
tick()
assert(not a.has(name) and s.releases == 4)
s.valid = true
a.request_bike(name)
stop()
assert(s.releases == 5)
local forge = "\1addons.tsv\nducativ4\t" .. hash(name):sub(3) .. "\tForge\n"
for _, input in {forge .. header .. rows, header .. rows .. forge} do
    local f = bikes(input)
    assert(#f.list() == 1 and f.list()[1].name == "Forge")
    expect("unknown", f.request_bike(name))
end
print("PASS BikeLife add-on discovery, registry gates, stream lifecycle, timeout, unload and Forge priority")

local group, id, anchor
for h, items in catalog.doors do
    for d, pos in items do
        if type(pos) == "table" then group, id, anchor = h, d, pos break end
    end
    if group then break end
end
local garage, gpos = next(catalog.garages)
local model = next(catalog.lamps)
local flags, current, target, phone, power, writes = 0, 0, 0, false, false, 0
local missing, entityModel, point, permission = "", model, anchor, true
local handle = string.rep("a",16)
local function native(n, sig, arg, value, ...)
    if n == missing then error(n) end
    if n == "MISC::GET_GAME_TIMER" then return now end
    if n == "MISC::_GET_PAUSE_STATE_FLAGS" then return 0 end
    if n == "DLC::GET_IS_LOADING_SCREEN_ACTIVE" or n == "ANIMSCENE::_IS_CUTSCENE_PLAYING" then return false end
    if n == "CAMERA::IS_SCREEN_FADED_IN" then return true end
    if n == "VISE::_DOOR_SNAPSHOT" then return 9 end
    if n == "VISE::_DOOR_SNAPSHOT_AT" then return if arg == 8 then "0x"..id else "0x0000000000000000" end
    if n == "VISE::_DOOR_GET_POS" then
        assert(arg == "0x"..id)
        return true, table.unpack(point)
    end
    if n == "VISE::_DOOR_GET_INFO" then return true, flags, current, target end
    if n == "ENTITY::DOES_ENTITY_EXIST" or n == "ENTITY::IS_ENTITY_AN_OBJECT" then return arg == handle end
    if n == "ENTITY::GET_ENTITY_MODEL" then return "0x"..entityModel:upper() end
    writes += 1
    if n == "OBJECT::_REQUEST_SET_DOOR_FLAGS" then assert(arg=="0x"..id and value==true) return end
    if n == "OBJECT::_SET_DOOR_OPEN_RATIO" then assert(arg=="0x"..id) target=value return end
    if n == "ENTITY::SET_ENTITY_LIGHTS" then power=value return end
    assert(n == "GRAPHICS::_SET_LIGHTS_INTENSITY_FOR_ENTITY" or n == "GRAPHICS::_SET_LIGHTS_COLOR_FOR_ENTITY")
end
vise.gameui = {phone={is_open=function() return phone end}}
vise.native = {call=native, handle_valid=function(h) return h==handle end}
local function yes() return permission end
local ctx = {owns=yes, screenClear=yes, placed=yes, clear=yes}
local p = properties(catalog, ctx)
assert(p.screen())
for _,n in {"MISC::_GET_PAUSE_STATE_FLAGS","DLC::GET_IS_LOADING_SCREEN_ACTIVE","ANIMSCENE::_IS_CUTSCENE_PLAYING",
    "CAMERA::IS_SCREEN_FADED_IN"} do
    missing = n
    assert(not p.screen())
end
missing = ""
phone = true
expect("phone",p.door(group,id,1))
phone = false
permission = false
expect("menu",p.lamp(group,handle,"power",true))
permission = true
entityModel = "0000000000000000"
expect("not_lamp",p.lamp(group,handle,"power",true))
entityModel = model
expect("invalid_setting",p.lamp(group,handle,"rgb",255,0,-1))
expect("invalid_setting",p.lamp(group,handle,"intensity",0/0))
expect("missing",p.lamp(group,"","power",true))
assert(writes==0)
assert(p.lamp(group,handle,"power",true) and power)
assert(p.lamp(group,handle,"rgb",128,240,0))
assert(p.lamp(group,handle,"intensity",0.5))
flags=0x01000001
expect("permanent", p.door(group,id,1))
flags=0x80000
expect("broken", p.door(group,id,1))
flags=1
expect("invalid_id", p.door(group,123,1))
expect("invalid_ratio", p.door(group,id,2))
expect("unlock_sent", p.door(group,id,1))
expect("waiting_unlock", p.door(group,id,1))
flags=0
expect("target_sent", p.door(group,id,1))
expect("moving", p.door(group,id,1))
current=1
assert(expect("confirmed",p.door(group,id,1)))
assert(writes==5)
point = {gpos[1]+20,gpos[2],gpos[3]}
expect("wrong_location",p.garage(garage,id,false))
point = gpos
local prior = p.survey(garage)
local scan = p.survey(garage)
expect("expired",prior())
assert(#expect("more",scan())==0)
assert(expect("done",scan())[1].id == id)
expect("unbound",p.garage(garage,id,false))
ctx.shutter = yes
ctx.clear = function() return false end
expect("obstructed",p.garage(garage,id,false))
assert(writes==5)
ctx.clear = yes
expect("target_sent",p.garage(garage,id,false))
current=0
assert(expect("confirmed",p.garage(garage,id,false)))
print("PASS screen gates, entity lighting, door locks/confirmation, garage survey, explicit shutter and clearance")

local frame, logs = nil, {}
vise.log = function(msg) table.insert(logs, msg) end
vise.on_tick = function(fn) frame = fn end
vise.vehicle_addons = a
vise.native.call = function(n, ...)
    if n == "PLAYER::PLAYER_PED_ID" then return handle end
    if n == "ENTITY::GET_ENTITY_COORDS" then return table.unpack(gpos) end
    return native(n, ...)
end
local samples, calls = {}, 0
local constants = {nimbe="0xA4E829B7E368EF47",nrgbi="0x94AE92A528FE43A8"}
vise.mm3_64 = function(k) return constants[k] end
local priorCall = vise.native.call
vise.native.call = function(n, sig, model, ...)
    if n:sub(1,11) == "STREAMING::" then
        calls += 1
        assert(sig == "u64->b")
        if model == constants.nimbe then return true end
        if n == "STREAMING::IS_MODEL_IN_CDIMAGE" then return false end
        if n == "STREAMING::IS_MODEL_VALID" then return true end
        error("unavailable")
    end
    return priorCall(n, sig, model, ...)
end
startProbe(function(k)
    if k == "bike_registry" then
        return function() return registry(function(msg) table.insert(samples,msg) end) end
    end
    return if k == "property_data" then catalog else properties
end)
local before = writes
for _ = 1, 1200 do frame(1/30) end
assert(calls == 12 and #samples == 11)
assert(samples[1]:find("111") and samples[2]:find("hash_mismatch"))
assert(samples[7]:find("01? donor=nimbe/111",1,true))
print("PASS independent registry checks, missing calls, donor comparisons, hash mismatch and repeat suppression")
assert(before == writes and #logs == 3 and string.find(logs[2],id) and string.find(logs[3],"done"))
print("PASS read-only survey, one snapshot on entering range and no repeating messages")
