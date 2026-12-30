// Rows of a phone screen of the game that only some saves have (phone.label_rows, after VISE's core/src/game_ui.cpp by
// letilav0, MIT). The phone's scripts tell the screen of each field they write (command 0x6D604F0, its place first).
// There a watched label is found, in a thing of the phone's program; the two yes / no bytes 8 and 7 before it are the
// section and its first row. They are written only while the label stands there and both read 0 or 1; the script's own
// values are kept, also new ones, and put back. Included by core.cpp.
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
static struct {
    u32 hash;
    u64 at;
} pw[8];
static struct {
    u32 hash;
    u64 at, home;
    u8 saved[2], want[2];
} pr; // pw: watched labels and where each was seen last; home: the thing it is in, as it was then
static bool pr_in(u64 a, u32 n) { // in the memory of the game's scripts
    for (int i = 0; i < 2; i++) {
        const u64 p = S.base + (i ? 0xE7C5210u : 0xE7C5280u), h = readable(p, 8) ? *(const u64 *)p : 0;
        if (h && a >= h && a + n <= h + (i ? 2u << 20 : 16u << 20)) return readable(a, n);
    }
    return false;
}
static u64 pr_home(u64 at) { // the thing around this place when it is one of the phone's program (0x17CA1D94), its kind
                             // in the first 8 bytes; size: +0x70 of the kind
    for (u64 o = (at & ~7ull) - 16; o + 0x200 > at; o -= 8) {
        if (!pr_in(o, 8)) return 0;
        const u64 k = *(const u64 *)o & 0xFFFFFFFFFFFFFFull;
        if (k < 0x10000 || (k & 7) || !readable(k, 0x88)) continue;
        const u64 p = *(const u64 *)(k + 0x50);
        const u32 n = *(const u32 *)(k + 0x70);
        if (p > 0xFFFF && readable(p, 0x14) && *(const u32 *)(p + 0x10) == 0x17CA1D94u && n < 0x2000)
            return at + 4 <= o + 8 + n ? o : 0;
    }
    return 0;
}
static bool pr_there() {
    return pr.at && pr_in(pr.at - 8, 12) && *(const u32 *)pr.at == pr.hash && pr_home(pr.at) == pr.home &&
           ((const u8 *)pr.at)[-8] < 2 && ((const u8 *)pr.at)[-7] < 2;
}
static void pr_tell(u64 field) {
    alignas(32) u64 q[4] = {field}, r[16] = {};
    game_cmd(0x6D604F0u, q, 1, r);
}
static bool pr_put() { // ours over the script's; false: these are not two yes / no
    if (!pr_there()) return false;
    u8 *const b = (u8 *)(pr.at - 8);
    for (int i = 0; i < 2; i++)
        if (b[i] != pr.want[i]) {
            b[i] = pr.want[i];
            pr_tell((u64)&b[i]);
        }
    return true;
}
static void pr_back() {
    if (pr_there()) {
        u8 *const b = (u8 *)(pr.at - 8);
        for (int i = 0; i < 2; i++)
            if (b[i] != pr.saved[i]) {
                b[i] = pr.saved[i];
                pr_tell((u64)&b[i]);
            }
    }
    memset(&pr, 0, sizeof pr);
}
static bool pr_take(u64 at) {
    const u64 h = pr_home(at);
    const u8 *b = (const u8 *)at - 8;
    if (!h || h + 16 > at || b[0] > 1 || b[1] > 1) return false;
    if (at != pr.at || h != pr.home) {
        pr.saved[0] = b[0];
        pr.saved[1] = b[1];
    }
    pr.at = at;
    pr.home = h;
    return true;
}
extern "C" void vm_field(cells *x) { // after the game's own work with it
    if (!S.on || x->n < 1 || on_script() ||
        !(pw[0].hash | pw[1].hash | pw[2].hash | pw[3].hash | pw[4].hash | pw[5].hash | pw[6].hash | pw[7].hash))
        return;
    const u64 f = x->a[0] & 0xFFFFFFFFFFFFFFull;
    if (__atomic_exchange_n(&busy, 1, __ATOMIC_ACQUIRE)) return;
    __atomic_store_n(&holder, me(), __ATOMIC_RELAXED);
    char mod[48];
    memcpy(mod, S.now_mod, 48);
    memcpy(S.now_mod, "rows on the phone", 18);
    if (pr.at && (f == pr.at - 8 || f == pr.at - 7) && pr_there()) {
        pr.saved[f - (pr.at - 8)] = *(const u8 *)f;
        pr_put();
    } // the script wrote its own value
    else if (pr_in(f, 8))
        for (u32 s = 0; s < 6; s += 2) {
            const u32 v = *(const u32 *)(f + s);
            if (v)
                for (auto &w : pw)
                    if (w.hash == v) {
                        w.at = f + s;
                        if (pr.hash == v && !(pr_take(w.at) && pr_put())) {
                            static u32 said;
                            if (said++ < 4) logv("phone: the rows before label %08x cannot be shown there", v);
                        }
                        s = 6;
                        break;
                    }
        }
    memcpy(S.now_mod, mod, 48);
    __atomic_store_n(&holder, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
}
static int l_phrows(
    lua_State *l) { // 0 label: watch it | 1 label: no longer | 2 label, with the header: its rows | 3 label: as they
                    // were | 4 -> 0 a moment, 1 ready, 2 not possible. -> 0 done, 1 not watched, 2 not possible
    const int op = (int)luaL_checkinteger(l, 1);
    const u32 h = (u32)luaL_optnumber(l, 2, 0);
    int at = -1, r = 0;
    for (int i = 0; i < 8; i++)
        if (pw[i].hash == h) {
            at = i;
            break;
        }
    if (!(S.allow & MAY_PROW))
        r = 2;
    else if (op == 4)
        r = S.prow_in;
    else if (!h)
        r = 1;
    else if (op == 0) {
        if (at < 0)
            for (int i = 0; i < 8 && at < 0; i++)
                if (!pw[i].hash) pw[at = i] = {h, 0};
        r = at < 0;
        if (!r) S.prow_want = 1;
    } else if (at < 0)
        r = 1;
    else if (op == 1 || op == 3) {
        if (pr.hash == h) pr_back();
        if (op == 1) pw[at] = {};
    } else if (S.prow_in == 2)
        r = 2;
    else {
        const bool other = pr.hash != h;
        if (other) {
            pr_back();
            pr.hash = h;
        }
        pr.want[0] = lua_toboolean(l, 3);
        pr.want[1] = 1;
        if (const u64 p = pw[at].at; p && pr_in(p - 8, 12) && *(const u32 *)p == h && !(pr_take(p) && pr_put())) {
            r = 2;
            if (other) memset(&pr, 0, sizeof pr);
        } // not seen yet, or gone: when the script writes it again
    }
    lua_pushnumber(l, r);
    return 1;
}
#pragma clang attribute pop
