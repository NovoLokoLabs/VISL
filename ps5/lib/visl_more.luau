-- VISL: more of the VISE commands (API of VISE v1.2.0 by letilav0, MIT). Runs once for every script, before the script.
-- vise.ui draws with the game's own sprites and font through VISE's ui_kit_draw: the PC's overlay window does not exist on PS5.
return function(s, vise, api)
    local finite, say, order, handlers = api.finite, api.say, api.order, {}
    local function nums(what, ...)
        for i = 1, select("#", ...) do
            if not finite((select(i, ...))) then
                error(what .. ": number " .. i .. " must be finite", 3)
            end
        end
    end
    local function once(what)
        if not s.told[what] then
            s.told[what] = true
            say(s, what)
        end
    end

    -- the pen: a ui_kit_draw of our own, so that it never mixes with a script that uses the kit itself -------------------------
    local Draw, tried, inside = nil, false, false
    local function pen()
        if Draw or tried then
            return Draw
        end
        tried, s.own_pen = true, true
        local ok, v = pcall(function()
            return assert(api.load("lib/ui_kit_draw", api.env))()
        end)
        s.own_pen = false
        if ok then
            Draw = v
        else
            say(s, "screen drawing is off: " .. tostring(v))
        end
        return Draw
    end
    local function on(what)
        if not inside then
            error("vise.ui." .. what .. " requires an active UI callback", 3)
        end
        return Draw
    end
    local function col(r, g, b, a)
        return { math.clamp(r, 0, 1) * 255, math.clamp(g, 0, 1) * 255, math.clamp(b, 0, 1) * 255, math.clamp(a, 0, 1) }
    end

    local fonts, stack, FONT = {}, {}, 16 -- a font is only a size here: the letters are the game's
    local function size_of(id)
        return fonts[id or 0] or fonts[stack[#stack] or 0] or FONT
    end
    local function write(D, x, y, text, size, c, face, align)
        local line = 0
        for part in string.gmatch(text .. "\n", "([^\n]*)\n") do
            if part ~= "" then
                D.text(part, x, y + line * size * 1.2, { size = size, color = c, face = face, align = align })
            end
            line += 1
        end
    end
    local function measure(D, text, size, face)
        local w, n = 0, 0
        for part in string.gmatch(text .. "\n", "([^\n]*)\n") do
            w = math.max(w, D.measure(part, size, face))
            n += 1
        end
        return w, n * size * 1.2
    end

    local ui = vise.ui
    local function def(k, fn)
        rawset(ui, k, fn)
    end
    def("available", function()
        return true
    end)
    def("on_menu", function(fn)
        assert(type(fn) == "function", "function expected")
    end) -- the overlay menu never opens on PS5
    def("on_hud", function(fn)
        assert(type(fn) == "function", "function expected")
        if s.own_pen or s.loading.ui_kit_draw then
            return
        end -- the kit's way out for a PC without sprites
        if #handlers >= 8 then
            error("Luau UI handler limit exceeded", 2)
        end
        table.insert(handlers, fn)
        s.hud = s.draw
    end)
    def("viewport_size", function()
        return if Draw then Draw.width() else 1920, 1080
    end)
    def("draw_rect", function(x, y, w, h, r, g, b, a, round)
        local D = on("draw_rect")
        nums("draw_rect", x, y, w, h, r, g, b, a)
        if (round or 0) > 0.5 then
            D.round_rect(x, y, w, h, round, col(r, g, b, a))
        else
            D.rect(x, y, w, h, col(r, g, b, a))
        end
    end)
    def("draw_rect_outline", function(x, y, w, h, r, g, b, a, _, thick)
        local D = on("draw_rect_outline")
        nums("draw_rect_outline", x, y, w, h, r, g, b, a)
        D.frame(x, y, w, h, thick or 1, col(r, g, b, a))
    end)
    def("draw_line", function(x1, y1, x2, y2, r, g, b, a, thick)
        local D = on("draw_line")
        nums("draw_line", x1, y1, x2, y2, r, g, b, a)
        D.line(x1, y1, x2, y2, thick or 1, col(r, g, b, a))
    end)
    def("draw_rect_gradient", function(x, y, w, h, r0, g0, b0, a0, r1, g1, b1, a1, dir)
        local D, N = on("draw_rect_gradient"), 24
        nums("draw_rect_gradient", x, y, w, h, r0, g0, b0, a0, r1, g1, b1, a1)
        for i = 0, N - 1 do
            local t = (i + 0.5) / N
            local c = col(r0 + (r1 - r0) * t, g0 + (g1 - g0) * t, b0 + (b1 - b0) * t, a0 + (a1 - a0) * t)
            if dir == 1 then
                D.rect(x, y + h * i / N, w, h / N, c)
            else
                D.rect(x + w * i / N, y, w / N, h, c)
            end
        end
        return true
    end)
    def("draw_text", function(x, y, text, r, g, b, a, font)
        local D = on("draw_text")
        nums("draw_text", x, y, r, g, b, a)
        write(D, x, y, tostring(text), size_of(font), col(r, g, b, a))
    end)
    local FACE, ALIGN = { [0] = "plain", "bold", "bold" }, { [0] = "left", "center", "right" }
    def("draw_text_px", function(x, y, text, size, r, g, b, a, weight, align)
        local D = on("draw_text_px")
        nums("draw_text_px", x, y, size, r, g, b, a)
        if size <= 0 then
            return false
        end
        write(D, x, y, tostring(text), size, col(r, g, b, a), FACE[weight or 0], ALIGN[align or 0])
        return true
    end)
    def("measure_text", function(text, font)
        local D = pen()
        if not D then
            return 0, 0
        end
        return measure(D, tostring(text), size_of(font))
    end)
    def("measure_text_px", function(text, size, weight)
        local D = pen()
        if not D or not finite(size) or size <= 0 then
            return 0, 0
        end
        return measure(D, tostring(text), size, FACE[weight or 0])
    end)
    def("load_font", function(path, size)
        if not finite(size) or size < 6 or size > 128 then
            error("load_font: a size from 6 to 128 expected", 2)
        end
        once("own fonts are drawn with the game's letters on PS5 (" .. tostring(path) .. ")")
        for i, v in fonts do
            if v == size then
                return i
            end
        end
        table.insert(fonts, size)
        return #fonts
    end)
    def("push_font", function(id)
        if not fonts[id] then
            return false
        end
        table.insert(stack, id)
        return true
    end)
    def("pop_font", function()
        table.remove(stack)
    end)
    def("draw_image", function(path, x, y, w, h, r, g, b, a, uv) -- uv { u0, v0, u1, v1 }: only this part of it (VISL)
        local D = on("draw_image")
        nums("draw_image", x, y, w, h, r, g, b, a)
        local p = D.picture((string.gsub(tostring(path), "\\", "/")))
        if not p then
            return false
        end
        D.image(p, x, y, w, h, col(r, g, b, a), uv)
        return true
    end)
    local clips = {}
    def("push_clip_rect", function(x, y, w, h)
        local D = on("push_clip_rect")
        nums("push_clip_rect", x, y, w, h)
        local c = clips[#clips]
        if c then
            local x2, y2 = math.min(x + w, c[1] + c[3]), math.min(y + h, c[2] + c[4])
            x, y = math.max(x, c[1]), math.max(y, c[2])
            w, h = math.max(x2 - x, 0), math.max(y2 - y, 0)
        end
        table.insert(clips, { x, y, w, h })
        D.clip(clips[#clips])
    end)
    def("pop_clip_rect", function()
        local D = on("pop_clip_rect")
        table.remove(clips)
        D.clip(clips[#clips])
    end)
    def(
        "draw_game_atlas",
        function(x, y, w, h, u0, v0, u1, v1, r, g, b, a) -- a part of the picture with the game's own letters and buttons (vise.gameui.game_atlas)
            r, g, b, a = r or 1, g or 1, b or 1, a or 1
            nums("draw_game_atlas", x, y, w, h, u0, v0, u1, v1, r, g, b, a)
            if not inside or not Draw then
                return false
            end
            local at = vise.gameui.game_atlas()
            if not at then
                return false
            end
            Draw.image(at, x, y, w, h, col(r, g, b, a), { u0, v0, u1, v1 })
            return true
        end
    )
    local mine = nil -- live pictures: number -> true
    def("canvas_create", function(w, h)
        if not mine then
            mine = {}
            table.insert(s.unload, 1, function()
                for id in mine do
                    api.vm.canvas(3, id)
                end
            end)
        end
        local id = api.vm.canvas(0, w, h)
        if id then
            mine[id] = true
        end
        return id
    end)
    def("canvas_update", function(id, points, stride)
        return mine ~= nil and mine[id] ~= nil and api.vm.canvas(1, id, points, stride)
    end)
    def("canvas_destroy", function(id)
        if not mine or not mine[id] then
            return false
        end
        mine[id] = nil
        api.vm.canvas(3, id)
        return true
    end)
    def("canvas_draw", function(id, x, y, w, h, r, g, b, a)
        local D = on("canvas_draw")
        nums("canvas_draw", x, y, w, h, r or 1, g or 1, b or 1, a or 1)
        local key = mine and mine[id] and api.vm.canvas(2, id)
        if not key then
            return false
        end
        D.image({ key = key, name = "canvas" }, x, y, w, h, col(r or 1, g or 1, b or 1, a or 1))
        return true
    end)

    -- windows: shown as a panel. There is no mouse on the PS5, so its buttons only show ---------------------------------------
    local NAMES = { window_bg = 0, text = 1, button = 2, button_hover = 3, border = 4, title_bg = 5 }
    local colors, seen, win = {}, {}, nil
    local function color(id, r, g, b, a)
        for i = #colors, 1, -1 do
            if colors[i][1] == id then
                return colors[i][2]
            end
        end
        return { r, g, b, a }
    end
    local function put(what, text, box)
        local D = on(what)
        if not win then
            error("vise.ui." .. what .. " works only inside a window", 3)
        end
        local pad = if box then 8 else 0
        local w, h = measure(D, text, FONT)
        local x, y = win.x + 10, win.at
        if win.same then
            x, y = win.right + 8, win.row
        end
        if box then
            D.round_rect(x, y, w + pad * 2, h + 6, 3, color(2, 66, 110, 160, 0.8))
        end
        write(D, x + pad, y + (if box then 3 else 0), text, FONT, color(1, 255, 255, 255, 1))
        win.right, win.row, win.same = x + w + pad * 2, y, false
        win.at = math.max(win.at, y + h + (if box then 12 else 4))
        win.wide = math.max(win.wide, win.right - win.x + 10)
    end
    def("push_color", function(id, r, g, b, a)
        nums("push_color", r, g, b, a)
        table.insert(colors, { NAMES[id] or id, col(r, g, b, a) })
    end)
    def("pop_color", function(n)
        for _ = 1, n or 1 do
            table.remove(colors)
        end
    end)
    def("window", function(title, body, o)
        local D = on("window")
        o = o or {}
        local last = seen[title] or { w = 320, h = 60 }
        local x, y = o.x or 60, o.y or 60
        local w, h = if o.auto_resize or not o.w then last.w else o.w, if o.auto_resize or not o.h then last.h else o.h
        local bar = if o.no_title then 0 else 26
        if not o.no_bg then
            local c = if o.bg
                then col(o.bg.r or o.bg[1], o.bg.g or o.bg[2], o.bg.b or o.bg[3], o.bg.a or o.bg[4] or 1)
                else color(0, 15, 15, 15, 0.9)
            D.round_rect(x, y, w, h, 4, c)
        end
        if bar > 0 then
            D.rect(x, y, w, bar, color(5, 41, 74, 122, 1))
            write(D, x + 8, y + 4, (string.gsub(tostring(title), "##.*$", "")), FONT, color(1, 255, 255, 255, 1))
        end
        local before, depth = win, #colors
        win = {
            x = x,
            at = y + bar + 8,
            right = x + 10,
            row = y + bar + 8,
            wide = if o.no_title then 40 else D.measure(tostring(title), FONT) + 24,
            same = false,
        }
        local ok, err = pcall(body)
        seen[title] = { w = win.wide, h = win.at - y + 6 }
        while #colors > depth do
            table.remove(colors)
        end
        win = before
        if not ok then
            error(err, 0)
        end
    end)
    local function name(t)
        return (string.gsub(tostring(t), "##.*$", ""))
    end
    def("text", function(t)
        put("text", tostring(t))
    end)
    def("button", function(t)
        put("button", name(t), true)
        return false
    end)
    def("checkbox", function(t, v)
        put("checkbox", (if v then "[x] " else "[  ] ") .. name(t))
        return v == true, false
    end)
    def("slider_float", function(t, v)
        put("slider_float", string.format("%s: %.3f", name(t), v))
        return v, false
    end)
    def("slider_int", function(t, v)
        put("slider_int", string.format("%s: %d", name(t), v))
        return v, false
    end)
    def("separator", function()
        local D = on("separator")
        if win then
            D.rect(win.x + 8, win.at + 2, math.max(win.wide - 16, 20), 1, { 255, 255, 255, 0.35 })
            win.at += 8
            win.same = false
        end
    end)
    def("same_line", function()
        if win then
            win.same = true
        end
    end)

    -- subtitles: drawn by VISL, bottom centre ------------------------------------------------------------------------------
    local subs, sub_id = {}, 0
    vise.subtitle = {
        show = function(text, ms)
            if type(text) ~= "string" or #text == 0 or #text > 512 then
                return nil, "subtitle text must be 1..512 bytes without a NUL"
            end
            ms = if finite(ms) and ms > 0 then math.min(ms, 30000) else 4000
            sub_id += 1
            subs = { { id = sub_id, text = text, till = api.clock() + ms } }
            s.hud = s.draw
            return sub_id
        end,
        clear = function(id)
            local had = subs[1] ~= nil and (id == nil or id == 0 or subs[1].id == id)
            if had then
                subs = {}
            end
            return had
        end,
    }

    local painters = {} -- notices of visl_world: each is asked every frame until it says it is done
    local function paint(fn)
        if not table.find(painters, fn) then
            table.insert(painters, fn)
        end
        s.hud = s.draw
    end

    -- one frame of it, after the script's own tick --------------------------------------------------------------------------
    function s.draw(dt)
        if #handlers == 0 and #subs == 0 and #painters == 0 then
            return
        end
        local D = pen()
        if not D then
            s.hud = nil
            return
        end
        D.begin_frame(dt)
        inside = true
        for i, fn in handlers do
            local ok, err = pcall(fn)
            if not ok then
                say(s, "ERROR in on_hud: " .. tostring(err))
                say(s, "this on_hud handler is stopped")
                handlers[i] = function() end
            end
            if #clips > 0 then
                table.clear(clips)
                D.clip(nil)
            end
            table.clear(colors)
            table.clear(stack)
            win = nil
        end
        local sub = subs[1]
        if sub and api.clock() >= sub.till then
            subs = {}
            sub = nil
        end
        if sub then
            local w = D.width()
            D.text(sub.text, w / 2 + 2, 922, { size = 32, color = { 0, 0, 0, 0.8 }, align = "center", wrap = w * 0.6 })
            D.text(sub.text, w / 2, 920, { size = 32, color = { 255, 255, 255, 1 }, align = "center", wrap = w * 0.6 })
        end
        for i = #painters, 1, -1 do
            local ok, more = pcall(painters[i], D)
            if not ok then
                say(s, "ERROR in a notice: " .. tostring(more))
            end
            if not ok or not more then
                table.remove(painters, i)
            end
        end
        inside = false
        D.end_frame()
    end

    if s.name == "lib/visl_draw" then -- what plugins (.visl, .asi) draw
        local ready = false
        def("visl_key", function(key, x, y, w, h, r, g, b, a, u0, v0, u1, v1)
            Draw.image(
                { key = key, name = "canvas" },
                x,
                y,
                w,
                h,
                col(r, g, b, a),
                if u0 then { u0, v0, u1, v1 } else nil
            )
        end)
        ui.on_hud(function()
            if not ready then
                ready = vise.gameui.visl_letters()
            end
            api.vm.plug_hud(ui, Draw.width())
        end)
    end

    -- parts that are not ported: the answer VISE gives when the game lacks them, so that a mod takes its own way out ----------
    local function off(path, names, a, b)
        local at = vise
        for k in string.gmatch(path, "[^.]+") do
            at = at[k]
        end
        for _, k in names do
            rawset(at, k, function()
                once("vise." .. path .. "." .. k .. " is not on PS5 yet")
                return a, b
            end)
        end
    end
    local no = "not_supported"
    rawset(vise.gameui, "available", function()
        return false
    end)
    rawset(vise.gameui, "status", function()
        return no
    end)
    rawset(vise.gameui, "mission_flag", function()
        return nil, no
    end)
    off(
        "gameui",
        {
            "notice",
            "cancel",
            "hud",
            "hud_poll",
            "prompt",
            "prompt_pressed",
            "prompt_hide",
            "group",
            "group_poll",
            "group_close",
            "page",
            "page_update",
            "page_poll",
            "page_close",
            "phone_contact_add",
            "phone_contact_remove",
            "phone_contact_poll",
            "text_key",
            "text_key_release",
            "text_set",
            "text_clear",
            "text_override",
        },
        false,
        no
    )
    -- settings of a mod: it says what can be set, the web app shows it and sends back what was chosen; kept with vise.storage. Mods that say nothing show nothing.
    -- VISE's own calls (vise.gameui.settings, there in the game's menu: switches only) end up here too; vise.settings is VISL's own and knows more kinds
    local vm = api.vm
    local Q = { rows = {}, order = {}, sections = {}, next = 1, sent = nil, seq = 0, at = 0 }
    local function kept()
        local t = s.store["visl.settings"]
        if type(t) ~= "table" then
            t = {}
            s.store["visl.settings"] = t
        end
        return t
    end
    local function fit(r, v) -- the value as this row can take it | nil
        if r.kind == "switch" then
            if v == 0 or v == 1 then
                v = v == 1
            end
            return if type(v) == "boolean" then v else nil
        end
        if r.kind == "slider" then
            v = tonumber(v)
            if not v or v ~= v then
                return nil
            end
            v = math.clamp(v, r.min, r.max)
            return math.clamp(r.min + math.floor((v - r.min) / r.step + 0.5) * r.step, r.min, r.max)
        end
        if r.kind == "choice" then
            return if table.find(r.choices, v) then v else nil
        end
        return if type(v) == "string" and #v <= 200 and utf8.len(v) and not string.find(v, "%c") then v else nil
    end
    -- the same rows in the game's own Settings menu, at the end of the Display page (src/setmenu.h). A text cannot be typed there: that kind is only in the web app
    local function menu_words(r)
        local words, more = r.name, "Mod: " .. string.gsub(s.name, "/.*", "")
        if r.kind == "choice" then
            words ..= ": " .. r.value
            local l = {}
            for i, c in r.choices do
                l[i] = i .. " " .. c
            end
            more = table.concat(l, ", ")
        end
        vm.newlabel(0x5E710000 + r.slot, string.sub(words, 1, 200))
        vm.newlabel(0x5E720000 + r.slot, string.sub(more, 1, 480))
    end
    local function menu_number(r)
        return if r.kind == "choice" then table.find(r.choices, r.value) or 1 else r.value
    end
    local function menu_value(r)
        r.shown = menu_number(r)
        vm.setrow(3, r.slot, r.shown)
        if r.kind == "choice" then
            menu_words(r)
        end
    end
    local function menu_away(r)
        if r.slot then
            vm.setrow(4, r.slot)
            vm.newlabel(0x5E710000 + r.slot)
            vm.newlabel(0x5E720000 + r.slot)
            r.slot = nil
        end
    end
    local function menu_row(r)
        if r.kind == "text" or not r.menu then
            return
        end
        r.slot = vm.setrow(0)
        if not r.slot then
            return
        end
        local title = r.section or string.gsub(s.name, "/.*", "")
        local sect = vise.joaat("visl " .. title)
        menu_words(r)
        if not vm.newlabel(sect, title) then
            menu_away(r)
            return
        end
        local lo, hi, step =
            r.min or (if r.kind == "choice" then 1 else 0),
            r.max or (if r.kind == "choice" then #r.choices else 1),
            r.step or 1
        local whole = lo % 1 == 0 and hi % 1 == 0 and step % 1 == 0 and math.abs(lo) < 1e9 and math.abs(hi) < 1e9
        r.shown = menu_number(r)
        vm.setrow(
            1,
            r.slot,
            if r.kind == "switch" then 0 elseif whole then 5 else 7,
            sect,
            0x5E710000 + r.slot,
            0x5E720000 + r.slot,
            1000 - r.slot,
            math.clamp(lo, -1e9, 1e9),
            math.clamp(hi, -1e9, 1e9),
            math.min(step, 1e9),
            r.shown
        )
    end
    local function change(r, v, tell)
        if v == r.value then
            return
        end
        r.value = v
        if r.slot then
            menu_value(r)
        end
        if r.keep then
            kept()[r.id] = v
            s.dirty = true
        end
        if tell and r.on_change then
            local ok, e = pcall(r.on_change, v)
            if not ok then
                api.say(s, "setting " .. r.name .. ": " .. tostring(e))
            end
        end
        Q.sent = nil
    end
    local function row_new(o)
        if type(o) ~= "table" then
            return nil, "a table expected"
        end
        local kind = o.kind
            or (
                if type(o.value) == "boolean"
                    then "switch"
                    elseif type(o.value) == "number" then "slider"
                    elseif o.choices then "choice"
                    else "text"
            )
        local r = {
            id = tostring(o.id or o.name or ""),
            name = tostring(o.name or o.id or ""),
            kind = kind,
            section = o.section and tostring(o.section),
            on_change = o.on_change,
            keep = o.keep ~= false,
            menu = o.menu ~= false,
        }
        if r.id == "" or #r.id > 64 or #r.name > 100 or string.find(r.id .. r.name, "%c") then
            return nil, "id and name: 1 to 64 letters expected"
        end
        if #Q.order >= 256 and not Q.rows[r.id] then
            return nil, "256 settings at most"
        end
        if kind == "slider" then
            r.min, r.max, r.step = tonumber(o.min) or 0, tonumber(o.max) or 100, tonumber(o.step) or 1
            if not (r.max > r.min and r.step > 0 and r.max - r.min < math.huge) then
                return nil, "min, max and step do not fit"
            end
        elseif kind == "choice" then
            r.choices = {}
            for i, c in ipairs(type(o.choices) == "table" and o.choices or {}) do
                r.choices[i] = tostring(c)
            end
            if #r.choices < 1 or #r.choices > 32 then
                return nil, "1 to 32 choices expected"
            end
        elseif kind ~= "switch" and kind ~= "text" then
            return nil, "kind must be switch, slider, choice or text"
        end
        r.start = fit(
            r,
            if o.value ~= nil
                then o.value
                elseif kind == "switch" then false
                elseif kind == "slider" then r.min
                elseif kind == "choice" then r.choices[1]
                else ""
        )
        if r.start == nil then
            return nil, "the start value does not fit"
        end
        if r.on_change ~= nil and type(r.on_change) ~= "function" then
            return nil, "on_change must be a function"
        end
        local was = if r.keep then kept()[r.id] else nil
        if was ~= nil then
            was = fit(r, was)
        end
        r.value = if was ~= nil then was else r.start
        if not Q.rows[r.id] then
            table.insert(Q.order, r.id)
        end
        if Q.rows[r.id] then
            menu_away(Q.rows[r.id])
        end
        Q.rows[r.id], Q.sent = r, nil
        menu_row(r)
        return r.id
    end
    local function row_gone(id)
        local i = table.find(Q.order, id)
        if not i then
            return false, "not_found"
        end
        table.remove(Q.order, i)
        menu_away(Q.rows[id])
        Q.rows[id], Q.sent = nil, nil
        return true
    end
    vise.settings = {
        add = row_new,
        get = function(id)
            local r = Q.rows[id]
            return if r then r.value else nil
        end,
        set = function(id, v)
            local r = Q.rows[id]
            if not r then
                return false, "not_found"
            end
            v = fit(r, v)
            if v == nil then
                return false, "the value does not fit"
            end
            change(r, v, false)
            return true
        end,
        remove = row_gone,
    }
    rawset(vise.gameui.settings, "section_add", function(title)
        if type(title) ~= "string" then
            error("string expected", 2)
        end
        local id = Q.next
        Q.next += 1
        Q.sections[id] = title
        return id
    end)
    rawset(vise.gameui.settings, "row_add", function(section, label, kind, value, on_change)
        if type(section) ~= "number" or type(label) ~= "string" then
            error("number and string expected", 2)
        end
        if not Q.sections[section] then
            return false, "not_found"
        end
        if kind ~= nil and kind ~= 0 and kind ~= "bool" then
            return false, 'kind must be 0 or "bool" (the lent row is a switch)'
        end
        if value == nil then
            value = false
        elseif value == 0 or value == 1 then
            value = value == 1
        elseif type(value) ~= "boolean" then
            return false, "value must be false/0 or true/1"
        end
        if on_change ~= nil and type(on_change) ~= "function" then
            return false, "on_change must be a function"
        end
        local id = Q.next
        local ok, why = row_new({
            id = "row " .. id,
            name = label,
            kind = "switch",
            value = value,
            section = Q.sections[section],
            on_change = on_change,
            keep = false,
        }) -- the mod keeps these itself, as in VISE
        if not ok then
            return false, why
        end
        Q.next += 1
        Q.rows[ok].of = section
        return id
    end)
    rawset(vise.gameui.settings, "row_remove", function(id)
        return row_gone("row " .. tostring(id))
    end)
    rawset(vise.gameui.settings, "section_remove", function(id)
        if not Q.sections[id] then
            return false, "not_found"
        end
        Q.sections[id] = nil
        for _, k in table.clone(Q.order) do
            if Q.rows[k].of == id then
                row_gone(k)
            end
        end
        return true
    end)
    local function menu_tick() -- what the player did in the game's menu
        for _, id in table.clone(Q.order) do
            local r = Q.rows[id]
            if not r or not r.slot then
                continue
            end
            local v = vm.setrow(2, r.slot)
            if
                v == nil
                or v == r.shown
                or (type(v) == "number" and math.abs(v - r.shown) < 1e-6 * math.max(1, math.abs(v)))
            then
                continue
            end
            r.shown = v
            if r.kind == "choice" then
                v = r.choices[v]
            end
            v = fit(r, v)
            if v ~= nil then
                change(r, v, true)
            end
        end
    end
    vise.on_unload(function()
        for _, r in Q.rows do
            menu_away(r)
        end
    end)
    local function settings_tick()
        menu_tick()
        if (#Q.order == 0 and not Q.shown) or api.clock() < Q.at then
            return
        end
        Q.at = api.clock() + 300
        for line in string.gmatch(vm.text("@set/" .. s.name) or "", "[^\n]+") do -- number, id, value: every number only once
            local n, id, v = string.match(line, "^(%d+)\t([^\t]*)\t(.*)$")
            n = tonumber(n)
            if n and n > Q.seq then
                Q.seq = n
                local r = Q.rows[id]
                if r then
                    if r.kind == "switch" then
                        v = v == "1"
                    end
                    v = fit(r, v)
                    if v ~= nil then
                        change(r, v, true)
                    end
                    Q.sent = nil
                end
            end
        end
        if Q.sent then
            return
        end
        local list = {}
        for i, id in Q.order do
            local r = Q.rows[id]
            list[i] = {
                id = r.id,
                name = r.name,
                kind = r.kind,
                section = r.section,
                value = r.value,
                min = r.min,
                max = r.max,
                step = r.step,
                choices = r.choices,
            }
        end
        local doc = api.to_json(list, 0)
        while #doc > 65536 do -- the letter to the app holds 64 KB: the last ones stay in the script
            for _ = 1, math.max(1, #list // 16) do
                table.remove(list)
            end
            doc = api.to_json(list, 0)
            if #doc <= 65536 and not Q.cut then
                Q.cut = true
                api.say(s, "settings: only the first " .. #list .. " fit in the app")
            end
        end
        if vm.out("@settings/" .. s.name, doc) then
            Q.sent, Q.shown = true, #list > 0
        end
    end
    for n in string.gmatch(vm.text("@set/" .. s.name) or "", "(%d+)\t[^\n]*") do
        Q.seq = math.max(Q.seq, tonumber(n))
    end -- chosen before this start: already kept
    table.insert(s.each, settings_tick)
    rawset(vise.spawn, "available", function()
        return false
    end)
    rawset(vise.spawn, "is_enabled", function()
        return false
    end)
    rawset(vise.spawn, "clear", function()
        return 0
    end)
    off("spawn", { "set_enabled", "add_rule", "on_ped", "on_vehicle", "on_spawn", "remove" }, false, no)
    rawset(vise.item, "is_available", function()
        return false
    end)
    rawset(vise.weapon, "is_available", function()
        return false
    end)
    rawset(vise.weapon, "can_register", function()
        return false
    end)
    off("item", { "register_wheel_item" }, false, no)

    local world = api.load("lib/visl_world", api.env) -- only there when a mod uses it
    if world then
        world()(s, vise, api, paint)
    end

    -- small ones --------------------------------------------------------------------------------------------------------------
    vise.input.mods_key = function()
        return nil
    end
    vise.input.pad_type = function()
        return if vise.input.pad_connected() then "dualsense" else "none"
    end
    vise.input.pad_name = function()
        return if vise.input.pad_connected() then "DualSense Wireless Controller" else nil
    end
    vise.input.pad_backend = function()
        return if vise.input.pad_connected() then "hid" else "none"
    end
    vise.timer.clear = function()
        local n = #s.timers
        for _, t in s.timers do
            t.off = true
        end
        table.clear(s.timers)
        return n
    end
    vise.perf = {
        now_ms = function()
            return os.clock() * 1000
        end,
        reset = function()
            for _, o in order do
                o.perf = { n = 0, last = 0, max = 0, sum = 0 }
            end
        end,
        stats = function()
            local r = { ticks = 0, total_last_ms = 0, total_avg_ms = 0, total_max_ms = 0, scripts = {} }
            for _, o in order do
                local p = o.perf
                local avg = p.sum / math.max(p.n, 1)
                r.ticks = math.max(r.ticks, p.n)
                r.total_last_ms += p.last
                r.total_avg_ms += avg
                r.total_max_ms += p.max
                table.insert(
                    r.scripts,
                    {
                        name = o.name,
                        ticks = p.n,
                        last_ms = p.last,
                        avg_ms = avg,
                        max_ms = p.max,
                        total_ms = p.sum,
                        memory_kb = 0,
                        handlers = #o.ticks,
                        timers = #o.timers,
                    }
                )
            end
            table.sort(r.scripts, function(a, b)
                return a.avg_ms > b.avg_ms
            end)
            return r
        end,
    }
    local stats = vise.stats
    function vise.stats()
        local r, n = stats(), 0
        for _ in s.store do
            n += 1
        end
        r.active_timers, r.storage_keys, r.last_tick_us, r.max_tick_us =
            #s.timers, n, math.floor(s.perf.last * 1000), math.floor(s.perf.max * 1000)
        return r
    end
    vise.menu = {
        sync = function()
            once("the VISE menu is not on PS5: its pages do not show")
            return false
        end,
        poll_cmd = function()
            return nil
        end,
    }
    vise.screen = {
        capture_png = function()
            return false, "not on PS5"
        end,
        save_rgba_png = function()
            return false, "not on PS5"
        end,
    }
    -- sound -------------------------------------------------------------------------------------------------------------------
    local vm = api.vm
    local function file(path) -- "Mod|sounds/x.wav"; the payload finds it in the mod's folder
        path = string.gsub(tostring(path), "\\", "/")
        if string.find(path, "..", 1, true) or string.sub(path, 1, 1) == "/" or string.find(path, "|", 1, true) then
            return nil
        end
        if string.lower(string.sub(path, -4)) ~= ".wav" then
            if not s.told[path] then
                s.told[path] = true
                say(s, path .. ": only .wav sounds on PS5 yet")
            end
            return nil
        end
        return string.match(s.name, "^[^/]*") .. "|" .. path
    end
    api.sound_file = file
    local function sound_off(id)
        s.sounds[id] = nil
        vm.snd(3, id)
    end
    local _ = vise.audio -- made by the first look at it; asking for a command it lacks is logged
    rawset(vise.audio, "play_at", function(path, x, y, z, opts)
        local f = file(path)
        if not f then
            return nil
        end
        if not (finite(x) and finite(y) and finite(z)) then
            error("play_at: a place (x, y, z) expected", 2)
        end
        opts = opts or {}
        local near = math.max(tonumber(opts.near) or 2, 0)
        local id = vm.snd(
            1,
            0,
            x,
            y,
            z,
            math.clamp(tonumber(opts.volume) or 1, 0, 4),
            near,
            math.max(tonumber(opts.far) or 40, near + 0.01),
            f
        )
        if id then
            s.sounds[id] = true
        end
        return id
    end)
    rawset(vise.audio, "play", function(path)
        local f = file(path)
        if not f then
            return false
        end
        if s.flat then
            sound_off(s.flat)
        end
        s.flat = vm.snd(1, 0, nil, nil, nil, 1, nil, nil, f)
        if s.flat then
            s.sounds[s.flat] = true
        end
        return s.flat ~= nil
    end)
    rawset(vise.audio, "playing", function(id)
        return type(id) == "number" and id > 0 and s.sounds[id] ~= nil and vm.snd_on(id)
    end)
    rawset(vise.audio, "stop", function(id)
        if type(id) ~= "number" or not s.sounds[id] then
            return false
        end
        local on = vm.snd_on(id)
        sound_off(id)
        return on
    end)
    rawset(vise.audio, "move", function(id, x, y, z, volume) -- volume: VISL's own addition
        if
            type(id) ~= "number"
            or not s.sounds[id]
            or not vm.snd_on(id)
            or not (finite(x) and finite(y) and finite(z))
        then
            return false
        end
        return vm.snd(2, id, x, y, z, if finite(volume) and volume > 0 then math.min(volume, 4) else 0) ~= nil
    end)
    rawset(vise.audio, "listener", function(x, y, z, heading)
        if finite(x) and finite(y) and finite(z) and finite(heading) then
            vm.snd(4, 0, x, y, z, heading)
        end
    end)
    local banks = {}
    local function bank(n)
        if type(n) == "number" then
            return n
        end
        return tonumber(string.match(n, "^0[xX](%x+)$") or "", 16) or vise.joaat(n)
    end
    rawset(vise.audio, "bank_register", function(n)
        local h = bank(n)
        local ok = vise.native.call("AUDIO::_REGISTER_SCRIPT_AUDIO_BANK", "u32->b", h)
        if ok then
            banks[h] = true
        end
        return ok
    end)
    rawset(vise.audio, "bank_loaded", function(n)
        return vise.native.call("AUDIO::_IS_SCRIPT_AUDIO_BANK_LOADED", "u32->b", bank(n))
    end)
    rawset(vise.audio, "bank_unregister", function(n)
        local h = bank(n)
        if not banks[h] then
            return false
        end
        banks[h] = nil
        vise.native.call("AUDIO::_UNREGISTER_SCRIPT_AUDIO_BANK", "u32->", h)
        return true
    end)
    vise.on_unload(function()
        for h in banks do
            vise.native.call("AUDIO::_UNREGISTER_SCRIPT_AUDIO_BANK", "u32->", h)
        end
    end)
end
