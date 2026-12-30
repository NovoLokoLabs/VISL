// The shelves of a store: the store's script tells the game a "you can do something here" place for every shelf, a
// "browse" choice on it and the words of that choice. VISL looks on (four commands, after the game's own work) and
// remembers which shelf is where; a mod opens one from the counter by sending the script the same event the game sends
// when the player uses the shelf. After VISE's native_counter.cpp (letilav0, MIT). The hooks go in when a mod first
// asks. Included by core.cpp.
struct rack_t {
    i32 group, option;
    float at[3];
    u32 words;
};
static rack_t racks[64];
static u32 racks_seen;
static void rack_after(const cells *x, const u64 *a,
                       int kind) { // 2 place made, 3 choice on it, 4 its words, 5 place gone
    glock g;
    const i32 id = (i32)a[0],
              made =
                  kind < 4 && x->r
                      ? (i32)x->r[0]
                      : 0; // words and gone give no answer: the script has no place for one (crash of 2026-12-29 23:00)
    if (kind == 2) {
        rack_t n = {made, 0, {}, 0};
        memcpy(n.at, a + 1, 12);
        if ((u32)a[0] != 0xAF7C55A7u || !made ||
            !(n.at[0] - n.at[0] == 0 && n.at[1] - n.at[1] == 0 && n.at[2] - n.at[2] == 0) ||
            (n.at[0] == 0 && n.at[1] == 0 && n.at[2] == 0))
            return;
        int put = -1;
        for (int i = 0; i < 64; i++)
            if (racks[i].group == made) {
                put = i;
                break;
            } else if (!racks[i].group && put < 0)
                put = i;
        if (put >= 0) {
            racks[put] = n;
            racks_seen++;
        }
        return;
    }
    if (!id) return;
    for (rack_t &r : racks)
        if (r.group) {
            if (kind == 3 ? r.group == id && (u32)a[1] == 0x86466347u : kind == 5 && r.group == id) {
                if (kind == 3)
                    r.option = made;
                else
                    memset(&r, 0, sizeof r);
                return;
            }
            if (kind == 4 && r.option == id && (u32)a[1]) {
                r.words = (u32)a[1];
                return;
            }
        }
}
static int l_racks(lua_State *l) { // () -> state of the hooks (0 not yet, 1 in, 2 refused), 24 bytes a shelf; (buffer
                                   // of 12: where) -> the script is told that shelf is used
    if (lua_isnoneornil(l, 1)) {
        if (S.allow & MAY_SHOP) S.rack_want = 1;
        rack_t now[64];
        u32 n = 0;
        {
            glock g;
            for (rack_t &r : racks)
                if (r.group) now[n++] = r;
        }
        lua_pushnumber(l, S.rack_in);
        memcpy(lua_newbuffer(l, n * sizeof(rack_t)), now, n * sizeof(rack_t));
        return 2;
    }
    size_t n;
    const void *b = luaL_checkbuffer(l, 1, &n);
    luaL_argcheck(l, n == 12, 1, "12 bytes");
    bool there = false;
    {
        glock g;
        for (rack_t &r : racks) there |= r.group && !memcmp(r.at, b, 12);
    }
    if (!there || S.rack_in != 1) {
        lua_pushboolean(l, 0);
        return 1;
    }
    static u64 data[6], info[16], type[4];
    memset(data, 0, sizeof data);
    memset(info, 0, sizeof info);
    memcpy(data + 2, b, 12);
    data[4] = 0x86466347u;
    *(u32 *)((u8 *)info + 0x18) = 0x1F998B4Du;
    *(u32 *)((u8 *)info + 0x70) = 0x30;
    type[2] = (u64)info;
    u64 mask = 1, q[4] = {(u64)data, (u64)type, (u64)&mask, 0}, r[4] = {};
    game_cmd(0x6CC55D0u, q, 3, r);
    lua_pushboolean(l, 1);
    return 1;
}
