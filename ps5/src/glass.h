// The windows of bulletproof cars in a crash, after VISE's vehicle_durability.cpp (letilav0, MIT): a crash (not a shot)
// spares them. Off with "crash" in off.txt. Included by core.cpp.
//   0x177B520 (hit): +0x70 who, +0x74 car, +0x90 weapon, +0xA0, +0xAC; 0x1770C50 (car, piece, ..): may it be hit;
//   0x4050690 (piece, hit, ..): piece +0xEC marks (0x20 cracked, 0x80), +0xED 1 = unbreakable 0x174910 (car number) ->
//   state, +0x254 bit 15 bulletproof; 0x11450 (car number) +0x18 -> its pieces; 0x1774AD0 (pieces, bone number) -> bone
static volatile u32 glass_on, glass_hits, glass_kept;
static volatile u64 glass_in; // glass_in: the thread inside a crash hit
#ifdef VM_PC
#define G_CALL(rva, a, b) pc_glass(rva, (u64)(a), (u64)(b))
extern "C" uint64_t pc_glass(uint32_t rva, uint64_t a, uint64_t b);
static u64 thr() {
    return 1;
}
#else
#define G_CALL(rva, a, b) ((u64 (*)(u64, u64))(S.base + rva))((u64)(a), (u64)(b))
static u64 thr() {
    u64 f;
    __asm__("mov %%fs:0, %0" : "=r"(f));
    return f;
}
#endif
extern "C" int vm_glass_hit(const u8 *h) {
    if (!glass_on || !S.on || (*(u32 *)(h + 0x70) & 0x1FFFF) != 0x1FFFF || *(u32 *)(h + 0x90) != ~0u ||
        *(u32 *)(h + 0xA0) || *(u32 *)(h + 0xAC))
        return 0;
    const u32 car = *(u32 *)(h + 0x74);
    if ((car & 0x1FFFF) == 0x1FFFF) return 0;
    __atomic_add_fetch(&glass_hits, 1, __ATOMIC_RELAXED);
    const u8 *s = (const u8 *)G_CALL(0x174910u, car, 0);
    if (!s || !(*(u32 *)(s + 0x254) >> 15 & 1)) return 0;
    u64 none = 0;
    return __atomic_compare_exchange_n(&glass_in, &none, thr(), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}
extern "C" void vm_glass_done() {
    __atomic_store_n(&glass_in, 0, __ATOMIC_RELEASE);
}
extern "C" u32 vm_glass_may(const u8 *car, int piece, u32 may) {
    if (!(may & 0xFF) || !car || glass_in != thr() || car[0x30] != 2 || piece < 0) return may;
    const u64 st = G_CALL(0x11450u, *(u32 *)(car + 0x9C), 0), all = st ? *(u64 *)(st + 0x18) : 0,
              set = all ? *(u64 *)(all + 0x198) : 0;
    if (!set || piece >= *(u16 *)(set + 0x34)) return may;
    const u64 rows = *(u64 *)(set + 0x20), model = *(u64 *)(car + 0x20), holder = model ? *(u64 *)(model + 0x100) : 0;
    const short *bones = holder ? *(const short **)holder : 0;
    if (!rows || !bones) return may;
    const int bone = (int)G_CALL(0x1774AD0u, all, *(u32 *)(rows + piece * 0x70ull + 8));
    if (bone < 0) return may;
    for (int w = 0x51; w <= 0x5E; w++)
        if (bones[w] == bone) {
            __atomic_add_fetch(&glass_kept, 1, __ATOMIC_RELAXED);
            return 0;
        }
    return may;
}
extern "C" void vm_glass_piece(u8 *p, const u32 *hit) {
    if (!glass_on || !S.on || !p || !hit || (p[0xEC] & 0xA0) != 0x20 || !(p[0xED] & 1) ||
        (hit[0] == 0x7F7FFFFF && hit[1] == 0x7F7FFFFF && hit[2] == 0x7F7FFFFF))
        return;
    p[0xEC] &= ~0x20;
    __atomic_add_fetch(&glass_kept, 1, __ATOMIC_RELAXED);
}
static int l_glass(lua_State *l) { // on | off | nil -> hooks (0 asked, 1 in, 2 refused), hits, kept
    if (!lua_isnoneornil(l, 1)) {
        const bool on = lua_toboolean(l, 1) && (S.allow & MAY_CRASH);
        if (on) S.glass_want = 1;
        glass_on = on;
    }
    lua_pushnumber(l, S.glass_in);
    lua_pushnumber(l, glass_hits);
    lua_pushnumber(l, glass_kept);
    return 3;
}
