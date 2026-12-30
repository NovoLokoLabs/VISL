// The game's own saving held back for a while (ViceHook's holdGameSaves, dropHeldSaves, autosaveRunning, holdPauseSave:
// after its trace.cpp, MIT). A save that a script of the game asks for while a mod holds them is noted, answered with 0
// (not taken: the scripts of the game drop that answer) and asked for again as soon as nobody holds it any more. Saves
// of mods are never held. Included by core.cpp.
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
#define HELD_MOST 300000000ll // a held save waits 5 minutes at most, however long the hold is renewed
#define HELD_TRY 10000000ll   // the game says no to it: tried again each frame, for 10 s
static volatile u32 sv_wait, sv_hot, ps_no, ps_hot;
static volatile i64 sv_till, sv_since[3];
static i64 sv_free[3];
static volatile double ps_till;
static double ps_clock,
    ps_said = -1e9; // hot: a mod has asked for it; the clock of the pause menu's part runs only while scripts run
extern "C" int
vm_save_hold(cells *x, int kind) { // 0 a save in memory (what: 0 or 1), 1 the autosave on the free map -> 1: not now
    if (!S.on || !sv_hot || !x || x->n < 0 || on_script()) return 0;
    u32 b = 2;
    if (!kind) {
        if (x->n < 1 || (u32)x->a[0] > 1) return 0;
        b = (u32)x->a[0];
    }
    const i64 t = now_us();
    if (t >= __atomic_load_n(&sv_till, __ATOMIC_ACQUIRE)) return 0;
    if (!(sv_wait >> b & 1)) {
        sv_since[b] = t;
        __atomic_or_fetch(&sv_wait, 1u << b, __ATOMIC_ACQ_REL);
    }
    S.save_held = 1;
    if (x->r) x->r[0] = 0;
    return 1;
}
extern "C" int vm_pause_hold(const u8 *msg) { // "save" or "pause_save" was picked in the pause menu -> 1: the game's
                                              // own "no", as when a save is on its way
    if (!S.on || !ps_hot || !(ps_till > ps_clock)) return 0;
    const u32 id = *(const u32 *)(msg + 0x18);
    if (id != 0x20B21257u && id != 0xC817E308u) return 0;
    __atomic_add_fetch(&ps_no, 1, __ATOMIC_RELAXED);
    ps_said = ps_clock;
    return 1;
}
static bool story_back(); // flow.h: the story a mod stopped is not started again yet
static void hold_let(u32 b) {
    __atomic_and_fetch(&sv_wait, ~(1u << b), __ATOMIC_ACQ_REL);
    sv_free[b] = 0;
}
static void hold_tick(i64 t, double dt) { // at the end of a frame
    ps_clock += dt;
    const u32 w = __atomic_load_n(&sv_wait, __ATOMIC_ACQUIRE);
    if (!w) {
        S.save_held = story_back();
        return;
    }
    for (u32 b = 0; b < 3; b++)
        if (w >> b & 1) {
            if (t < sv_till && t - sv_since[b] < HELD_MOST) {
                sv_free[b] = 0;
                continue;
            }
            if (!sv_free[b]) {
                sv_free[b] = t;
                if (t < sv_till)
                    logz("saves: one was held for 5 minutes, it is made now although a mod still holds them");
            }
            alignas(32) u64 q[4] = {b}, r[16] = {};
            char mod[48];
            memcpy(mod, S.now_mod, 48);
            memcpy(S.now_mod, "a held save", 12);
            game_cmd(b == 2 ? 0x6CC5EF0u : 0x6BD1950u, q, b == 2 ? 0 : 1, r);
            memcpy(S.now_mod, mod, 48);
            if (r[0] & 0xFF) {
                hold_let(b);
                logv("saves: the held one (%u) is made now", b);
            } else if (t - sv_free[b] > HELD_TRY) {
                hold_let(b);
                logv("saves: the game did not take the held one (%u) for 10 s, it is dropped", b);
            }
        }
    S.save_held = sv_wait != 0 || story_back();
}
static void hold_end() {
    __atomic_store_n(&sv_till, 0, __ATOMIC_RELEASE);
    ps_till = 0;
}
// 0 ms: hold the game's saves (0: let go) -> 0 not ready yet, 1 yes, 2 not possible; which wait | 1 bits: forget them |
// 2: does the autosave run -> 1, 0, -1 | 3 ms: the pause menu's Save -> as 0 | 4 -> how many were refused, ms since the
// last one | 5 which: only the state
static int l_hold(lua_State *l) {
    const int op = (int)luaL_checkinteger(l, 1);
    const double v = luaL_optnumber(l, 2, 0);
    const bool may = S.allow & MAY_SAVE;
    if (op == 0) {
        if (!may) {
            lua_pushnumber(l, 2);
            return 1;
        }
        if (v > 0) {
            sv_hot = 1;
            S.save_want = 1;
        }
        __atomic_store_n(&sv_till, v > 0 ? now_us() + (i64)((v < 600000 ? v : 600000) * 1000) : 0, __ATOMIC_RELEASE);
        if (v <= 0 && !S.save_want)
            lua_pushnumber(l, 1);
        else
            lua_pushnumber(l, S.save_in);
        lua_pushnumber(l, sv_wait);
        return 2;
    }
    if (op == 1) {
        for (u32 b = 0; b < 3; b++)
            if ((u32)v >> b & 1) hold_let(b);
        return 0;
    }
    if (op == 2) {
        const u64 p = S.base + 0xC042F20u;
        u64 j = 0;
        if (may && readable(p, 8)) j = *(const u64 *)p;
        lua_pushnumber(l, !may || !readable(p, 8) ? -1
                          : !j                    ? 0
                          : !readable(j + 8, 4)   ? -1
                                                  : *(const u32 *)(j + 8) == 1);
        return 1;
    }
    if (op == 3) {
        if (v > 0) {
            if (!may) {
                lua_pushnumber(l, 2);
                return 1;
            }
            ps_hot = 1;
            S.psave_want = 1;
            ps_till = ps_clock + (v < 600000 ? v : 600000);
        } else
            ps_till = 0;
        lua_pushnumber(l, v > 0 ? S.psave_in : 1);
        return 1;
    }
    if (op == 5) {
        lua_pushnumber(l, !may ? 2 : v ? S.psave_in : S.save_in);
        return 1;
    }
    lua_pushnumber(l, ps_no);
    lua_pushnumber(l, ps_clock - ps_said);
    return 2;
}
#pragma clang attribute pop
