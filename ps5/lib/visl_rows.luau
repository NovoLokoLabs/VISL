-- VISL: rows of mods in the list of the pause menu (API and rules of VISE v1.2.0 by letilav0, MIT). Loaded by visl_world. The work is done in src/pause.h.
-- Four at most, all mods together. The accept button opens a page with the row's words and a Back button; VISE has no call-back for these rows either.
return function(s, vise, api, paint, W)
    local vm, hub = api.vm, W.hub
    local P = hub.pause_rows
    if not P then
        P = { list = {}, next = 1 }
        hub.pause_rows = P
    end
    local function tell() -- slot 0 to 3 keeps its label; the order is the one of adding
        local t = {}
        for _, e in P.list do
            table.insert(t, e.id)
            table.insert(t, e.slot + (if e.pass == 2 then 32 elseif e.pass then 16 else 0))
        end
        return vm.prows(t)
    end
    local function words(e, on)
        vm.newlabel(vise.joaat("visl_row_" .. e.slot + 1), if on then e.label else nil)
    end
    local function drop(e)
        table.remove(P.list, table.find(P.list, e))
        words(e, false)
        tell()
    end
    rawset(vise.gameui.pause, "row_add", function(label)
        if type(label) ~= "string" then
            error("string expected", 2)
        end
        if label == "" or #label > 255 or string.find(label, "%c") or not utf8.len(label) then
            return false, "invalid_arg"
        end
        if vm.prows() == 2 then
            return false, "not_supported"
        end
        local used = {}
        for _, e in P.list do
            if e.label == label then
                return false, "invalid_arg"
            end
            used[e.slot] = true
        end
        if #P.list >= 4 then
            return false, "out_of_memory"
        end
        local e = { id = P.next, slot = 0, label = label, by = s }
        while used[e.slot] do
            e.slot += 1
        end
        if
            not vm.newlabel(vise.joaat("visl_row_back"), "Back")
            or not vm.newlabel(vise.joaat("visl_row_" .. e.slot + 1), label)
        then
            return false, "unavailable"
        end
        P.next += 1
        table.insert(P.list, e)
        tell()
        return e.id
    end)
    rawset(vise.gameui.pause, "row_remove", function(id)
        if type(id) ~= "number" then
            error("number expected", 2)
        end
        if id == 0 then
            return false, "invalid_arg"
        end
        for _, e in P.list do
            if e.id == id and e.by == s then
                drop(e)
                return true
            end
        end
        return false, "not_found"
    end)
    function P.pass(id, on) -- ViceHook: a press does what the copied row (Settings) does, no page; 2: it closes the pause menu
        for _, e in P.list do
            if e.id == id then
                e.pass = on
                tell()
                return true
            end
        end
        return false
    end
    local WHY = {
        [1] = "no row before the hidden part",
        [2] = "a row is bigger than expected",
        [3] = "the words of the last row were not found",
    }
    local MISS = {
        "ours are not on that screen",
        "ours is there without the light",
        "the light is on the whole list",
        "two rows have the light",
        "too many parts",
    }
    W.each(function() -- say once what came of it
        if #P.list == 0 or P.at == api.clock() then
            return
        end
        P.at = api.clock()
        local on, made, near, why, room, open, _, lost, miss = vm.prows()
        if on == 1 and not P.on then
            P.on = true
            api.say(s, "rows for the pause menu: ready, they show the next time it opens")
        end
        if made > 0 and not P.made then
            P.made = true
            api.say(s, "rows for the pause menu: the game has made them")
        end
        if near > (P.near or 0) then
            P.near = near + 100
            api.say(s, "rows for the pause menu: a list looked like it, but was left alone: " .. (WHY[why] or "?"))
        end
        if room > 0 and not P.room then
            P.room = true
            api.say(s, "rows for the pause menu: no memory")
        end
        if lost ~= (P.lost or 0) and (P.told or 0) < 6 then
            P.told = (P.told or 0) + 1
            api.say(s, "rows for the pause menu: a press for another row: " .. (MISS[miss] or "?"))
        end
        P.lost = lost
        if open > 0 and not P.open then
            P.open = true
            api.say(s, "rows for the pause menu: a page was opened")
        end
    end)
    vise.on_unload(function()
        for _, e in table.clone(P.list) do
            if e.by == s then
                drop(e)
            end
        end
    end)
end
