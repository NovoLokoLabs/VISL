// Native plugins (.visl): VISE's plugin functions (sdk/include/vise.h, VISE by letilav0, MIT) offered from the core.
// The payload puts the plugin's image into the game and connects its functions; here it is started, called every frame,
// and given events, game commands and hooks.
#include "vise.h"
struct plug {
    u32 used, id;
    char name[48];
    u64 shut;
    vise_host_api_v1 api;
};
struct ptick {
    plug *p;
    vise_tick_fn fn;
    void *user;
    u32 gen;
    i64 last;
};
struct psub {
    plug *p;
    vise_event_fn fn;
    void *user;
    u32 gen;
    char name[VISE_EVENT_MAX_NAME_BYTES + 1];
};
struct phook {
    plug *p;
    u32 gen, slot;
};
struct pev {
    pev *next;
    u32 skip, nn, nj;
    char d[1];
};
struct pall {
    plug plugs[PLUG_N];
    ptick ticks[64];
    psub subs[64];
    phook hooks[SLOT_N];
    struct {
        plug *p;
        vise_hud_fn fn;
        void *user;
        u32 gen;
    } huds[16];
};
static pall *pa; // made with the first plugin
#define plugs pa->plugs
#define pticks pa->ticks
#define psubs pa->subs
#define phooks pa->hooks
static u32 pgen;
static int r_emit;
static lua_State *cur; // where Lua stands when a plugin is called
static volatile u32 ev_lock;
static pev *ev_first, *ev_last;
static u32 ev_n;
static bool on_script();
// the game runs its scripts on several threads: a plugin called from the game waits for its turn (at most 5 ms). 0 no
// turn, 1 it has it (visl_leave gives it back), 2 it had it already
extern "C" int visl_enter() {
    if (on_script()) return 2;
    for (const i64 t = now_us(); __atomic_exchange_n(&busy, 1, __ATOMIC_ACQUIRE); __builtin_ia32_pause())
        if (now_us() - t > 5000) return 0;
    __atomic_store_n(&holder, me(), __ATOMIC_RELAXED);
    return 1;
}
extern "C" void visl_leave() {
    __atomic_store_n(&holder, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
}
static bool on_script() {
    return __atomic_load_n(&busy, __ATOMIC_ACQUIRE) && __atomic_load_n(&holder, __ATOMIC_RELAXED) == me();
}
static void spin(volatile u32 *l) {
    while (__atomic_exchange_n(l, 1, __ATOMIC_ACQUIRE)) __builtin_ia32_pause();
}
static void unspin(volatile u32 *l) {
    __atomic_store_n(l, 0, __ATOMIC_RELEASE);
}
static lua_State *now_l() {
    return asker ? asker : cur ? cur : L;
}
static plug *cur_p; // whose code runs now
struct as_plug {
    char was[48];
    plug *wp;
    u32 row, home;
    as_plug(plug *p) {
        home = mt_home;
        row = mt_who(p->name, true);
        mt_home = mt_at;
        wp = cur_p;
        cur_p = p;
        memcpy(was, S.now_mod, 48);
        memcpy(S.now_mod, p->name, 48);
    }
    ~as_plug() {
        cur_p = wp;
        memcpy(S.now_mod, was, 48);
        mt_home = home;
        mt_go(row);
    }
}; // for the crash warning and the speed meter
static void plog(const plug *p, const char *t, size_t n) {
    char b[900];
    int k = snprintf(b, sizeof b, "[%s] ", p->name);
    if (n > sizeof b - k) n = sizeof b - k;
    memcpy(b + k, t, n);
    logs(b, k + n);
}
static void plogz(const plug *p, const char *t) {
    plog(p, t, strlen(t));
}
#define P ((plug *)c)
#define OKP (c && P->used)
static vise_status_t not_yet(void *c, const char *what) {
    if (OKP) {
        char b[96];
        snprintf(b, sizeof b, "asked for %s: VISL does not have that yet", what);
        plogz(P, b);
    }
    return VISE_ERR_NOT_SUPPORTED;
}
static void h_log(void *c, vise_log_level_t v, vise_str_view_t m) {
    if (!OKP || !m.data) return;
    if (v >= VISE_LOG_WARN) {
        char b[600];
        size_t n = m.len < 580 ? m.len : 580;
        memcpy(b, v == VISE_LOG_ERROR ? "ERROR: " : "warning: ", 9);
        const int k = v == VISE_LOG_ERROR ? 7 : 9;
        memcpy(b + k, m.data, n);
        plog(P, b, k + n);
    } else
        plog(P, m.data, m.len);
}
static vise_status_t h_tick(void *c, vise_tick_fn fn, void *user, vise_handle_t *o) {
    if (!OKP || !fn || !o) return VISE_ERR_INVALID_ARG;
    if (!on_script()) return VISE_ERR_UNAVAILABLE;
    for (u32 i = 0; i < 64; i++)
        if (!pticks[i].p) {
            pticks[i] = {P, fn, user, ++pgen, 0};
            *o = {i + 1, pgen};
            return VISE_OK;
        }
    return VISE_ERR_OUT_OF_MEMORY;
}
static vise_status_t h_untick(void *c, vise_handle_t h) {
    if (!OKP || !h.id) return VISE_ERR_INVALID_ARG;
    if (h.id > 64 || pticks[h.id - 1].p != P || pticks[h.id - 1].gen != h.generation) return VISE_ERR_NOT_FOUND;
    pticks[h.id - 1].p = 0;
    return VISE_OK;
}
static bool is(vise_str_view_t v, const char *s) {
    return v.data && v.len == strlen(s) && !memcmp(v.data, s, v.len);
}
static vise_status_t h_cap(void *c, vise_str_view_t n, int32_t *o) {
    if (!OKP || !o) return VISE_ERR_INVALID_ARG;
    *o = is(n, "script_tick") || is(n, "events") || is(n, "natives") || is(n, "target_image") ||
         (is(n, "hooks") && S.plug_at);
    return VISE_OK;
}
static vise_status_t h_ui(void *c, vise_str_view_t, vise_ui_fn, void *, vise_handle_t *) {
    return not_yet(c, "a menu tab");
}
static vise_status_t h_none(void *c, vise_handle_t) {
    return OKP ? VISE_ERR_NOT_FOUND : VISE_ERR_INVALID_ARG;
}
static vise_status_t h_native(void *c, u64 id, vise_native_ctx_v1 *k) {
    if (!OKP || !k || k->size != sizeof *k || k->flags || k->arg_count > VISE_NATIVE_MAX_ARGS)
        return VISE_ERR_INVALID_ARG;
    if (!on_script()) return VISE_ERR_UNAVAILABLE;
    const vm_nat *n = nat_find(id, 0);
    if (!n) return VISE_ERR_NOT_FOUND;
    alignas(32) u64 a[VISE_NATIVE_MAX_ARGS + 4], r[16];
    memset(a, 0, sizeof a);
    memset(r, 0, sizeof r);
    memcpy(a, k->args, k->arg_count * 8);
    struct {
        void *args, *ret;
        i32 argc, pad;
    } x = {a, r, (i32)k->arg_count, 0};
    lua_State *const was = asker;
    const u32 nat = S.now_native;
    asker = now_l();
    S.now_native = rva_of(n);
    if (!own_sprite(rva_of(n), a, k->arg_count, r) && !own_car(rva_of(n), a, k->arg_count, r))
#ifdef VM_PC
        pc_native(rva_of(n), &x);
#else
        ((void (*)(void *))(S.base + rva_of(n)))(&x);
#endif
    S.now_native = nat;
    asker = was;
    memcpy(k->returns, r, sizeof k->returns);
    k->return_count = VISE_NATIVE_MAX_RETURNS;
    return VISE_OK;
}
static vise_status_t h_iface(void *c, uint32_t, uint32_t, vise_native_ctx_v1 *) {
    return not_yet(c, "a typed interface");
}
static vise_status_t h_name(void *c, vise_str_view_t n, u64 *o) {
    if (!OKP || !n.data || !n.len || !o) return VISE_ERR_INVALID_ARG;
    const vm_nat *t = nat_find(fnv(n.data, n.len), 1);
    if (!t) return VISE_ERR_NOT_FOUND;
    const vm_nat *a = (const vm_nat *)S.nat;
    for (u32 i = 0; i < S.nat_n; i++)
        if (a[i].rva == rva_of(t)) {
            *o = a[i].key;
            return VISE_OK;
        }
    return VISE_ERR_NOT_FOUND;
}
static vise_status_t h_menu(void *c, int32_t *o) {
    if (!OKP || !o) return VISE_ERR_INVALID_ARG;
    *o = 0;
    return VISE_OK;
}
static vise_status_t h_image(void *c, vise_target_image_info_v1 *o) {
    if (!OKP || !o || o->size != sizeof *o) return VISE_ERR_INVALID_ARG;
    static const char B[] = "ps5-01.002.001";
    o->coff_timestamp = 0;
    o->base_address = S.base;
    o->image_size = VM_RVA;
    o->build = {B, sizeof B - 1};
    return VISE_OK;
}
static vise_status_t h_sub(void *c, vise_str_view_t n, vise_event_fn fn, void *user, vise_handle_t *o) {
    if (!OKP || !fn || !o || !n.data || !n.len || n.len > VISE_EVENT_MAX_NAME_BYTES || memchr(n.data, 0, n.len))
        return VISE_ERR_INVALID_ARG;
    if (!on_script()) return VISE_ERR_UNAVAILABLE;
    for (u32 i = 0; i < 64; i++)
        if (psub &s = psubs[i]; !s.p) {
            s.fn = fn;
            s.user = user;
            s.gen = ++pgen;
            memcpy(s.name, n.data, n.len);
            s.name[n.len] = 0;
            s.p = P;
            *o = {i + 1, s.gen};
            return VISE_OK;
        }
    return VISE_ERR_OUT_OF_MEMORY;
}
static vise_status_t h_unsub(void *c, vise_handle_t h) {
    if (!OKP || !h.id) return VISE_ERR_INVALID_ARG;
    if (h.id > 64 || psubs[h.id - 1].p != P || psubs[h.id - 1].gen != h.generation) return VISE_ERR_NOT_FOUND;
    psubs[h.id - 1].p = 0;
    return VISE_OK;
}
static void emit_now(const char *n, size_t nn, const char *j, size_t nj,
                     u32 skip) { // scripts and plugins, through the one event list of the script side
    lua_State *l = now_l();
    if (!l || !lua_checkstack(l, 8)) return;
    const int top = lua_gettop(l);
    const i64 lim = t_limit;
    t_limit = now_us() + 60000;
    lua_getref(l, r_emit);
    lua_pushlstring(l, n, nn);
    lua_pushlstring(l, j, nj);
    lua_pushnumber(l, skip);
    if (lua_pcall(l, 3, 0, 0)) {
        S.faults++;
        const char *e = lua_tostring(l, -1);
        logz("event from a plugin:");
        logz(e ? e : "?");
    }
    lua_settop(l, top);
    t_limit = lim;
}
static vise_status_t h_emit(void *c, vise_str_view_t n, vise_str_view_t j, uint32_t fl) {
    if (!OKP || !n.data || !n.len || n.len > VISE_EVENT_MAX_NAME_BYTES || memchr(n.data, 0, n.len) || is(n, "*") ||
        j.len > VISE_EVENT_MAX_PAYLOAD_BYTES || (j.len && (!j.data || memchr(j.data, 0, j.len))) || fl & ~3u)
        return VISE_ERR_INVALID_ARG;
    const u32 skip = fl & VISE_EVENT_EMIT_EXCLUDE_SELF ? P->id : 0;
    if (!(fl & VISE_EVENT_EMIT_DEFERRED) && on_script()) {
        emit_now(n.data, n.len, j.data ? j.data : "", j.len, skip);
        return VISE_OK;
    }
    if (ev_n >= 256) return VISE_ERR_OUT_OF_MEMORY;
    pev *e = (pev *)h_alloc(sizeof(pev) + n.len + j.len);
    if (!e) return VISE_ERR_OUT_OF_MEMORY;
    e->next = 0;
    e->skip = skip;
    e->nn = (u32)n.len;
    e->nj = (u32)j.len;
    memcpy(e->d, n.data, n.len);
    if (j.len) memcpy(e->d + n.len, j.data, j.len);
    spin(&ev_lock);
    if (ev_last)
        ev_last->next = e;
    else
        ev_first = e;
    ev_last = e;
    ev_n++;
    unspin(&ev_lock);
    return VISE_OK;
}
static vise_status_t h_script(void *c, vise_script_fn, void *, vise_handle_t *) {
    return not_yet(c, "a script that waits");
}
static vise_status_t h_wait(void *c, double) {
    return OKP ? VISE_ERR_UNAVAILABLE : VISE_ERR_INVALID_ARG;
}
// ---- drawing: a hidden script (lib/visl_draw) has the plugins called in its own on_hud; what they draw goes through
// vise.ui, so it looks the same as from a script
static lua_State *ui_l;
static int ui_at;
static bool ui_bad;
struct uarg {
    double n;
    const char *s;
    size_t len;
    uarg(double v) : n(v), s(0), len(0) {}
    uarg(vise_str_view_t v) : n(0), s(v.data ? v.data : ""), len(v.data ? v.len : 0) {}
    uarg(u64 key) : n(0), s(0), len(key) {}
};
static bool ui(const char *name, int back, const uarg *a, int n) {
    lua_State *l = ui_l;
    if (!l || !on_script()) return false;
    if (!lua_checkstack(l, n + 4)) return false;
    lua_getfield(l, ui_at, name);
    for (int i = 0; i < n; i++)
        if (a[i].s)
            lua_pushlstring(l, a[i].s, a[i].len);
        else if (a[i].len)
            push_hex(l, a[i].len);
        else
            lua_pushnumber(l, a[i].n);
    if (!lua_pcall(l, n, back, 0)) return true;
    if (!ui_bad) {
        ui_bad = true;
        plogz(cur_p, luaL_optstring(l, -1, "drawing: error"));
    }
    lua_pop(l, 1);
    return false;
}
#define UI(name, back, ...)                                                                                            \
    ({                                                                                                                 \
        const uarg a_[] = {__VA_ARGS__};                                                                               \
        ui(name, back, a_, sizeof a_ / sizeof *a_);                                                                    \
    })
static void d_rect(void *, float x, float y, float w, float h, float r, float g, float b, float a, float q) {
    UI("draw_rect", 0, x, y, w, h, r, g, b, a, q);
}
static void d_line_box(void *, float x, float y, float w, float h, float r, float g, float b, float a, float q,
                       float t) {
    UI("draw_rect_outline", 0, x, y, w, h, r, g, b, a, q, t);
}
static void d_line(void *, float x, float y, float w, float h, float r, float g, float b, float a, float t) {
    UI("draw_line", 0, x, y, w, h, r, g, b, a, t);
}
static void d_text_px(void *, float x, float y, vise_str_view_t t, float s, i32 we, float r, float g, float b, float a,
                      i32 al) {
    UI("draw_text_px", 0, x, y, t, s, r, g, b, a, (double)we, (double)al);
}
static void d_text(void *c, float x, float y, vise_str_view_t t, float s, float r, float g, float b, float a, i32 al) {
    d_text_px(c, x, y, t, s * 16, 0, r, g, b, a, al);
}
static void d_size_px(void *, vise_str_view_t t, float s, i32 we, float *w, float *h) {
    if (w) *w = 0;
    if (h) *h = 0;
    if (UI("measure_text_px", 2, t, s, (double)we)) {
        if (w) *w = (float)lua_tonumber(ui_l, -2);
        if (h) *h = (float)lua_tonumber(ui_l, -1);
        lua_pop(ui_l, 2);
    }
}
static void d_size(void *c, vise_str_view_t t, float s, float *w, float *h) {
    d_size_px(c, t, s * 16, 0, w, h);
}
static void d_fade(void *, float x, float y, float w, float h, float r, float g, float b, float a, float r1, float g1,
                   float b1, float a1, i32 dir) {
    UI("draw_rect_gradient", 0, x, y, w, h, r, g, b, a, r1, g1, b1, a1, (double)dir);
}
static void d_clip(void *, float x, float y, float w, float h) {
    UI("push_clip_rect", 0, x, y, w, h);
}
static void d_unclip(void *) {
    ui("pop_clip_rect", 0, 0, 0);
}
static u32 d_new(void *c, u32 w, u32 h) {
    return OKP ? canvas_new(P, w, h, 2048) : 0;
}
static i32 d_put(void *c, u32 id, const u8 *d, size_t n, u32 stride) {
    return canvas_put(id, P, d, n, stride);
}
static i32 d_show(void *c, u32 id, float x, float y, float w, float h, float r, float g, float b, float a) {
    const u64 k = canvas_key(id, P);
    return k && UI("visl_key", 0, k, x, y, w, h, r, g, b, a);
}
static void d_gone(void *c, u32 id) {
    if (canvas_key(id, P) || (id && id <= 16 && canvases[id - 1].owner == P)) canvas_free(id);
}
extern "C" int visl_part(u32 id, const float *v) {
    const u64 k = cur_p ? canvas_key(id, cur_p) : 0;
    return k && UI("visl_key", 0, k, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11]);
} // x, y, w, h, r, g, b, a, u0, v0, u1, v1: a part of a canvas, while the plugin draws
static i32 d_back(void *, u32, float, float, float, float, float, float, float, float) {
    return 0;
}
static int hud_new; // the hidden script is not there yet
static int
l_plug_hud(lua_State *l) { // nothing: is the hidden script wanted; the table vise.ui, width: every plugin draws
    if (lua_isnoneornil(l, 1)) {
        lua_pushboolean(l, hud_new);
        hud_new = 0;
        return 1;
    }
    if (!pa) return 0;
    lua_State *was = cur, *wl = ui_l;
    const int wa = ui_at;
    cur = l;
    ui_l = l;
    ui_at = 1;
    vise_draw_api_v1 d = {sizeof d,  0,         (float)luaL_checknumber(l, 2),
                          1080,      d_rect,    d_line_box,
                          d_line,    d_text,    d_size,
                          d_text_px, d_size_px, d_fade,
                          d_clip,    d_unclip,  d_new,
                          d_put,     d_show,    d_gone,
                          d_back};
    for (auto &h : pa->huds)
        if (plug *p = h.p) {
            as_plug a(p);
            d.ctx = p;
            h.fn(h.user, &d);
            lua_settop(l, 2);
        }
    cur = was;
    ui_l = wl;
    ui_at = wa;
    return 0;
}
static vise_status_t h_hud(void *c, vise_hud_fn fn, void *user, vise_handle_t *o) {
    if (!OKP || !fn || !o) return VISE_ERR_INVALID_ARG;
    for (u32 i = 0; i < 16; i++)
        if (!pa->huds[i].p) {
            pa->huds[i] = {P, fn, user, ++pgen};
            *o = {i + 1, pgen};
            hud_new = 1;
            return VISE_OK;
        }
    return VISE_ERR_OUT_OF_MEMORY;
}
static vise_status_t h_unhud(void *c, vise_handle_t h) {
    if (!OKP || !h.id) return VISE_ERR_INVALID_ARG;
    if (h.id > 16 || pa->huds[h.id - 1].p != P || pa->huds[h.id - 1].gen != h.generation) return VISE_ERR_NOT_FOUND;
    pa->huds[h.id - 1].p = 0;
    return VISE_OK;
}
static vise_status_t h_key(void *c, vise_key_fn, void *, vise_handle_t *) {
    return not_yet(c, "a keyboard");
}
static vise_status_t h_pause(void *c, const vise_pause_entry_desc_v1 *, vise_handle_t *) {
    return not_yet(c, "a pause menu entry");
}
static vise_status_t h_page(void *c, vise_handle_t, int32_t) {
    return OKP ? VISE_ERR_NOT_FOUND : VISE_ERR_INVALID_ARG;
}
// a hook: only the payload can read the game's code, so it does the work while the game's script waits (some ms)
static volatile u32 hk_lock;
static int hook_ask(u32 op, u32 slot, u64 rva, u64 to, const u8 *want, u32 n, u64 *back) {
    if (!S.plug_at) return VISE_ERR_NOT_SUPPORTED;
    spin(&hk_lock);
    S.hk_op = op;
    S.hk_slot = slot;
    S.hk_rva = rva;
    S.hk_to = to;
    S.hk_len = n;
    if (n) memcpy((void *)S.hk_want, want, n);
    S.hk_res = VISE_ERR_UNAVAILABLE;
    const u32 q = S.hk_seq + 1;
    __atomic_store_n(&S.hk_seq, q, __ATOMIC_RELEASE);
    const i64 end = now_us() + 1000000;
    while (__atomic_load_n(&S.hk_ack, __ATOMIC_ACQUIRE) != q && now_us() < end)
        for (int i = 0; i < 500; i++) __builtin_ia32_pause();
    int r = VISE_ERR_UNAVAILABLE;
    if (S.hk_ack == q) {
        r = S.hk_res;
        if (back) *back = S.hk_back;
    } else
        __atomic_store_n(&S.hk_drop, q, __ATOMIC_RELEASE); // too late: the payload takes it back
    unspin(&hk_lock);
    return r;
}
static vise_status_t h_hook(void *c, const vise_hook_desc_v1 *d, vise_handle_t *o) {
    if (!OKP || !d || !o || d->size != sizeof *d || d->flags || d->reserved || !d->detour || !d->target_rva ||
        d->expected_len > VISE_HOOK_MAX_EXPECTED_BYTES || (d->expected_len && !d->expected))
        return VISE_ERR_INVALID_ARG;
    spin(&ev_lock);
    u32 i = 0;
    while (i < SLOT_N && phooks[i].p) i++;
    if (i < SLOT_N) phooks[i] = {P, 0, i};
    unspin(&ev_lock);
    if (i == SLOT_N) return VISE_ERR_OUT_OF_MEMORY;
    void *const was = d->original ? *d->original : 0;
    if (d->original)
        *d->original =
            (void *)(S.plug_at + i * sizeof(vm_slot) + offsetof(vm_slot, code)); // known before the hook is live
    const int r = hook_ask(1, i, d->target_rva, (u64)d->detour, d->expected, d->expected_len, 0);
    if (r) {
        if (d->original) *d->original = was;
        phooks[i].p = 0;
        return (vise_status_t)r;
    }
    phooks[i].gen = __atomic_add_fetch(&pgen, 1, __ATOMIC_RELAXED);
    *o = {i + 1, phooks[i].gen};
    return VISE_OK;
}
static vise_status_t h_unhook(void *c, vise_handle_t h) {
    if (!OKP || !h.id) return VISE_ERR_INVALID_ARG;
    if (h.id > SLOT_N || phooks[h.id - 1].p != P || phooks[h.id - 1].gen != h.generation) return VISE_ERR_NOT_FOUND;
    const int r = hook_ask(2, h.id - 1, 0, 0, 0, 0, 0);
    if (!r) phooks[h.id - 1].p = 0;
    return (vise_status_t)r;
}
static vise_status_t h_readlog(void *c, u64 a, vise_log_line_fn, void *, u64 *o) {
    if (o) *o = a;
    return OKP ? VISE_ERR_UNAVAILABLE : VISE_ERR_INVALID_ARG;
}
#undef P
#undef OKP
// a file of the plugin's own mod folder ("clips/x.vip"), read by the payload, comes in parts with the letters;
// done(user, bytes, size) in a later frame, bytes = 0: not there. The bytes are gone after done
typedef void (*file_fn)(void *user, const void *bytes, size_t size);
static struct pfile {
    plug *p;
    u32 id, got, total;
    file_fn fn;
    void *user;
    u8 *b;
} pfiles[8];
static u32 file_ids;
extern "C" int visl_file(const char *path, file_fn fn, void *user) {
    if (!plug_here() || !path || !fn || !pa || !cur_p) return -1;
    const size_t n = strlen(path);
    if (!n || n > 90 ||
        [&] {
            for (size_t i = 0; i + 1 < n; i++)
                if (path[i] == '.' && path[i + 1] == '.') return true;
            return false;
        }() ||
        strchr(path, '|') || strchr(path, '\\') || path[0] == '/')
        return -2;
    pfile *f = 0;
    for (auto &x : pfiles)
        if (!x.p) {
            f = &x;
            break;
        }
    const u32 w = S.snd_w;
    if (!f || w - __atomic_load_n(&S.snd_r, __ATOMIC_ACQUIRE) >= SND_N) return -3;
    size_t m = 0;
    while (cur_p->name[m] && cur_p->name[m] != '/') m++;
    vm_snd &c = S.snd[w % SND_N];
    memset(&c, 0, sizeof c);
    c.op = SND_FILE;
    c.id = ++file_ids;
    memcpy(c.path, cur_p->name, m);
    c.path[m] = '|';
    memcpy(c.path + m + 1, path, n + 1);
    if (!S.box && (S.box = (u64)h_alloc(512u << 10)))
        S.box_cap = 512u << 10; // a bigger letter box: most files come in one frame
    *f = {cur_p, c.id, 0, 0, fn, user, 0};
    __atomic_store_n(&S.snd_w, w + 1, __ATOMIC_RELEASE);
    return 0;
}
static int file_part() {
    u32 id = 0;
    for (const char *q = S.name; *q >= '0' && *q <= '9'; q++) id = id * 10 + (*q - '0');
    pfile *f = 0;
    for (auto &x : pfiles)
        if (x.p && x.id == id) f = &x;
    if (!f) return 0; // the plugin is gone: nobody needs it
    if (S.len) {
        const bool wide = S.len > S.mail_cap;
        if (S.len > (wide ? S.box_cap : S.mail_cap) || S.total > (4u << 20) || S.off > S.total ||
            S.len > S.total - S.off)
            return -1;
        if (!S.off) {
            h_free(f->b);
            f->b = (u8 *)h_alloc(S.total);
            f->got = 0;
            f->total = S.total;
        }
        if (f->b && (f->got != S.off || f->total != S.total)) return -1;
        if (f->b) {
            memcpy(f->b + S.off, (void *)(wide ? S.box : S.mail), S.len);
            f->got += S.len;
            if (f->got < f->total) return 0;
        }
    }
    pfile d = *f;
    f->p = 0;
    f->b = 0;
    cur = L;
    {
        as_plug a(d.p);
        d.fn(d.user, S.len ? d.b : 0, S.len && d.b ? d.total : 0);
    }
    h_free(d.b);
    return d.b || !S.len ? 0 : -1;
}
#include "watch.h"
#include "keys.h"
// ---- ViceHook mods (win/vh.h): one command of their hidden script "<mod>/~vh<n>" (lib/visl_vh.luau). It is started by
// the first command and ends with the plugin
struct vh_cell {
    u32 t, n;
    u64 v;
}; // t: 0 nothing, 1 number, 2 yes / no, 3 text (n bytes at v; good until the next command)
static int vh_door[PLUG_N];
static void vh_name(const plug *p, char *o) {
    u32 k = 0;
    while (k < 40 && p->name[k] && p->name[k] != '/') k++;
    if (!p->name[k] && k > 4 && p->name[k - 4] == '.') k -= 4;
    memcpy(o, p->name, k);
    snprintf(o + k, 8, "/~vh%u", p->id);
}
static int l_door(lua_State *l) {
    luaL_checktype(l, 1, LUA_TFUNCTION);
    if (cur_p) {
        int &r = vh_door[cur_p->id - 1];
        if (r) lua_unref(l, r);
        lua_pushvalue(l, 1);
        r = lua_ref(l, -1);
        lua_pop(l, 1);
    }
    return 0;
}
static bool vh_run(lua_State *l, int n, int back, const char *what) {
    const i64 lim = t_limit;
    t_limit = now_us() + 60000;
    const bool ok = !lua_pcall(l, n, back, 0);
    t_limit = lim;
    if (!ok) {
        S.faults++;
        char b[300];
        const char *e = lua_tostring(l, -1);
        snprintf(b, sizeof b, "ViceHook %s: %s", what, e ? e : "?");
        plogz(cur_p, b);
    }
    return ok;
}
static void vh_end(plug *p) {
    int &r = vh_door[p->id - 1];
    if (!r) return;
    lua_State *l = now_l();
    const int top = lua_gettop(l);
    char n[56];
    lua_unref(l, r);
    r = 0;
    vh_name(p, n);
    lua_getref(l, r_stop);
    lua_pushstring(l, n);
    vh_run(l, 1, 0, "end");
    lua_settop(l, top);
}
extern "C" int visl_call(const char *name, const vh_cell *a, int n, vh_cell *o,
                         int most) { // how many answers | -1: not now, -2: it failed (said in the log)
    lua_State *l = now_l();
    if (!cur_p || !l || !on_script() || !lua_checkstack(l, n + most + 8)) return -1;
    plug *const p = cur_p;
    const int top = lua_gettop(l);
    int &r = vh_door[p->id - 1];
    if (!r) {
        char s[56];
        vh_name(p, s);
        lua_getref(l, r_start);
        lua_pushstring(l, s);
        if (!vh_run(l, 1, 0, "start") || !r) {
            lua_settop(l, top);
            return -2;
        }
    }
    lua_getref(l, r);
    lua_pushstring(l, name);
    for (int i = 0; i < n; i++)
        if (a[i].t == 1) {
            double d;
            memcpy(&d, &a[i].v, 8);
            lua_pushnumber(l, d);
        } else if (a[i].t == 2)
            lua_pushboolean(l, a[i].v != 0);
        else if (a[i].t == 3)
            lua_pushlstring(l, (const char *)a[i].v, a[i].n);
        else
            lua_pushnil(l);
    if (!vh_run(l, n + 1, LUA_MULTRET, name)) {
        lua_settop(l, top);
        return -2;
    }
    int k = lua_gettop(l) - top;
    if (k > most) k = most;
    for (int i = 0; i < k; i++) {
        const int t = lua_type(l, top + 1 + i);
        vh_cell &c = o[i];
        c = {0, 0, 0};
        if (t == LUA_TNUMBER) {
            const double d = lua_tonumber(l, top + 1 + i);
            c.t = 1;
            memcpy(&c.v, &d, 8);
        } else if (t == LUA_TBOOLEAN) {
            c.t = 2;
            c.v = lua_toboolean(l, top + 1 + i);
        } else if (t == LUA_TSTRING) {
            size_t z;
            c.t = 3;
            c.v = (u64)lua_tolstring(l, top + 1 + i, &z);
            c.n = (u32)z;
        }
    }
    lua_settop(l, top);
    return k;
}
static void plug_end(plug *p) {
    watch_end(p);
    for (u32 i = 0; i < SLOT_N; i++)
        if (phooks[i].p == p) {
            hook_ask(2, i, 0, 0, 0, 0, 0);
            phooks[i].p = 0;
        }
    if (p->shut) {
        as_plug a(p);
        ((vise_plugin_shutdown_fn)p->shut)(&p->api);
    }
    if (vh_door[p->id - 1]) {
        as_plug a(p);
        vh_end(p);
    }
    for (auto &t : pticks)
        if (t.p == p) t.p = 0;
    for (auto &s : psubs)
        if (s.p == p) s.p = 0;
    for (auto &h : pa->huds)
        if (h.p == p) h.p = 0;
    for (u32 i = 1; i <= 16; i++)
        if (canvases[i - 1].owner == p) canvas_free(i);
    for (auto &f : pfiles)
        if (f.p == p) {
            h_free(f.b);
            f.p = 0;
            f.b = 0;
        }
    p->used = 0;
    mt_gone(p->name, true);
}
static int plug_start(const char *name, const vm_plug_in *in) {
    if (!pa) {
        pa = (pall *)h_alloc(sizeof *pa);
        if (!pa) return -1;
        memset(pa, 0, sizeof *pa);
    }
    plug *p = 0;
    for (auto &x : plugs)
        if (x.used && !strcmp(x.name, name)) return -1;
    for (auto &x : plugs)
        if (!x.used) {
            p = &x;
            break;
        }
    if (!p) {
        logz("too many plugins");
        return -1;
    }
    memset(p, 0, sizeof *p);
    p->used = 1;
    p->id = (u32)(p - plugs) + 1;
    strncpy(p->name, name, 47);
    p->shut = 0;
    p->api = {sizeof(vise_host_api_v1),
              VISE_ABI_MAJOR,
              VISE_ABI_MINOR,
              p,
              h_log,
              h_tick,
              h_untick,
              h_cap,
              h_ui,
              h_none,
              h_native,
              h_iface,
              h_name,
              h_menu,
              h_image,
              h_sub,
              h_unsub,
              h_emit,
              h_script,
              h_none,
              h_wait,
              h_hud,
              h_unhud,
              h_key,
              h_none,
              h_pause,
              h_none,
              h_page,
              h_none,
              h_hook,
              h_unhook,
              h_readlog};
    as_plug a(p);
    cur = L;
    for (u32 i = 0; i < in->starts; i++)
        if (u64 f = ((const u64 *)in->start_at)[i]; f && f != ~0ull) ((void (*)())f)();
    vise_plugin_info_v1 inf;
    memset(&inf, 0, sizeof inf);
    inf.size = sizeof inf;
    const vise_status_t r = ((vise_plugin_entry_fn)in->init)(&p->api, &inf);
    char b[200];
    if (r != VISE_OK) {
        snprintf(b, sizeof b, "did not start: %s", vise_status_name(r));
        plogz(p, b);
        plug_end(p);
        return -1;
    }
    p->shut = in->shut;
    size_t k = 0;
    auto add = [&](const char *t, size_t n) {
        if (!t) n = 0;
        if (n > 40) n = 40;
        memcpy(b + k, t, n);
        k += n;
    };
    add("plugin running: ", 16);
    add(inf.name.data, inf.name.len);
    add(" ", 1);
    add(inf.version.data, inf.version.len);
    add(" by ", 4);
    add(inf.author.data, inf.author.len);
    b[k] = 0;
    plogz(p, b);
    return 0;
}
static void plugs_stop() {
    if (!pa) return;
    cur = L;
    for (auto &p : plugs)
        if (p.used) {
            plug_end(&p);
        }
}
static int plug_out(const char *name) {
    if (pa)
        for (auto &p : plugs)
            if (p.used && !strcmp(p.name, name)) {
                cur = L;
                plug_end(&p);
                return 0;
            }
    return -1;
}                            // one goes: it is loaded again
static void plugs_events() { // what came from other threads or was put off
    if (!ev_first) return;
    cur = L;
    spin(&ev_lock);
    pev *e = ev_first;
    ev_first = ev_last = 0;
    ev_n = 0;
    unspin(&ev_lock);
    while (e) {
        pev *n = e->next;
        emit_now(e->d, e->nn, e->d + e->nn, e->nj, e->skip);
        h_free(e);
        e = n;
    }
}
static void plugs_tick(i64 now) {
    if (!pa) return;
    cur = L;
    for (auto &t : pticks)
        if (plug *p = t.p) {
            double dt = t.last ? (double)(now - t.last) / 1e6 : 0;
            if (dt < 0) dt = 0;
            if (dt > 0.25) dt = 0.25;
            t.last = now;
            as_plug a(p);
            t.fn(t.user, dt);
        }
}
static int l_plug_want(lua_State *l) {
    const char *n = luaL_checklstring(l, 1, 0);
    int k = 0;
    if (pa)
        for (auto &s : psubs)
            if (s.p && (!strcmp(s.name, n) || !strcmp(s.name, "*"))) k++;
    lua_pushboolean(l, k);
    return 1;
}
static int l_plug_event(lua_State *l) { // name, payload as text, plugin to leave out -> how many got it
    size_t nn, nj;
    const char *n = luaL_checklstring(l, 1, &nn), *j = luaL_checklstring(l, 2, &nj);
    const u32 skip = (u32)luaL_optinteger(l, 3, 0);
    int k = 0;
    if (nj > VISE_EVENT_MAX_PAYLOAD_BYTES) luaL_errorL(l, "event payload over 32 KB");
    if (!pa) {
        lua_pushnumber(l, 0);
        return 1;
    }
    lua_State *was = cur, *wa = asker;
    cur = l;
    asker = 0;
    for (auto &s : psubs)
        if (plug *p = s.p; p && p->id != skip && (!strcmp(s.name, n) || !strcmp(s.name, "*"))) {
            as_plug a(p);
            s.fn(s.user, {n, nn}, {j, nj});
            k++;
        }
    cur = was;
    asker = wa;
    lua_pushnumber(l, k);
    return 1;
}
// ---- what a plugin may link to in the core; everything else comes from the game's own system libraries
extern "C" {
static void *x_malloc(size_t n) {
    return h_alloc(n ? n : 1);
}
static void x_free(void *p) {
    h_free(p);
}
static void *x_calloc(size_t a, size_t b) {
    u64 n;
    if (__builtin_mul_overflow(a, b, &n)) return 0;
    void *p = h_alloc(n ? n : 1);
    if (p) memset(p, 0, n);
    return p;
}
static void *x_realloc(void *p, size_t n) {
    if (!p) return x_malloc(n);
    if (!n) {
        h_free(p);
        return 0;
    }
    const size_t os = (((blk *)p - 1)->sz & ~15ull) - 16;
    if (n <= os) return p;
    void *q = h_alloc(n);
    if (q) {
        memcpy(q, p, os);
        h_free(p);
    }
    return q;
}
static void *x_new(size_t n) {
    void *p = x_malloc(n);
    if (!p) {
        logz("a plugin got no memory");
        vm_abort();
    }
    return p;
}
static void *x_newn(size_t n, const void *) {
    return x_malloc(n);
}
static int x_atexit(void *, void *, void *) {
    return 0;
}
static int x_guard(volatile u64 *g) {
    return !(*(volatile u8 *)g);
}
static void x_guard_end(volatile u64 *g) {
    *(volatile u8 *)g = 1;
}
static void x_pure() {
    logz("a plugin called an empty function");
    vm_abort();
}
}
#define SAME(n) {#n, (void *)(n)}
// maths of single size out of the game's own double functions
#define NB __attribute__((no_builtin))
#define F1(n)                                                                                                          \
    NB static float x_##n##f(float v) {                                                                                \
        return (float)n((double)v);                                                                                    \
    }
