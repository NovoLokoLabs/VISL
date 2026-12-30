-- VISL: the story's list of missions, what is active now, what is inside the game's scripts: looking only (API of VISE v1.2.0 by letilav0, MIT; story layout after ViceHook, MIT). Loaded by visl_world.
return function(s, vise, api, paint, W)
    local vm, own, hub, base, try, once = api.vm, W.own, W.hub, api.vm.base, W.try, W.once
    local u32, u64 = W.u32, W.u64
    local story = vise.story
    local function whole(v, max)
        return type(v) == "number" and v >= 0 and v <= (max or 0xFFFFFFFF) and v == math.floor(v)
    end
    local function u16(a)
        local b = vm.read(a, 2)
        return if b then buffer.readu16(b, 0) else nil
    end
    local LIST = [==[
5C26B547s11|int_cred|Prologue
92396B93s11|int_prolo|Prologue
8584206Es11|int_chase|Gone Fishing
CA9FE4B1h11||
CB438CFAh10||
C52336CAh10||Bring Out the Chimp
941FF956t10||Gear Up
420D4E5Fh10||
2E52C93Fh10||VC Oceanarium
390EC5B1h10||
0B8F732Bh11||The Final Flush
1F918674t10||Just a Scratch
D4C46B13t10||Just a Scratch
AA6777D0c10|com_kbos_shop|Lab Fees
6D00A899t10||
5C2DDF0Ah10|csc_eco_whale|
BCDC8945c11||
24291CCBc11||
80117A7Fc11||
A2C3E9CEh10||Bring Out the Chimp
9D6E8379t10||Gear Up
F4297B22h11||The Final Flush
D0BB271Eh10||The Chimpathon
5CC06D4Bh11||The Final Flush
9966545Ch11||The Final Flush
8E2C223Fh11||The Final Flush
BE16EF50c10|com_kbos_colat|Unwanted Attention
3A0F4AB6c10||Pipework
8D1D5CB9c10|com_kbos_radr|Hey Arnold!
CF59487Dh10|csc_trh_chart|Island Dreams
435658D4h10|csc_trh_rival|Treasure Hunter - Rivals
2BDCBCCFs10|com_sfh_mvfn|Feng Shui
3DBD93B8t10||Flowers For a Lady
491D8680c11||If the Clothes Fit
CCD62768t10||Keepsake
80685507t10||Pick Up Groceries
D04CA003t10||Go Home and Sleep
76020812s11||Coming Home
82F71C77s10||Coming Home
572D8934h11||
01928BEEh11||Skunk Apeology 101
9F49ABFBh11||
6F22C05Dh11||
81774A5Ah11||
5C799F59h11||
C981B3A2h11||Advanced Skunk Apeonomics
B8997E7Bh11||
0BD0775Ah11||
04EA5AB7h11||Skunk Apeology 101
85B7DED5h11||
01A90CF1h11||Aerial Application
D67687FCh11||Aerial Application
D9181F44h11||Aerial Application
C0742DE7h11|css_mmgmp|Skunk Apeology 101
BD0A420Bh11||
9F7E7AD5h11||Skunk Apeology 101
FCC153D8h11||Advanced Skunk Apeonomics
D4D493BCh11||Skunk Apeology 101
F113EA2Eh11||Skunk Apeology 101
72D5EF60h11||
AA31EBACh11||Retest Freddie's Defenses
286E9662s10|int_bank|Buck Me
B3D95257h10|csc_srs_ropes|Bumper to Bumper
B0A38666h11||
3B1E5B12h11|css_farmtr|Buddy...?
85E346AFh11||
018E507Bc10||Down to Earth
5CABCFC1h11||Jutting Cliff Meditation
7050A4E9h11||Lucia Tutorial Meditation
5E66F85Ah11||Red Rocks Meditation
423031CCh11||Seaside Meditation
D88DF72Ah11||Smooth Sand Meditation
E9AE2E0Bh11||Swamp Meditation
2A4822B9h11||Water Wheel Meditation
4AAAE4B5h11||Waterfall Meditation
A54D9AF2h11||Worn Stone Meditation
EA7EAE22s10|int_plnsh|Clear Skies
9958F01Ac11|com_sfh_fltpk|Building a Life
CD5BE500s10|bil_fun|Day Release
8A13EAEBs10|int_air|Swamped
C0247E09c10|com_kbos_clean|Don Gone
25012A4Ds10|ho_par_keyco|Recalibration
57992DCCs10||Tourist Trap
C86B8CD3s10||Tourist Trap
9FD70CADs11|bil_house|Home Sweet Home
553AED00s11|bil_wheel|Discharge Time
A03CE927s21|mtl_wake|What's in the Bag?
C6BB4257t20||
9B64B0C9t20||
6F40F559t20||
D1A409AFt20||
65BFF777c21||Overnight Charges
8B4CA7DEc21||Overnight Charges
2ED28E2Ct20||Just Moved In
4D0DD718s20|mtl_ambul|Ambulance Chaser
33EE17F7s20|mtl_drive|Girls' Trip
898411BCs20||Play Nurse
8C9868E8s20||Play Nurse
E825169Cs20||
2485051Ds20|mtl_pain|Slam Dunk
5B56FAC9t20||Behind on Payments
C32DF869t20||Behind on Payments
0EA3EE18t20||Behind on Payments
2292A831t20||Behind on Payments
2C0933CEs20|mtl_mont|Breakfast Run
A0E1218Es21|ho_par_frint|Coffee Break
E329558Eh21||
03BCA411h20||
A99F1F88h20||Dodo, Rise!
55527DFAh21||
BC294FC0h21||Missing Person
A2B2F7F5h20||Twin Flames
34FB193Bh21||Lucia Tutorial Meditation 02
577749AFh21|css_ufoara|Non-Disclosure Agreement
CDCA69F0s20|mtl_mud|Thrillbillies
66672A36h21||Veteran Hunted
0F9674A9h20||Twin Flames
5816F4A6h20||Dodo, Rise!
E6C723EBh20||Dodo, Rise!
A82AAEF8h20||Dodo, Rise!
C90CB045h20||Twin Flames
73087E8Fh20|csc_srs_bybst|Brother to Brother
8B6D9DB7t20||Collect your Dominator Buggy
AB2090A3h20|csc_drt_cnvy|Twist Wrist, Smash, Grab
C10AE38Ah21||Pick Up the Transgressor
A038AC1Dh21||Pick Up the Kit Car
AB30BA86h21||Pick Up the Mamba GT
51B9CEB4h21||Pick Up the Riata
BC739A75h21||Pick Up the Deviant
3580E071h21||Meditation Outro
AF9FDBBEs20|mtl_cont|Afternoon Delight
54204C4Ds20||Checking Out
CFF805D4s20||Checking Out
ED45730Fs21|clb_meet|Welcome to Vice City
B928CB97t30||Collect your '55 Vapid Stanier
40023181h30||The Unknown Stuntman
5B4288FAh30||Trial by Tire
9E85318Eh30||Trial by Tire
B2150F00s30|clb_deal|Dealer's Choice
767AF876h31||
4A8A2D73h31||
D4A3EF99h31||
F1306EC9h31||
64E2D10Eh31||SAY YES TO YIELD
6ABA5177h31||
9D391944h31||
B4C0596Eh31||
6B46D728h31||
24069D6Fh30||Quit Your Job, Sell Your House
04D74313h31||SAY YES TO YIELD
BF972A57h30||Quit Your Job, Sell Your House
7D0D6AAEh30||AudaCity Stunts: Downtown
9CE73934h30||AudaCity Stunts: VCIA
353F29E8h30|csc_stu_plane|Catching a Whale
85CECCC6h30|csc_stu_party|The AudaCity
1654C7A8s30||Dubious Provenance
ACFD0B83s31||Dubious Provenance
7F06C74Cs30||Dubious Provenance
9A2D377Cs30||Dubious Provenance
18F3B1E4s30|ant_srch|Dubious Provenance
79A9F8C7s31|ant_give|Dubious Provenance
C0EEA94Ft30||Explore Capri Together
DDE63EAEs30|ant_chase|Dubious Provenance
6BECA975h30|csc_mom_flip|Mami Knows Best
3F7D2082c30|com_cbo_cbint|Boobie Time
D0D962A8c31|com_deal_intr|Tyrone
2AEA11A4s30|rob_veh|Meet the Heders
2E9AD343h30||Climbing the Cellerichain
9006DDC1h30||Climbing the Cellerichain
1E937D02h30||Climbing the Cellerichain
FD33344Dh30|csc_trh_plane|Maritime Disputes
02D89377h30||Climbing the Cellerichain
CCCDF502h30||Climbing the Cellerichain
FE30D3AAh30||Climbing the Cellerichain
3F16B037h30|csc_mlm_initi|PEACH!
8A571D20h30||Read the Label
B97E0D5Fh30|csc_mlm_wrhs|Puff Puff Pass
DC43C745c31||Here, Kitty Kitty
2A54BD24c30||Car Service
93812CA8t30||Collect your Venturas BLVD Elegy
10BB0C98s30|rob_drive|First Impressions
B093FCCDt30||
180036EAs30|clb_scuff|Top Billing
6DA1950Fs30||Crosstown Traffic
C3253109s30||Crosstown Traffic
85AD5E13s30|rob_bank|Credit Check
3778FCBEh30|csc_drt_mall|Mall Rats
C9C24DE2h31|csc_drt_prep|The Impaler
48AEC03Ah30|csc_drt_final|Hometown Heroes
6E99A861s30|bil_red|Caught Slipping
3CF5D21Bs30|clb_steal|Ride or Die
C7C740D8s30|ban_setup|Sinfrontera National Bank
FA81A355s31|ban_rescu|Security Expert
8E675A9Fs30|ban_explo|Company Property
8A7DD197s30|ban_safe|Safe Word
3C2471D2t30||
685239C0s30|ban_carte|The Missing Link
1541778Fs30|clb_video|Cooties
C8DC351Ch31||Pick Up Shayna
A3D087E0c31||The Last Mile: Backseat Pilot
4AAD5602c31||The Last Mile: Stormy Weather
3F58776Fc31||
0EFCBAEFc31||The Last Mile: Over and Out
1C44A526h30|csc_mom_msevn|South Leonida Real Estate
85EB6AB9s30|ban_pkbmb|Hidden Charges
AAAC9F8As30|clb_tower|Bricked Up
B90DD244s30|ban_final|The Cartel Heist
E095F276s31||Ocean Beach
14145070s30|mny_hotel|Ocean Beach
F43E37C2s41|sfh_taxi|Another Life
9737FFD0h41||
D57E1F9Ah41||Tip Line Photo
A1B3E551h41||
3515AEE3h40|csc_dig_data|Lawyer Up
9545B768s40|air_tail|Heavy Lifting
92B06BCDc40||Bad Driver!
E762D7FAt40||It's a Date!
5B2FAC83s40|mny_car|Company Cars
A898E844s40|mny_party|Party Hard
D897FCC6s40|clb_heli|Photo/Shoot
FDB3F3ECs41||
1EC7958Dc40|com_show_trailer|Delivery Day
556D6294t40||Dre'Quan's Gift
DCF93FD1t40||
F4E396F2s40|air_train|Making Gainz
8B6C9445t40||Risen From the Ashes
86241177c41|com_up_bbwor|Blood Sweat and Gear
C4006BEDs40|clb_promo|Watch It
20AEA9DCs40|air_scope|Too Much Baggage
F6CC073Bs40|mny_escrt|Adventures in Babysitting
6F6B1A5Ds40||Child's Play
877CB7ACs40|air_bus|Amateur Hour
AFDA6AF7s40|air_beach|Cash Injections
E6700EEAs40|clb_evi|Fresh Evidence
A6757BD6s40|air_gang|Dirty Work
7D77DE74s40|mny_kidnp|Child's Play
53771CA4s40|mny_kidnp|Child's Play
BAC3B1A5s40|air_truck|Power Play
1FDF224Fs40|air_drone|Close Surveillance
427A4991s40|air_hack|Delivery Method
23DCA5C3s40|air_recru|Team Building
D9573744s40||Fully Catered
8DBD397Bs40||Fully Catered
BF3459D5s40||Fully Catered
E187592Cs40|clb_party|Headliners
10FFCE8Ds40||VCIA Takedown
D734A81Ds40||VCIA Takedown
905FCFFCs40|rob_death|Sunset
D56CD134s41|bil_confr|Starting From Zero
5D9F71F5s51|coa_helis|Bird in the Hand
12D68F90s51|bil_boss|Taking Liberties
D737BF42s50|bil_preg|VC Baby
531D79BBs50|coa_dog|Doggie Bag
2D95FB88s51|coa_ship|Operation Savage Glory
807C964Bs51|coa_raid|Operation Savage Glory
1E722157h51||
81D9FD4Ch51||
A03CAEC5s50|bil_law|Honest Abe
F729F426s50|bil_preci|Protective Custody
35697AD2s51||The End of the Road
79791CD0s51||The End of the Road
0057BCB7s51||The End of the Road
5CBA76FAs51||The End of the Road
69F1DEC8s51||The End of the Road
90F3F919s51||The End of the Road
9897C896s51||The End of the Road
]==]
    local KIND = { s = "Story", c = "Contact", h = "Character", t = "Task" }
    rawset(story, "list_missions", function()
        local r = {}
        for node, kind, chapter, own_start, id, title in
            string.gmatch(LIST, "(%x%x%x%x%x%x%x%x)(%l)(%d)(%d)|([^|\n]*)|([^\n]*)")
        do
            table.insert(
                r,
                {
                    node = tonumber(node, 16),
                    title = if title ~= "" then title else nil,
                    id = if id ~= "" then id else nil,
                    category = KIND[kind],
                    chapter = tonumber(chapter),
                    self_start = own_start == "1",
                }
            )
        end
        return r
    end)

    -- the scripts the game has loaded ------------------------------------------------------------------------------------------------------------------------
    local function sound(p, h)
        return p ~= nil and p ~= 0 and p % 8 == 0 and vm.read(p, 0x150) ~= nil and u32(p + 0x10) == h
    end
    -- the game's name table of script programs, as its own "start a script" reads it (0x6E2D1B0): number -> slot -> program. 0xC56BD00 is something else: the packages they came in
    local function program(h)
        local n, buckets, rows = u32(base + 0xD82F5A8), u64(base + 0xD82F5A0), u64(base + 0xD82F590)
        local size, pool = u32(base + 0xD82F558), u64(base + 0xD82F550)
        if
            not n
            or n == 0
            or n > 65536
            or not buckets
            or not rows
            or not pool
            or not size
            or size < 8
            or size > 4096
        then
            return nil
        end
        local i = u32(buckets + h % n * 4)
        for _ = 1, 512 do
            if not i or i == 0xFFFFFFFF then
                return nil
            end
            local r = vm.read(rows + i * 12, 12)
            if not r then
                return nil
            end
            if buffer.readu32(r, 0) == h then
                local slot = bit32.band(buffer.readu32(r, 4), 0x3FFFFF)
                local p = if slot ~= 0x3FFFFF then u64(pool + slot * size) else nil
                return if sound(p, h) then p else nil
            end
            i = buffer.readu32(r, 8)
        end
        return nil
    end
    local function name(v)
        if type(v) == "number" then
            return if whole(v) and v > 0 then v else nil
        end
        if type(v) ~= "string" or v == "" then
            return nil
        end
        local d = string.match(v, "^0[xX](%x+)$")
        if d then
            local n = if #d <= 16 then tonumber(d, 16) else nil
            return if n and n > 0 and n <= 0xFFFFFFFF then n else nil
        end
        return vise.joaat(v)
    end
    rawset(story, "inspect_script", function(v)
        local h = name(v)
        if not h then
            return nil, "expected a script name or hash"
        end
        local r =
            { loaded = false, hash = h, entry_count = 0, first_hash = 0, first_pc = 0, first_argc = 0, entries = {} }
        local p = program(h)
        local n, at = if p then u32(p + 0xC8) else nil, if p then u64(p + 0x100) else nil
        local b = if n and n > 0 and n <= 4096 and at then vm.read(at, n * 12) else nil
        if not n or n > 4096 or (n > 0 and not b) then
            return r
        end
        r.loaded, r.entry_count = true, n
        for i = 0, n - 1 do
            r.entries[i + 1] = {
                hash = buffer.readu32(b, i * 12),
                pc = buffer.readu32(b, i * 12 + 4),
                argc = buffer.readu32(b, i * 12 + 8),
            }
        end
        if n > 0 then
            local e = r.entries[1]
            r.first_hash, r.first_pc, r.first_argc = e.hash, e.pc, e.argc
        end
        return r
    end)
    rawset(
        story,
        "script_code",
        function(v, pc, n) -- a piece of a loaded script's code, as hex (looking only) | nil, how long its code is
            local p = program(name(v) or 0)
            local size, at = if p then u32(p + 0xF8) else nil, if p then u64(p + 0xE8) else nil
            if not size or not at or at == 0 or not whole(pc) or not whole(n, 256) or n < 1 or pc + n > size then
                return nil, size
            end
            local b = vm.read(at + pc, n)
            return if b
                then (string.gsub(buffer.tostring(b), ".", function(c)
                    return string.format("%02X", string.byte(c))
                end))
                else nil,
                size
        end
    )
    local function imports(p) -- the scripts it uses: { program, hash, first, last }
        local n, at = u32(p + 0x144), u64(p + 0x148)
        local b = if n and n > 0 and n <= 512 and at then vm.read(at, n * 24) else nil
        local r = {}
        for i = 0, if b then n - 1 else -1 do
            table.insert(
                r,
                {
                    u64(at + i * 24),
                    buffer.readu32(b, i * 24 + 8),
                    buffer.readu32(b, i * 24 + 16),
                    buffer.readu32(b, i * 24 + 20),
                }
            )
        end
        return r
    end
    local function kind_at(p, i) -- one kind of thing the script defines | nil
        local list = u64(p + 0x30)
        local at = if list and list ~= 0 then list + i * 0x88 else nil
        local b = if at then vm.read(at, 0x88) else nil
        if not b or buffer.readu32(b, 0x1C) ~= i or u64(at + 0x50) ~= p then
            return nil
        end
        local flags = buffer.readu32(b, 0x6C)
        return {
            found = true,
            program_hash = u32(p + 0x10),
            type_hash = string.format("0x%08X%08X", buffer.readu32(b, 0x14), buffer.readu32(b, 0x10)),
            local_index = i,
            kind = buffer.readu32(b, 0x18),
            flags = flags,
            arg_kind = if bit32.btest(flags, 0x1C) then "value" else "reference",
            payload_size = buffer.readu16(b, 0x70),
            has_ctor = bit32.btest(flags, 0x4000),
        },
            at
    end
    local function kinds(p, visit)
        local n, sure = 200000, false
        for _, m in imports(p) do
            if m[1] == p and m[4] > m[3] then
                n, sure = math.min(m[4] - m[3], n), true
                break
            end
        end
        for i = 0, n - 1 do
            local k = kind_at(p, i)
            if k then
                if visit(k) then
                    return
                end
            elseif not sure and i > 0 then
                return
            end
        end
    end
    local NOTHING = {
        found = false,
        program_hash = 0,
        type_hash = "0x0000000000000000",
        local_index = 0,
        kind = 0,
        flags = 0,
        arg_kind = "reference",
        payload_size = 0,
        has_ctor = false,
    }
    rawset(story, "inspect_type", function(v, which)
        local h = name(v)
        if not h then
            return nil, "expected a script name or hash"
        end
        local want
        if type(which) == "string" then
            local d = string.match(which, "^0[xX](%x+)$")
            if d and #d <= 16 then
                want = "0x" .. string.rep("0", 16 - #d) .. string.upper(d)
            end
        elseif whole(which, 9007199254740991) then
            want = if which < 256 then which else string.format("0x%08X%08X", which // 4294967296, which % 4294967296)
        end
        if want == nil then
            return nil, "expected a type hash or index"
        end
        local p, r = program(h), nil
        if p and type(want) == "number" then
            r = kind_at(p, want)
        elseif p then
            kinds(p, function(k)
                if k.type_hash == want then
                    r = k
                    return true
                end
                return false
            end)
        end
        return r or table.clone(NOTHING)
    end)
    rawset(story, "list_script_types", function(v, limit)
        local h = name(v)
        if not h then
            return nil, "expected a script name or hash"
        end
        if limit == nil then
            limit = 256
        elseif not whole(limit, 256) then
            return nil, "limit must be an integer 0..256"
        end
        local p, r = program(h), {}
        if p and limit > 0 then
            kinds(p, function(k)
                table.insert(r, k)
                return #r >= limit
            end)
        end
        return r
    end)

    -- starting a script the game has loaded, with what it wants to be told -----------------------------------------------------------------------------------
    local L = hub.launch
    if not L then
        L = { id = 0, rows = {} }
        hub.launch = L
    end
    local mine = 0
    local function choose(h, o, size) -- -> why not | nil, entry hash, the kind
        local p, r = program(h), story.inspect_script(h)
        if not p or not r.loaded then
            return "not_loaded"
        end
        local e
        for _, x in r.entries do
            if o.entry_hash == nil or x.hash == o.entry_hash then
                e = x
                break
            end
        end
        if not e then
            return "no_entry"
        end
        local k
        if o.type_index ~= nil or o.type_hash ~= nil then
            if o.type_index ~= nil and o.type_hash ~= nil then
                return "invalid_type"
            end
            if o.type_index ~= nil then
                k = kind_at(p, o.type_index)
            else
                kinds(p, function(x)
                    if x.type_hash == o.type_hash then
                        k = x
                        return true
                    end
                    return false
                end)
            end
            if not k or k.type_hash == NOTHING.type_hash then
                return "invalid_type"
            end
        end
        if e.argc == 0 then
            if k then
                return "invalid_type"
            end
            return if size > 0 then "size_mismatch" else nil, e.hash
        end
        if not k then
            return "need_descriptor"
        end
        if e.argc ~= 1 or k.flags >= 0x80000000 then
            return "invalid_type"
        end
        if size > k.payload_size or (k.arg_kind == "value" and size ~= k.payload_size) then
            return "size_mismatch"
        end
        if k.arg_kind ~= "value" then
            once("scripts that want an object (not plain values) cannot be started on the PS5 yet")
            return "unavailable"
        end
        return nil, e.hash, k
    end
    rawset(story, "launch_with_args", function(v, payload, o)
        local h = name(v)
        if not h then
            return nil, "expected a script name or hash"
        end
        local s_ = payload
        if type(s_) == "table" then
            local r = {}
            for i, x in ipairs(s_) do
                if not whole(x, 255) then
                    return nil, "payload must be a byte string or array of 0..255"
                end
                r[i] = string.char(x)
            end
            if #r ~= #s_ then
                return nil, "payload must be a byte string or array of 0..255"
            end
            s_ = table.concat(r)
        end
        if s_ == nil then
            s_ = ""
        end
        if type(s_) ~= "string" or #s_ > 65535 then
            return nil, "payload must be a byte string or array of 0..255"
        end
        if o ~= nil and type(o) ~= "table" then
            return nil, "expected launch options"
        end
        o = table.clone(o or {})
        for _, f in { "entry_hash", "stage_hash", "type_index" } do
            if o[f] ~= nil and not whole(o[f]) then
                return nil, "expected launch options"
            end
        end
        if o.type_hash ~= nil then
            local w = o.type_hash
            local d = if type(w) == "string" then string.match(w, "^0[xX](%x+)$") else nil
            if d and #d <= 16 then
                o.type_hash = "0x" .. string.rep("0", 16 - #d) .. string.upper(d)
            elseif whole(w, 9007199254740991) then
                o.type_hash = string.format("0x%08X%08X", w // 4294967296, w % 4294967296)
            else
                return nil, "expected launch options"
            end
        end
        if L.next then
            return nil, "busy"
        end
        local why, entry = choose(h, o, #s_)
        if why then
            return nil, why
        end
        L.id += 1
        mine = L.id
        L.rows[L.id % 16] = { id = L.id, state = "queued", thread = 0 }
        L.next = { h = h, entry = entry, bytes = s_, o = o, row = L.rows[L.id % 16], frame = vm.ticks() }
        return L.id, "queued"
    end)
    W.each(function()
        local q = L.next
        if not q or q.frame == vm.ticks() then
            return
        end
        L.next = nil
        local why, entry = choose(q.h, q.o, #q.bytes) -- looked up afresh: the script may be gone by now
        if why then
            q.row.state = why
            return
        end
        local b
        if #q.bytes > 0 then
            b = buffer.create((#q.bytes + 7) // 8 * 8)
            buffer.writestring(b, 0, q.bytes)
        end
        local thread = vm.launch(q.h, entry, b)
        if thread == 0 then
            q.row.state = "start_failed"
            return
        end
        q.row.thread = thread
        local good = true
        if not q.o.skip_guid then
            good =
                try("SCRIPT::_SET_PROGRAM_GUID_FOR_THREAD", "u32,u32,u32,u32->", thread, q.h, q.o.stage_hash or 0, q.h)
        end
        if good and not q.o.skip_unpause then
            good = try("SCRIPT::_SETUP_SCRIPT_THREAD_GUID_ACTIVE", "u32,u32->", thread, 0)
        end
        q.row.state = if good then "started" else "setup_failed"
    end)
    rawset(story, "launch_script_status", function(id)
        if id ~= nil and type(id) ~= "number" then
            error("number expected", 2)
        end
        if id ~= nil and not whole(id) then
            return nil, "expected a uint32 request id"
        end
        id = id or mine
        local r = L.rows[id % 16]
        if id == 0 then
            return { result = "idle", thread_id = 0, request_id = 0 }
        end
        if not r or r.id ~= id then
            return { result = "expired", thread_id = 0, request_id = id }
        end
        return { result = r.state, thread_id = r.thread, request_id = id }
    end)

    -- what of the story is active: the game's story controller, found by its kind in the scripts' own memory (a piece each frame), then followed ----------------
    local F = hub.flow
    if not F then
        F = { nodes = {}, on = false, at = -10000, want = false, ready = false }
        hub.flow = F
    end
    local SHARED, STORY = 0x08D17348, 0x17CA1D94
    local function head(o)
        local b = if o and o ~= 0 and o % 8 == 0 then vm.read(o, 8) else nil
        return if b then buffer.readu32(b, 0) + buffer.readu32(b, 4) % 16777216 * 4294967296 else nil
    end
    local function controller(o) -- -> runner, context
        local T = F.types
        if head(o) ~= T.controller or head(u64(o + 8)) ~= T.api or head(u64(o + 32)) ~= T.store then
            return nil
        end
        local run = u64(o + 16)
        if head(run) ~= T.runner then
            return nil
        end
        local c = u64(run + 8)
        if head(c) ~= T.context or head(u64(c + 0x10)) ~= T.provider then
            return nil
        end
        return run, c
    end
    local function nodes(d) -- the keys of a script's dictionary
        local b = if d and d ~= 0 then vm.read(d, 0x30) else nil
        local t = head(d)
        if not b or not t or u32(t + 0x34) ~= 0x8000004A then
            return nil
        end
        local n, key, e = buffer.readu32(b, 0x18), buffer.readu8(b, 0x29), u64(d + 0x10)
        if n > 4096 then
            return nil
        end
        local r = {}
        if n == 0 then
            return r
        end
        local row = if e then u32(e + 0x10) else nil
        if not row or key < 8 or key + 4 > row or row > 64 then
            return nil
        end
        for i = 0, n - 1 do
            local q = vm.read(e + 0x28 + i * row, row)
            if not q then
                return nil
            end
            if buffer.readi32(q, 0) >= 0 then
                local v = buffer.readu32(q, key)
                if v ~= 0 then
                    table.insert(r, v)
                end
            end
        end
        return r
    end
    local function look(o)
        local run, c = controller(o)
        if not run then
            return false
        end
        local r = nodes(u64(c + 0x18))
        if r then
            F.nodes = r
        end
        local on = vm.read(run + 0x20, 1)
        F.on, F.ready, F.at, F.want = on ~= nil and buffer.readu8(on, 0) ~= 0, true, api.clock(), false
        return true
    end
    local function begin()
        local a, b = program(SHARED), program(STORY)
        if not a or not b then
            return false
        end
        local T, bad = {}, false
        for k, i in { controller = 17881, runner = 15749, api = 3830, context = 19552, provider = 14843 } do
            local _, at = kind_at(a, i)
            T[k] = at
            bad = bad or not at
        end
        local _, at = kind_at(b, 3869)
        T.store = at
        if bad or not at then
            return false
        end
        F.types, F.scan, F.best = T, { heap = 0, at = 0 }, nil
        return true
    end
    W.each(function()
        if not F.want or F.frame == vm.ticks() then
            return
        end
        F.frame = vm.ticks()
        if not F.scan then
            if api.clock() < (F.wait or 0) then
                return
            end
            if F.types and F.controller and look(F.controller) then
                return
            end
            if not begin() then
                F.nodes, F.on, F.want, F.at = {}, false, false, api.clock()
            end
            return
        end
        local list, next_ = vm.scan(F.types.controller, F.scan.heap, F.scan.at)
        for _, o in list or {} do
            local run, c = controller(o)
            if run then
                local on, n =
                    buffer.readu8(vm.read(run + 0x20, 1) or buffer.create(1), 0) ~= 0, #(nodes(u64(c + 0x18)) or {})
                local e = F.best
                if not e or (on and not e.on) or (on == e.on and n > e.n) then
                    F.best = { o = o, on = on, n = n }
                end
            end
        end
        if next_ then
            F.scan.at = next_
        elseif F.scan.heap == 0 then
            F.scan = { heap = 1, at = 0 }
        else
            F.scan = nil
            F.controller = F.best and F.best.o
            if not F.controller or not look(F.controller) then
                F.nodes, F.on, F.want, F.at, F.wait = {}, false, false, api.clock(), api.clock() + 5000
            end
        end
    end)
    local function fresh()
        if api.clock() - F.at > 1000 then
            F.want = true
        end
    end
    own["VISE::_FLOW_REFRESH"] = function()
        F.want = true
        return true
    end
    own["VISE::_FLOW_IS_RUNNING"] = function()
        fresh()
        return F.on
    end
    own["VISE::_FLOW_ACTIVE_COUNT"] = function()
        fresh()
        return #F.nodes
    end
    own["VISE::_FLOW_ACTIVE_NODE"] = function(_, i)
        return if whole(i) then F.nodes[i + 1] or 0 else 0
    end

    -- jump to a place of the story, give an active node its result: after VISE's story_flow.cpp. The work is done on the visit of the story's own script (vm.visit), with the
    -- functions of the game's scripts (vm.engine). On; off with its word in /data/visl/off.txt (vm.may(2)).
    local J = hub.jump
    if not J then
        J = { status = "idle", node = 0, cool = -100000 }
        hub.jump = J
    end
    local TEAR, CODES = 30000, { [1316] = 0, [2293] = 1, [537] = 2, [1430] = 3, [4424] = 4 }
    local function byte(a)
        local b = vm.read(a, 1)
        return if b then buffer.readu8(b, 0) else nil
    end
    local function ends(status, why)
        if why then
            vise.log("story: " .. why)
        end
        if J.op == "halt" or J.op == "go" then
            J.done, status = status == "completed", J.status
        end -- stopping the story is no jump
        J.status, J.op, J.scan, J.at_work = status, nil, nil, nil
        if status == "completed" and J.done == nil then
            J.cool = api.clock() + TEAR
        end
        if not J.hold then
            vm.visit(nil)
        end -- a held object is let go on the next visit
    end
    local function run(p, at, args)
        local r = vm.engine(0, p, at, args)
        if not r then
            J.broken = r == false
            error(
                if r == false
                    then "a function of the game's script did not come to its end"
                    else "the game's script lacks a function",
                0
            )
        end
        return r
    end
    local function yes(cell)
        return cell % 256 ~= 0
    end
    local function has(d, node)
        return table.find(nodes(d) or {}, node) ~= nil
    end
    local function let_go()
        if J.hold then
            vm.engine(4, J.hold)
            J.hold = nil
        end
    end
    local function finds(kind)
        return J.found[kind] or {}
    end
    local function ready() -- the one story controller that runs -> controller, runner, context | nil, why, final
        local got, n = nil, 0
        for _, o in finds("controller") do
            local r, c = controller(o)
            if r then
                n += 1
                if byte(r + 0x20) ~= 0 then
                    if got and got[1] ~= o then
                        return nil, "more than one story is running", true
                    end
                    got = { o, r, c }
                end
            end
        end
        if n == 0 then
            return nil, "the story's controller was not found"
        end
        if not got then
            return nil, "the story stands still (a mission runs, or it was stopped)", true
        end
        return got[1], got[2], got[3]
    end
    local function jump(shared, coll)
        local set_kind
        do
            local k, at = kind_at(coll, 8699)
            if k and k.type_hash == "0xCA428A12394DDACC" then
                set_kind = at
            end
        end
        if not set_kind then
            return "the list the jump needs is not known"
        end
        local c, r, final = ready()
        if not c then
            if final then
                ends("blocked", r)
                return nil
            end
            return r
        end
        local store = false
        for _, o in finds("service") do
            local w = u64(o + 24)
            if byte(o + 68) == 0 and w and head(w) == J.kinds.content and (byte(w + 36) or 0) ~= 0 then
                store = true
            end
        end
        if not store then
            return "the story's contents are not loaded"
        end
        if byte(c + 56) ~= 0 then
            ends("blocked", "another jump is on its way")
            return nil
        end
        -- VISE stops when the scripts' memory was tidied up in between; here the game's own strong handles keep the objects and tell where they are
        local hs = vm.engine(2, vm.engine(1, set_kind))
        J.hold = vm.engine(2, c)
        local hc = 0
        local function where(h)
            local o = vm.engine(3, h)
            if not o or o == 0 then
                error("an object of the jump is gone", 0)
            end
            return o
        end
        local ok, why = pcall(function()
            if hs == 0 or J.hold == 0 then
                error("no room for the jump", 0)
            end
            hc = vm.engine(2, run(coll, 0x3426C, {}))
            local set, cmp = where(hs), where(hc)
            if head(set) ~= set_kind then
                error("the list for the jump is not right", 0)
            end
            local b = buffer.create(8)
            local function put(at, lo, hi)
                buffer.writeu32(b, 0, lo)
                buffer.writeu32(b, 4, hi)
                if not vm.poke(at, b) then
                    error("the list for the jump cannot be written", 0)
                end
            end
            put(set + 8, 0, 0)
            put(set + 16, 0xFFFFFFFF, 0)
            put(set + 24, cmp % 4294967296, cmp // 4294967296)
            if not yes(run(coll, 0x1EFC10, { set, J.node })) then
                error("the place was not taken into the list", 0)
            end
            run(shared, 0x38B3B8, { where(J.hold) }) -- the story stops
            J.stopped = true
            if yes(run(shared, 0x38B3ED, { where(J.hold) })) then
                error("the story did not stop", 0)
            end
            local task = run(shared, 0x7BC90E, { where(J.hold), where(hs), 30, 0, 1 })
            if task == 0 then
                error("the game refused the jump", 0)
            end
        end)
        if hs ~= 0 then
            vm.engine(4, hs)
        end
        if hc ~= 0 then
            vm.engine(4, hc)
        end
        if not ok then
            if J.stopped and not J.broken then
                pcall(run, shared, 0x38B381, { vm.engine(3, J.hold) })
            end -- the story goes on
            J.stopped = nil
            let_go()
            ends(if J.broken then "faulted" else "blocked", tostring(why))
            return nil
        end
        J.stopped, J.status, J.scan, J.began, J.till = nil, "running", nil, api.clock(), api.clock() + 300000
        J.busy = byte(vm.engine(3, J.hold) + 56) ~= 0
        vise.log(string.format("story: the jump to %08X was taken", J.node))
        return nil
    end
    local function follow(shared) -- a jump on its way
        local c = vm.engine(3, J.hold)
        local r, x = nil, nil
        if c and c ~= 0 then
            r, x = controller(c)
        end
        if not c or c == 0 or head(c) ~= F.types.controller then
            let_go()
            ends("unavailable", "the story's controller is gone")
            return
        end
        if byte(c + 56) ~= 0 then
            J.busy = true
            return
        end
        local on = yes(run(shared, 0x38B3ED, { c }))
        if not on then
            if not J.busy and api.clock() - J.began < 250 then
                return
            end
            run(shared, 0x38B381, { c })
            let_go()
            ends("blocked", "the story stood still after the jump; started again")
            return
        end
        local there = x ~= nil and (has(u64(x + 0x18), J.node) or has(u64(x + 0x20), J.node))
        let_go()
        F.want = true
        if there then
            ends("completed", string.format("the jump to %08X is done", J.node))
        else
            ends("blocked", "after the jump the place is not active")
        end
    end
    local function forget()
        if vm.engine(6, 0) == 1 then
            vm.engine(4, J.halted.h)
        end
        vm.engine(5, 0)
        J.halted = nil
    end
    local function set(shared, want) -- ViceHook's setFlowRunning: the game's own StopFlow / StartFlow; only a story that a mod stopped is started
        local got, n = nil, 0
        for _, o in finds("controller") do
            local r = controller(o)
            if r then
                n += 1
                if byte(r + 0x20) ~= 0 then
                    if got then
                        ends("blocked", "more than one story is running")
                        return nil
                    end
                    got = o
                end
            end
        end
        if n == 0 then
            return "the story's controller was not found"
        end
        if (got ~= nil) == want then
            if want and J.halted then
                forget()
            end
            ends("completed")
            return nil
        end
        if want and not (J.halted and vm.engine(6, 0) == 1) then
            if J.halted then
                forget()
            end
            ends("blocked", "the story was not stopped by a mod: it is not started")
            return nil
        end
        if not want and J.halted then
            forget()
        end
        local h = if want then J.halted.h else vm.engine(2, got)
        local c = if h ~= 0 then vm.engine(3, h) else nil
        if not c or c == 0 or not controller(c) then
            if want then
                forget()
            elseif h ~= 0 then
                vm.engine(4, h)
            end
            ends("unavailable", "the story's controller is gone")
            return nil
        end
        if byte(c + 56) ~= 0 then
            if not want then
                vm.engine(4, h)
            end
            ends("blocked", "a jump is on its way")
            return nil
        end
        if not want then
            J.halted = { h = h, by = J.by }
            vm.engine(5, h)
        end -- noted first: whatever comes now, it is put back
        run(shared, if want then 0x38B381 else 0x38B3B8, { c })
        local on = yes(run(shared, 0x38B3ED, { vm.engine(3, h) }))
        if on then
            forget()
        end
        F.on, F.at, F.want = on, api.clock(), true
        ends(
            if on == want then "completed" else "blocked",
            if on == want then (if on then "a mod let it go on" else "a mod stopped it") else "the game did not do it"
        )
        return nil
    end
    local function pass(shared, own_)
        local c, r, x = ready()
        if not c then
            if x then
                ends("blocked", r)
                return nil
            end
            return r
        end
        if byte(c + 56) ~= 0 then
            ends("blocked", "a jump is on its way")
            return nil
        end
        if not has(u64(x + 0x18), J.node) then
            ends("blocked", "the place is not active")
            return nil
        end
        local exec, n, all = nil, 0, finds("binder")
        if #all > 32 then
            ends("blocked", "too many binders")
            return nil
        end
        for _, o in all do
            if u64(o + 8) == r then
                local e = u64(o + 16)
                if e and head(e) == J.kinds.executor then
                    exec = e
                    n += 1
                end
            end
        end
        if n ~= 1 then
            ends("blocked", "expected one binder of the story, found " .. n)
            return nil
        end
        local d = u64(exec + 0x28)
        local b, t = if d and d ~= 0 then vm.read(d, 0x30) else nil, head(d)
        if not b or not t or u32(t + 0x34) ~= 0x8000004A then
            ends("blocked", "the story's list of tasks is not readable")
            return nil
        end
        local rows, count, key, val =
            u64(d + 0x10), buffer.readi32(b, 0x18), buffer.readu8(b, 0x29), buffer.readu16(b, 0x2C)
        local size = if rows and rows ~= 0 then u32(rows + 0x10) else nil
        if not size or count <= 0 or count > 100000 or size > 128 or key < 8 or val < key + 4 or val + 16 > size then
            ends("blocked", "the story's list of tasks has another form")
            return nil
        end
        local task
        for i = 0, count - 1 do
            local e = rows + 0x28 + i * size
            if (u32(e) or 0x80000000) < 0x80000000 and u32(e + key) == J.node then
                local q = u64(e + val)
                if head(q) ~= J.kinds.descriptor or u32(q + 8) ~= J.node then
                    ends("blocked", "the task belongs to another place")
                    return nil
                end
                task = u64(e + val + 8)
                break
            end
        end
        if not task or head(task) ~= J.kinds.behaviour then
            ends("blocked", "the place has no task that waits for a result")
            return nil
        end
        local data, most = head(u64(task + 0x70)), nil
        for i, m in CODES do
            local _, at = kind_at(own_, i)
            if at and at == data then
                most = m
            end
        end
        if not most then
            ends("blocked", "the task takes no result")
            return nil
        end
        if J.code > most then
            ends("blocked", "the result must be 0 to " .. most)
            return nil
        end
        local wait = u32(task + 8) == J.node
            and u32(task + 0x78) == 0
            and byte(task + 0x7E) == 1
            and ((u64(task + 0x58) or 0) ~= 0 or (u64(task + 0x60) or 0) ~= 0)
        if not wait then
            ends("blocked", "the task is not waiting for a result")
            return nil
        end
        local sink = u64(task + 0x10)
        if not sink or head(sink) ~= J.kinds.deferred or (u64(sink + 0x10) or 0) == 0 then
            ends("blocked", "nobody waits for the task's result")
            return nil
        end
        run(own_, 0x14823C, { task, J.code, 1 })
        F.want = true
        ends("completed", string.format("result %d was given to %08X", J.code, J.node))
        return nil
    end
    local KINDS = {
        controller = { SHARED, 17881 },
        service = { SHARED, 7817 },
        content = { SHARED, 11823 },
        binder = { SHARED, 20563 },
        executor = { SHARED, 12027 },
        descriptor = { SHARED, 15850 },
        deferred = { SHARED, 22700 },
        behaviour = { STORY, 4883, "0xC9B96DA99E566EC4" },
    }
    local function on_visit(_, root)
        local ok, why = pcall(function()
            if not J.op then
                let_go()
                vm.visit(nil)
                return
            end
            local a, b = program(SHARED), program(STORY)
            if not a or not b then
                return
            end
            if J.status == "running" then
                follow(a)
                return
            end
            if not J.scanned then
                return
            end
            local stop = J.stop and J.stop() -- a mission, a save, the wrong person: looked at every frame
            if stop then
                ends("blocked", stop)
                return
            end
            if J.op == "pass" then
                J.wait = pass(a, b)
                return
            end
            if J.op == "halt" or J.op == "go" then
                J.wait = set(a, J.op == "go")
                return
            end
            local coll = nil
            for _, m in imports(root) do
                if u32(m[1] + 0x10) == 0xB6CB0CEB then
                    coll = m[1]
                end
            end
            if not coll or coll ~= program(0xB6CB0CEB) then
                J.wait = "a script the jump needs is not loaded"
                return
            end
            J.wait = jump(a, coll)
        end)
        if not ok then
            local broken = J.broken
            if J.hold and not broken then
                pcall(let_go)
            end
            if broken then
                J.hold = nil
            end
            ends(if broken then "faulted" else "unavailable", tostring(why))
        end
    end
    local function mission_on()
        local ok, m = pcall(vise.gameui.mission_flag)
        return if ok then m else nil
    end
    W.each(function()
        local m = mission_on()
        if J.was and m == false then
            J.cool = api.clock() + TEAR
        end
        J.was = m == true
        if not J.op or J.frame == vm.ticks() then
            return
        end
        J.frame = vm.ticks()
        if J.status == "running" then
            if api.clock() > J.till then
                ends("unavailable", "the jump took too long")
            end
            return
        end
        if api.clock() > J.till then
            ends("unavailable", J.wait or "the story's script did not come by")
            return
        end
        local ok, who = try("PLAYER::_GET_PLAYER_CHARACTER_HASH", "i32->u32", 0)
        local _, save = try("MISC::_IS_SAVE_IN_PROGRESS", "->b")
        local why = if m == nil
            then "it cannot be seen if a mission runs"
            elseif m then "a mission runs"
            elseif save == true then "the game is saving"
            elseif
                J.op == "jump" and not (ok and (who == 0x072B3FF4 or who == 0xD058819F))
            then "only as Jason or Lucia"
            elseif J.op == "jump" and api.clock() < J.cool then "a mission has just ended"
            else nil
        J.stop = function()
            return why
        end
        if not J.scan then -- the kinds, then all of the scripts' memory for them, a few MB a frame
            local a, b = program(SHARED), program(STORY)
            if not a or not b or not begin() then
                J.wait = "the story's scripts are not loaded"
                return
            end
            F.scan = nil
            J.kinds, J.found, J.scanned, J.wait = {}, {}, false, nil
            for name, k in KINDS do
                local d, at = kind_at(if k[1] == SHARED then a else b, k[2])
                if at and (not k[3] or d.type_hash == k[3]) then
                    J.kinds[name] = at
                end
            end
            for _, name in
                if J.op == "halt" or J.op == "go"
                    then { "controller" }
                    elseif J.op == "pass" then {
                        "controller",
                        "binder",
                        "executor",
                        "descriptor",
                        "deferred",
                        "behaviour",
                    }
                    else { "controller", "service", "content" }
            do
                if not J.kinds[name] then
                    J.wait = "a kind of the story's scripts is not known: " .. name
                    return
                end
            end
            J.scan = {
                list = if J.op == "halt" or J.op == "go"
                    then { "controller" }
                    elseif J.op == "pass" then { "controller", "binder" }
                    else { "controller", "service" },
                i = 1,
                heap = 0,
                at = 0,
            }
        end
        for _ = 1, 4 do
            local q = J.scan
            local name = q.list[q.i]
            if not name then
                if not J.scanned then
                    J.scanned = true
                elseif J.wait and api.clock() - (J.again or 0) > 500 then
                    J.again, J.scan = api.clock(), nil
                end -- not found yet: look again
                return
            end
            local list, next_ = vm.scan(J.kinds[name], q.heap, q.at)
            J.found[name] = J.found[name] or {}
            for _, o in list or {} do
                table.insert(J.found[name], o)
            end
            if next_ then
                q.at = next_
            elseif q.heap == 0 then
                q.heap, q.at = 1, 0
            else
                q.i, q.heap, q.at = q.i + 1, 0, 0
            end
        end
    end)
    local function order(op, node, code) -- true | false (busy) | nil, why
        if not vm.may(2) then
            once("story jumps are switched off in off.txt")
            return nil, "unavailable"
        end
        local m = mission_on()
        if J.broken or m == nil then
            return nil, "unavailable"
        end
        if m or J.op or (op == "jump" and api.clock() < J.cool) then
            return false
        end
        J.done = nil
        if op == "halt" or op == "go" then
            J.op, J.scan, J.scanned, J.wait, J.stop, J.till = op, nil, false, nil, nil, api.clock() + 5000
            vm.visit(on_visit)
            return true
        end
        J.op, J.node, J.code, J.status, J.scan, J.scanned, J.wait, J.busy, J.stop, J.till =
            op, node, code, "queued", nil, false, nil, false, nil, api.clock() + 5000
        vm.visit(on_visit)
        return true
    end
    function hub.flow_set(want, by)
        local ok = order(if want then "go" else "halt", 0)
        if ok then
            J.by = by
        end
        return ok == true
    end
    function hub.flow_done()
        return if J.op == "halt" or J.op == "go" then nil else J.done == true
    end
    function hub.flow_mine()
        return J.halted ~= nil
    end
    function hub.flow_leave(by) -- the mod goes: what it stopped goes on (src/flow.h does it, there may be no mod left)
        if J.by == by and (J.op == "halt" or J.op == "go") then
            J.op, J.scan, J.done = nil, nil, false
        end
        if J.halted and J.halted.by == by then
            J.halted = nil
            vm.visit(true)
        end
    end
    local MISSIONS
    local function mission_of(v)
        if not MISSIONS then
            MISSIONS = story.list_missions()
        end
        if type(v) == "number" then
            if not whole(v) or v == 0 then
                return nil, "expected a uint32 flow node"
            end
            for _, m in MISSIONS do
                if m.node == v then
                    return m
                end
            end
        elseif type(v) == "string" and v ~= "" then
            local d = string.match(v, "^0[xX](%x+)$")
            if d then
                if #d > 8 then
                    return nil, "unknown story flow node"
                end
                return mission_of(tonumber(d, 16))
            end
            local got, want = nil, string.lower(v)
            for _, m in MISSIONS do
                if string.lower(m.id or "") == want or string.lower(m.title or "") == want then
                    if got then
                        return nil, "ambiguous mission name; use the flow node hash"
                    end
                    got = m
                end
            end
            if got then
                return got
            end
        end
        return nil, "unknown story flow node"
    end
    rawset(story, "run_flow", function(v)
        local m, why = mission_of(v)
        if not m then
            return nil, why
        end
        local ok, bad = order("jump", m.node, 0)
        if ok == nil then
            return nil, bad
        end
        if not ok then
            return false, "active mission, flow request or teardown cooldown"
        end
        return true
    end)
    rawset(story, "flow_status", function()
        return J.status, J.node
    end)
    rawset(story, "flow_pass_node", function(node, code)
        if not whole(node) or node == 0 then
            return nil, "expected a uint32 flow node"
        end
        if code == nil then
            code = 0
        elseif type(code) ~= "number" then
            error("number expected", 2)
        elseif not whole(code, 4) then
            return nil, "result_code must be an integer 0..4"
        end
        return order("pass", node, code)
    end)
    own["VISE::_FLOW_RUN"] = function(_, node)
        local m = mission_of(node)
        if not m then
            error("native VISE::_FLOW_RUN failed: not_found", 0)
        end
        return order("jump", node, 0) == true
    end
    own["VISE::_FLOW_STATUS"] = function()
        return J.node,
            (
                table.find({ "idle", "queued", "running", "completed", "blocked", "unavailable", "faulted" }, J.status)
                or 6
            ) - 1
    end
    own["VISE::_FLOW_PASS_NODE"] = function(_, node, code)
        if not whole(node) or node == 0 or not whole(code, 4) then
            error("native VISE::_FLOW_PASS_NODE failed: invalid_arg", 0)
        end
        return order("pass", node, code) == true
    end
    -- how far each mission is (the game's own books; places and meaning after OpenLeonidaMenu by James St-Pierre, MIT) --------------------------------------
    local BOOK, SCRIPTS, OFFERED, READY =
        { 0xC359118, 0xD0 }, { 0xC354770, 0x10 }, { 0xB024D90, 0x08 }, { 0xC354BB8, 0x10 }
    local function head(t) -- groups (a power of two), where they are | nil
        local n, at = u32(base + t[1]), u64(base + t[1] + 8)
        return if n and n > 0 and n <= 4096 and bit32.band(n, n - 1) == 0 and at and at ~= 0 then n else nil, at
    end
    local function row(t, lo, hi) -- the place of a key's row | nil
        local n, at = head(t)
        if not n then
            return nil
        end
        local size, tag = 16 + 16 * t[2], bit32.band(lo, 127)
        for i = 0, n - 1 do
            local g = at + bit32.band(bit32.rshift(lo, 7) + i, n - 1) * size
            local tags = vm.read(g, 16)
            if not tags then
                return nil
            end
            local full = true
            for k = 0, 15 do
                local v, r = buffer.readu8(tags, k), g + 16 + k * t[2]
                if v == tag and u32(r) == lo and (hi == nil or u32(r + 4) == hi) then
                    return r
                end
                if v == 128 then
                    full = false
                end
            end
            if not full then
                return nil
            end
        end
        return nil
    end
    -- the list above has the story's own numbers; the books know a mission by its name ("bil_boss"). One without a name cannot be looked up
    local BY_NAME = {}
    for node, id in string.gmatch(LIST, "(%x%x%x%x%x%x%x%x)%l%d%d|([^|\n]+)|") do
        BY_NAME[tonumber(node, 16)] = vise.joaat(id)
    end
    local function book_key(node)
        return if whole(node) then BY_NAME[node] or node else node
    end
    local owners, owners_at = {}, -100000 -- mission -> its script's number (two halves), start place
    local function owner(node)
        if not owners[node] and api.clock() - owners_at > 5000 then
            owners_at = api.clock()
            table.clear(owners)
            local b = vm.owners(base + SCRIPTS[1])
            for at = 0, if b then buffer.len(b) - 0x44 else -1, 0x44 do
                local s = buffer.create(0x3C)
                buffer.copy(s, 0, b :: buffer, at + 8, 0x3C)
                owners[buffer.readu32(s, 0x10)] =
                    { buffer.readu32(b :: buffer, at), buffer.readu32(b :: buffer, at + 4), s }
            end
        end
        return owners[node]
    end
    local function any_running() -- one of the missions runs: only what the game has waiting or running is looked at
        local n, at = head(READY)
        local on = {}
        for g = 0, if n then n - 1 else -1 do
            local b = vm.read(at + g * 0x110, 0x110)
            for k = 0, if b then 15 else -1 do
                if buffer.readu8(b :: buffer, k) < 128 then
                    local st = u64(at + g * 0x110 + 24 + k * 16)
                    local v = if st and st ~= 0 then u32(st) else nil
                    if v and v > 0 and v < 0x80000000 then
                        on[buffer.readu32(b :: buffer, 16 + k * 16)] = buffer.readu32(b :: buffer, 20 + k * 16)
                    end
                end
            end
        end
        if next(on) == nil then
            return false
        end
        for id, o in owners do
            if on[o[1]] == o[2] and row(BOOK, id) then
                return true
            end
        end
        return false
    end
    local function mission(node) -- { state, open, done, held, offered, running, x, y, z } | nil
        local r = if whole(node) and node > 0 then row(BOOK, node) else nil
        local flags = if r then u32(r + 0x18) else nil
        if not flags then
            return nil
        end
        local o, m =
            owner(node),
            {
                open = bit32.btest(flags, 1),
                held = bit32.btest(flags, 4),
                done = bit32.btest(flags, 128),
                offered = false,
                running = false,
            }
        if o then
            m.offered = row(OFFERED, o[1], o[2]) ~= nil
            local w = row(READY, o[1], o[2])
            local st = if w then u64(w + 8) else nil
            local v = if st and st ~= 0 then u32(st) else nil
            m.running = v ~= nil and v > 0 and v < 0x80000000
            local x, y, z = buffer.readf32(o[3], 0x30), buffer.readf32(o[3], 0x34), buffer.readf32(o[3], 0x38)
            if (x ~= 0 or y ~= 0) and api.finite(x) and api.finite(y) and api.finite(z) then
                m.x, m.y, m.z = x, y, z
            end
        end
        m.state = if m.running
            then "running"
            elseif m.done then "done"
            elseif m.offered then "available"
            elseif bit32.btest(flags, 0x101) then "paused"
            else "locked"
        return m, o
    end
    rawset(story, "mission_state", function(node)
        local m = mission(book_key(node))
        if not m then
            return nil, "not_found"
        end
        return m
    end)
    -- a mission that is done is offered again; mission_put_back ends that. It counts as not done until it is finished
    local again = hub.again
    if not again then
        again = {}
        hub.again = again
    end
    local function switch(o, on)
        return (try("MISC::_SET_UNLOCKED_FOR_GUID", "h,b->", buffer.readstring(o[3], 0, 16), on))
    end
    rawset(story, "mission_replay", function(node)
        node = book_key(node)
        local m, o = mission(node)
        if not m then
            return false, "not_found"
        end
        if again[node] then
            return false, "busy"
        end
        if not o or not m.done or m.held or not m.open or m.offered then
            return false, "blocked"
        end
        if any_running() then
            return false, "mission_active"
        end
        if not switch(o, true) or not row(OFFERED, o[1], o[2]) then
            return false, "refused"
        end
        if not try("MISC::_CLEAR_STATE_FLAG_OF_CONTENT_LOCATION", "u32,i32->", node, 7) then
            switch(o, false)
            return false, "refused"
        end
        again[node] = true
        return true
    end)
    rawset(story, "mission_put_back", function(node)
        node = book_key(node)
        local m, o = mission(node)
        if not again[node] then
            return false, "not_found"
        end
        if not m or not o or not m.open then
            again[node] = nil
            return false, "changed"
        end -- another save was loaded
        if m.running then
            return false, "mission_active"
        end
        if not m.done then
            try("MISC::_SET_STATE_FLAG_OF_CONTENT_LOCATION", "u32,i32->", node, 7)
        end
        if m.offered then
            switch(o, false)
        end
        again[node] = nil
        return true
    end)
    rawset(story, "flow_refresh", function()
        return own["VISE::_FLOW_REFRESH"]()
    end)
    rawset(story, "flow_is_running", function()
        return own["VISE::_FLOW_IS_RUNNING"]()
    end)
    rawset(story, "flow_active_count", function()
        return own["VISE::_FLOW_ACTIVE_COUNT"]()
    end)
    rawset(story, "flow_active_node", function(i)
        if type(i) ~= "number" then
            error("number expected", 2)
        end
        if not whole(i) then
            return nil, "expected a uint32 node index"
        end
        return own["VISE::_FLOW_ACTIVE_NODE"]("", i)
    end)
end
