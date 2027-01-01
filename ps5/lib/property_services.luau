-- Optional VISL services for a property script. No per-frame work until called.
-- Keys are lowercase hex strings without a prefix. Never cast a model or door to a double.
local function call(name, sig, ...)
    return pcall(vise.native.call, name, sig, ...)
end

local function test(name, sig, ...)
    local ok, value = call(name, sig, ...)
    return ok and value == true
end

local function finite(v)
    return type(v) == "number" and math.abs(v) < math.huge
end

local function near(anchor, x, y, z, radius)
    return finite(x) and finite(y) and finite(z)
        and (anchor[1]-x)^2 + (anchor[2]-y)^2 + (anchor[3]-z)^2 <= radius^2
end

local function key(id)
    if type(id) ~= "string" then return nil end
    local s = string.lower(string.gsub(id, "^0[xX]", ""))
    if #s == 16 and s ~= "0000000000000000" and string.match(s, "^%x+$") then return s end
    return nil
end

local function permits(fn, ...)
    local ok, result = pcall(fn, ...)
    return ok and result == true
end

return function(data, context)
    local service = {}
    local pending = {}
    function service.screen()
        local ok, flags = call("MISC::_GET_PAUSE_STATE_FLAGS", "->u32")
        if not ok or flags ~= 0 then return false, "pause" end
        local loading, active = call("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "->b")
        if not loading or active ~= false then return false, "loading" end
        local scene, playing = call("ANIMSCENE::_IS_CUTSCENE_PLAYING", "->b")
        if not scene or playing ~= false then return false, "cutscene" end
        if not test("CAMERA::IS_SCREEN_FADED_IN", "->b") then return false, "fade" end
        local read, phone = pcall(function() return vise.gameui.phone.is_open() end)
        if not read or phone ~= false then return false, "phone" end
        if not permits(context.screenClear) then return false, "menu" end
        return true, "ready"
    end

    -- Separate operations so a color error cannot leave a half-applied on/off transaction.
    function service.lamp(home, object, operation, value, g, b)
        local ready, why = service.screen()
        if not ready then return false, why end
        if not permits(context.owns, home) or not permits(context.placed, home, object) then
            return false, "unowned"
        end
        if not vise.native.handle_valid(object) or not test("ENTITY::DOES_ENTITY_EXIST", "h->b", object)
            or not test("ENTITY::IS_ENTITY_AN_OBJECT", "h->b", object) then return false, "missing" end
        local ok, model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", object)
        if not ok or not data.lamps[key(model)] then return false, "not_lamp" end
        local function channel(c)
            return finite(c) and c % 1 == 0 and c >= 0 and c <= 255
        end
        local sent
        if operation == "power" and type(value) == "boolean" then
            sent = call("ENTITY::SET_ENTITY_LIGHTS", "h,b->", object, value)
        elseif operation == "intensity" and finite(value) and value >= 0 and value <= 1 then
            sent = call("GRAPHICS::_SET_LIGHTS_INTENSITY_FOR_ENTITY", "h,f32->", object, value)
        elseif operation == "rgb" and channel(value) and channel(g) and channel(b) then
            sent = call("GRAPHICS::_SET_LIGHTS_COLOR_FOR_ENTITY", "h,i32,i32,i32->", object, value, g, b)
        else
            return false, "invalid_setting"
        end
        return sent, if sent then "sent" else "unavailable"
    end

    -- Read-only survey. Never treat the nearest door, or a garage's 32-bit field, as a binding.
    function service.inspect(home, id)
        id = key(id)
        if not id then return nil, "invalid_id" end
        local garage = data.garages[home]
        local anchor = garage or (data.doors[home] and data.doors[home][id])
        if not anchor then return nil, "unknown" end
        local ok, found, x, y, z = call("VISE::_DOOR_GET_POS", "u64->b,v3", "0x" .. id)
        if not ok or found ~= true or not finite(x) or not finite(y) or not finite(z) then
            return nil, "missing"
        end
        if anchor ~= true and not near(anchor, x, y, z, if garage then 15 else 3) then
            return nil, "wrong_location"
        end
        local read, live, flags, actual, target = call("VISE::_DOOR_GET_INFO", "u64->b,u32,f32,f32", "0x" .. id)
        if not read or live ~= true or not finite(flags) or not finite(actual) or not finite(target) then
            return nil, "missing"
        end
        return { id=id, x=x, y=y, z=z, flags=flags, actual=actual, target=target, garage=garage ~= nil }
    end

    -- Invoke once per survey, then call the returned function once per tick.
    -- A new door snapshot in this script invalidates the old cursor.
    local epoch = 0
    function service.survey(home)
        if not data.garages[home] then return nil, "unknown" end
        epoch += 1
        local token, cursor = epoch, 0
        local ok, count = call("VISE::_DOOR_SNAPSHOT", "->i32")
        if not ok or not finite(count) or count < 0 or count > 262144 then return nil, "unavailable" end
        return function()
            if token ~= epoch then return nil, "expired" end
            local found = {}
            for _ = 1, 8 do
                if cursor >= count then break end
                local read, id = call("VISE::_DOOR_SNAPSHOT_AT", "i32->u64", cursor)
                cursor += 1
                if not read then return nil, "unavailable" end
                local state = service.inspect(home, id)
                if state then table.insert(found, state) end
            end
            return found, if cursor >= count then "done" else "more"
        end
    end

    local function drive(home, id, ratio, garage)
        if not finite(ratio) or math.abs(ratio) > 1 then return false, "invalid_ratio" end
        local ready, why = service.screen()
        if not ready then return false, why end
        if not permits(context.owns, home) then return false, "unowned" end
        local state, reason = service.inspect(home, id)
        if not state then return false, reason end
        if state.garage ~= garage then return false, "wrong_type" end
        id = state.id
        if garage and not permits(context.shutter, home, id) then return false, "unbound" end
        if bit32.band(state.flags, 0x01000001) == 0x01000001 then return false, "permanent" end
        if bit32.band(state.flags, 0x00280000) == 0x00080000 then return false, "broken" end
        local clock, now = call("MISC::GET_GAME_TIMER", "->i32")
        if not clock or not finite(now) then return false, "no_clock" end
        local prev = pending[id]
        if prev and (now - prev.at) % 4294967296 >= 2500 then
            pending[id], prev = nil, nil
        end
        local locked = bit32.band(state.flags, 1) ~= 0
        if math.abs(state.actual - ratio) <= 0.03 and math.abs(state.target - ratio) <= 0.03 then
            pending[id] = nil
            return true, "confirmed"
        end
        if not permits(context.clear, home, id, ratio) then return false, "obstructed" end
        local full = "0x" .. id
        if locked then
            if ratio == 0 then return false, "locked" end
            if prev then return false, "waiting_unlock" end
            if not call("OBJECT::_REQUEST_SET_DOOR_FLAGS", "u64,b,i32,i32,i32->", full, true, 1, 0, 0) then
                return false, "unavailable"
            end
            pending[id] = { at=now }
            return false, "unlock_sent"
        end
        if prev and prev.ratio == ratio then return false, "moving" end
        if not call("OBJECT::_SET_DOOR_OPEN_RATIO", "u64,f32,b,i32->", full, ratio, false, 2) then
            return false, "unavailable"
        end
        pending[id] = { at=now, ratio=ratio }
        return false, "target_sent"
    end

    function service.door(home, id, ratio)
        return drive(home, id, ratio, false)
    end
    function service.garage(home, id, open)
        if type(open) ~= "boolean" then return false, "invalid_state" end
        return drive(home, id, if open then 1 else 0, true)
    end
    return service
end