F1(sin) F1(cos) F1(tan) F1(asin) F1(acos) F1(atan) F1(tanh) F1(exp) F1(log) NB static float x_atan2f(float a, float b) {
    return (float)atan2((double)a, (double)b);
}
NB static float x_fmodf(float a, float b) {
    return (float)fmod((double)a, (double)b);
}
NB static float x_powf(float a, float b) {
    return (float)pow((double)a, (double)b);
}
NB static void x_sincosf(float v, float *s, float *c) {
    *s = x_sinf(v);
    *c = x_cosf(v);
}
NB static void x_sincos(double v, double *s, double *c) {
    *s = sin(v);
    *c = cos(v);
}
#define FX(n) {#n, (void *)x_##n}
#define D1(n) {#n, (void *)(double (*)(double))n}
#define D2(n) {#n, (void *)(double (*)(double, double))n}
struct visl_glyph {
    i32 w, h;
    float xoff, adv;
    const u8 *a;
    i32 sw, sh;
};
extern "C" int visl_letter(int weight, u32 code, float size, visl_glyph *o); // the ui_kit's letters; 0: not there (yet)
extern "C" __attribute__((used))
const vm_export vm_exports[] = {{"malloc", (void *)x_malloc},
                                {"free", (void *)x_free},
                                {"calloc", (void *)x_calloc},
                                {"realloc", (void *)x_realloc},
                                {"_Znwm", (void *)x_new},
                                {"_Znam", (void *)x_new},
                                {"_ZnwmRKSt9nothrow_t", (void *)x_newn},
                                {"_ZnamRKSt9nothrow_t", (void *)x_newn},
                                {"_ZdlPv", (void *)x_free},
                                {"_ZdaPv", (void *)x_free},
                                {"_ZdlPvm", (void *)x_free},
                                {"_ZdaPvm", (void *)x_free},
                                {"__cxa_atexit", (void *)x_atexit},
                                {"__cxa_guard_acquire", (void *)x_guard},
                                {"__cxa_guard_release", (void *)x_guard_end},
                                {"__cxa_pure_virtual", (void *)x_pure},
                                {"abort", (void *)vm_abort},
#ifndef VM_PC
                                {"memcpy", (void *)(void *(*)(void *, const void *, size_t))memcpy},
                                {"memmove", (void *)(void *(*)(void *, const void *, size_t))memmove},
                                {"memset", (void *)(void *(*)(void *, int, size_t))memset},
                                {"memcmp", (void *)(int (*)(const void *, const void *, size_t))memcmp},
                                {"strlen", (void *)(size_t (*)(const char *))strlen},
#endif
                                FX(sinf),
                                FX(cosf),
                                FX(tanf),
                                FX(asinf),
                                FX(acosf),
                                FX(atanf),
                                FX(tanhf),
                                FX(expf),
                                FX(logf),
                                FX(atan2f),
                                FX(fmodf),
                                FX(powf),
                                FX(sincosf),
                                FX(sincos),
#ifndef VM_PC
                                D1(sin),
                                D1(cos),
                                D1(tan),
                                D1(asin),
                                D1(acos),
                                D1(atan),
                                D1(exp),
                                D1(log),
                                D2(atan2),
                                D2(pow),
                                D2(fmod),
                                {"snprintf", (void *)snprintf},
                                {"strcmp", (void *)(int (*)(const char *, const char *))strcmp},
                                {"memchr", (void *)(const void *(*)(const void *, int, size_t))memchr},
#endif
                                SAME(visl_bones),
                                SAME(visl_pose),
                                SAME(visl_pose_state),
                                SAME(visl_pose_seen),
                                SAME(visl_limit),
                                SAME(visl_pose_more),
                                SAME(visl_turn),
                                SAME(visl_file),
                                SAME(visl_letter),
                                SAME(visl_pcm),
                                SAME(visl_read),
                                SAME(visl_pad),
                                SAME(visl_call),
                                SAME(visl_part),
                                SAME(visl_time),
                                SAME(visl_watch),
                                SAME(visl_keys),
                                SAME(visl_mouse),
                                SAME(visl_each),
                                SAME(visl_enter),
                                SAME(visl_leave),
                                SAME(visl_heap),
                                SAME(visl_program),
                                SAME(visl_pin),
                                {"", 0}};
