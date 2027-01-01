-- VISL: the VISE script commands on PS5 (API of VISE v1.2.0 by letilav0, MIT). C primitives come in as "vm".
local vm = ...
local create, resume, yield, status, running =
    coroutine.create, coroutine.resume, coroutine.yield, coroutine.status, coroutine.running
local traceback = debug.traceback
local clock_ms = 0
local scripts, order = {}, {}
local DONE = {}
local MAX_DEPTH = 8

local function finite(x)
    return type(x) == "number" and x == x and x ~= math.huge and x ~= -math.huge
end
local function copy(v, depth)
    local t = type(v)
    if t == "table" then
        if depth > 16 then
            error("event payload nested too deep", 0)
        end
        local r = {}
        for k, x in v do
            r[k] = copy(x, depth + 1)
        end
        return r
    elseif t == "function" or t == "thread" or t == "userdata" then
        error("event payload holds a " .. t, 0)
    end
    return v
end
local function say(s, text)
    vm.log("[" .. s.name .. "] " .. text)
end
local function fail(s, what, err, co)
    say(s, "ERROR in " .. what .. ": " .. tostring(err))
    if co then
        for line in string.gmatch(traceback(co), "[^\n]+") do
            say(s, "  at " .. line)
        end
    end
end
-- the script running right now, for the crash warning
local current = ""
local function mark(name)
    local old = current
    current = name
    vm.now(name)
    return old
end
local function back(old, ok, ...)
    mark(old)
    if not ok then
        error((...), 0)
    end
    return ...
end -- after mark and pcall: what a function of another script gave
-- run fn(...) in its own coroutine; returns the coroutine if it waits, nil if it ended, false on an error
local function run(s, what, co, ...)
    local old = mark(s.name)
    local ok, tag, ms = resume(co, ...)
    mark(old)
    if not ok then
        fail(s, what, tag, co)
        return false
    end
    if status(co) == "dead" or tag == DONE then
        return nil
    end
    return co, clock_ms + (tonumber(ms) or 0)
end

local depth, to_json = 0, nil
local function send(name, payload, skip) -- skip: the number of the plugin that must not get it back
    if depth >= MAX_DEPTH then
        error("vise.events.emit recursion limit exceeded", 0)
    end
    depth += 1
    local n = 0
    for _, s in table.clone(order) do
        for _, l in table.clone(s.listeners) do
            if l.name == name and not l.off then
                local old = mark(s.name)
                local ok, err = pcall(l.fn, if payload == nil then nil else copy(payload, 0))
                mark(old)
                if ok then
                    n += 1
                else
                    fail(s, "event " .. name, err)
                end
            end
        end
    end
    if vm.plug_want(name) then
        local old = mark("")
        local ok, got = pcall(function()
            return vm.plug_event(name, if payload == nil then "" else to_json(payload, 0), skip)
        end)
        mark(old)
        if ok then
            n += got
        else
            vm.log("event " .. tostring(name) .. " for the plugins: " .. tostring(got))
        end
    end
    depth -= 1
    return n
end
local function emit(name, payload)
    return send(name, payload)
end

