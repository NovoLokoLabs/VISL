// Places in the game's code a mod's wish makes VISL change, from version 0.22 on: one table instead of a set of
// functions for each. Needs at / rd / wr from the file that includes it. A group goes in as a whole or not at all, when
// a script asks for it (want in vm_shared), and out as a whole. callee: the place is a call of that function and only
// its address changes; otherwise a jump over n bytes.
#pragma once
struct spot {
    const char *what;
    uint32_t want, in, place, callee, to;
    uint8_t n, was[8];
};
#define SPOT(what, f) what, (uint32_t)offsetof(vm_shared, f##_want), (uint32_t)offsetof(vm_shared, f##_in)
#define PUSHES3 6, {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56}
#define PUSHES2 6, {0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x83, 0x7f}
static const spot SPOTS[] = {
    {SPOT("pictures of mods in the game", pict), 0x3262162u, 0x8D8E00u, VM_PSIZE_ENTRY, 5, {}},
    {SPOT("pictures of mods in the game", pict), 0x2402F82u, 0x8D8E00u, VM_PIMG_ENTRY, 5, {}},
    {SPOT("pictures of mods in the game", pict), 0x3368C90u, 0, VM_PTHERE_ENTRY, PUSHES3},
    {SPOT("how far metal bends", bend), 0x2272120u, 0, VM_BEND_ENTRY, PUSHES3},
    {SPOT("through the windscreen", thrown), 0x5D6766Eu, 0x7CB4AA0u, VM_THROWN_ENTRY, 5, {}},
    {SPOT("through the windscreen", thrown), 0x5D6AE2Cu, 0x7CB4AA0u, VM_THROWN_ENTRY, 5, {}},
    {SPOT("rows in the pause menu", menu), 0x843C220u, 0, VM_PLIST_ENTRY, PUSHES3},
    {SPOT("rows in the pause menu", menu), 0x393ED22u, 0x52771B0u, VM_ROUTE_ENTRY, 5, {}},
    {SPOT("rows in the map's list", mrow), 0x6D56760u, 0, VM_MTICK_ENTRY, PUSHES3},
    {SPOT("rows in the map's list", mrow), 0x528D900u, 0, VM_MSHOW_ENTRY, PUSHES3},
    {SPOT("rows in the map's list", mrow), 0x8C2BDDDu, 0xF842B0u, VM_MFILL_ENTRY, 5, {}},
    {SPOT("rows in the map's list", mrow), 0x2FAEFC1u, 0xF842B0u, VM_MEVT_ENTRY, 5, {}},
    {SPOT("rows in the map's list", mrow), 0x6D575FBu, 0xF842B0u, VM_MEVT2_ENTRY, 5, {}},
    {SPOT("rows in the map's list", mrow), 0x52502EAu, 0xF842B0u, VM_MEVT3_ENTRY, 5, {}},
    {SPOT("items of mods in shops", sell), 0x6BF71A0u, 0, VM_SELL1_ENTRY, PUSHES3},
    {SPOT("items of mods in shops", sell), 0x6BB8EB0u, 0, VM_SELL2_ENTRY, PUSHES3},
    {SPOT("items of mods in shops", sell), 0x6BB0B90u, 0, VM_SELL3_ENTRY, PUSHES3},
    {SPOT("items of mods in shops", sell), 0x6D56220u, 0, VM_SELL4_ENTRY, PUSHES2},
    {SPOT("items of mods in shops", sell), 0x6D56420u, 0, VM_SELL5_ENTRY, PUSHES2},
    {SPOT("items of mods in shops", sell), 0x6D56520u, 0, VM_SELL6_ENTRY, PUSHES2},
    {SPOT("items of mods in shops", sell), 0x6BE23E0u, 0, VM_PAY1_ENTRY, PUSHES3},
    {SPOT("items of mods in shops", sell), 0x6BDF9D0u, 0, VM_PAY2_ENTRY, PUSHES3},
    {SPOT("items of mods in shops", sell), 0x56CBAF0u, 0, VM_BUY_ENTRY, PUSHES3},
    {SPOT("items of mods in shops", sell),
     0x56C7E12u,
     0,
     VM_BUY2_ENTRY,
     6,
     {0x8a, 0x48, 0x50, 0x44, 0x8b, 0x08, 0x45, 0x85}},
    {SPOT("items of mods in shops", sell),
     0x56C8869u,
     0,
     VM_BUY3_ENTRY,
     6,
     {0x8a, 0x48, 0x50, 0x44, 0x8b, 0x08, 0x45, 0x85}},
    {SPOT("rows on the phone's screens", prow), 0x6D604F0u, 0, VM_FIELD_ENTRY, PUSHES3},
    {SPOT("the game's saves held back", save), 0x6BD1950u, 0, VM_HSAVE_ENTRY, PUSHES3},
    {SPOT("the game's saves held back", save),
     0x6CC5EF0u,
     0,
     VM_HAUTO_ENTRY,
     6,
     {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x83}},
    {SPOT("Save in the pause menu held back", psave),
     0x51D0CA0u,
     0,
     VM_HPAUSE_ENTRY,
     6,
     {0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x44}},
};
static bool spot_bytes(const spot &s, bool in, uint8_t *b) {
    const uint32_t p = at(s.place), c = s.callee ? at(s.callee) : 0;
    if (!p || (s.callee && !c)) return false;
    int32_t r = (int32_t)((in ? s.to : c) - (p + 5));
    if (s.callee) {
        b[0] = 0xe8;
        memcpy(b + 1, &r, 4);
    } else {
        memcpy(b, s.was, 8);
        if (in) {
            b[0] = 0xe9;
            memcpy(b + 1, &r, 4);
            memset(b + 5, 0x90, s.n - 5);
        }
    }
    return true;
}
static uint32_t spot_len(const spot &s) {
    return s.callee ? 5 : 8;
}
static bool spot_is(const spot &s, bool in) {
    uint8_t b[8], c[8];
    return spot_bytes(s, in, b) && rd(at(s.place), c, spot_len(s)) && !memcmp(b, c, spot_len(s));
}
static bool spot_ours(const spot &s) { // from this VISL or an earlier one
    uint8_t c[8];
    int32_t r;
    if (!at(s.place) || !rd(at(s.place), c, 5) || c[0] != (s.callee ? 0xe8 : 0xe9)) return false;
    memcpy(&r, c + 1, 4);
    const uint32_t t = at(s.place) + 5 + r;
    return t >= VM_RVA && t < VM_RVA + VM_SIZE;
}
static bool spot_put(const spot &s, bool in) {
    uint8_t b[8];
    return spot_bytes(s, in, b) && wr(at(s.place), b, spot_len(s)) && spot_is(s, in);
}
static void spots_out(const char *what = 0) {
    for (auto &s : SPOTS)
        if ((!what || !strcmp(what, s.what)) && spot_ours(s)) spot_put(s, false);
}
static bool spots_in(const char *what) {
    for (auto &s : SPOTS)
        if (!strcmp(what, s.what) && !spot_is(s, false)) return false;
    for (auto &s : SPOTS)
        if (!strcmp(what, s.what) && !spot_put(s, true)) {
            spots_out(what);
            return false;
        }
    return true;
}
static bool spots_ours(const char *what) {
    for (auto &s : SPOTS)
        if (!strcmp(what, s.what) && spot_ours(s)) return true;
    return false;
}
static bool spot_at(uint32_t rva) {
    for (auto &s : SPOTS)
        if (rva && at(s.place) == rva) return true;
    return false;
}
