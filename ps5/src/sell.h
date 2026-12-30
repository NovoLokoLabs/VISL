// Items of mods in the clothes shops. Before a shop shows and sells an item, its script asks the game: is it on this
// shop's list, is it visible, unlocked, in stock, can it be worn; and the game itself asks once more when it is paid.
// The game knows nothing about a mod's item, so all of these say no and the menu has nothing but "Exit". VISL lets the
// game answer first and says yes for items of mods only (as VISE's native_store.cpp and native_items.cpp, letilav0 /
// Clairikus, MIT). Included by core.cpp.
struct own_item {
    u32 hash, sale;
}; // sale: a shop has it right now
static own_item own_it[2][512];
static volatile u32 own_now; // which of the two lists | how many << 1: asked from any thread of the game, so no lock
static int own_have(u32 h) {
    const u32 w = __atomic_load_n(&own_now, __ATOMIC_ACQUIRE);
    const own_item *t = own_it[w & 1];
    if (h && S.on)
        for (u32 i = 0; i < w >> 1; i++)
            if (t[i].hash == h) return t[i].sale ? 2 : 1;
    return 0;
}
// what the shop's script asks about a whole purchase: may it be (0xDB7F6CAE1493F80E, a list) and do it
// (0xC9EDCC5CD8AED9FD, one request). Only looked at, while a mod has items of its own; the newest 16 different ones are
// kept
struct own_pay {
    u32 seq, kind, item, bag;
    i64 r;
    u8 b[0x100];
}; // kind: 9 may it be, 10 do it; item: a mod's item found in it | 0; r: the game's answer
static own_pay *pays;
static u32 pay_seq;
static u32 pay_item(u64 at, u32 n, int deep) {
    if ((at & 7) || at >> 47 || !readable(at, n)) return 0;
    const u32 *w = (const u32 *)at;
    for (u32 i = 0; i < n / 4; i++)
        if (own_have(w[i])) return w[i];
    if (deep)
        for (u32 i = 0; i < n / 8; i++) {
            const u64 q = ((const u64 *)at)[i];
            if (q > 0x10000 && q != at)
                if (const u32 h = pay_item(q, 0x80, deep - 1)) return h;
        }
    return 0;
}
static void pay_after(const cells *x, const u64 *a, int kind) {
    if (!(own_now >> 1) || !pays || !x->r || (a[1] & 7) || a[1] >> 47 || !readable(a[1], 0x100)) return;
    const i64 r = (i64)x->r[0];
    glock g;
    if (kind == 9)
        for (u32 i = 0; i < 16; i++)
            if (pays[i].seq && pays[i].kind == 9 && pays[i].r == r && !memcmp(pays[i].b, (const void *)a[1], 0x100))
                return; // asked again and again while the menu is open
    own_pay &p = pays[pay_seq % 16];
    p.kind = (u32)kind;
    p.bag = (u32)a[0];
    p.r = r;
    memcpy(p.b, (const void *)a[1], 0x100);
    p.item = pay_item(a[1], 0x100, 2);
    p.seq = ++pay_seq;
}
static int l_own_pays(lua_State *l) { // (seq) -> all newer than that, oldest first, 0x118 bytes each
    const u32 from = (u32)num(l, 1, 0, 4294967295., "a number");
    if (!pays && (pays = (own_pay *)h_alloc(16 * sizeof(own_pay)))) memset(pays, 0, 16 * sizeof(own_pay));
    if (!pays) {
        lua_newbuffer(l, 0);
        return 1;
    }
    glock g;
    u32 n = pay_seq - from;
    if (n > 16) n = pay_seq < 16 ? pay_seq : 16;
    u8 *o = (u8 *)lua_newbuffer(l, n * sizeof(own_pay));
    for (u32 i = 0; i < n; i++) memcpy(o + i * sizeof(own_pay), &pays[(pay_seq - n + i) % 16], sizeof(own_pay));
    return 1;
}
static void sell_after(const cells *x, const u64 *a,
                       int kind) { // 6 on the shop's list, 7 can be worn, 8 visible / unlocked / in stock
    if (kind > 8) {
        pay_after(x, a, kind);
        return;
    }
    if (!x->r || (u8)x->r[0]) return;
    if (kind == 7 && ((a[0] & 0xFFFF) == 0xFFFF || !a[2]))
        return; // no person or no set of clothes: the game's no stands
    if (own_have((u32)a[kind == 7]) >= (kind == 8 ? 1 : 2)) x->r[0] = 1;
}
extern "C" int vm_own_item(const u32 *item) {
    return item && own_have(*item) == 2;
}                                      // it is being paid
static int l_own_items(lua_State *l) { // { hash, on sale } of all items of mods, 8 bytes each -> are the hooks in: 0
                                       // not yet, 1 yes, 2 refused
    size_t n;
    const void *b = luaL_checkbuffer(l, 1, &n);
    luaL_argcheck(l, n % sizeof(own_item) == 0 && n <= sizeof own_it[0], 1, "512 items at most");
    if (S.allow & MAY_SHOP) {
        const u32 to = ~own_now & 1;
        memcpy(own_it[to], b, n);
        __atomic_store_n(&own_now, to | (u32)(n / sizeof(own_item)) << 1, __ATOMIC_RELEASE);
        if (n) S.sell_want = 1;
    }
    lua_pushnumber(l, S.sell_in);
    return 1;
}
