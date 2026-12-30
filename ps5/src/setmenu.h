// Rows of mods in the game's own Settings menu (Display page, at its end). The game builds a page from the members of
// its settings; right after that VISL gives the game's own row maker (0x52C0010) one made-up member per row, so the row
// is the game's in every way. The hook goes in when a mod adds its first row.
struct srow {
    u64 rec[3], member[2], box[2];
    u8 desc[0x30], w[0x50];
    u32 value, state;
}; // state 0 free, 1 being filled, 2 shown; a row the menu still shows may write into value: nothing here is ever given
   // back
static srow *srows;
static u32 srow_next;
static u64 srow_vt[3];
extern "C" const void *vm_row_get(const u64 *box, u32 id) {
    static const struct {
        u32 at, to;
    } A[] = {{0xE799360u, 0},    {0xE79935Cu, 8},    {0xE799380u, 0x10}, {0xE799384u, 0x14}, {0xE799350u, 0x18},
             {0xE556850u, 0x20}, {0xE799358u, 0x24}, {0xE5606C8u, 0x34}, {0xE5606D8u, 0x38}, {0xE560718u, 0x3C},
             {0xE75A7F0u, 0x40}, {0xE75A800u, 0x44}, {0xE7C4668u, 0x48}, {0xE79938Cu, 0x4C}};
    for (auto &a : A)
        if (*(const u32 *)(S.base + a.at) == id) return (const u8 *)box[1] + a.to;
    return 0;
}
extern "C" bool vm_row_has(const u64 *box, u32 id) {
    return vm_row_get(box, id) != 0;
}
extern "C" void vm_rows(u8 *page) {
    srow *all = __atomic_load_n(&srows, __ATOMIC_ACQUIRE);
    if (!S.on || !all) return;
    static const u64 none[18] = {};
    u64 ctx[4] = {(u64)none, (u64)none, *(u32 *)(page + 0x22C), (u64)page};
    for (int i = 0; i < 64; i++)
        if (__atomic_load_n(&all[i].state, __ATOMIC_ACQUIRE) == 2) {
#ifdef VM_PC
            extern void pc_row(u64 *, u64 *);
            pc_row(ctx, all[i].rec);
#else
            ((void (*)(u64 *, u64 *))(S.base + 0x52C0010u))(ctx, all[i].rec);
#endif
            S.rows_made++;
        }
}
// 0 -> a free row; 1 row, type (0 switch, 5 whole number, 7 number), section, words, more words, order, min, max, step,
// value: show it; 2 row -> its value; 3 row, value; 4 row: away
static int l_setrow(lua_State *l) {
    const int op = (int)num(l, 1, 0, 4, "0..4");
    if (!op) {
        if (!srows) {
            srow *m = (srow *)h_alloc(64 * sizeof(srow));
            if (!m) return 0;
            memset(m, 0, 64 * sizeof(srow));
            srow_vt[0] = (u64)vm_row_has;
            srow_vt[1] = (u64)vm_row_get;
            srow_vt[2] = S.base + 0x1A1C230u;
            __atomic_store_n(&srows, m, __ATOMIC_RELEASE);
        }
        for (u32 k = 0; k < 64; k++) {
            const u32 i = (srow_next + k) % 64;
            if (!srows[i].state) {
                srows[i].state = 1;
                srow_next = i + 1;
                lua_pushnumber(l, i);
                return 1;
            }
        }
        return 0;
    }
    if (!srows) return 0;
    srow &r = srows[(int)num(l, 2, 0, 63, "a row")];
    if (!r.state) return 0;
    const u8 ty = r.desc[0x1C];
    const auto set = [&](int at) {
        const double v = lua_isboolean(l, at) ? lua_toboolean(l, at) : num(l, at, -1e9, 1e9, "a value");
        u32 b = 0;
        if (r.desc[0x1C] == 7) {
            const float f = (float)v;
            memcpy(&b, &f, 4);
        } else
            b = r.desc[0x1C] ? (u32)(i32)v : v != 0;
        __atomic_store_n(&r.value, b, __ATOMIC_RELEASE);
        return v;
    };
    if (op == 1) {
        const int t = (int)num(l, 3, 0, 7, "0, 5 or 7");
        const auto U = [&](int i) { return (u32)num(l, i, 0, 4294967295., "a number"); };
        memset(r.desc, 0, sizeof r.desc);
        memset(r.w, 0, sizeof r.w);
        r.desc[0x1C] = (u8)t;
        r.desc[0x1E] = 1;
        r.desc[0x20] = r.desc[0x21] = 0xFF;
        const double v = set(11);
        memcpy(r.desc + 0x24, &v, 8);
        const u32 name = 0x5E700000u + (u32)(&r - srows);
        memcpy(r.desc + 0x18, &name, 4);
        const u64 box = (u64)r.box;
        memcpy(r.desc, &box, 8);
        u32 *w = (u32 *)r.w;
        w[0] = w[1] = 0x8CB118F1u;
        w[2] = U(4);
        w[4] = U(5);
        w[5] = U(6);
        w[6] = t == 5;
        w[9] = U(7);
        for (int k = 0; k < 3; k++) {
            const double q = num(l, 8 + k, -1e9, 1e9, "a number");
            if (t == 7)
                ((float *)w)[16 + k] = (float)q;
            else
                ((i32 *)w)[13 + k] = (i32)q;
        }
        r.box[0] = (u64)srow_vt;
        r.box[1] = (u64)r.w;
        r.member[0] = S.base + 0xA291370u;
        r.member[1] = (u64)r.desc;
        r.rec[0] = (u64)r.member;
        r.rec[1] = 0;
        r.rec[2] = (u64)&r.value;
        __atomic_store_n(&r.state, 2, __ATOMIC_RELEASE);
        S.rows_want = 1;
        lua_pushboolean(l, S.rows_in != 2);
        return 1;
    }
    if (op == 2) {
        const u32 b = __atomic_load_n(&r.value, __ATOMIC_ACQUIRE);
        if (ty == 7) {
            float f;
            memcpy(&f, &b, 4);
            lua_pushnumber(l, f);
        } else if (ty)
            lua_pushnumber(l, (i32)b);
        else
            lua_pushboolean(l, b & 0xFF);
        return 1;
    }
    if (op == 3) {
        set(3);
        return 0;
    }
    __atomic_store_n(&r.state, 0, __ATOMIC_RELEASE);
    return 0;
}
