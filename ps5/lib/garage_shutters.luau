-- Facing the building from outside. GTA owns proximity, locks and movement.
-- Only observe verified IDs. Other nearby doors can have identical flags.
local tandem = "05ed16a9"
local doors = { left="1b4fad8bb0d8cdda", right="3d1cd6b875557559" }

local function classify(row)
    if not row then return "unavailable" end
    if row.actual < -0.03 or row.actual > 1.03 or row.target < -0.03 or row.target > 1.03 then
        return "unavailable"
    end
    if math.abs(row.target-row.actual) > 0.03 then
        return if row.target > row.actual then "opening" else "closing"
    end
    if row.actual <= 0.03 and row.target <= 0.03 then return "closed" end
    if row.actual >= 0.97 and row.target >= 0.97 then return "open" end
    return "partial"
end

return function(data, service, report)
    local anchor = data.garages[tandem]
    local last, active, elapsed = {}, false, 0
    local function update(side, state)
        if last[side] == state then return end
        last[side] = state
        report({garage=tandem, side=side, id=doors[side], state=state})
    end
    local function leave()
        if active then
            active = false
            update("left", "unavailable")
            update("right", "unavailable")
        end
    end
    return function(dt)
        if not anchor then return end
        elapsed += dt
        if elapsed < (if active then 0.2 else 1) then return end
        elapsed = 0
        if not service.screen() then return leave() end
        local ok, ped = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
        if not ok or not vise.native.handle_valid(ped) then return leave() end
        local read, x, y, z = pcall(vise.native.call, "ENTITY::GET_ENTITY_COORDS", "h,b->v3", ped, true)
        if not read or type(x) ~= "number" or type(y) ~= "number" or type(z) ~= "number" then return leave() end
        local d2 = (anchor[1]-x)^2 + (anchor[2]-y)^2 + (anchor[3]-z)^2
        if not (d2 <= (if active then 23^2 else 18^2)) then return leave() end
        active = true
        for _, side in {"left","right"} do
            update(side, classify(service.inspect(tandem, doors[side])))
        end
    end
end