local BIT = {
    LS = 0x2,
    L3 = 0x2,
    RS = 0x4,
    R3 = 0x4,
    START = 0x8,
    MENU = 0x8,
    DPAD_UP = 0x10,
    DPAD_RIGHT = 0x20,
    DPAD_DOWN = 0x40,
    DPAD_LEFT = 0x80,
    UP = 0x10,
    RIGHT = 0x20,
    DOWN = 0x40,
    LEFT = 0x80,
    LT = 0x100,
    L2 = 0x100,
    RT = 0x200,
    R2 = 0x200,
    LB = 0x400,
    L1 = 0x400,
    RB = 0x800,
    R1 = 0x800,
    Y = 0x1000,
    TRIANGLE = 0x1000,
    B = 0x2000,
    CIRCLE = 0x2000,
    A = 0x4000,
    CROSS = 0x4000,
    X = 0x8000,
    SQUARE = 0x8000,
    BACK = 0x100000,
    VIEW = 0x100000,
    SELECT = 0x100000,
    TOUCHPAD = 0x100000,
}
local AXIS = { LX = 1, LY = 2, RX = 3, RY = 4, LT = 5, RT = 6 }
local pad = { ok = false, now = 0, old = 0, ax = { 0, 0, 0, 0, 0, 0 } }
local function pad_tick()
    local ok, b, lx, ly, rx, ry, l2, r2 = vm.pad()
    pad.old = if pad.ok then pad.now else 0
    pad.ok, pad.now = ok, if ok then b else 0
    local function st(v, sign)
        local x = math.clamp((v - 128) / 127, -1, 1) * sign
        return if math.abs(x) < 0.1 then 0 else x
    end
    local a = pad.ax
    if ok then
        a[1], a[2], a[3], a[4], a[5], a[6] = st(lx, 1), st(ly, -1), st(rx, 1), st(ry, -1), l2 / 255, r2 / 255
    else
        a[1], a[2], a[3], a[4], a[5], a[6] = 0, 0, 0, 0, 0, 0
    end
end

