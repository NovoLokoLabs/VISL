// The gun shop's lists. A script of the game asks for "all items like this"
// (ITEMDATABASE::_ITEMDATABASE_CREATE_ITEM_COLLECTION), the game keeps the answer in one of 5 places { u32 *items, u16
// count, u16 room, .. } from 0xC31DA20 on, 0xA8 bytes each. Mods add items to that answer, as VISE's shop_catalog.cpp
// does (letilav0, MIT). The list grows in the game's own way (its allocator, its free), so the game may keep, grow or
// free it later. Included by core.cpp.
struct shop_item {
    u32 hash, mask, unlock;
};
struct shop_seen {
    u32 seq, slot, mask;
    u16 count, n;
    u8 filter[48];
    u32 sample[16];
};
static shop_item shop_it[256];
static u32 shop_n, shop_seq;
static shop_seen *shop_ring;
#ifdef VM_PC
extern "C" u8 *pc_shop_lists;
extern "C" void pc_game_free(void *);
#define SHOP_AT pc_shop_lists
#else
#define SHOP_AT ((u8 *)(S.base + 0xC31DA20u))
#endif
extern "C" void vm_shop_before(const cells *x, u64 *keep, int kind) {
    const int n = kind > 1 ? 3 : kind ? 1 : 11;
    if (x->n >= 0)
        for (int i = 0; i < n; i++) keep[i] = x->a[i];
} // the answer may land on top of the question
extern "C" void vm_shop_after(const cells *x, const u64 *a, int kind) {
    if (!S.on || x->n < 0) return;
    if (kind > 5) {
        sell_after(x, a, kind);
        return;
    }
    if (kind > 1) {
        rack_after(x, a, kind);
        return;
    }
    glock g;
    if (!x->r) return;
    if (kind) {
        if (x->r[0] & 0xFFFFFFFF)
            for (u32 i = 0; i < shop_n; i++)
                if (shop_it[i].unlock && shop_it[i].hash == (u32)a[0]) {
                    x->r[0] = 0;
                    break;
                }
        return;
    }
    const u64 slot = x->r[0];
    if (slot > 4 || !shop_ring) return;
    u8 *at = SHOP_AT + slot * 0xA8;
    u32 *l = *(u32 **)at;
    u32 n = *(u16 *)(at + 8), room = *(u16 *)(at + 10);
    u32 mask = 0;
    for (int i = 0; i < 9; i++)
        if (((const u8 *)(a + 6))[i]) mask |= 1u << i;
    shop_seen &s = shop_ring[shop_seq % 16];
    s.seq = ++shop_seq;
    s.slot = (u32)slot;
    s.mask = mask;
    s.count = (u16)n;
    s.n = l ? (u16)(n < 16 ? n : 16) : 0;
    memcpy(s.filter, a, 48);
    memset(s.sample, 0, sizeof s.sample);
    if (s.n) memcpy(s.sample, l, s.n * 4u);
    if (!l || !n || n > room) return;
    bool more = false;
    for (u32 i = 0; i < shop_n; i++) {
        const shop_item &t = shop_it[i];
        if ((mask & t.mask) != t.mask || n >= 0xFFE0) continue;
        u32 k = 0;
        while (k < n && l[k] != t.hash) k++;
        if (k < n) continue;
        if (n == room) {
#ifdef VM_PC
            u32 *b = (u32 *)pc_game_alloc((room + 16) * 4u);
            if (!b) break;
            memcpy(b, l, n * 4u);
            pc_game_free(l);
#else
            u32 *b = ((u32 * (*)(size_t, size_t))(S.base + 0x5D0100u))((room + 16) * 4u, 4);
            if (!b) break;
            memcpy(b, l, n * 4u);
            ((void (*)(void *))(S.base + 0x3A4CA0u))(l);
#endif
            l = b;
            room += 16;
            *(u32 **)at = l;
            *(u16 *)(at + 10) = (u16)room;
        }
        l[n++] = t.hash;
        *(u16 *)(at + 8) = (u16)n;
        more = true;
    }
    if (more && a[8]) *(i32 *)a[8] = (i32)n;
}
static int l_shop_items(lua_State *l) { // { hash, mask, unlock } of every mod's items, 12 bytes each -> is the hook in:
                                        // 0 not yet, 1 yes, 2 refused
    size_t n;
    const void *b = luaL_checkbuffer(l, 1, &n);
    luaL_argcheck(l, n % sizeof(shop_item) == 0 && n <= sizeof shop_it, 1, "256 items at most");
    if (S.allow & MAY_SHOP) {
        if (!shop_ring && (shop_ring = (shop_seen *)h_alloc(16 * sizeof(shop_seen))))
            memset(shop_ring, 0, 16 * sizeof(shop_seen));
        glock g;
        memcpy(shop_it, b, n);
        shop_n = (u32)(n / sizeof(shop_item));
        if (shop_n && shop_ring) S.shop_want = 1;
    }
    lua_pushnumber(l, S.shop_in);
    return 1;
}
static int l_shop_seen(lua_State *l) { // the newest 16 lists, oldest first, 128 bytes each
    const u32 n = shop_ring ? shop_seq < 16 ? shop_seq : 16 : 0;
    u8 *o = (u8 *)lua_newbuffer(l, n * sizeof(shop_seen));
    for (u32 i = 0; i < n; i++)
        memcpy(o + i * sizeof(shop_seen), &shop_ring[(shop_seq - n + i) % 16], sizeof(shop_seen));
    lua_pushnumber(l, S.shop_in);
    return 2;
}
