-- VISL: map styles, pictures made by a script, picture sets, the frame's room for pieces (API of VISE v1.2.0 by letilav0, MIT). Loaded by visl_world.
return function(s, vise, api, paint, W)
    local vm, own, try, hub = api.vm, W.own, W.try, W.hub
    local g, map = vise.gameui, vise.gameui.map
    local function whole(v, max)
        return type(v) == "number" and v >= 0 and v <= (max or 0xFFFFFFFF) and v == math.floor(v)
    end
    local function bad()
        return false, "invalid_arg"
    end

    -- 1. a style of the mod's own for marks on the map: a stock style, then the mark gets its sprite and size with the game's own commands ----------------
    local M = hub.map
    if not M then
        M = { styles = {}, blips = {} }
        hub.map = M
    end
    local PARENT = 0xFA79D23F -- a style without a parent is made from the safehouse's, as in VISE
    local ROW = 0x4D524F56 -- the number of a row is this plus 1 to 64, as in VISE
    rawset(map, "style_add", function(name, o)
        if type(name) ~= "string" or name == "" or string.find(name, "%z") or type(o) ~= "table" then
            return bad()
        end
        for _, k in { "parent", "sprite", "sprite_color", "frame_color", "category" } do
            if o[k] ~= nil and not whole(o[k]) then
                return bad()
            end
        end
        if o.size ~= nil and not (type(o.size) == "number" and o.size >= 0.5 and o.size <= 2) then
            return bad()
        end
        local cat = o.category
        if cat == 0 then
            cat = nil
        end
        if cat and not (hub.map_rows and hub.map_rows.rows[cat]) then
            return false, "not_found"
        end
        local id = vise.joaat(#s.name .. ":" .. s.name .. name)
        local e = M.styles[id]
        if e and e.s ~= s then
            e = nil
        end
        M.styles[id] = {
            s = s,
            n = if e then e.n + 1 else 1,
            parent = o.parent,
            sprite = o.sprite,
            size = o.size,
            tint = o.sprite_color,
            plate = o.frame_color,
            cat = cat,
        }
        return id
    end)
    rawset(map, "style_remove", function(id)
        if not whole(id) or id == 0 then
            return bad()
        end
        local e = M.styles[id]
        if not e or e.s ~= s then
            return false, "not_found"
        end
        e.n -= 1
        if e.n == 0 then
            M.styles[id] = nil
        end
        return true
    end)
    -- The colours of a mark come from its style: the safehouse's, which most own styles are made from, says "the picture black". A style with nothing but our colours goes on top (BLIP_ADD_MODIFIER
    -- keeps the rest): a row more in the game's sorted table of styles { key, 0, parent, group, room, count, -> parts, 0 }. A colour is { vtable, which part (8 the picture, 16 the plate), colour with red
    -- lowest, 1 = it is a colour and not a name } (as VISE's map_style_made). Row and parts stay until the game closes: marks keep pointing at them.
    local STYLES, COLOUR, BYTES = vm.base + 0xE76F330, vm.base + 0xA3C4BC0, 0x28
    local function put64(b, at, v)
        buffer.writeu32(b, at, v % 4294967296)
        buffer.writeu32(b, at + 4, math.floor(v / 4294967296))
    end
    M.tints = M.tints or {}
    local function tint(picture, plate)
        local name = string.format(
            "visl tint %s %s",
            if picture then string.format("%06X", picture % 0x1000000) else "-",
            if plate then string.format("%06X", plate % 0x1000000) else "-"
        )
        local key = vise.joaat(name)
        local rows, n = W.u64(STYLES), W.u32(STYLES + 8)
        if not rows or rows == 0 or not n or n % 65536 == 0 then
            return nil
        end
        if M.tints[key] == rows then
            return key
        end -- the game's table is the one we changed
        local parts = {}
        for _, c in { { 8, picture }, { 16, plate } } do
            if c[2] then
                local b = buffer.create(24)
                put64(b, 0, COLOUR)
                buffer.writeu8(b, 8, c[1])
                buffer.writeu32(b, 12, bit32.byteswap(c[2] % 0x1000000 * 256))
                buffer.writeu8(b, 16, 1)
                local at = vm.block(b)
                if not at then
                    return nil
                end
                table.insert(parts, at)
            end
        end
        local list = buffer.create(#parts * 8)
        for i, at in parts do
            put64(list, i * 8 - 8, at)
        end
        local at, row = vm.block(list), buffer.create(BYTES)
        if not at then
            return nil
        end
        buffer.writeu32(row, 0, key)
        buffer.writeu32(row, 0x10, #parts)
        buffer.writeu32(row, 0x14, #parts)
        put64(row, 0x18, at)
        local ok, why = vm.table(STYLES, BYTES, row)
        if not ok then
            W.once("the colours of marks: " .. tostring(why))
            return nil
        end
        local now = W.u64(STYLES)
        for k, r in M.tints do
            if r == rows then
                M.tints[k] = now
            end
        end -- our rows from before were copied along
        M.tints[key] = now
        return key
    end
    local function dress(blip, e)
        if type(blip) ~= "number" or blip == 0 or not e then
            return blip
        end
        if e.cat then
            vm.mrows(blip, e.cat - ROW)
            M.cats = true
        elseif M.cats then
            vm.mrows(blip, 0)
        end
        if e.sprite and e.sprite ~= 0 then
            try("MAP::SET_BLIP_SPRITE", "i32,u32,b->", blip, e.sprite, true)
        end
        local own_scale = e.sprite and hub.marks and hub.marks.scale[e.sprite]
        local picture = e.tint or (if own_scale then 0xFFFFFF else nil) -- a picture in colours needs white
        if picture or e.plate then
            local key = tint(picture, e.plate)
            if key then
                try("MAP::BLIP_ADD_MODIFIER", "i32,u32->b", blip, key)
            elseif not e.tint and picture then
                try("MAP::_BLIP_OVERRIDE_COLOUR", "i32,b,u32->b", blip, true, vise.joaat("COLOR_WHITE"))
            end
        end
        local size = (e.size or 1) * (own_scale or 1)
        if e.size or size ~= 1 then
            try("HUD::SET_BLIP_SCALE", "i32,f32->b", blip, size)
        end
        return blip
    end
    local function stock(e)
        return if e.parent and e.parent ~= 0 then e.parent else PARENT
    end
    local raw = W.native
    for _, name in
        {
            "MAP::BLIP_ADD_FOR_COORDS",
            "MAP::BLIP_ADD_FOR_ENTITY",
            "MAP::BLIP_ADD_FOR_RADIUS",
            "MAP::_BLIP_ADD_FOR_STYLE",
        }
    do
        own[name] = function(sig, style, ...)
            local e = M.styles[style]
            if not e then
                return raw(name, sig, style, ...)
            end
            return dress(raw(name, sig, stock(e), ...), e)
        end
    end
    for _, name in { "MAP::_BLIP_SET_STYLE", "MAP::_BLIP_ADD_STYLE" } do
        own[name] = function(sig, blip, style, ...)
            local e = M.styles[style]
            if not e then
                if M.cats and name == "MAP::_BLIP_SET_STYLE" then
                    vm.mrows(blip, 0)
                end
                return raw(name, sig, blip, style, ...)
            end
            local r = raw(name, sig, blip, stock(e), ...)
            dress(blip, e)
            return r
        end
    end

    -- 2. pictures ---------------------------------------------------------------------------------------------------------------------------
    local mod = string.match(s.name, "^[^/]*")
    rawset(g, "picture_rgba", function(name, w, h, data)
        if type(name) ~= "string" or name == "" or #name > 255 or string.find(name, "%z") then
            return false, "name must be a non-empty string of at most 255 bytes without NUL"
        end
        if not whole(w, 4096) or not whole(h, 4096) or w == 0 or h == 0 then
            return false, "width and height must be integers in 1..4096"
        end
        local n = if type(data) == "buffer" then buffer.len(data) elseif type(data) == "string" then #data else -1
        if n ~= w * h * 4 then
            return false, "pixels must be a buffer or string of width * height * 4 RGBA8 bytes"
        end
        local key, why =
            vm.pixels(string.format("%s/@%08X %dx%d", string.sub(mod, 1, 50), vise.joaat(name), w, h), w, h, data)
        if not key then
            return false, why
        end
        vm.pict(0)
        return key
    end)
    -- letters the kit's font lacks: drawn by the payload with the PS5's own fonts. One list for all mods; new letters go behind the old ones, so what a mod already has stays right
    local L = hub.extra_letters
    if not L then
        L = { codes = {}, has = {}, sent = 0 }
        hub.extra_letters = L
    end
    if not L.latin then
        L.latin = {}
        for _, c in
            {
                0xA0,
                0xA3,
                0xA9,
                0xB0,
                0xB7,
                0xE9,
                0xE8,
                0xE0,
                0xE7,
                0xF6,
                0xFC,
                0xE4,
                0xF1,
                0x2013,
                0x2014,
                0x2018,
                0x2019,
                0x201C,
                0x201D,
                0x2022,
                0x2026,
                0x20AC,
                0xD7,
                0x2190,
                0x2191,
                0x2192,
                0x2193,
            }
        do
            L.latin[c] = true
        end
    end
    rawset(g, "need_text", function(text)
        if type(text) ~= "string" then
            return bad()
        end
        if not utf8.len(text) then
            return false, "invalid_arg"
        end
        for _, c in utf8.codes(text) do
            local odd = c < 0xA0
                or c > 0xFFFF
                or c >= 0x200B and c <= 0x200D
                or c == 0xFEFF
                or c >= 0xD800 and c <= 0xDFFF
            if not odd and not L.latin[c] and not L.has[c] and #L.codes < 1024 then
                L.has[c] = true
                table.insert(L.codes, c)
            end
        end
        return true
    end)
    rawset(g, "glyph_atlas", function()
        if #L.codes == 0 then
            return nil, "empty"
        end
        local want, have, height = vm.letters()
        if want ~= have then
            return nil, "building"
        end
        if #L.codes > L.sent then
            local b = buffer.create(#L.codes * 2)
            for i, c in L.codes do
                buffer.writeu16(b, i * 2 - 2, c)
            end
            L.sent, L.atlas = #L.codes, nil
            vm.letters(b)
            return nil, "building"
        end
        if L.atlas then
            return L.atlas
        end
        if height == 0 then
            return nil, "not_supported"
        end
        local key = vm.pic("lib/visl_letters_" .. height .. ".png")
        local more = key and vm.load("lib/visl_letters", {})
        if not more then
            return nil, "internal"
        end
        local a = more()
        a.key, a.name, a.hash = key, "vise_ui_kit_glyph_atlas", vise.joaat("vise_ui_kit_glyph_atlas")
        L.atlas = a
        return a
    end)
    -- the game's own letters and buttons: read out of the game's archives by the core, drawn by the payload, once for all mods (src/gfont.h)
    rawset(g, "game_atlas", function()
        if hub.game_letters then
            return hub.game_letters
        end
        local height, why = vm.gfont()
        if not height then
            return nil, why
        end
        local key = vm.pic("lib/visl_game_" .. height .. ".png")
        local more = key and vm.load("lib/visl_game", {})
        if not more then
            return nil, "internal"
        end
        local a = more()
        a.key, a.name, a.hash = key, "vise_ui_kit_game_atlas", vise.joaat("vise_ui_kit_game_atlas")
        hub.game_letters = a
        return a
    end)
    -- the game's own picture sets and single pictures: asked for once, held until the last script gives them back, 32 at a time
    local T = hub.sets
    if not T then
        T = {}
        hub.sets = T
    end -- key -> { [script] = true }
    local KEY = "key must be a non-zero 64-bit key (number or 0x string)"
    local function set_key(key)
        if type(key) == "number" then
            return if whole(key, 2 ^ 53) and key > 0
                then string.format("0x%08X%08X", key // 2 ^ 32, key % 2 ^ 32)
                else nil
        end
        local t = type(key) == "string" and string.match(key, "^0[xX](%x+)$")
        if not t or #t > 16 or not string.find(t, "[^0]") then
            return nil
        end
        return "0x" .. string.rep("0", 16 - #t) .. string.upper(t)
    end
    rawset(g, "texture_set", function(key)
        local k = set_key(key)
        if not k then
            return nil, KEY
        end
        if string.sub(k, 1, 10) == "0x5649534C" then
            return nil, "invalid_arg"
        end -- a picture VISL made
        local kind, there = vm.texset(0, k)
        if kind == 0 then
            return nil, "not_found"
        end
        local e = T[k]
        if not e then
            if kind == 1 and there then
                return true
            end -- in memory already: nothing to hold
            if not vm.texset(1, k) then
                return nil, "out_of_memory"
            end
            e = {}
            T[k] = e
        end
        e[s] = true
        if kind == 1 then
            return there
        end
        local ok, r = try("TXD::_HAS_TEXTURE_DICT_LOADED", "u64->b", k)
        return ok and r == true
    end)
    -- a mod's picture in the place of one of the game's (phone, radio, wallpaper): by key, the game's own stays in its place and is back at once
    local B = hub.binds
    if not B then
        B = {}
        hub.binds = B
    end -- key of the game -> the script that did it
    local STAY = { ["0xC58E8A5D46542B25"] = true, ["0x54F160E4511CF7A3"] = true } -- two wallpapers VISE leaves alone
    rawset(g, "picture_bind", function(asset, picture)
        local a = set_key(asset)
        if not a then
            return bad()
        end
        if picture == nil or picture == 0 then
            local ok, why = vm.pict(2, a)
            if ok then
                B[a] = nil
                return true
            end
            return false, why
        end
        local p = set_key(picture)
        if not p then
            return bad()
        end
        if STAY[a] then
            return false, "not_supported"
        end
        local ok, why = vm.pict(1, a, p)
        if ok then
            B[a] = s
            return true
        end
        return false, why
    end)
    rawset(g, "picture_release", function(picture)
        local p = set_key(picture)
        if not p then
            return bad()
        end
        local ok, why = vm.pict(3, p)
        if ok then
            return true
        end
        return false, why
    end)
    vise.on_unload(function()
        for a, by in table.clone(B) do
            if by == s then
                vm.pict(2, a)
                B[a] = nil
            end
        end
    end)
    local function give_back(k)
        local e = T[k]
        if not e or not e[s] then
            return false
        end
        e[s] = nil
        if next(e) == nil then
            vm.texset(2, k)
            T[k] = nil
        end
        return true
    end
    rawset(g, "texture_set_release", function(key)
        local k = set_key(key)
        if not k then
            return false, KEY
        end
        if give_back(k) then
            return true
        end
        return false, "not_found"
    end)

    -- one picture drawn from a list of shapes, texts and pictures ---------------------------------------------------------------------------
    local function letters() -- the letters of the ui_kit (Roboto), once
        if hub.letters ~= nil then
            return
        end
        local key = vm.pic("lib/ui_kit_atlas.png")
        local made = key and api.load("lib/ui_kit_font", api.env)
        if not made then
            return
        end -- not in memory yet: asked again with the next picture
        hub.letters = false
        local kit = made()
        local FACE, n, at = { plain = 0, bold = 1, condensed = 2, heavy = 3 }, 0, 0
        for _, f in kit.fonts do
            n += #f.glyphs // 7
        end
        local fb, gb = buffer.create(#kit.fonts * 8), buffer.create(n * 14)
        for i, f in kit.fonts do
            local o, m = (i - 1) * 8, #f.glyphs // 7
            buffer.writeu8(fb, o, FACE[f.face] or 255)
            buffer.writeu16(fb, o + 2, f.size)
            buffer.writeu16(fb, o + 4, at)
            buffer.writeu16(fb, o + 6, m)
            for j = 0, m * 7 - 1 do
                local v = f.glyphs[j + 1]
                if j % 7 < 5 then
                    buffer.writeu16(gb, at * 14 + j * 2, v)
                else
                    buffer.writei16(gb, at * 14 + j * 2, math.round(v))
                end
            end
            at += m
        end
        hub.letters = vm.raster_font(fb, gb, key)
    end
    rawset(g, "visl_letters", function()
        letters()
        return hub.letters
    end)
    rawset(g, "raster_frame", function(name, w, h, commands, images)
        if type(name) ~= "string" or name == "" or #name > 255 or string.find(name, "%z") then
            return false, "name must be a non-empty string of at most 255 bytes without NUL"
        end
        if not whole(w, 512) or not whole(h, 1024) or w == 0 or h == 0 then
            return false, "width and height must be integers in 1..512 by 1..1024"
        end
        if commands ~= nil and type(commands) ~= "buffer" then
            return false, "commands must be a buffer"
        end
        if commands and buffer.len(commands) > 2 ^ 20 then
            return false, "commands must be at most 1 MiB"
        end
        if images ~= nil and type(images) ~= "table" then
            return false, "images must be a table or nil"
        end
        local list = {}
        if images then
            if #images > 64 then
                return false, "images must hold at most 64 pictures"
            end
            for i, p in ipairs(images) do
                if type(p) ~= "table" then
                    return false, "each image must be a table"
                end
                local n = if type(p.rgba) == "buffer"
                    then buffer.len(p.rgba)
                    elseif type(p.rgba) == "string" then #p.rgba
                    else -1
                if
                    not whole(p.id, 65535)
                    or not whole(p.width, 4096)
                    or not whole(p.height, 4096)
                    or p.width == 0
                    or p.height == 0
                    or n ~= p.width * p.height * 4
                then
                    return false, "image id, width, height or rgba is invalid"
                end
                list[i] = { p.id, p.width, p.height, p.rgba }
            end
        end
        letters()
        local key, more = vm.raster(
            string.format("%s/@%08X %dx%d", string.sub(mod, 1, 50), vise.joaat(name), w, h),
            w,
            h,
            commands,
            list
        )
        if not key then
            return false, more
        end
        if more then
            return key, more
        end
        return key
    end)
    local B = { frame = 0, now = 0, peak = 0 }
    rawset(g, "sprite_budget", function()
        local n = vm.budget()
        B.peak = math.max(B.peak, n)
        return { frame = vm.ticks(), current = n, peak = B.peak, cap = 400, warn = 360, over = n >= 400, other = 0 }
    end)

    -- 3. pictures of the mod's own for marks: baked into one of VISE's shapes, then the game knows them like its own. On; off with its word in /data/visl/off.txt (vm.may(0)) ----------------
    local P = hub.marks
    if not P then
        P = { held = {}, scale = {}, swaps = {} }
        hub.marks = P
    end -- held: key -> { [script] = times }; swaps: key of the game -> { s, key }
    local SHAPE = { circle = 3, rounded = 4, diamond = 5, hexagon = 6, shield = 7, pin = 8, silhouette = 9 }
    local FRAME, FIT = { safehouse = 0, bank = 1, none = 2 }, { inside = 0, contain = 1, cover = 2 }
    local function size_of(v)
        return if type(v) == "buffer" then buffer.len(v) elseif type(v) == "string" then #v else -1
    end
    local function file(path)
        return type(path) == "string" and path ~= "" and (vm.pic(mod .. "/" .. path) or vm.pic(path)) or nil
    end
    rawset(map, "sprite_add", function(name, o)
        if type(name) ~= "string" or name == "" or string.find(name, "%z") or type(o) ~= "table" then
            return bad()
        end
        for _, k in { "width", "height", "rim", "rim_color", "ground", "mask_width", "mask_height" } do
            if o[k] ~= nil and not whole(o[k]) then
                return bad()
            end
        end
        for _, k in { "image", "shape", "frame", "fit" } do
            if o[k] ~= nil and type(o[k]) ~= "string" then
                return bad()
            end
        end
        if
            (o.image ~= nil) == (o.rgba ~= nil)
            or (o.shape and o.frame)
            or (o.rim or 0) > 32
            or (o.rim_color or 0) > 0xFFFFFF
            or (o.ground or 0) > 0xFFFFFF
        then
            return bad()
        end
        local px, w, h = o.rgba, o.width or 0, o.height or 0
        if px ~= nil then
            if w == 0 or h == 0 or w > 2048 or h > 2048 or size_of(px) ~= w * h * 4 then
                return bad()
            end
        else
            if o.width ~= nil or o.height ~= nil then
                return bad()
            end
            px, w, h = file(o.image), 0, 0
            if not px then
                return bad()
            end
        end
        local mask, mw, mh = o.mask_rgba, o.mask_width or 0, o.mask_height or 0
        local any = mask ~= nil or o.mask_width ~= nil or o.mask_height ~= nil
        local shape = if o.frame then FRAME[o.frame] elseif o.shape then SHAPE[o.shape] else 0
        if o.shape and not shape then -- a picture of the mod is the shape
            if o.shape == "" or any then
                return bad()
            end
            shape, mask, mw, mh = 9, file(o.shape), 0, 0
            if not mask then
                return bad()
            end
        elseif shape == 9 then
            if mask == nil or mw == 0 or mh == 0 or mw > 2048 or mh > 2048 or size_of(mask) ~= mw * mh * 4 then
                return bad()
            end
        elseif any then
            return bad()
        end
        local fit = FIT[o.fit or "inside"]
        if not shape or not fit then
            return bad()
        end
        local key, scale = vm.mark(
            vise.joaat(#s.name .. ":" .. s.name .. name),
            shape,
            fit,
            o.rim or 8,
            o.rim_color or 0xFFFFFF,
            o.ground or -1,
            px,
            w,
            h,
            mask,
            mw,
            mh
        )
        if not key then
            return false, scale
        end
        P.scale[key] = scale
        local e = P.held[key] or {}
        P.held[key] = e
        e[s] = (e[s] or 0) + 1
        return key
    end)
    local function put_back(stock)
        P.swaps[stock] = nil
        return vm.mark_swap(stock, 0)
    end
    local function let_go(key)
        local e = P.held[key]
        e[s] = nil
        if next(e) ~= nil then
            return
        end
        P.held[key] = nil
        for stock, x in table.clone(P.swaps) do
            if x.key == key then
                put_back(stock)
            end
        end
    end
    rawset(map, "sprite_remove", function(key)
        if not whole(key) or key == 0 then
            return bad()
        end
        local e = P.held[key]
        if not e or not e[s] then
            return false, "not_found"
        end
        if e[s] > 1 then
            e[s] -= 1
        else
            let_go(key)
        end
        return true
    end)
    rawset(map, "sprite_swap", function(stock, key)
        if type(stock) == "string" and stock ~= "" then
            stock = vise.joaat(stock)
        end
        if not whole(stock) or stock == 0 or P.held[stock] or (key ~= nil and not whole(key)) then
            return bad()
        end
        if key == nil or key == 0 then
            local x = P.swaps[stock]
            if not x or x.s ~= s then
                return false, "not_found"
            end
            return put_back(stock)
        end
        local e = P.held[key]
        if not e or not e[s] then
            return false, "not_found"
        end
        local ok, why = vm.mark_swap(stock, key)
        if not ok then
            return false, why
        end
        P.swaps[stock] = { s = s, key = key }
        return true
    end)
    -- 4. rows of the mod's own in the list of the pause map, and groups inside them. The work is done in src/mrows.h; off with "map" in off.txt ----------------
    local R = hub.map_rows
    if not R then
        R = { rows = {}, slots = {}, n = 0, next = 1 }
        hub.map_rows = R
    end -- slots: name -> number, for good; rows: number -> row that is held by somebody
    local function tell_rows()
        local all, t = {}, {}
        for id, r in R.rows do
            table.insert(all, r)
        end
        table.sort(all, function(a, b)
            return a.order < b.order
        end)
        for _, r in all do
            for _, v in { r.id - ROW, if r.parent == 0 then 0 else r.parent - ROW, r.words, r.key or 0 } do
                table.insert(t, v)
            end
        end
        return vm.mrows(t)
    end
    local function inside(id)
        for _, r in R.rows do
            if r.parent == id then
                return true
            end
        end
        return false
    end
    rawset(map, "row_add", function(name, o)
        if type(name) ~= "string" then
            error("string expected", 2)
        end
        if type(o) ~= "table" then
            error("table expected", 2)
        end
        if name == "" or string.find(name, "%z") then
            return bad()
        end
        local parent, image, glyph = o.parent or 0, o.image, o.glyph
        if
            type(o.label) ~= "string"
            or o.label == ""
            or #o.label > 511
            or string.find(o.label, "%c")
            or not utf8.len(o.label)
            or not whole(parent)
        then
            return bad()
        end
        if
            (image ~= nil and (type(image) ~= "string" or image == ""))
            or (glyph ~= nil and type(glyph) ~= "boolean")
            or (glyph and not image)
            or (parent ~= 0 and image)
        then
            return bad()
        end
        if vm.mrows() == 2 then
            return false, "not_supported"
        end
        local up = R.rows[parent]
        if parent ~= 0 and not (up and up.by[s] and up.parent == 0) then
            return false, "not_found"
        end
        local full = #s.name .. ":" .. s.name .. name
        local slot = R.slots[full]
        local id = if slot then ROW + slot else 0
        if parent ~= 0 and slot and (parent == id or inside(id)) then
            return bad()
        end
        local tops = 0
        for k, r in R.rows do
            if r.parent == 0 and k ~= id then
                tops += 1
            end
        end
        if parent == 0 and tops >= 7 or not slot and R.n >= 64 then
            return false, "out_of_memory"
        end
        if not slot then
            slot = R.n + 1
            id = ROW + slot
        end -- a number is only used up when the row is made
        local key
        if image then
            local pic = file(image)
            if not pic then
                return bad()
            end
            local made, why = vm.rowpic(string.format("%s/@row %d", string.sub(mod, 1, 50), slot), pic, glyph == true)
            if not made then
                return false, why
            end
            key = made
            vm.pict(0)
        end
        local words = vise.joaat("visl_map_row_" .. slot)
        if not vm.newlabel(words, o.label) then
            return false, "unavailable"
        end
        R.slots[full], R.n = slot, math.max(R.n, slot)
        local r = R.rows[id]
        if not r then
            r = { id = id, by = {}, order = R.next }
            R.next += 1
            R.rows[id] = r
        end
        r.parent, r.words, r.key = parent, words, key
        r.by[s] = (r.by[s] or 0) + 1
        tell_rows()
        return id
    end)
    local function row_gone(r)
        R.rows[r.id] = nil
        vm.newlabel(r.words, nil)
        tell_rows()
    end
    rawset(map, "row_remove", function(id)
        if type(id) ~= "number" then
            error("number expected", 2)
        end
        if not whole(id) or id == 0 then
            return bad()
        end
        local r = R.rows[id]
        if not r or not r.by[s] then
            return false, "not_found"
        end
        if r.by[s] == 1 and inside(id) then
            return bad()
        end
        r.by[s] -= 1
        if r.by[s] == 0 then
            row_gone(r)
        end
        return true
    end)
    W.each(function() -- say once what came of it
        if next(R.rows) == nil or R.at == api.clock() then
            return
        end
        R.at = api.clock()
        local on, made, shown, laid, failed, why = vm.mrows()
        if on == 1 and not R.on then
            R.on = true
            api.say(s, "rows for the map: ready, they show the next time the map opens")
        end
        if made > (R.made or 0) then
            R.made = made
            api.say(
                s,
                string.format(
                    "rows for the map: put in %d times, shown on the right %d times, laid out %d times",
                    made,
                    shown,
                    laid
                )
            )
        end
        if failed > (R.failed or 0) then
            R.failed = failed * 2
            api.say(s, "rows for the map: something was left alone: " .. tostring(why))
        end
    end)
    vise.on_unload(function()
        for _, sub in { true, false } do
            for _, r in table.clone(R.rows) do
                if r.by[s] and (r.parent ~= 0) == sub then
                    r.by[s] = nil
                    if next(r.by) == nil and not inside(r.id) then
                        row_gone(r)
                    end
                end
            end
        end
        for id, e in M.styles do
            if e.s == s then
                M.styles[id] = nil
            end
        end
        for k in table.clone(T) do
            give_back(k)
        end
        for stock, x in table.clone(P.swaps) do
            if x.s == s then
                put_back(stock)
            end
        end
        for key, e in table.clone(P.held) do
            if e[s] then
                let_go(key)
            end
        end
    end)
end
