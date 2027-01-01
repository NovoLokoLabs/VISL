-- Read-only comparison against TDBBikeLife 1.5's four stock donors.
-- Do not short-circuit validity on a failed CD image query or change the spawn gates.
local models = {
    {"nimbe", "a4e829b7e368ef47"},
    {"alvinov1", "303fce14bf767611"},
    {"sanchez", "10d323d555ac74db"},
    {"blazer4", "f72d33977c9e3bbb"},
    {"ducativ4", "3a2c5632a9abc16f", "alvinov1"},
    {"ltr450v", "3e8407b37b6d14d4", "blazer4"},
    {"nrgbi", "94ae92a528fe43a8", "nimbe"},
    {"rmz250b", "ddfab90448591320", "sanchez"},
    {"superleg", "2af59abd08872db5", "alvinov1"},
    {"yz450sm", "c8e9e4c0f4d3131d", "sanchez"},
    {"yzf450a", "b7a4be62a4949b74", "blazer4"},
}

local function query(key, name)
    local ok, result = pcall(vise.native.call, "STREAMING::IS_MODEL_" .. name, "u64->b", key)
    return if ok and type(result) == "boolean" then (if result then "1" else "0") else "?"
end

return function(report)
    local last, donor, i, delay = {}, {}, 1, 0
    return function(dt)
        delay -= dt
        if delay > 0 then return end
        local row = models[i]
        local id, expected, base = row[1], row[2], row[3]
        local key = vise.mm3_64(id)
        local result = "hash_mismatch"
        if type(key) == "string" and key:lower():gsub("^0x","") == expected then
            local cd = query(key, "IN_CDIMAGE")
            local valid = query(key, "VALID")
            local vehicle = query(key, "A_VEHICLE")
            result = cd .. valid .. vehicle
        end
        if not base then donor[id] = result end
        local comparison = if base then result .. " donor=" .. base .. "/" .. donor[base] else result
        if last[id] ~= comparison then
            last[id] = comparison
            report("Bike registry " .. id .. " cd/valid/vehicle=" .. comparison)
        end
        i = i % #models + 1
        delay = if i == 1 then 30 else 0.2
    end
end
