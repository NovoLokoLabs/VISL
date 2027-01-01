-- Optional VISL rider companion. No spawn, input binding or stock model fallback.
local style = 2 -- 0 normal, 1 relaxed, 2 back, 3 attack, 4 side
local N = vise.native.call
local V, dot, cross = vector.create, vector.dot, vector.cross
local length, unit = vector.magnitude, vector.normalize
local X, Y, Z, O = V(1,0,0), V(0,1,0), V(0,0,1), V(0,0,0)
local identity = {v=O, w=1}
local bikes = {
    [vise.mm3_64("ducativ4")] = {.36,.56}, [vise.mm3_64("superleg")] = {.36,.56},
    [vise.mm3_64("rmz250b")] = {.50,.645}, [vise.mm3_64("yz450sm")] = {.50,.645},
    [vise.mm3_64("nrgbi")] = {.57,.72},
}
-- Right, forward, up in metres, then local pitch, roll and twist in radians.
local positions = {
    {V(0,-.080,.006), -.17, 0, .12}, {V(0,-.145,.012), -.06, 0, .24},
    {V(0,-.110,.030), .12, 0, .20}, {V(-.075,-.110,.004), -.06, -.13, .34},
}

local function tag(name)
    local h = 0
    for i=1,#name do
        h = bit32.lshift(h,4) + string.byte(name,i)
        h = bit32.band(bit32.bxor(h,bit32.lshift(bit32.rshift(h,28),4)),0x0fffffff)
    end
    return h % 0xfe8f + 0x170
end
local names = {"ROOT","SPINE0","L_UPPERARM","L_FOREARM","L_HAND","R_UPPERARM","R_FOREARM","R_HAND",
    "L_THIGH","L_CALF","L_FOOT","R_THIGH","R_CALF","R_FOOT"}
local tags = {}
for i,name in names do tags[i] = tag("SKEL_"..name) end
local pelvis = tag("SKEL_PELVIS")

local function turn(axis,t)
    return {v=axis*math.sin(t/2), w=math.cos(t/2)}
end
local function compose(a,b)
    return {v=a.w*b.v+b.w*a.v+cross(a.v,b.v), w=a.w*b.w-dot(a.v,b.v)}
end
local function inverse(q) return {v=-q.v,w=q.w} end
local function rotate(q,p) return p+2*cross(q.v,q.w*p+cross(q.v,p)) end
local function aim(a,b)
    a,b = unit(a),unit(b)
    local d = dot(a,b)
    if not (d > -.97) then return nil end
    local w = math.sqrt((1+d)*.5)
    return {v=cross(a,b)*(.5/w),w=w}
end
local function project(frame,v)
    return V(dot(frame[1],v),dot(frame[2],v),dot(frame[3],v))
end
local function localRotation(bone,q)
    local v = project(bone,q.v)
    return {rot={x=v.x,y=v.y,z=v.z,w=q.w}}
end

-- Solve two rigid segments to the calibrated bar or peg. Undo the parent
-- rotation at each joint so the original hand/foot orientation survives.
local function limb(rows,a,b,c,start,parent)
    local upper,lower,reach = b.p-a.p,c.p-b.p,c.p-start
    local l,r,d = length(upper),length(lower),length(reach)
    if not (l>.1 and l<.85 and r>.1 and r<.85 and d>math.abs(l-r)+.001 and d<l+r-.0001) then return false end
    local dir = reach/d
    local bend = upper-dir*dot(upper,dir)
    if not (length(bend)>.0001) then return false end
    local x = (l*l-r*r+d*d)/(2*d)
    local part = dir*x+unit(bend)*math.sqrt(math.max(0,l*l-x*x))
    local u,v = aim(upper,part),aim(lower,reach-part)
    if not u or not v then return false end
    rows[a.index] = localRotation(a,compose(inverse(parent),u))
    rows[b.index] = localRotation(b,compose(inverse(u),v))
    rows[c.index] = localRotation(c,inverse(v))
    return true
end

local function solve(j,s,w)
    local shift = s[1]*w
    local body = compose(turn(Z,w*s[4]),compose(turn(Y,w*s[3]),turn(X,w*s[2])))
    local rows = {
        [j[1].index]={pos={x=shift.x,y=shift.y,z=shift.z}},
        [j[2].index]=localRotation(j[2],body),
    }
    for i=3,12,3 do
        local parent = if i<9 then body else identity
        local start = j[2].p+shift+rotate(parent,j[i].p-j[2].p)
        if not limb(rows,j[i],j[i+1],j[i+2],start,parent) then return nil end
    end
    return rows
end

local function fit(j,s,w)
    local rows = solve(j,s,w)
    if rows then return rows end
    local lo,hi = 0,w
    for _=1,8 do
        local mid = (lo+hi)*.5
        local attempt = solve(j,s,mid)
        if attempt then rows,lo = attempt,mid else hi = mid end
    end
    return rows
end

