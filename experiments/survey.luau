-- Opt-in reader for a separate VISL mod folder. No writes, UI, requests, spawns or controller bindings.
local data = require("property_data")
local api = require("property_services")(data, { screenClear = function() return true end })
local elapsed, last, scanning, location = 0, nil, nil, nil
local count = 0
local probe = require("bike_registry")(vise.log)
local ready = false
local function position()
    local ok, ped = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
    if not ok or not vise.native.handle_valid(ped) then return nil end
    local read, x, y, z = pcall(vise.native.call, "ENTITY::GET_ENTITY_COORDS", "h,b->v3", ped, true)
    if not read or type(x) ~= "number" or type(y) ~= "number" or type(z) ~= "number" then return nil end
    for id, pt in data.garages do
        if (pt[1]-x)^2 + (pt[2]-y)^2 + (pt[3]-z)^2 <= 12^2 then return id end
    end
    return nil
end
vise.on_tick(function(dt)
    elapsed += dt
    if elapsed >= 1 then
        elapsed = 0
        local why
        ready, why = api.screen()
        if not ready then
            if last ~= why then vise.log("Survey paused: " .. why) end
            last, location, scanning = why, nil, nil
            return
        end
        local ids = {}
        for id, stage in vise.vehicle_addons.bike_status() do
            table.insert(ids, id .. "=" .. stage)
        end
        table.sort(ids)
        local status = if #ids > 0 then "BikeLife " .. table.concat(ids, " ") else "No BikeLife candidates"
        if last ~= status then vise.log(status) last = status end
        local here = position()
        if here ~= location then
            location, scanning, count = here, nil, 0
            if here then
                scanning = api.survey(here)
                if not scanning then vise.log("No door snapshot for garage " .. here) end
            end
        end
    end
    if ready then probe(dt) end
    if scanning then
        local found, reason = scanning()
        for _, door in found or {} do
            count += 1
            if count <= 16 then
                vise.log(string.format("Garage %s candidate %s flags=%08x actual=%.2f target=%.2f",
                    location, door.id, door.flags, door.actual, door.target))
            end
        end
        if reason ~= "more" then
            vise.log(string.format("Garage %s survey %s, %d candidates", location, reason, count))
            scanning = nil
        end
    end
end)
