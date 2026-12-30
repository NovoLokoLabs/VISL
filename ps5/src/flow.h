// The story jump: calls functions of the game's own story scripts, on the visit of the story's script itself, as VISE's
// story_flow.cpp does (letilav0, MIT; layouts after ViceHook, MIT). Which functions and when is decided in
// lib/visl_story.luau. Off with "story" in off.txt. Included by core.cpp.
//   0x124F2D0 (thread, { offset, 0, program }, how many, arguments, result, how many results): the game's own "call a
//   script function"; state +0x10: 1 before, 2 when it came to its end 0xF9A650 (kind, 0): a new object of the scripts
static int visit_fn = LUA_NOREF;
static u8 *visit_th;
static u64 visit_root, visit_shared;
static struct {
    u32 h;
    bool back;
    u64 heap;
} halted; // a mod stopped the story (setFlowRunning): the controller it stopped. back: that mod is gone, or VISL goes:
          // the story goes on again
#ifdef VM_PC
extern "C" int pc_engine(int op, uint64_t a, uint64_t b, const uint64_t *args, int n, uint64_t *out);
#endif
static int l_visit(lua_State *l) {
    if (lua_isboolean(l, 1)) {
        halted.back = halted.h != 0;
        return 0;
    }
    if (visit_fn != LUA_NOREF) lua_unref(l, visit_fn);
    visit_fn = LUA_NOREF;
    if (lua_isfunction(l, 1)) visit_fn = lua_ref(l, 1);
    return 0;
}
static u64 strong_at(u32 h) { // where the object is now
    const u64 o = script_heap();
    const u32 i = h >> 4 & 0xFFFFFF;
    if (!o || (h & 0x8000000F) != 0x80000002u) return 0;
    const u64 rows = *(u64 *)(o + 0x1628);
    const u32 n = *(u32 *)(o + 0x1630), size = *(u32 *)(o + 0x1634);
    if (i >= n || size < 8 || size > 4096 || !readable(rows + (u64)i * size, 8)) return 0;
    const u64 v = *(u64 *)(rows + (u64)i * size);
    return v >> 56 ? v & 0xFFFFFFFFFFFFFFull : 0;
}
// 0 program, offset, { arguments } -> result | nil (not run) | false (did not come to its end); 1 kind -> object; 2
// object -> handle; 3 handle -> object; 4 handle: let go; 5 handle: of the story a mod stopped, 0 none; 6 is that one
// still of this heap?
static bool script_call(u64 prog, u32 off, const u64 *v, int n, u64 *r) {
#ifdef VM_PC
    return pc_engine(0, prog, off, v, n, r) != 0;
#else
    struct {
        u32 off, none;
        u64 prog;
    } fn = {off, 0, prog};
    volatile u8 *st = visit_th + 0x10;
    const u8 was = *st;
    *st = 1;
    ((void (*)(void *, void *, u32, const u64 *, u64 *, u32))(S.base + 0x124F2D0u))(visit_th, &fn, (u32)n, v, r, 1);
    const bool ok = *st == 2;
    *st = was;
    return ok;
#endif
}
static int l_engine(lua_State *l) {
    const int op = (int)num(l, 1, 0, 6, "0..6");
    if (!visit_th || !(S.allow & MAY_STORY)) {
        lua_pushnil(l);
        return 1;
    }
    const u64 a = addr(l, 2);
    if (op == 5) {
        halted = {(u32)a, false, script_heap()};
        return 0;
    }
    if (op == 6) {
        lua_pushnumber(l, halted.h && halted.heap == script_heap());
        return 1;
    }
    if (!op) {
        u64 v[8] = {}, r = 0;
        const u32 off = (u32)num(l, 3, 0, 4294967295., "a place");
        luaL_checktype(l, 4, LUA_TTABLE);
        const int n = lua_objlen(l, 4);
        if (n > 8) luaL_errorL(l, "8 arguments at most");
        for (int i = 0; i < n; i++) {
            lua_rawgeti(l, 4, i + 1);
            v[i] = (u64)luaL_checknumber(l, -1);
            lua_pop(l, 1);
        }
#ifndef VM_PC
        if (!readable(a, 0x150) || off >= *(u32 *)(a + 0xF8)) {
            lua_pushnil(l);
            return 1;
        }
#endif
        const bool ok = script_call(a, off, v, n, &r);
        if (ok)
            lua_pushnumber(l, (double)r);
        else
            lua_pushboolean(l, 0);
        return 1;
    }
#ifdef VM_PC
    u64 r = 0;
    pc_engine(op, a, 0, 0, 0, &r);
    lua_pushnumber(l, (double)r);
    return 1;
#else
    u64 r = 0;
    u32 w[4] = {};
    if (op == 1)
        r = ((u64 (*)(u64, u64))(S.base + 0xF9A650u))(a, 0);
    else if (op == 2) {
        const u64 o = script_heap();
        if (o && (~*(u64 *)(o + 0x1620) & 0xFFFF00000000ull)) {
            strong(w, a);
            r = w[0];
        }
    } else if (op == 3)
        r = strong_at((u32)a);
    else {
        w[0] = (u32)a;
        strong(w, 0);
    }
    lua_pushnumber(l, (double)r);
    return 1;
#endif
}
static void visit_run() {
    t_limit = now_us() + 60000;
    lua_getref(L, visit_fn);
    lua_pushnumber(L, (double)(u64)visit_th);
    lua_pushnumber(L, (double)visit_root);
    if (lua_pcall(L, 2, 0, 0)) {
        S.faults++;
        logz("story: error:");
        if (const char *e = lua_tostring(L, -1)) logz(e);
    }
    lua_settop(L, 0);
}
static bool story_script(
    u8 *th) { // does this script use the story's (17CA1D94), the shared (08D17348) and the modes' program (0E8E47D1)?
#ifdef VM_PC
    visit_root = pc_vmobj(0x17CA1D94);
    return true;
#else
    u8 *f = *(u8 **)(th + 0x48);
    int k = 0;
    for (; k < 64 && !*(u64 *)(f + 0x18); k++) f -= 0x38;
    if (k == 64) return false;
    const u64 p = *(u64 *)(f + 8);
    if (!p) return false;
    static struct {
        u64 p, t, sh;
        bool yes;
    } had[64];
    auto &h = had[p >> 4 & 63];
    if (!readable(p + 0x144, 12)) return false;
    const u64 t = *(u64 *)(p + 0x148);
    if (h.p != p || h.t != t) {
        const u32 n = *(u32 *)(p + 0x144);
        u32 got = 0;
        h.sh = 0;
        if (n && n <= 512 && readable(t, n * 24))
            for (u32 i = 0; i < n; i++) {
                const u32 x = *(u32 *)(t + i * 24 + 8);
                if (x == 0x08D17348u) h.sh = *(u64 *)(t + i * 24);
                got |= x == 0x17CA1D94u ? 1 : x == 0x08D17348u ? 2 : x == 0x0E8E47D1u ? 4 : 0;
            }
        h.p = p;
        h.t = t;
        h.yes = got == 7;
    }
    visit_root = p;
    visit_shared = h.sh;
    return h.yes;
#endif
}
static u64 halted_obj(int op) { // 3 where it is, 4 let go
    u64 r = 0;
#ifdef VM_PC
    pc_engine(op, halted.h, 0, 0, 0, &r);
#else
    if (op == 3)
        r = strong_at(halted.h);
    else {
        u32 w[4] = {halted.h};
        strong(w, 0);
    }
#endif
    return r;
}
static void flow_back() { // StartFlow, once no mission runs (when one ends the game starts the story itself, then this
                          // changes nothing) and no jump is on its way
    if (halted.heap == script_heap()) {
        const u64 o = halted_obj(3), m = S.base + 0xCC5CEC0u;
        if (o && readable(o, 64)) {
            if (!readable(m, 1) || *(volatile u8 *)m || *(volatile u8 *)(o + 56)) return;
            u64 r = 0;
            logz(script_call(visit_shared, 0x38B381, &o, 1, &r)
                     ? "the story goes on: the mod that had stopped it is gone"
                     : "the story could not be started again: load your save");
        }
        halted_obj(4);
    }
    halted = {};
}
static bool story_back() {
    return halted.back;
}
static void flow_leave() {
    halted.back = halted.h != 0;
}
static void visit(u8 *th) {
    if (halted.back && (S.allow & MAY_STORY) && owned(th) && story_script(th)) {
        visit_th = th;
#ifdef VM_PC
        flow_back();
#else
        if (readable(visit_shared, 0x150) && 0x38B381 < *(u32 *)(visit_shared + 0xF8))
            on_stack(flow_back, (u8 *)((u64)(own_stack + OWN_STACK) & ~63ull));
#endif
        visit_th = 0;
    }
    if (visit_fn == LUA_NOREF || !(S.allow & MAY_STORY) || !L || !owned(th) || !story_script(th)) return;
    visit_th = th;
#ifdef VM_PC
    visit_run();
#else
    on_stack(visit_run, (u8 *)((u64)(own_stack + OWN_STACK) & ~63ull));
    if (*(u64 *)own_stack != 0x4B434154534C5349ull) {
        S.on = 0;
        S.faults++;
        logz("the mods' own stack was too small: stopped");
    }
#endif
    visit_th = 0;
}