local function point(p,id,v)
    return V(N("PED::GET_PED_BONE_COORDS","h,i32,v3->v3",p,id,v.x,v.y,v.z))
end

-- Collect one chain at a time in a common frame. Reject missing axes,
-- duplicate indices, foot-down poses and discontinuous calibration.
local function learn(state,f,range)
    local p,m = state.p,state.m
    local right = V(N("ENTITY::_GET_ENTITY_RIGHT_VECTOR","h->v3",m))
    if not (math.abs(length(right)-1)<.05 and math.abs(right.z)<.12
        and math.abs(dot(right,f))<.035 and cross(right,f).z>.94) then return false end
    right = unit(right)
    local frame = {right,unit(f),unit(cross(right,f))}
    local origin = point(p,tags[1],O)
    local seat = project(frame,point(p,pelvis,O)-V(N("ENTITY::GET_ENTITY_COORDS","h,b->v3",m,true)))
    if not (seat.z>=range[1] and seat.z<=range[2]) or
       (state.seat and length(seat-state.seat)>.04) then return false end
    state.seat = state.seat or seat
    local first = #state.j+1
    for i=first,first+(if first==1 then 1 else 2) do
        local index = N("PED::GET_PED_BONE_INDEX","h,i32->i32",p,tags[i])
        if not (index>=0 and index<65535) or state.used[index] then return false end
        local at = point(p,tags[i],O)
        local function axis(by)
            return unit(project(frame,point(p,tags[i],by*.25)-at))
        end
        local x,y,z = axis(X),axis(Y),axis(Z)
        if not (dot(cross(x,y),z)>.995 and math.abs(dot(x,y))<.035
            and math.abs(dot(x,z))<.035 and math.abs(dot(y,z))<.035) then return false end
        state.j[i] = {x,y,z,p=project(frame,at-origin),index=index}
        state.used[index] = true
    end
    return true
end

local function registration(id)
    if not N("STREAMING::IS_MODEL_IN_CDIMAGE","u64->b",id) then return "unlisted" end
    if not N("STREAMING::IS_MODEL_VALID","u64->b",id) then return "invalid model" end
    if not N("STREAMING::IS_MODEL_A_VEHICLE","u64->b",id) then return "not a vehicle" end
    return "recognized"
end

-- A single pass after the player appears. Do not request or spawn a model.
-- Recheck at mount time since the catalogue might arrive after this pass.
local pending = {"ducativ4","superleg","rmz250b","yz450sm","nrgbi","ltr450v","yzf450a"}
local function update(st,dt)
    if not positions[style] or not (dt>0 and dt<=.2) then return nil end
    local p = N("PLAYER::PLAYER_PED_ID","->h")
    if not vise.native.handle_valid(p) or not N("ENTITY::DOES_ENTITY_EXIST","h->b",p) then return nil end
    if #pending>0 then
        local name = table.remove(pending)
        vise.log("BikeLife "..name.." / "..registration(vise.mm3_64(name)))
    end
    local m = N("PED::GET_VEHICLE_PED_IS_USING","h,b->h",p,false)
    if not vise.native.handle_valid(m) or not N("ENTITY::DOES_ENTITY_EXIST","h->b",m) then return nil end
    local id = N("ENTITY::GET_ENTITY_MODEL","h->u64",m)
    local range = bikes[id]
    if not range or N("VEHICLE::GET_PED_IN_VEHICLE_SEAT","h,i32->h",m,-1)~=p
        or not N("PED::IS_PED_SITTING_IN_VEHICLE","h,h->b",p,m)
        or N("PED::IS_PED_RAGDOLL","h->b",p) or N("ENTITY::IS_ENTITY_DEAD","h,b->b",p,false)
        or N("ENTITY::IS_ENTITY_IN_AIR","h->b",m) then return nil end
    if not st or st.p~=p or st.m~=m or st.id~=id then
        if registration(id)~="recognized" then return nil end
        st = {p=p,m=m,id=id,j={},used={},weight=0}
    end
    local f = V(N("ENTITY::GET_ENTITY_FORWARD_VECTOR","h->v3",m))
    if not (math.abs(length(f)-1)<.05) then return nil end
    local flat = N("VEHICLE::IS_VEHICLE_ON_ALL_WHEELS","h->b",m)
    local speed = N("ENTITY::GET_ENTITY_SPEED","h->f32",m)
    if #st.j<14 then
        if flat and math.abs(f.z)<.12 and speed>2 and learn(st,f,range) then return st end
        return nil
    end
    local goal = if not flat and speed>2 then math.clamp((f.z-.24)*3.5,0,1) else 0
    st.weight += math.clamp(goal-st.weight,-6*dt,4*dt)
    if st.weight>.001 then
        local rows = fit(st.j,positions[style],st.weight)
        if not rows or not vise.anim.pose.try_add(p,rows,150) then return nil end
    end
    return st
end

local state
vise.on_tick(function(dt)
    state = update(state,dt)
end)
