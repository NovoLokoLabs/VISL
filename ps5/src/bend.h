// How far the metal of a car bends in a crash, and who is thrown through the windscreen; after VISE's
// vehicle_durability.cpp (letilav0, MIT). Off with "crash" in off.txt. Included by core.cpp after glass.h.
//   0x2272120 (metal, seconds, corners) bends the metal of one car: +0x24 how many rows, +0x28 rows of 0x80: +0 flags
//   (1 locked, 4 fading), +4 softness (1 / strength), +0x0C 29 numbers: the bend. Runs on the game's physics threads.
//   0x7CB4AA0 (person, car, hit, force, limit, always) -> thrown?; 0x1A393A0 (car, bone id, 1, 0) -> is that window
//   still in the car
struct bend_rule {
    float lo, hi, keep;
};
enum { BEND_RULES = 32, BEND_ROWS = 40, BEND_NUMS = 29 };
static struct {
    volatile u32 seq, n;
    bend_rule r[BEND_RULES];
} bend;
static volatile u32 bend_rows, thrown_on, thrown_no, thrown_yes;
static volatile u64 bend_calls, bend_want, bend_kept, bend_same;
#ifdef VM_PC
extern "C" {
void pc_bend(u8 *metal, float s, void *corners);
u32 pc_thrown(u8 *, u8 *, void *, float, float, u32);
u64 pc_window(u8 *car, int id);
}
#define vm_bend_game pc_bend
#define THROWN pc_thrown
#define WINDOW(car, id) pc_window(car, id)
#else
extern "C" void vm_bend_game(u8 *metal, float s, void *corners);
#define THROWN ((u32 (*)(u8 *, u8 *, void *, float, float, u32))(S.base + 0x7CB4AA0u))
#define WINDOW(car, id) ((u64 (*)(u8 *, int, u32, u32))(S.base + 0x1A393A0u))(car, id, 1, 0)
#endif
static int bend_get(bend_rule *to) { // the rules as they are now; 0 = none, or just being changed
    for (int t = 0; t < 4; t++) {
        const u32 a = __atomic_load_n(&bend.seq, __ATOMIC_ACQUIRE);
        if (a & 1) continue;
        u32 n = bend.n;
        if (n > BEND_RULES) n = 0;
        __builtin_memcpy(to, bend.r, n * sizeof *to);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (bend.seq == a) return (int)n;
    }
    return 0;
}
static bool bend_fine(float f) {
    u32 b;
    __builtin_memcpy(&b, &f, 4);
    return (b & 0x7F800000) != 0x7F800000;
}
static float bend_most(const float *a, const float *b) {
    float m = 0;
    for (int i = 1; i < BEND_NUMS; i++) {
        const float d = b[i] > a[i] ? b[i] - a[i] : a[i] - b[i];
        if (d < 10 && d > m) m = d;
    }
    return m;
}
extern "C" void vm_bend(u8 *metal, float seconds, void *corners) {
    bend_rule rules[BEND_RULES];
    const int n = bend.n && S.on ? bend_get(rules) : 0;
    __atomic_add_fetch(&bend_calls, 1, __ATOMIC_RELAXED);
    const u32 count = n && metal ? *(u32 *)(metal + 0x24) : 0;
    u8 *rows = count && count <= BEND_ROWS ? *(u8 **)(metal + 0x28) : 0;
    float keep[BEND_ROWS];
    int hits = 0;
    if (rows)
        for (u32 i = 0; i < count; i++) {
            const u8 *r = rows + i * 0x80;
            const float soft = *(const float *)(r + 4);
            keep[i] = -1;
            if ((r[0] & 5) || !(soft > 0) || !bend_fine(soft)) continue;
            const float strong = 1.0f / soft;
            if (!bend_fine(strong)) continue;
            for (int k = 0; k < n; k++)
                if (strong >= rules[k].lo && (rules[k].hi == 0 || strong < rules[k].hi)) {
                    keep[i] = rules[k].keep;
                    hits++;
                    break;
                }
        }
    if (!hits) {
        __atomic_add_fetch(&bend_same, 1, __ATOMIC_RELAXED);
        vm_bend_game(metal, seconds, corners);
        return;
    }
    float *was = (float *)__builtin_alloca(hits * BEND_NUMS * 4), *w = was;
    for (u32 i = 0; i < count; i++)
        if (keep[i] >= 0) {
            __builtin_memcpy(w, rows + i * 0x80 + 0xC, BEND_NUMS * 4);
            w += BEND_NUMS;
        }
    vm_bend_game(metal, seconds, corners);
    if (*(u8 **)(metal + 0x28) != rows || *(u32 *)(metal + 0x24) != count) return;
    w = was;
    double want = 0, kept = 0;
    for (u32 i = 0; i < count; i++)
        if (keep[i] >= 0) {
            float now[BEND_NUMS], *at = (float *)(rows + i * 0x80 + 0xC);
            __builtin_memcpy(now, at, sizeof now);
            want += bend_most(w, now);
            if (keep[i] != 1)
                for (int f = 0; f < BEND_NUMS; f++) {
                    const float v = w[f] + (now[f] - w[f]) * keep[i];
                    if (bend_fine(v) && v != now[f]) at[f] = now[f] = v;
                }
            kept += bend_most(w, now);
            w += BEND_NUMS;
        }
    __atomic_add_fetch(&bend_rows, hits, __ATOMIC_RELAXED);
    __atomic_add_fetch(&bend_want, (u64)(want * 1e6), __ATOMIC_RELAXED);
    __atomic_add_fetch(&bend_kept, (u64)(kept * 1e6), __ATOMIC_RELAXED);
}
extern "C" u32 vm_thrown(u8 *person, u8 *car, void *hit, float force, float limit, u32 always) {
    const u32 out = THROWN(person, car, hit, force, limit, always);
    if (!(out & 0xFF) || !thrown_on || !S.on || !car || car[0x30] != 2) return out;
    const u8 *s = (const u8 *)G_CALL(0x174910u, *(u32 *)(car + 0x9C), 0);
    if (s && (*(u32 *)(s + 0x254) >> 15 & 1) && (WINDOW(car, 0x51) & 0xFF)) {
        __atomic_add_fetch(&thrown_no, 1, __ATOMIC_RELAXED);
        return 0;
    }
    __atomic_add_fetch(&thrown_yes, 1, __ATOMIC_RELAXED);
    return out;
}
static int l_bend(lua_State *l) { // {lo,hi,keep, lo,hi,keep, ..} | nil -> hook (0 asked, 1 in, 2 refused), cars, rows
                                  // changed, wanted, kept, cars left alone
    if (lua_istable(l, 1)) {
        bend_rule r[BEND_RULES];
        int n = lua_objlen(l, 1) / 3;
        if (n > BEND_RULES) n = BEND_RULES;
        if (!(S.allow & MAY_CRASH)) n = 0;
        for (int i = 0; i < n * 3; i++) {
            lua_rawgeti(l, 1, i + 1);
            ((float *)r)[i] = (float)lua_tonumber(l, -1);
            lua_pop(l, 1);
        }
        __atomic_add_fetch(&bend.seq, 1, __ATOMIC_ACQ_REL);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        __builtin_memcpy(bend.r, r, n * sizeof *r);
        bend.n = n;
        __atomic_add_fetch(&bend.seq, 1, __ATOMIC_ACQ_REL);
        if (n) S.bend_want = 1;
    }
    lua_pushnumber(l, S.bend_in);
    lua_pushnumber(l, (double)bend_calls);
    lua_pushnumber(l, bend_rows);
    lua_pushnumber(l, (double)bend_want);
    lua_pushnumber(l, (double)bend_kept);
    lua_pushnumber(l, (double)bend_same);
    return 6;
}
static int l_thrown(lua_State *l) { // on | off | nil -> hook, thrown, kept in the car
    if (!lua_isnoneornil(l, 1)) {
        const bool on = lua_toboolean(l, 1) && (S.allow & MAY_CRASH);
        if (on) S.thrown_want = 1;
        thrown_on = on;
    }
    lua_pushnumber(l, S.thrown_in);
    lua_pushnumber(l, thrown_yes);
    lua_pushnumber(l, thrown_no);
    return 3;
}
