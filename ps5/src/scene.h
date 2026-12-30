// Anim scenes of the game for mods (ViceHook's animScene*; after VISE's vh_anim_scene.cpp by letilav0, MIT). A scene is
// an object of the game's scripts: the game throws it away with the scene when nobody holds it, so it is held as a task
// is (strong, model.h). What can be done with it are the game's own functions for such an object, found where the game
// makes them known to its scripts (0x6AFAC30): they are only called, nothing in the game is changed. All of it on the
// script's own thread. Included by marks.h after mrows.h.
enum { SC_N = 16, SC_START = 0, SC_PLACE = 5, SC_HANDLE = 7, SC_FNS = 16 };
// start, loaded, started, playing, state, place, bind, handle, then write and read of yes / no, whole number, float,
// name
static __attribute__((noinline, optnone)) u32
scene_fn(u32 f) { // in code, not in a table: so the list of places (tools/sites.py) knows that l_scene needs them
    switch (f) {
    case 0:
        return 0x6B00B30u;
    case 1:
        return 0x6B01020u;
    case 2:
        return 0x6B00BF0u;
    case 3:
        return 0x6B00CC0u;
    case 4:
        return 0x6B07C00u;
    case 5:
        return 0x6B04430u;
    case 6:
        return 0x6B04F40u;
    case 7:
        return 0x6B07CD0u;
    case 8:
        return 0x6B059B0u;
    case 9:
        return 0x6B06310u;
    case 10:
        return 0x6B06120u;
    case 11:
        return 0x6B064E0u;
    case 12:
        return 0x6B05AA0u;
    case 13:
        return 0x6B06400u;
    case 14:
        return 0x6B06220u;
    case 15:
        return 0x6B065E0u;
    }
    return 0;
}
static struct scene {
    u32 w[4];
    u64 heap, kind;
} *scenes;                   // half a KB of the game's memory, made for the first one
static u64 scene_at(u32 i) { // where the object is now (the game moves them) | 0: gone, or not what it was
    if (!scenes || i >= SC_N || !scenes[i].w[0] || scenes[i].heap != script_heap()) return 0;
    const u64 o = m_handle(scenes[i].w[0]);
    return o && m_ok(o, 0x18) && (M8(o) & 0xFFFFFFFFFFFFFFull) == scenes[i].kind && M4(o + 0x10) ? o : 0;
}
static void scene_drop(u32 i) {
    if (scenes && i < SC_N && scenes[i].w[0]) {
        if (scenes[i].heap == script_heap()) strong(scenes[i].w, 0);
        memset(&scenes[i], 0, sizeof scenes[i]);
    }
}
static int l_scene(lua_State *l) {
    // (0, name) -> number | nil; (1, number) let go; (2, number, what, a, b, c) -> two answers of 8 bytes as one text |
    // nil; (3, number, person, entry) goes in -> true | false
    const int op = (int)num(l, 1, 0, 3, "0..3");
    alignas(32) u64 a[8] = {}, r[16] = {};
    if (op == 0) {
        a[0] = (u32)num(l, 2, 1, 4294967295., "a name");
        a[4] = 1;
        if (!scenes) {
            scenes = (scene *)g_alloc(SC_N * sizeof(scene));
            if (!scenes) {
                lua_pushnil(l);
                return 1;
            }
            memset(scenes, 0, SC_N * sizeof(scene));
        }
        u32 i = 0;
        while (i < SC_N && scenes[i].w[0]) i++;
        const u64 h = script_heap();
        if (i == SC_N || !h || !(~__atomic_load_n((u64 *)(h + 0x1620), __ATOMIC_ACQUIRE) & 0xFFFF00000000ull)) {
            lua_pushnil(l);
            return 1;
        } // no place left with the game: it would stop, so ask first
        game_cmd(0x6AF8900u, a, 5, r);
        if (!m_ok(r[0], 0x18)) {
            lua_pushnil(l);
            return 1;
        }
        strong(scenes[i].w, r[0]);
        scenes[i].heap = h;
        scenes[i].kind = M8(r[0]) & 0xFFFFFFFFFFFFFFull;
        if (!scene_at(i)) {
            scene_drop(i);
            lua_pushnil(l);
            return 1;
        }
        lua_pushnumber(l, i);
        return 1;
    }
    const u32 i = (u32)num(l, 2, 0, SC_N - 1, "a scene");
    if (op == 1) {
        scene_drop(i);
        return 0;
    }
    const u64 o = scene_at(i);
    if (!o) {
        lua_pushnil(l);
        return 1;
    }
    a[0] = o;
    if (op == 2) {
        const u32 f = (u32)num(l, 3, 0, SC_FNS - 1, "a function");
        size_t n = 0;
        const char *s = luaL_optlstring(l, 4, "", &n);
        if (n > 40) n = 40;
        memcpy(a + 1, s, n); // cells of 8 bytes, as the script would hand them over
        game_cmd(scene_fn(f), a, 6, r);
        lua_pushlstring(l, (const char *)r, 16);
        return 1;
    }
    size_t n;
    const char *who = luaL_checklstring(l, 3, &n);
    if (n != 16) luaL_argerror(l, 3, "handle must be a 16-byte string");
    const u32 entry = (u32)num(l, 4, 0, 4294967295., "a name");
    game_cmd(scene_fn(SC_HANDLE), a, 1, r);
    if (!r[0]) {
        lua_pushboolean(l, 0);
        return 1;
    }
    alignas(16) struct {
        u64 z, h[2];
        u32 entry;
        float blend;
        u64 flags;
        u32 ms;
        float d[3];
        u64 pad;
    } q = {0, {r[0], r[1]}, entry, -1, 9, 20000, {-1, -1, -1}, 0};
    static_assert(sizeof q == 0x40 && offsetof(decltype(q), ms) == 0x28, "as the game's scripts have it");
    memset(a, 0, sizeof a);
    memset(r, 0, sizeof r);
    memcpy(a, who, 16);
    a[2] = (u64)&q;
    game_cmd(0x6D2A0D0u, a, 3, r);
    lua_pushboolean(l, r[0] != 0);
    return 1;
}
