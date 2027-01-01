-- Replay outside-facing left and right observations, including an opening right shutter.
local home, left, right = "05ed16a9", "1b4fad8bb0d8cdda", "3d1cd6b875557559"
local point = catalog.garages[home] or {1651.8,444.2,2.9}
local data = {garages={[home]=point},doors={}}
local readings, events, states, x, reads = {}, {}, {}, 0, 0
local bad = false
vise.native.call = function(n,sig,arg,...)
    if n == "PLAYER::PLAYER_PED_ID" then return handle end
    if n == "ENTITY::GET_ENTITY_COORDS" then return point[1]+x,point[2],point[3] end
    if n == "VISE::_DOOR_GET_POS" then
        reads += 1
        if arg ~= "0x"..left and arg ~= "0x"..right then bad = true end
        return true,point[1],point[2],point[3]
    end
    if n == "VISE::_DOOR_GET_INFO" then
        local r = readings[arg:sub(3)]
        if not r then return false end
        return true,0x01800000,r[1],r[2]
    end
    if n:find("DOOR") then bad = true end
    return native(n,sig,arg,...)
end
vise.events = {emit=function(event,msg)
    assert(event == "homestead.shutter" and msg.garage == home)
    assert(msg.id == (if msg.side=="left" then left else right))
    table.insert(events,msg)
    states[msg.side] = msg.state
end}
startGarage(function(k)
    return ({property_data=data,property_services=properties,garage_shutters=watch})[k]
end)
local function replay(l,r,a,b)
    readings[left],readings[right] = l,r
    frame(1)
    assert(states.left == a and states.right == b)
    local count = #events
    frame(0.21)
    assert(#events == count)
end
x=25
frame(1)
assert(reads == 0)
x=0
replay({0,0},{0.13,1},"closed","opening")
replay({1,1},{1,1},"open","open")
replay({0,0},{0,0},"closed","closed")
replay({1,1},{0,0},"open","closed")
assert(#events == 7)
x=20
replay({0.6,0},nil,"closing","unavailable")
replay({0.5,0.5},{0,0},"partial","closed")
phone=true
local atPause=reads
frame(1)
assert(reads==atPause and states.left=="unavailable" and states.right=="unavailable")
phone=false
frame(1)
assert(reads==atPause)
x=17
replay({1,1},{0,0},"open","closed")
x=24
frame(1)
assert(states.left=="unavailable" and states.right=="unavailable")
assert(not bad and writes==before)
print("PASS independent Tandem proximity replay, pause, dropout, hysteresis and zero door writes")