-- JSON for the saved settings (vise.storage)
local ESC = { ['"'] = '\\"', ["\\"] = "\\\\", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
function to_json(v, depth)
    local t = type(v)
    if t == "nil" then
        return "null"
    elseif t == "boolean" then
        return tostring(v)
    elseif t == "number" then
        if not finite(v) then
            error("storage: only finite numbers can be saved", 0)
        end
        return if v == math.floor(v) and math.abs(v) < 1e15 then string.format("%.0f", v) else string.format("%.17g", v)
    elseif t == "string" then
        return '"'
            .. string.gsub(v, '[%c"\\]', function(c)
                return ESC[c] or string.format("\\u%04x", string.byte(c))
            end)
            .. '"'
    elseif t ~= "table" then
        error("storage: a " .. t .. " cannot be saved", 0)
    end
    if depth > 16 then
        error("storage: nested too deep", 0)
    end
    local out = {}
    if #v > 0 then
        local n = 0
        for _ in v do
            n += 1
        end
        if n ~= #v then
            error("storage: a table is a list or has names, not both", 0)
        end
        for _, x in ipairs(v) do
            table.insert(out, to_json(x, depth + 1))
        end
        return "[" .. table.concat(out, ",") .. "]"
    end
    local keys = {}
    for k in v do
        if type(k) ~= "string" then
            error("storage: names must be text", 0)
        end
        table.insert(keys, k)
    end
    table.sort(keys)
    for _, k in keys do
        table.insert(out, to_json(k, 0) .. ":" .. to_json(v[k], depth + 1))
    end
    return "{" .. table.concat(out, ",") .. "}"
end
local UNESC = { n = "\n", r = "\r", t = "\t", b = "\b", f = "\f", ["/"] = "/", ["\\"] = "\\", ['"'] = '"' }
local function from_json(text)
    local at, value = 1, nil
    local function bad()
        error("not valid at " .. at, 0)
    end
    local function gap()
        at = string.find(text, "[^ \t\r\n]", at) or #text + 1
        return string.sub(text, at, at)
    end
    local function str()
        local out = {}
        at += 1
        while true do
            local a = string.find(text, '["\\]', at)
            if not a then
                bad()
            end
            table.insert(out, string.sub(text, at, a - 1))
            at = a + 1
            if string.sub(text, a, a) == '"' then
                return table.concat(out)
            end
            local c = string.sub(text, at, at)
            if c == "u" then
                local h = tonumber(string.sub(text, at + 1, at + 4), 16)
                if not h then
                    bad()
                end
                table.insert(out, utf8.char(h))
                at += 5
            else
                table.insert(out, UNESC[c] or bad())
                at += 1
            end
        end
    end
    function value(depth)
        if depth > 20 then
            bad()
        end
        local c = gap()
        if c == "{" or c == "[" then
            local r, list, stop = {}, c == "[", if c == "[" then "]" else "}"
            at += 1
            if gap() == stop then
                at += 1
                return r
            end
            while true do
                if list then
                    table.insert(r, value(depth + 1))
                else
                    if gap() ~= '"' then
                        bad()
                    end
                    local k = str()
                    if gap() ~= ":" then
                        bad()
                    end
                    at += 1
                    r[k] = value(depth + 1)
                end
                local e = gap()
                at += 1
                if e == stop then
                    return r
                elseif e ~= "," then
                    bad()
                end
            end
        elseif c == '"' then
            return str()
        end
        for w, v in { ["true"] = true, ["false"] = false } do
            if string.sub(text, at, at + #w - 1) == w then
                at += #w
                return v
            end
        end
        if string.sub(text, at, at + 3) == "null" then
            at += 4
            return nil
        end
        local n = string.match(text, "^-?%d+%.?%d*[eE]?[+-]?%d*", at)
        if not n or not tonumber(n) then
            bad()
        end
        at += #n
        return tonumber(n)
    end
    local v = value(0)
    if gap() ~= "" then
        bad()
    end
    return v
end

-- commands that are not on PS5 yet: calling one is logged once per script and gives nil
local function missing(s, path)
    return setmetatable({}, {
        __index = function(t, k)
            local p = path .. "." .. tostring(k)
            local m = missing(s, p)
            rawset(t, k, m)
            return m
        end,
        __call = function()
            if not s.told[path] then
                s.told[path] = true
                say(s, path .. " is not on PS5 yet")
            end
            return nil
        end,
    })
end

local function make_env(s)
    local vise = {}
    local env = setmetatable({}, { __index = vm.G })
    function vise.log(m)
        say(s, string.sub(tostring(m), 1, 256))
    end
    function vise.on_tick(fn)
        assert(type(fn) == "function", "function expected")
        table.insert(s.ticks, { fn = fn })
    end
    function vise.on_unload(fn)
        assert(type(fn) == "function", "function expected")
        table.insert(s.unload, fn)
    end
    function vise.wait(ms)
        if not finite(ms) or ms < 0 or ms > 60000 then
            error("wait: 0 to 60000 ms expected", 2)
        end
        yield("wait", ms)
    end
    env.WAIT = vise.wait
    vise.joaat, vise.joaat_lit, vise.mm3_64 = vm.joaat, vm.joaat_lit, vm.mm3_64
    function vise.version()
        return { version = "1.2.0", abi_major = 1, abi_minor = 11, engine = "VISL PS5" }
    end
    function vise.platform()
        return "unknown"
    end
    vise.native = {
        call = vm.native,
        resolve = vm.resolve,
        available = function()
            return true
        end,
        handle_valid = function(h)
            return type(h) == "string" and #h == 16 and h ~= string.rep("\0", 16)
        end,
    }
    -- no version of VISE has an interface behind this call (its table is filled in its tests only), so the answer is VISE's own: not found
    vise.native.interface_call = function(id, slot, sig, ...)
        for i, v in { id, slot } do
            if type(v) ~= "number" or v ~= v or v < 0 or v > 4294967295 or v % 1 ~= 0 then
                error(
                    "invalid argument #"
                        .. i
                        .. " to 'interface_call' ("
                        .. (if i == 1 then "type_id" else "method_slot")
                        .. " must be a uint32)",
                    2
                )
            end
        end
        return vm.native(if id == 0 then "\1invalid_arg" else "\1not_found", sig, ...)
    end
    vise.vehicle_addons = {}
    vise.memory = { read = vm.read, read_string = vm.read_string }
    vise.time = { now = os.time, date = os.date, clock = os.clock, diff = os.difftime }
    function vise.stats()
        return {
            uptime_ms = clock_ms,
            ticks = vm.ticks(),
            scripts_loaded = #order,
            active_listeners = #s.listeners,
            storage_keys = 0,
            last_tick_us = 0,
            max_tick_us = 0,
        }
    end
    local function button(n)
        return BIT[string.upper((string.gsub(tostring(n), "^PAD_", "")))] or 0
    end
    vise.input = {
        is_key_down = function()
            return false
        end,
        is_down = function()
            return false
        end,
        just_pressed = function()
            return false
        end,
        pad_connected = function()
            return pad.ok
        end,
        pad_is_down = function(n)
            return bit32.btest(pad.now, button(n))
        end,
        pad_just_pressed = function(n)
            local b = button(n)
            return bit32.btest(pad.now, b) and not bit32.btest(pad.old, b)
        end,
        pad_axis = function(n)
            return pad.ax[AXIS[string.upper(tostring(n))] or 0] or 0
        end,
        pad_type = function()
            return "ps5"
        end,
        pad_name = function()
            return "DualSense"
        end,
        pad_backend = function()
            return "scePad"
        end,
    }
    vise.events = {
        on = function(name, fn)
            s.timer_id += 1
            table.insert(s.listeners, { name = name, fn = fn, id = s.timer_id })
            return s.timer_id
        end,
        off = function(id)
            for i, l in s.listeners do
                if l.id == id then
                    l.off = true
                    table.remove(s.listeners, i)
                    return true
                end
            end
            return false
        end,
        emit = emit,
    }
    local function timer(ms, fn, every)
        if not finite(ms) or ms < 0 then
            error("timer: ms expected", 3)
        end
        s.timer_id += 1
        table.insert(s.timers, { id = s.timer_id, at = clock_ms + ms, fn = fn, every = every })
        return s.timer_id
    end
    vise.timer = {
        after = function(ms, fn)
            return timer(ms, fn, nil)
        end,
        every = function(ms, fn)
            return timer(ms, fn, math.max(ms, 1))
        end,
        cancel = function(id)
            for i, t in s.timers do
                if t.id == id then
                    t.off = true
                    table.remove(s.timers, i)
                    return true
                end
            end
            return false
        end,
    }
    vise.exports = {
        provide = function(n, fn)
            s.exports[n] = fn
        end,
        revoke = function(n)
            s.exports[n] = nil
        end,
        has = function(n)
            for _, o in order do
                if o.exports[n] then
                    return true
                end
            end
            return false
        end,
        call = function(n, ...)
            for _, o in order do
                if o.exports[n] then
                    return back(mark(o.name), pcall(o.exports[n], ...))
                end
            end
            error("no script provides " .. tostring(n), 2)
        end,
        list = function()
            local r = {}
            for _, o in order do
                for n in o.exports do
                    table.insert(r, n)
                end
            end
            return r
        end,
    }
    vise.storage = { -- one file per script on the PS5: /data/visl/saves
        get = function(k)
            return copy(s.store[k], 0)
        end,
        set = function(k, v)
            if type(k) ~= "string" then
                error("storage: the name must be text", 2)
            end
            to_json(v, 0)
            s.store[k] = copy(v, 0)
            s.dirty = true
            return true
        end,
        remove = function(k)
            local had = s.store[k] ~= nil
            s.store[k] = nil
            s.dirty = s.dirty or had
            return had
        end,
        clear = function()
            table.clear(s.store)
            s.dirty = true
            return true
        end,
        keys = function()
            local r = {}
            for k in s.store do
                table.insert(r, k)
            end
            table.sort(r)
            return r
        end,
    }
    vise.mod = table.freeze({
        id = string.match(s.name, "^[^/]*"),
        name = string.match(s.name, "^[^/]*"),
        version = "",
        entry = s.name,
    })
    vise.hot = {
        keep = function(fn)
            s.keep = fn
        end,
        take = function()
            local v = s.kept
            s.kept = nil
            return v
        end,
    }
    vise.anim = missing(s, "vise.anim")
    local function ped_of(p) -- "16 bytes" | { lo =, hi = } -> 16 bytes
        local lo, hi = nil, 0 -- also as VISE: a number, "0x...", "id", 32 hex digits
        local b = buffer.create(16)
        local function half(at, v)
            if type(v) == "string" then
                local h = string.match(v, "^0[xX](%x+)$")
                if h and #h <= 16 then
                    h = string.rep("0", 16 - #h) .. h
                    buffer.writeu32(b, at + 4, tonumber(string.sub(h, 1, 8), 16))
                    buffer.writeu32(b, at, tonumber(string.sub(h, 9), 16))
                    return true
                end
                v = if string.match(v, "^%d+$") then tonumber(v) else nil
            end
            if not finite(v) or v < 0 or v >= 2 ^ 53 or v ~= math.floor(v) then
                return false
            end
            buffer.writeu32(b, at, v % 2 ^ 32)
            buffer.writeu32(b, at + 4, v // 2 ^ 32)
            return true
        end
        local ok, id = false, false
        if type(p) == "string" and #p == 16 and not string.match(p, "^0[xX]%x+$") and not string.match(p, "^%d+$") then
            return p
        end
        local h = type(p) == "string" and (string.match(p, "^0[xX](%x+)$") or string.match(p, "^%x+$"))
        if h and #h == 32 then
            ok = half(0, "0x" .. string.sub(h, 1, 16)) and half(8, "0x" .. string.sub(h, 17))
        elseif type(p) == "table" then
            lo, hi = p.lo or p[1], p.hi or p[2]
            ok = (lo ~= nil or hi ~= nil) and half(0, lo or 0) and half(8, hi or 0)
        else
            ok, id = half(0, p), true
        end
        local r = buffer.tostring(b)
        if not ok or r == string.rep("\0", 16) then
            error("pose: a ped handle expected", 3)
        end
        if id then -- only the first half: the player's own handle is known whole
            local found, me = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
            if found and string.sub(me, 1, 8) == string.sub(r, 1, 8) then
                return me
            end
        end
        return r
    end
    local function shared(o, rows) -- weight, additive and ttl are one value for the whole ped
        local w, add, ttl = o.weight, o.additive, if o.ttl ~= nil then o.ttl else o.ttl_ms
        for _, r in rows do
            if type(r) == "table" then
                local t = if r.ttl ~= nil then r.ttl else r.ttl_ms
                if r.weight ~= nil then
                    w = r.weight
                end
                if r.additive ~= nil then
                    add = r.additive
                end
                if t ~= nil then
                    ttl = t
                end
            end
        end
        return w or 1, add == true, ttl or 0
    end
    local function pose(ped, rows, o, keep)
        local w, add, ttl = shared(o, rows)
        local ok, me = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
        return vm.pose(ped, rows, w, add, ttl, keep, ok and me == ped)
    end
    -- One short-lived additive adjustment per script. No s.posed entry:
    -- unloading this script must never clear a newer animation's pose.
    local leasedPed, lease
    rawset(vise.anim, "pose", {
        try_add = function(ped, rows, ttl_ms)
            ped = ped_of(ped)
            local found, me = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
            local ok, result = vm.pose(ped, rows, 1, true, ttl_ms or 150, false,
                found and me == ped, if leasedPed == ped then lease else 0)
            if ok then
                leasedPed, lease = ped, result
                return true
            end
            leasedPed, lease = nil, nil
            return ok, result
        end,
        set = function(ped, bone, opts)
            ped = ped_of(ped)
            local rows = { [bone] = opts or {} }
            s.posed[ped] = true
            return pose(ped, rows, {}, true)
        end,
        set_many = function(ped, rows, opts)
            ped = ped_of(ped)
            if type(rows) ~= "table" then
                error("pose.set_many: a table of bones expected", 2)
            end
            s.posed[ped] = true
            return pose(ped, rows, opts or {}, false)
        end,
        clear = function(ped, bone)
            ped = ped_of(ped)
            if bone == nil then
                s.posed[ped] = nil
            end
            return vm.pose_off(ped, bone)
        end,
        clear_all = function()
            for p in s.posed do
                vm.pose_off(p)
            end
            table.clear(s.posed)
            return true
        end,
        is_available = function()
            return true
        end,
    })
    local later = function()
        return nil, "not on PS5 yet"
    end
    vise.ui = missing(s, "vise.ui")
    rawset(vise.ui, "available", function()
        return false
    end) -- the PC overlay; the kit draws with the game's own sprites
    rawset(vise.ui, "on_hud", false)
    vise.gameui = missing(s, "vise.gameui")
    for _, k in { "game_atlas", "texture_set", "texture_set_release", "need_text", "glyph_atlas", "sprite_budget" } do
        rawset(vise.gameui, k, later)
    end
    for _, k in { "generation", "raster_frame", "picture_rgba" } do
        rawset(vise.gameui, k, false)
    end
    rawset(
        vise.gameui,
        "picture_load",
        function(path) -- the payload has sent every PNG the mod names before the mod started
            path = string.gsub(string.gsub(tostring(path), "\\", "/"), "^@/", "")
            local key = vm.pic(string.match(s.name, "^[^/]*") .. "/" .. path) or vm.pic(path)
            if key then
                vm.pict(0)
                return key
            end -- the game itself may show it too, by its key
            return nil, "picture not found: " .. path
        end
    )
    setmetatable(vise, {
        __index = function(t, k)
            local m = missing(s, "vise." .. tostring(k))
            rawset(t, k, m)
            return m
        end,
    })
    env.vise = vise
    env._G = env
    env.require = function(name)
        name = string.gsub(tostring(name), "^@/", "")
        if s.modules[name] ~= nil then
            return s.modules[name]
        end
        if s.loading[name] then
            error("require: circular module " .. name, 2)
        end
        local v
        do
            -- the mod's own lib folder first ("mod/script" -> "mod/lib/name"), then the shared one
            local own = string.match(s.name, "^(.*)/[^/]*$")
            local fn, err
            if own then
                fn, err = vm.load(own .. "/lib/" .. name, env)
            end
            if not fn then
                local fn2, err2 = vm.load("lib/" .. name, env)
                fn, err = fn2, err or err2
            end
            if not fn then
                error("require: " .. tostring(err), 2)
            end
            s.loading[name] = true
            v = fn()
            s.loading[name] = nil
        end
        s.modules[name] = if v == nil then true else v
        return s.modules[name]
    end
    local more = vm.load("lib/visl_more", env) -- the rest of the commands, sent by the payload
    if more then
        local ok, err = pcall(function()
            more()(s, vise, {
                order = order,
                finite = finite,
                say = say,
                vm = vm,
                load = vm.load,
                env = env,
                clock = function()
                    return clock_ms
                end,
                mark = mark,
                json = from_json,
                to_json = to_json,
            })
        end)
        if not ok then
            say(s, "visl_more: " .. tostring(err))
        end
    end
    env.print = function()
        error("print is not available in VISE Luau; use vise.log(message)", 2)
    end
    return env
end

local store = {}
local function stop(name, reason)
    local s = scripts[name]
    if not s then
        return false
    end
    if s.keep then
        local ok, v = pcall(s.keep)
        if ok then
            s.kept = v
        end
    end
    for i = #s.unload, 1, -1 do
        local old = mark(s.name)
        local ok, err = pcall(s.unload[i], reason)
        mark(old)
        if not ok then
            fail(s, "on_unload", err)
        end
    end
    for id in s.sounds do
        vm.snd(3, id)
    end
    for ped in s.posed do
        vm.pose_off(ped)
    end
    scripts[name] = nil
    table.remove(order, table.find(order, s))
    say(s, "stopped (" .. reason .. ")")
    vm.now(name, true)
    vm.now(current)
    return true, s.kept
end
local function start(name)
    local _, kept = stop(name, "reload")
    if not store[name] then
        store[name] = {}
        local text = vm.text("@save/" .. name)
        if text then
            local ok, v = pcall(from_json, text)
            if ok and type(v) == "table" then
                store[name] = v
            else
                vm.log("[" .. name .. "] its saved settings cannot be read: " .. tostring(v))
            end
        end
    end
    local s = {
        name = name,
        ticks = {},
        unload = {},
        listeners = {},
        timers = {},
        timer_id = 0,
        sounds = {},
        posed = {},
        each = {},
        exports = {},
        modules = {},
        loading = {},
        told = {},
        store = store[name],
        kept = kept,
        perf = { n = 0, last = 0, max = 0, sum = 0 },
    }
    local env, vh = make_env(s), string.find(name, "/~vh", 1, true)
    if vh then
        rawset(env.vise, "inside", {
            vm,
            order,
            string.sub(name, 1, vh - 1),
            from_json,
            to_json,
            function()
                return clock_ms
            end,
        })
    end -- VISL's own script behind a ViceHook mod (win/vh.h)
    local fn, err = vm.load(if vh then "lib/visl_vh" else name, env)
    if not fn then
        vm.log("[" .. name .. "] not loaded: " .. tostring(err))
        return false
    end
    scripts[name] = s
    table.insert(order, s)
    if run(s, "load", create(fn)) == false then
        for i = #s.unload, 1, -1 do
            pcall(s.unload[i], "load failed")
        end -- what its first lines had already asked for goes with it
        scripts[name] = nil
        table.remove(order, table.find(order, s))
        vm.now(name, true)
        vm.now(current)
        return false
    end
    s.up = true
    say(s, "running (" .. #s.ticks .. " tick handlers)")
    return true
end
-- one save at a time, at most one a second for each script
local function save_tick()
    for _, s in order do
        if s.dirty and clock_ms >= (s.save_at or 0) then
            local ok, text = pcall(to_json, s.store, 0)
            if ok and text == "[]" then
                text = "{}"
            end
            if not ok or #text > 65536 then
                s.dirty = false
                say(s, if ok then "settings not saved: more than 64 KB" else "settings not saved: " .. tostring(text))
            elseif vm.out(s.name, text) then
                s.dirty, s.save_at = false, clock_ms + 1000
            end
            return
        end
    end
end
local sweep = 0
local function tick(dt_ms)
    mark("")
    if vm.plug_hud() and not scripts["lib/visl_draw"] then
        start("lib/visl_draw")
    end
    save_tick()
    sweep += 1
    if sweep % 300 == 0 then
        for _, s in order do
            for id in s.sounds do
                if not vm.snd_on(id) then
                    s.sounds[id] = nil
                end
            end
        end
    end
    clock_ms += dt_ms
    pad_tick()
    local dt = dt_ms / 1000
    for _, s in table.clone(order) do
        local from = os.clock()
        for i = #s.timers, 1, -1 do
            local t = s.timers[i]
            if t and not t.off and clock_ms >= t.at then
                if t.every then
                    t.at = clock_ms + t.every
                else
                    table.remove(s.timers, i)
                end
                if run(s, "timer", create(t.fn)) == false and t.every then
                    table.remove(s.timers, i)
                end
            end
        end
        for i = #s.ticks, 1, -1 do
            if s.ticks[i].dead then
                table.remove(s.ticks, i)
            end
        end
        for _, h in s.ticks do
            local co, at
            if h.wait then
                if clock_ms >= h.at then
                    co, at = run(s, "on_tick", h.wait)
                else
                    co, at = h.wait, h.at
                end
            else
                -- one coroutine per handler, used again every tick
                h.co = h.co or create(function(d)
                    while true do
                        h.fn(d)
                        d = yield(DONE)
                    end
                end)
                co, at = run(s, "on_tick", h.co, dt)
            end
            if co == false then
                h.dead = true
                say(s, "this on_tick handler is stopped")
            end
            h.wait, h.at = co or nil, at
        end
        if #s.each > 0 then
            local old = mark(s.name) -- once for all of them: every change of the name reads the clock
            for i = #s.each, 1, -1 do
                local ok, err = pcall(s.each[i])
                if not ok then
                    mark(s.name)
                    table.remove(s.each, i)
                    fail(s, "VISL", err)
                end
            end
            mark(old)
        end
        if s.hud then
            local old = mark(s.name)
            local ok, err = pcall(s.hud, dt)
            mark(old)
            if not ok then
                s.hud = nil
                fail(s, "screen drawing", err)
            end
        end
        local p, ms = s.perf, (os.clock() - from) * 1000
        p.n += 1
        p.last = ms
        p.sum += ms
        p.max = math.max(p.max, ms)
    end
end
return start,
    function(name)
        return (stop(name, "removed"))
    end,
    function()
        for i = #order, 1, -1 do
            stop(order[i].name, "shutdown")
        end
    end,
    tick,
    function(name, text, skip)
        send(name, if text ~= "" then from_json(text) else nil, skip)
    end
