local function environment(...)
    -- PRELUDE
end

local p,m = string.rep("p",16),string.rep("m",16)
local model,driver,registered,flat,air,squash = "ducativ4",true,true,true,false,false
local calls,last,token,busy = 0,nil,0,false
local points,indices = {},{}
local function native(name,sig,a,b,x,y,z)
    if name=="PLAYER::PLAYER_PED_ID" then return p end
    if name=="ENTITY::DOES_ENTITY_EXIST" then return true end
    if name=="PED::GET_VEHICLE_PED_IS_USING" then return m end
    if name=="ENTITY::GET_ENTITY_MODEL" then return model end
    if name=="VEHICLE::GET_PED_IN_VEHICLE_SEAT" then return if driver then p else m end
    if name=="PED::IS_PED_SITTING_IN_VEHICLE" then return true end
    if name=="PED::IS_PED_RAGDOLL" or name=="ENTITY::IS_ENTITY_DEAD" then return false end
    if name=="ENTITY::IS_ENTITY_IN_AIR" then return air end
    if name:sub(1,11)=="STREAMING::" then return registered end
    if name=="ENTITY::_GET_ENTITY_RIGHT_VECTOR" then return 1,0,0 end
    if name=="ENTITY::GET_ENTITY_FORWARD_VECTOR" then
        if flat then return 0,1,0 end
        return 0,.8,.6
    end
    if name=="VEHICLE::IS_VEHICLE_ON_ALL_WHEELS" then return flat end
    if name=="ENTITY::GET_ENTITY_SPEED" then return 9 end
    if name=="ENTITY::GET_ENTITY_COORDS" then return 0,0,0 end
    if name=="PED::GET_PED_BONE_INDEX" then return if squash then 1 else indices[b] end
    if name=="PED::GET_PED_BONE_COORDS" then
        assert(sig=="h,i32,v3->v3")
        local pos = points[b]
        return pos.x+x,pos.y+y,pos.z+z
    end
    error(name)
end

local vm = {native=native,mm3_64=function(name) return name end,load=function() end,G={}}
local reports = {}
function vm.log(msg)
    local name = msg:match("BikeLife (%w+) / recognized")
    assert(name and not reports[name])
    reports[name]=true
end
function vm.pose(ped,rows,w,add,ttl,keep,player,expected)
    assert(ped==p and w==1 and add and ttl==150 and not keep and player)
    if busy then return false,"pose_busy" end
    assert(expected==token)
    token += 2
    calls += 1
    last = rows
    return true,token
end
local session = {name="rider",ticks={},posed={}}
local vise = environment(vm)(session).vise
-- RIDER

local coords = {O,V(0,0,.50)}
for _,s in {-1,1} do
    table.insert(coords,V(s*.2,.08,.96))
    table.insert(coords,V(s*.34,.27,.72))
    table.insert(coords,V(s*.31,.54,.88))
end
for _,s in {-1,1} do
    table.insert(coords,V(s*.12,0,.47))
    table.insert(coords,V(s*.26,.31,.2))
    table.insert(coords,V(s*.21,-.10,.04))
end
for i,id in tags do points[id],indices[id] = coords[i],i end
points[pelvis] = V(0,0,.48)
local function ticks(n)
    for _=1,n do session.ticks[1].fn(1/30) end
end
local function ride()
    flat=true
    ticks(8)
    flat=false
    ticks(9)
end
for _,bad in {"sanchez","ltr450v","yzf450a","unknown"} do model=bad ride() end
for _,name in {"ducativ4","superleg","rmz250b","yz450sm","nrgbi","ltr450v","yzf450a"} do
    assert(reports[name])
end
model="ducativ4"
driver=false ride() driver=true
registered=false ride() registered=true
squash=true ride() squash=false
air=true ride() air=false
assert(calls==0)

local function q(i)
    local r=last[i].rot
    local v=V(r.x,r.y,r.z)
    assert(math.abs(dot(v,v)+r.w*r.w-1)<.00001)
    return {v=v,w=r.w}
end
for mode=1,4 do
    style=mode
    local before=calls
    ride()
    assert(calls==before+9)
    local a=last[1].pos
    local delta=V(a.x,a.y,a.z)
    assert(a.y<-.01 and length(delta)<=length(positions[mode][1])+.00001)
    for i=3,12,3 do
        local parent=if i<9 then q(2) else identity
        local base=coords[2]+delta+rotate(parent,coords[i]-coords[2])
        local upper=compose(parent,q(i))
        local lower=compose(upper,q(i+1))
        local tip=base+rotate(upper,coords[i+1]-coords[i])+rotate(lower,coords[i+2]-coords[i+1])
        assert(length(tip-coords[i+2])<.0001)
        assert(length(compose(lower,q(i+2)).v)<.0001)
    end
    air=true ticks(1) air=false
    assert(state==nil)
end
busy=true
local before=calls
ride()
assert(calls==before and state==nil and not next(session.posed))
busy=false token=0
ride()
assert(calls==before+9)
flat=true ticks(12)
assert(state.weight==0)
for name,height in {superleg=.4,rmz250b=.54,yz450sm=.56,nrgbi=.65} do
    model=name
    points[pelvis]=V(0,0,height)
    before=calls
    ride()
    assert(calls==before+9)
end
print("PASS four rider profiles, 16 contacts and orientations, ownership loss, remount, filtering and fade")
