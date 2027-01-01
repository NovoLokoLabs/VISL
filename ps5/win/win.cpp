// VISL's Windows part: what an original .asi (Windows x64, made for VISE) asks Windows for. Own code after Microsoft's
// public documentation; loaded only when a mod has an .asi. The payload lays the .asi out and connects it to WIN[]
// below; here it is started, and VISE's functions are passed on from Windows' way of calling to the PS5's. The game
// runs mods one after the other on one thread, so locks have nothing to do. What cannot be done ends the mod with a
// line in the log, not the game.
#include "vise.h"
#include "asi.h"
#include <stddef.h>
#include <stdint.h>
#include <immintrin.h>
#define MS __attribute__((ms_abi))
#define WEAK __attribute__((weak))
#define NOIN __attribute__((noinline))
typedef uint64_t u64;
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;
typedef int64_t i64;
typedef int32_t i32;
typedef u16 wc;
typedef int16_t i16;
typedef void *H;
extern "C" {
void *malloc(size_t);
void free(void *);
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
struct tspec {
    i64 s;
    long ns;
};
int WEAK clock_gettime(int, tspec *);
int WEAK usleep(unsigned);
double WEAK strtod(const char *, char **);
int WEAK snprintf(char *, size_t, const char *, ...);
}
#define memcpy(d, s, n)                                                                                                \
    __builtin_memcpy(d, s, n) // small ones of a known size: no call (the build has the built-in ones off)
static asi_desc *now;         // the .asi that is running
static size_t len(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}
static size_t wlen(const wc *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}
static char low(char c) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}
static bool same(const char *a, const char *b) {
    while (*a && low(*a) == low(*b)) a++, b++;
    return low(*a) == low(*b);
}
struct text {
    char b[700];
    size_t n = 0;
    text &operator<<(const char *s) {
        while (s && *s && n < sizeof b - 1) b[n++] = *s++;
        b[n] = 0;
        return *this;
    }
    text &operator<<(const wc *s) {
        while (s && *s && n < sizeof b - 1) {
            b[n++] = *s < 127 ? (char)*s : '?';
            s++;
        }
        b[n] = 0;
        return *this;
    }
    text &hex(u64 v) {
        char t[20];
        int k = 19;
        t[k] = 0;
        do t[--k] = "0123456789abcdef"[v & 15];
        while (v >>= 4);
        return *this << "0x" << (t + k);
    }
    text() {
        b[0] = 0;
    }
};
static const vise_host_api_v1 *host(asi_desc *d) {
    return (const vise_host_api_v1 *)d->host;
}
static void say(const text &t, vise_log_level_t lv = VISE_LOG_INFO) {
    if (now && now->host) host(now)->log(host(now)->ctx, lv, {t.b, t.n});
}
static void once(u32 bit, const char *a, const char *b = "", const char *c = "") {
    if (!now || now->told >> bit & 1) return;
    now->told |= 1u << bit;
    text t;
    say(t << a << b << c, VISE_LOG_WARN);
}
struct guard {
    void *jb[5];
    guard *up;
    asi_desc *was;
    struct thr *t;
    void *err[4];
};
static guard *top;
[[noreturn]] static NOIN void leave() {
    guard *g = top;
    if (!g)
        for (;;) __builtin_trap();
    __builtin_longjmp(g->jb, 1);
}
[[noreturn]] static void end(const text &why) {
    if (now) {
        say(why, VISE_LOG_ERROR);
        text t;
        say(t << "this mod is switched off until the game is started again, the game goes on", VISE_LOG_ERROR);
        now->dead = 1;
    }
    leave();
}
[[noreturn]] static void end(const char *why) {
    text t;
    end(t << why);
}
extern "C" [[noreturn]] void fast_end() {
    end("it stopped itself (it found something wrong in its own work)");
}
extern "C" void win_fast();
__asm__(".text\n.globl win_fast\n.hidden win_fast\nwin_fast:\nand $-16,%rsp\ncall fast_end\nud2\n"); // instead of int
                                                                                                     // 29h, that would
                                                                                                     // end the game
extern "C" [[noreturn]] void win_missing(asi_desc *, const char *name) {
    text t;
    end(t << "it needs the Windows function " << name << ", VISL does not have that yet");
}
#pragma clang attribute push(__attribute__((minsize)),                                                                 \
                             apply_to = function) // small instead of fast; the drawing loops (gfx.h) are outside
// ---- memory: 16 bytes in front of each block hold its size
static void *get(size_t n, bool zero) {
    u8 *p = (u8 *)malloc(n + 16);
    if (!p) return 0;
    *(u64 *)p = n;
    if (zero) memset(p + 16, 0, n);
    return p + 16;
}
static void put(void *p) {
    if (p) free((u8 *)p - 16);
}
static size_t size(const void *p) {
    return p ? *(const u64 *)((const u8 *)p - 16) : 0;
}
static void *again(void *p, size_t n, bool zero) {
    if (!p) return get(n, zero);
    const size_t o = size(p);
    if (n <= o && n * 2 >= o) {
        return p;
    }
    void *q = get(n, false);
    if (!q) return 0;
    memcpy(q, p, o < n ? o : n);
    if (zero && n > o) memset((u8 *)q + o, 0, n - o);
    put(p);
    return q;
}
static u32 last_error;
static void *fls0[256], **fls = fls0;
static asi_desc *fls_by[256];
#include "threads.h"
template <class F> static NOIN bool run(asi_desc *d, F f) { // false: the mod had to be ended
    if (d->dead) return false;
    guard g;
    g.up = top;
    g.was = now;
    g.t = me;
    g.err[0] = cons;
    g.err[1] = cur_exc;
    g.err[2] = flying;
    g.err[3] = walking;
    cons = 0;
    walking = 0;
    guard *volatile gp = &g;
    top = &g;
    now = d;
    if (me) me->depth++;
    if (__builtin_setjmp(g.jb)) {
        guard *q = top;
        cons = (xnode *)q->err[0];
        cur_exc = q->err[1];
        flying = q->err[2];
        walking = q->err[3];
        now = q->was;
        top = q->up;
        if (me) me->depth--;
        return false;
    }
    f();
    cons = (xnode *)gp->err[0];
    walking = gp->err[3];
    now = gp->was;
    top = gp->up;
    if (me) me->depth--;
    return true;
}
// ---- VISE's functions, called the Windows way
struct cb {
    asi_desc *d;
    void *fn, *user;
    u32 kind;
    vise_handle_t h;
    cb *next;
};
#define D ((asi_desc *)c)
#define HO host(D)
static void t_tick(void *u, double dt) {
    cb *b = (cb *)u;
    run(b->d, [&] { ((MS void (*)(void *, double))b->fn)(b->user, dt); });
}
static void t_event(void *u, vise_str_view_t n, vise_str_view_t j) {
    cb *b = (cb *)u;
    run(b->d, [&] { ((MS void (*)(void *, vise_str_view_t, vise_str_view_t))b->fn)(b->user, n, j); });
}
static void t_none(void *) {}
static void t_key(void *, u32, i32, u32) {}
static cb *keep(asi_desc *d, void *fn, void *user, u32 kind) {
    cb *b = (cb *)malloc(sizeof(cb));
    if (b) *b = {d, fn, user, kind, {}, 0};
    return b;
}
static vise_status_t kept(cb *b, vise_status_t r, vise_handle_t *o) {
    if (r != VISE_OK) {
        free(b);
        return r;
    }
    b->h = *o;
    b->next = (cb *)b->d->cbs;
    b->d->cbs = b;
    return r;
}
static void drop(asi_desc *d, vise_handle_t h, u32 kind) {
    for (cb **p = (cb **)&d->cbs; *p; p = &(*p)->next)
        if ((*p)->kind == kind && (*p)->h.id == h.id && (*p)->h.generation == h.generation) {
            cb *b = *p;
            *p = b->next;
            b->next = (cb *)d->old;
            d->old = b;
            return;
        }
} // freed at the end: it may be running now
static bool is(vise_str_view_t v, const char *s) {
    return v.data && v.len == len(s) && !memcmp(v.data, s, v.len);
}
static MS void m_log(void *c, vise_log_level_t v, vise_str_view_t m) {
    HO->log(HO->ctx, v, m);
}
static MS vise_status_t m_tick(void *c, vise_tick_fn fn, void *u, vise_handle_t *o) {
    if (!fn || !o) return VISE_ERR_INVALID_ARG;
    cb *b = keep(D, (void *)fn, u, 1);
    return b ? kept(b, HO->register_tick(HO->ctx, t_tick, b, o), o) : VISE_ERR_OUT_OF_MEMORY;
}
static MS vise_status_t m_untick(void *c, vise_handle_t h) {
    const vise_status_t r = HO->unregister_tick(HO->ctx, h);
    if (r == VISE_OK) drop(D, h, 1);
    return r;
}
static MS vise_status_t m_cap(void *c, vise_str_view_t n, i32 *o) {
    if (o && (is(n, "hooks") || is(n, "target_image"))) {
        *o = 0;
        return VISE_OK;
    }
    return HO->query_capability(HO->ctx, n, o);
}
static MS vise_status_t m_ui(void *c, vise_str_view_t n, vise_ui_fn, void *, vise_handle_t *o) {
    return HO->register_ui(HO->ctx, n, t_none, 0, o);
}
static MS vise_status_t m_unui(void *c, vise_handle_t h) {
    return HO->unregister_ui(HO->ctx, h);
}
static MS vise_status_t m_native(void *c, u64 id, vise_native_ctx_v1 *k) {
    return HO->invoke_native(HO->ctx, id, k);
}
static MS vise_status_t m_iface(void *c, u32 a, u32 b, vise_native_ctx_v1 *k) {
    return HO->invoke_interface(HO->ctx, a, b, k);
}
static MS vise_status_t m_name(void *c, vise_str_view_t n, u64 *o) {
    return HO->resolve_native_name(HO->ctx, n, o);
}
static MS vise_status_t m_menu(void *c, i32 *o) {
    return HO->is_menu_open(HO->ctx, o);
}
static MS vise_status_t m_image(void *, vise_target_image_info_v1 *) {
    once(0, "it asked where the game's Xbox code is: that is not on a PS5");
    return VISE_ERR_UNAVAILABLE;
}
static MS vise_status_t m_sub(void *c, vise_str_view_t n, vise_event_fn fn, void *u, vise_handle_t *o) {
    if (!fn || !o) return VISE_ERR_INVALID_ARG;
    cb *b = keep(D, (void *)fn, u, 2);
    return b ? kept(b, HO->subscribe_event(HO->ctx, n, t_event, b, o), o) : VISE_ERR_OUT_OF_MEMORY;
}
static MS vise_status_t m_unsub(void *c, vise_handle_t h) {
    const vise_status_t r = HO->unsubscribe_event(HO->ctx, h);
    if (r == VISE_OK) drop(D, h, 2);
    return r;
}
static MS vise_status_t m_emit(void *c, vise_str_view_t n, vise_str_view_t j, u32 f) {
    return HO->emit_event(HO->ctx, n, j, f);
}
static MS vise_status_t m_script(void *c, vise_script_fn, void *, vise_handle_t *o) {
    return HO->register_script(HO->ctx, t_none, 0, o);
}
static MS vise_status_t m_unscript(void *c, vise_handle_t h) {
    return HO->unregister_script(HO->ctx, h);
}
static MS vise_status_t m_wait(void *c, double ms) {
    return HO->script_wait(HO->ctx, ms);
}
// VISE's drawing functions, the Windows way
static const vise_draw_api_v1 *HD;
#define DW(t, n, a, b)                                                                                                 \
    static MS t g_##n a {                                                                                              \
        return HD->n b;                                                                                                \
    }
DW(void, draw_rect, (void *, float x, float y, float w, float h, float r, float g, float b, float a, float q),
   (HD->ctx, x, y, w, h, r, g, b, a, q))
DW(void, draw_rect_outline,
   (void *, float x, float y, float w, float h, float r, float g, float b, float a, float q, float t),
   (HD->ctx, x, y, w, h, r, g, b, a, q,
    t)) DW(void, draw_line, (void *, float x, float y, float w, float h, float r, float g, float b, float a, float t),
           (HD->ctx, x, y, w, h, r, g, b, a, t)) DW(void, draw_text,
                                                    (void *, float x, float y, vise_str_view_t t, float s, float r,
                                                     float g, float b, float a, i32 l),
                                                    (HD->ctx, x, y, t, s, r, g, b, a, l))
    DW(void, measure_text, (void *, vise_str_view_t t, float s, float *w, float *h), (HD->ctx, t, s, w, h))
        DW(void, draw_text_px,
           (void *, float x, float y, vise_str_view_t t, float s, i32 e, float r, float g, float b, float a, i32 l),
           (HD->ctx, x, y, t, s, e, r, g, b, a, l))
            DW(void, measure_text_px, (void *, vise_str_view_t t, float s, i32 e, float *w, float *h),
               (HD->ctx, t, s, e, w, h)) DW(void, draw_rect_gradient,
                                            (void *, float x, float y, float w, float h, float r, float g, float b,
                                             float a, float r1, float g1, float b1, float a1, i32 d),
                                            (HD->ctx, x, y, w, h, r, g, b, a, r1, g1, b1, a1, d))
                DW(void, push_clip_rect, (void *, float x, float y, float w, float h),
                   (HD->ctx, x, y, w, h)) DW(void, pop_clip_rect, (void *),
                                             (HD->ctx)) DW(u32, create_canvas, (void *, u32 w, u32 h), (HD->ctx, w, h))
                    DW(i32, update_canvas, (void *, u32 i, const u8 *d, size_t n, u32 s), (HD->ctx, i, d, n, s))
                        DW(i32, draw_canvas,
                           (void *, u32 i, float x, float y, float w, float h, float r, float g, float b, float a),
                           (HD->ctx, i, x, y, w, h, r, g, b, a)) DW(void, destroy_canvas, (void *, u32 i), (HD->ctx, i))
                            DW(i32, draw_game_backdrop,
                               (void *, u32 p, float x, float y, float w, float h, float r, float g, float b, float a),
                               (HD->ctx, p, x, y, w, h, r, g, b, a)) static void t_hud(void *u,
                                                                                       const vise_draw_api_v1 *h) {
    cb *b = (cb *)u;
    void *f[] = {(void *)g_draw_rect,       (void *)g_draw_rect_outline,  (void *)g_draw_line,
                 (void *)g_draw_text,       (void *)g_measure_text,       (void *)g_draw_text_px,
                 (void *)g_measure_text_px, (void *)g_draw_rect_gradient, (void *)g_push_clip_rect,
                 (void *)g_pop_clip_rect,   (void *)g_create_canvas,      (void *)g_update_canvas,
                 (void *)g_draw_canvas,     (void *)g_destroy_canvas,     (void *)g_draw_game_backdrop};
    vise_draw_api_v1 t;
    t.size = sizeof t;
    t.ctx = b->d;
    t.viewport_width = h->viewport_width;
    t.viewport_height = h->viewport_height;
    static_assert(offsetof(vise_draw_api_v1, draw_rect) + sizeof f == sizeof t,
                  "VISE's drawing functions have changed");
    memcpy((u8 *)&t + offsetof(vise_draw_api_v1, draw_rect), f, sizeof f);
    const vise_draw_api_v1 *was = HD;
    HD = h;
    run(b->d, [&] { ((MS void (*)(void *, const vise_draw_api_v1 *))b->fn)(b->user, &t); });
    HD = was;
}
static MS vise_status_t m_hud(void *c, vise_hud_fn fn, void *u, vise_handle_t *o) {
    if (!fn || !o) return VISE_ERR_INVALID_ARG;
    cb *b = keep(D, (void *)fn, u, 3);
    return b ? kept(b, HO->register_hud(HO->ctx, t_hud, b, o), o) : VISE_ERR_OUT_OF_MEMORY;
}
static MS vise_status_t m_unhud(void *c, vise_handle_t h) {
    const vise_status_t r = HO->unregister_hud(HO->ctx, h);
    if (r == VISE_OK) drop(D, h, 3);
    return r;
}
static MS vise_status_t m_key(void *c, vise_key_fn, void *, vise_handle_t *o) {
    return HO->register_key(HO->ctx, t_key, 0, o);
}
static MS vise_status_t m_unkey(void *c, vise_handle_t h) {
    return HO->unregister_key(HO->ctx, h);
}
static MS vise_status_t m_pause(void *c, const vise_pause_entry_desc_v1 *e, vise_handle_t *o) {
    return HO->register_pause_entry(HO->ctx, e, o);
}
static MS vise_status_t m_unpause(void *c, vise_handle_t h) {
    return HO->unregister_pause_entry(HO->ctx, h);
}
static MS vise_status_t m_page(void *c, vise_handle_t h, i32 a) {
    return HO->set_pause_page_active(HO->ctx, h, a);
}
static MS vise_status_t m_back(void *c, vise_handle_t h) {
    return HO->return_to_pause_entry(HO->ctx, h);
}
static MS vise_status_t m_hook(void *, const vise_hook_desc_v1 *d, vise_handle_t *) {
    text t;
    if (now && !(now->told & 2)) {
        now->told |= 2;
        t << "it wants to change the game's Xbox code at ";
        say(t.hex(d ? d->target_rva : 0) << ": that needs a .visl version", VISE_LOG_WARN);
    }
    return VISE_ERR_NOT_SUPPORTED;
}
static MS vise_status_t m_unhook(void *, vise_handle_t) {
    return VISE_ERR_NOT_FOUND;
}
static MS vise_status_t m_readlog(void *, u64 a, vise_log_line_fn, void *, u64 *o) {
    if (o) *o = a;
    return VISE_ERR_UNAVAILABLE;
}
#undef D
#undef HO
// ---- Windows. W(type, name, what it is given) { ... }
#define W(t, n, a) static MS t w_##n a
static const H KERNEL = (H)0x4B324C;
W(u32, GetLastError, ()) {
    return last_error;
}
W(void, SetLastError, (u32 e)) {
    last_error = e;
}
W(H, GetProcessHeap, ()) {
    return (H)0x48454150;
}
W(void *, HeapAlloc, (H, u32 f, size_t n)) {
    breath();
    return get(n, f & 8);
}
W(i32, HeapFree, (H, u32, void *p)) {
    put(p);
    return 1;
}
W(void *, HeapReAlloc, (H, u32 f, void *p, size_t n)) {
    return again(p, n, f & 8);
}
W(size_t, HeapSize, (H, u32, const void *p)) {
    return size(p);
}
W(H, HeapCreate, (u32, size_t, size_t)) {
    return (H)0x48454150;
}
W(i32, HeapDestroy, (H)) {
    return 1;
}
W(i32, HeapValidate, (H, u32, const void *)) {
    return 1;
}
W(H, LocalAlloc, (u32 f, size_t n)) {
    return get(n, f & 0x40);
}
W(H, LocalFree, (H p)) {
    put(p);
    return 0;
}
// the pieces of the PC game this mod looks at (payload/game.hpp), 0 = none
extern "C" int WEAK visl_read(u64 at, void *o, size_t n);
static asi_game *pcgame() {
    return now ? (asi_game *)now->game : 0;
}
static bool in_game(const void *p) {
    asi_game *g = pcgame();
    return g && (u64)p >= g->base && (u64)p < g->base + GAME_ROOM(g->size) + 0x10000ull * (GAME_POOL + 2);
}
W(void *, VirtualAlloc, (void *at, size_t n, u32 how, u32 pr)) {
    if (in_game(at)) {
        asi_game *g = pcgame();
        const u64 o = (u64)at - g->base - GAME_ROOM(g->size);
        if (n > 4096 || o & 0xffff || o < 0x10000 || o > 0x10000ull * GAME_POOL || g->used >> (o / 0x10000 - 1) & 1) {
            last_error = 487;
            return 0;
        }
        g->used |= 1u << (o / 0x10000 - 1);
        return at;
    }
    if (at) {
        u64 had = 0;
        if ((u64)at & 0xfff || !visl_read || !visl_read((u64)at - 16, &had, 8) || had < n) {
            last_error = 487;
            return 0;
        }
        return at;
    }
    if (pr & 0xF0) once(2, "it wants memory for code of its own: not possible, it gets none");
    if (pr & 0xF0) {
        last_error = 8;
        return 0;
    }
    u8 *r = (u8 *)malloc(n + 0x1020);
    if (!r) {
        last_error = 8;
        return 0;
    }
    u8 *p = (u8 *)(((u64)r + 0x101F) & ~0xFFFull);
    ((u64 *)p)[-2] = n;
    ((u64 *)p)[-1] = (u64)r;
    memset(p, 0, n);
    return p;
}
W(i32, VirtualFree, (void *p, size_t, u32 t)) {
    if (p && t & 0x8000) free((void *)((u64 *)p)[-1]);
    return 1;
}
static bool mine(const void *p) {
    return now && (u64)p >= now->image && (u64)p < now->image + now->size;
}
W(i32, VirtualProtect, (void *p, size_t, u32, u32 *old)) {
    if (old) *old = in_game(p) ? 0x20 : 4;
    if (mine(p) || in_game(p)) return 1;
    once(3, "it wants to change memory of the game: that is Xbox code, it needs a .visl version");
    last_error = 5;
    return 0;
}
W(size_t, VirtualQuery, (const void *p, void *out, size_t n)) {
    asi_game *g = pcgame();
    if (!g || n < 48) {
        last_error = 87;
        return 0;
    }
    const u64 a = (u64)p & ~0xFFFull;
    if (a >> 47) {
        last_error = 87;
        return 0;
    }
    struct {
        u64 at, whole;
        u32 first, x;
        u64 size;
        u32 state, prot, kind, y;
    } m = {a, 0, 0, 0, 4096, 0x10000, 1, 0, 0};
    if (in_game(p)) {
        const u64 o = a - g->base;
        if (o < g->size) {
            m.whole = g->base;
            m.first = 0x80;
            m.kind = 0x1000000;
            m.state = 0x2000;
            m.prot = 0;
            u32 i = 0;
            while (i < g->n && g->page[i] < o) i++;
            if (i < g->n && g->page[i] == o) {
                m.state = 0x1000;
                m.prot = 0x20;
                for (; i + 1 < g->n && g->page[i + 1] == g->page[i] + 4096; i++) m.size += 4096;
            } else
                m.size = (i < g->n ? g->page[i] : g->size) - o;
        } else if (o < GAME_ROOM(g->size)) {
            m.state = 0x2000;
            m.prot = 0;
            m.size = GAME_ROOM(g->size) - o;
        } else {
            const u64 z = o - GAME_ROOM(g->size), k = z / 0x10000, q = z & 0xffff;
            const bool there = k && k <= GAME_POOL;
            m.size = 0x10000 - q;
            if (!there) {
                m.state = 0x2000;
                m.prot = 0;
            } else if (g->used >> (k - 1) & 1) {
                m.whole = a - q;
                m.first = 0x40;
                m.kind = 0x20000;
                if (q) {
                    m.state = 0x2000;
                    m.prot = 0;
                } else {
                    m.size = 4096;
                    m.state = 0x1000;
                    m.prot = 0x40;
                }
            }
        }
    } else {
        u8 b;
        if (a > 0x10000 && visl_read && visl_read(a, &b, 1)) {
            m.whole = a;
            m.first = 4;
            m.state = 0x1000;
            m.prot = 4;
            m.kind = 0x20000;
        } else
            m.size = (a < g->base ? g->base : 0x7FFFFFFF0000ull) - a;
    } // nothing there: up to the next thing it may know, so a mod that searches everything is done at once
    memcpy(out, &m, 48);
    return 48;
}
static bool game_read(const void *at, void *o, size_t n) { // only what is there, as Windows does it
    asi_game *g = pcgame();
    u64 a = (u64)at - g->base;
    const u64 e = a + n;
    if (e < a) return false;
    for (u64 q = a & ~0xFFFull; q < e; q += 4096) {
        if (q >= g->size) {
            const u64 z = q - GAME_ROOM(g->size), k = z / 0x10000;
            if (q < GAME_ROOM(g->size) || z & 0xffff || !k || k > GAME_POOL || !(g->used >> (k - 1) & 1)) return false;
            continue;
        }
        u32 lo = 0, hi = g->n;
        while (lo < hi) {
            const u32 m = (lo + hi) / 2;
            if (g->page[m] < q)
                lo = m + 1;
            else
                hi = m;
        }
        if (lo >= g->n || g->page[lo] != q) return false;
    }
    memcpy(o, at, n);
    return true;
}
W(i32, FlushInstructionCache, (H, const void *, size_t)) {
    return 1;
}
W(void, GetSystemInfo, (u32 * s)) {
    memset(s, 0, 48);
    s[0] = 9;
    s[1] = 4096;
    ((u64 *)s)[1] = 0x10000;
    ((u64 *)s)[2] = 0x7FFFFFFEFFFFull;
    ((u64 *)s)[3] = 0xFF;
    s[8] = 8;
    s[9] = 8664;
    s[10] = 0x10000;
}
static i64 ns(int k) {
    tspec t;
    if (clock_gettime && !clock_gettime(k, &t)) return t.s * 1000000000ll + t.ns;
    return (i64)((double)__builtin_ia32_rdtsc() * 0.6265);
}
W(i32, QueryPerformanceCounter, (i64 * o)) {
    breath();
    *o = ns(4) / 100;
    return 1;
}
W(i32, QueryPerformanceFrequency, (i64 * o)) {
    *o = 10000000;
    return 1;
}
W(u64, GetTickCount64, ()) {
    breath();
    return ns(4) / 1000000;
}
W(u32, GetTickCount, ()) {
    return (u32)(ns(4) / 1000000);
}
W(void, GetSystemTimeAsFileTime, (u64 * o)) {
    *o = ns(0) / 100 + 116444736000000000ull;
}
W(H, GetCurrentProcess, ()) {
    return (H)-1;
}
W(u32, GetCurrentProcessId, ()) {
    return 4242;
}
W(H, GetCurrentThread, ()) {
    return (H)-2;
}
static void fls_clear(u32 i) {
    fls0[i] = 0;
    for (thr *t = list(now); t; t = t->next) t->fls[i] = 0;
}
W(u32, TlsAlloc, ()) {
    for (u32 i = 1; i < 256; i++)
        if (!fls_by[i]) {
            fls_by[i] = now;
            fls_end[i] = 0;
            fls_clear(i);
            return i;
        }
    last_error = 259;
    return 0xFFFFFFFFu;
}
W(void *, TlsGetValue, (u32 i)) {
    last_error = 0;
    return i < 256 ? fls[i] : 0;
}
W(i32, TlsSetValue, (u32 i, void *v)) {
    if (i >= 256) return 0;
    fls[i] = v;
    return 1;
}
W(i32, TlsFree, (u32 i)) {
    if (!i || i >= 256 || fls_by[i] != now) {
        last_error = 87;
        return 0;
    }
    fls_clear(i);
    fls_end[i] = 0;
    fls_by[i] = 0;
    return 1;
}
W(u32, FlsAlloc, (void *f)) {
    const u32 i = w_TlsAlloc();
    if (i < 256) fls_end[i] = (MS void (*)(void *))f;
    return i;
}
W(i32, FlsFree, (u32 i)) {
    if (i && i < 256 && fls_by[i] == now)
        if (auto f = fls_end[i]) {
            fls_end[i] = 0;
            if (void *v = fls0[i]) f(v);
            for (thr *t = list(now); t; t = t->next)
                if (void *v = t->fls[i]) f(v);
        }
    return w_TlsFree(i);
}
W(void, lock, (void *)) {}
W(void, InitializeSListHead, (u64 * h)) {
    h[0] = h[1] = 0;
}
W(void *, InterlockedFlushSList, (u64 * h)) {
    void *r = (void *)h[1];
    h[0] = h[1] = 0;
    return r;
}
W(void *, InterlockedPushEntrySList, (u64 * h, u64 *e)) {
    void *r = (void *)h[1];
    *e = h[1];
    h[1] = (u64)e;
    return r;
}
W(void, ExitProcess, (u32)) {
    end("it wanted to close the game");
}
W(i32, TerminateProcess, (H, u32)) {
    end("it found an error in itself and stopped");
}
W(void, bad_end, ()) {
    end("it stopped itself (abort)");
}
W(void, unwind4, ()) {
    end("it threw a C++ error, and its error tables are of the newest kind (__CxxFrameHandler4): VISL cannot read "
        "those yet");
}
W(i64, none, ()) {
    return 0;
}
W(i64, one, ()) {
    return 1;
}
W(i64, minus, ()) {
    last_error = 2;
    return -1;
}
W(i32, UnhandledExceptionFilter, (void *)) {
    return 0;
}
W(void *, same_ptr, (void *p)) {
    return p;
}
W(void *, RtlPcToFileHeader, (void *p, void **o)) {
    void *r = mine(p) ? (void *)now->image : 0;
    if (o) *o = r;
    return r;
}
W(i32, IsProcessorFeaturePresent, (u32 f)) {
    return f == 6 || f == 10 || f == 13 || f == 17 || (f >= 36 && f <= 40);
}
W(void, GetStartupInfoW, (void *p)) {
    memset(p, 0, 104);
}
// modules
static bool kernel_name(const char *n) {
    static const char *const K[] = {
        "kernel32",       "kernelbase",
        "ntdll",          "bcryptprimitives",
        "bcrypt",         "user32",
        "gdi32",          "gdiplus",
        "winmm",          "shell32", "shlwapi",
        "ole32",          "combase",
        "xinput1_4", "xinput1_3", "xinput9_1_0",
#ifdef VICEHOOK
        "vicehook",
#endif
        "ucrtbase",       "vcruntime140",
        "vcruntime140_1", 0}; // the libraries VISL has functions of; GetProcAddress still says no to what is not there
    char b[40];
    u32 k = 0;
    for (; k < 39 && n[k]; k++) b[k] = n[k];
    b[k] = 0;
    if (k > 4 && b[k - 4] == '.') {
        if (!same(b + k - 4, ".dll")) return false;
        b[k - 4] = 0;
    }
    for (auto q = K; *q; q++)
        if (same(b, *q)) return true;
    return false;
}
// XInput 1.3 and 1.4 also expose GetStateEx by ordinal. Keep this lookup
// separate from the shared named exports so other DLLs cannot claim it.
static const H XPAD = (H)0x58494E;
static H library_handle(const char *n) {
    if (!n || !kernel_name(n)) return 0;
    if (same(n, "xinput1_4.dll") || same(n, "xinput1_4") ||
        same(n, "xinput1_3.dll") || same(n, "xinput1_3")) return XPAD;
    return KERNEL;
}
static H module(const char *n) {
    if (!n && pcgame()) return (H)pcgame()->base;
    // Kerosene pads::programHas and vpreview::tryDirs accept a missing executable.
    if (!n && now && same(now->name,"Kerosene/Kerosene.asi")) return 0;
    if (!n) end("it looks for the game's Xbox code: that is not on a PS5, it needs a .visl version");
    return library_handle(n);
}
W(H, GetModuleHandleA, (const char *n)) {
    H r = module(n);
    if (!r) last_error = 126;
    return r;
}
W(H, GetModuleHandleW, (const wc *n)) {
    text t;
    if (n) t << n;
    H r = module(n ? t.b : 0);
    if (!r) last_error = 126;
    return r;
}
W(i32, GetModuleHandleExW, (u32 f, const wc *n, H *o)) {
    if (f & 4) {
        *o = mine(n) ? (H)now->image : 0;
        return *o != 0;
    }
    *o = w_GetModuleHandleW(n);
    return *o != 0;
}
W(i32, GetModuleHandleExA, (u32 f, const char *n, H *o)) {
    if (f & 4) return w_GetModuleHandleExW(f, (const wc *)n, o);
    *o = w_GetModuleHandleA(n);
    return *o != 0;
}
W(H, LoadLibraryA, (const char *n)) {
    H r = library_handle(n);
    if (!r) last_error = 126;
    return r;
}
W(H, LoadLibraryW, (const wc *n)) {
    text t;
    t << n;
    return w_LoadLibraryA(t.b);
}
W(H, LoadLibraryExA, (const char *n, H, u32)) {
    return w_LoadLibraryA(n);
}
W(H, LoadLibraryExW, (const wc *n, H, u32)) {
    return w_LoadLibraryW(n);
}
W(u32, GetModuleFileNameA, (H, char *o, u32 n)) {
    text t;
    t << "C:\\visl\\mods\\";
    for (const char *s = now ? now->name : ""; *s; s++) {
        char c[2] = {*s == '/' ? '\\' : *s, 0};
        t << c;
    }
    if (!n) return 0;
    u32 k = t.n < n ? (u32)t.n : n - 1;
    memcpy(o, t.b, k);
    o[k] = 0;
    last_error = k < t.n ? 122 : 0;
    return k < t.n ? n : k;
}
W(u32, GetModuleFileNameW, (H h, wc *o, u32 n)) {
    char b[300];
    const u32 k = w_GetModuleFileNameA(h, b, n < 300 ? n : 300);
    for (u32 i = 0; i < k; i++) o[i] = (u8)b[i];
    if (k < n) o[k] = 0;
    return k;
}
W(void *, GetProcAddress, (H h, const char *n));
// text
W(const char *, GetCommandLineA, ()) {
    return "visl";
}
static const wc WCMD[] = {'v', 'i', 's', 'l', 0}, WNONE[2] = {0, 0};
W(const wc *, GetCommandLineW, ()) {
    return WCMD;
}
W(u32, GetACP, ()) {
    return 1252;
}
W(i32, GetCPInfo, (u32 cp, u8 *o)) {
    memset(o, 0, 20);
    *(u32 *)o = cp == 65001 ? 4 : 1;
    o[4] = '?';
    return 1;
}
W(i32, MultiByteToWideChar, (u32 cp, u32, const char *s, i32 n, wc *o, i32 room)) {
    const size_t l = n < 0 ? len(s) + 1 : n;
    i32 k = 0;
    auto add = [&](u32 c) {
        if (room) {
            if (k >= room) return false;
            o[k] = (wc)c;
        }
        k++;
        return true;
    };
    for (size_t i = 0; i < l;) {
        u32 c = (u8)s[i++];
        if (cp == 65001 && c >= 0xC0) {
            int m = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= 0x3F >> m;
            while (m-- && i < l && ((u8)s[i] & 0xC0) == 0x80) c = c << 6 | (s[i++] & 63);
        }
        if (c > 0xFFFF ? !(add(0xD800 + ((c - 0x10000) >> 10)) && add(0xDC00 + ((c - 0x10000) & 1023))) : !add(c)) {
            last_error = 122;
            return 0;
        }
    }
    return k;
}
W(i32, WideCharToMultiByte, (u32 cp, u32, const wc *s, i32 n, char *o, i32 room, const char *, i32 *used)) {
    const size_t l = n < 0 ? wlen(s) + 1 : n;
    i32 k = 0;
    if (used) *used = 0;
    auto add = [&](u32 c) {
        if (room) {
            if (k >= room) return false;
            o[k] = (char)c;
        }
        k++;
        return true;
    };
    for (size_t i = 0; i < l;) {
        u32 c = s[i++];
        if ((c & 0xFC00) == 0xD800 && i < l) c = 0x10000 + ((c & 1023) << 10) + (s[i++] & 1023);
        bool ok;
        if (cp != 65001)
            ok = add(c < 256 ? c : '?');
        else if (c < 0x80)
            ok = add(c);
        else if (c < 0x800)
            ok = add(0xC0 | c >> 6) && add(0x80 | (c & 63));
        else if (c < 0x10000)
            ok = add(0xE0 | c >> 12) && add(0x80 | (c >> 6 & 63)) && add(0x80 | (c & 63));
        else
            ok = add(0xF0 | c >> 18) && add(0x80 | (c >> 12 & 63)) && add(0x80 | (c >> 6 & 63)) && add(0x80 | (c & 63));
        if (!ok) {
            last_error = 122;
            return 0;
        }
    }
    return k;
}
W(i32, LCMapStringW, (u32, u32 f, const wc *s, i32 n, wc *o, i32 room)) {
    const i32 l = n < 0 ? (i32)wlen(s) + 1 : n;
    if (!room) return l;
    if (room < l) {
        last_error = 122;
        return 0;
    }
    for (i32 i = 0; i < l; i++) {
        wc c = s[i];
        if (f & 0x100 && c >= 'A' && c <= 'Z') c += 32;
        if (f & 0x200 && c >= 'a' && c <= 'z') c -= 32;
        o[i] = c;
    }
    return l;
}
W(i32, LCMapStringEx, (const wc *, u32 f, const wc *s, i32 n, wc *o, i32 room, void *, void *, i64)) {
    return w_LCMapStringW(0, f, s, n, o, room);
}
static u32 kind(u32 c) {
    u32 r = 0;
    if (c >= 'A' && c <= 'Z') r |= 0x101;
    if (c >= 'a' && c <= 'z') r |= 0x102;
    if (c >= '0' && c <= '9') r |= 4;
    if ((c >= 9 && c <= 13) || c == ' ') r |= 8;
    if ((c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126)) r |= 0x10;
    if (c < 32 || c == 127) r |= 0x20;
    if (c == ' ' || c == 9) r |= 0x40;
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f')) r |= 0x80;
    return r;
}
W(i32, GetStringTypeW, (u32 t, const wc *s, i32 n, u16 *o)) {
    const i32 l = n < 0 ? (i32)wlen(s) + 1 : n;
    for (i32 i = 0; i < l; i++) o[i] = t == 1 ? (u16)kind(s[i]) : 0;
    return 1;
}
W(void, OutputDebugStringA, (const char *s)) {
    text t;
    say(t << s);
}
W(void, OutputDebugStringW, (const wc *s)) {
    text t;
    say(t << s);
}
W(i32, MessageBoxA, (H, const char *s, const char *, u32)) {
    text t;
    say(t << "message: " << s);
    return 1;
}
W(i32, MessageBoxW, (H, const wc *s, const wc *, u32)) {
    text t;
    say(t << "message: " << s);
    return 1;
}

// ---- the C library as a .dll (mods not built with /MT)
typedef MS void (*vfn)();
typedef MS i32 (*ifn)();
struct table {
    vfn *first, *last, *end;
};
W(void *, malloc, (size_t n)) {
    breath();
    return get(n, false);
}
W(void, free, (void *p)) {
    put(p);
}
W(void *, calloc, (size_t a, size_t b)) {
    size_t n;
    return __builtin_mul_overflow(a, b, &n) ? 0 : get(n, true);
}
W(void *, realloc, (void *p, size_t n)) {
    if (p && !n) {
        put(p);
        return 0;
    }
    return again(p, n, false);
}
W(size_t, _msize, (void *p)) {
    return size(p);
}
W(void *, _aligned_malloc, (size_t n, size_t a)) {
    u8 *r = (u8 *)malloc(n + a + 8);
    if (!r) return 0;
    u8 *p = (u8 *)(((u64)r + 8 + a - 1) & ~(u64)(a - 1));
    ((u64 *)p)[-1] = (u64)r;
    return p;
}
W(void, _aligned_free, (void *p)) {
    if (p) free((void *)((u64 *)p)[-1]);
}
W(i32, _callnewh, (size_t)) {
    return 0;
}
W(i32, _initialize_onexit_table, (table * t)) {
    *t = {};
    return 0;
}
W(i32, _register_onexit_function, (table * t, vfn f)) {
    if (t->last == t->end) {
        const size_t n = t->last - t->first;
        vfn *q = (vfn *)again(t->first, (n * 2 + 8) * 8, false);
        if (!q) return -1;
        t->first = q;
        t->last = q + n;
        t->end = q + n * 2 + 8;
    }
    *t->last++ = f;
    return 0;
}
W(i32, _execute_onexit_table, (table * t)) {
    while (t->last && t->last != t->first)
        if (vfn f = *--t->last) f();
    put(t->first);
    *t = {};
    return 0;
}
W(i32, _crt_atexit, (vfn f)) {
    return now ? w__register_onexit_function((table *)now->atexit, f) : -1;
}
W(void, _initterm, (vfn * a, vfn *b)) {
    for (; a < b; a++)
        if (*a) (*a)();
}
W(i32, _initterm_e, (ifn * a, ifn *b)) {
    for (; a < b; a++)
        if (*a)
            if (i32 r = (*a)()) return r;
    return 0;
}
W(i32 *, _errno, ()) {
    return &err_no;
}
W(H, __acrt_iob_func, (u32 i)) {
    return (H)(u64)(0x100 + i);
}
W(void *, memcpy, (void *a, const void *b, size_t n)) {
    return memcpy(a, b, n);
}
W(void *, memmove, (void *a, const void *b, size_t n)) {
    return memmove(a, b, n);
}
W(void *, memset, (void *a, i32 c, size_t n)) {
    return memset(a, c, n);
}
W(i32, memcmp, (const void *a, const void *b, size_t n)) {
    return memcmp(a, b, n);
}
W(const void *, memchr, (const void *a, i32 c, size_t n)) {
    for (auto p = (const u8 *)a; n--; p++)
        if (*p == (u8)c) return p;
    return 0;
}
W(size_t, strlen, (const char *s)) {
    return len(s);
}
W(size_t, strnlen, (const char *s, size_t n)) {
    size_t k = 0;
    while (k < n && s[k]) k++;
    return k;
}
W(size_t, wcslen, (const wc *s)) {
    return wlen(s);
}
W(i32, strcmp, (const char *a, const char *b)) {
    while (*a && *a == *b) a++, b++;
    return (u8)*a - (u8)*b;
}
W(i32, strncmp, (const char *a, const char *b, size_t n)) {
    for (; n; n--, a++, b++)
        if (*a != *b || !*a) return (u8)*a - (u8)*b;
    return 0;
}
W(i32, _stricmp, (const char *a, const char *b)) {
    while (*a && low(*a) == low(*b)) a++, b++;
    return (u8)low(*a) - (u8)low(*b);
}
W(i32, _strnicmp, (const char *a, const char *b, size_t n)) {
    for (; n; n--, a++, b++)
        if (low(*a) != low(*b) || !*a) return (u8)low(*a) - (u8)low(*b);
    return 0;
}
W(char *, strcpy, (char *a, const char *b)) {
    memcpy(a, b, len(b) + 1);
    return a;
}
W(char *, strcat, (char *a, const char *b)) {
    memcpy(a + len(a), b, len(b) + 1);
    return a;
}
W(char *, strncpy, (char *a, const char *b, size_t n)) {
    size_t i = 0;
    for (; i < n && b[i]; i++) a[i] = b[i];
    for (; i < n; i++) a[i] = 0;
    return a;
}
W(const char *, strchr, (const char *s, i32 c)) {
    for (;; s++) {
        if (*s == (char)c) return s;
        if (!*s) return 0;
    }
}
W(const char *, strrchr, (const char *s, i32 c)) {
    const char *r = 0;
    for (;; s++) {
        if (*s == (char)c) r = s;
        if (!*s) return r;
    }
}
W(const char *, strstr, (const char *a, const char *b)) {
    const size_t n = len(b);
    for (;; a++) {
        size_t i = 0;
        while (i < n && a[i] == b[i]) i++;
        if (i == n) return a;
        if (!*a) return 0;
    }
}
W(char *, _strdup, (const char *s)) {
    const size_t n = len(s) + 1;
    char *p = (char *)get(n, false);
    if (p) memcpy(p, s, n);
    return p;
}
#define IS(n, m)                                                                                                       \
    W(i32, n, (i32 c)) {                                                                                               \
        return c >= 0 && c < 256 ? kind(c) & (m) : 0;                                                                  \
    }
IS(isalpha, 0x100)
IS(isdigit, 4) IS(isspace, 8) IS(isupper, 1) IS(islower, 2) IS(ispunct, 16) IS(isxdigit, 128) IS(isalnum, 0x104)
    IS(iscntrl, 32) W(i32, isprint, (i32 c)) {
    return c >= 32 && c < 127;
}
W(i32, tolower, (i32 c)) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}
W(i32, toupper, (i32 c)) {
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}
static u64 num(const char *s, const char **e, int base, bool *neg, bool *over) {
    const char *b = s;
    while (kind((u8)*s) & 8) s++;
    *neg = *s == '-';
    if (*s == '-' || *s == '+') s++;
    if ((!base || base == 16) && *s == '0' && (s[1] | 32) == 'x' && kind((u8)s[2]) & 128)
        s += 2, base = 16;
    else if (!base)
        base = *s == '0' ? 8 : 10;
    u64 v = 0;
    bool any = false;
    *over = false;
    for (;; s++) {
        int d = *s >= '0' && *s <= '9' ? *s - '0' : (*s | 32) >= 'a' && (*s | 32) <= 'z' ? (*s | 32) - 'a' + 10 : 99;
        if (d >= base) break;
        any = true;
        if (__builtin_mul_overflow(v, (u64)base, &v) || __builtin_add_overflow(v, (u64)d, &v)) *over = true;
    }
    if (e) *e = any ? s : b;
    return v;
}
static i64 sig(const char *s, const char **e, int b, i64 lo, i64 hi) {
    bool n, o;
    const u64 v = num(s, e, b, &n, &o);
    if (o || v > (u64)hi + n) {
        err_no = 34;
        return n ? lo : hi;
    }
    return n ? (i64)(0 - v) : (i64)v;
}
static u64 uns(const char *s, const char **e, int b, u64 hi) {
    bool n, o;
    const u64 v = num(s, e, b, &n, &o);
    if (o || v > hi) {
        err_no = 34;
        return hi;
    }
    return n ? (0 - v) & hi : v;
}
W(i32, strtol, (const char *s, const char **e, i32 b)) {
    return (i32)sig(s, e, b, -2147483648ll, 2147483647);
}
W(u32, strtoul, (const char *s, const char **e, i32 b)) {
    return (u32)uns(s, e, b, 0xFFFFFFFFu);
}
W(i64, strtoll, (const char *s, const char **e, i32 b)) {
    return sig(s, e, b, INT64_MIN, INT64_MAX);
}
W(u64, strtoull, (const char *s, const char **e, i32 b)) {
    return uns(s, e, b, ~0ull);
}
W(i32, atoi, (const char *s)) {
    return w_strtol(s, 0, 10);
}
static double to_num(const char *s,
                     char **e) { // used when the game's library has no strtod: 19 digits and 80-bit steps
    const char *b = s;
    while (kind((u8)*s) & 8) s++;
    const bool neg = *s == '-';
    if (*s == '-' || *s == '+') s++;
    auto word = [&](const char *w) {
        size_t i = 0;
        while (w[i] && low(s[i]) == w[i]) i++;
        if (w[i]) return false;
        s += i;
        return true;
    };
    if (word("infinity") || word("inf")) {
        if (e) *e = (char *)s;
        return neg ? -__builtin_inf() : __builtin_inf();
    }
    if (word("nan")) {
        if (e) *e = (char *)s;
        return __builtin_nan("");
    }
    u64 m = 0;
    i64 x = 0;
    bool any = false, dot = false;
    for (;; s++) {
        if (*s == '.' && !dot) {
            dot = true;
            continue;
        }
        if (*s < '0' || *s > '9') break;
        any = true;
        if (m < 1000000000000000000ull) {
            m = m * 10 + (*s - '0');
            x -= dot;
        } else
            x += !dot;
    }
    if (!any) {
        if (e) *e = (char *)b;
        return 0;
    }
    if ((*s | 32) == 'e') {
        const char *q = s + 1;
        const bool en = *q == '-';
        if (*q == '-' || *q == '+') q++;
        if (*q >= '0' && *q <= '9') {
            i64 v = 0;
            for (; *q >= '0' && *q <= '9'; q++)
                if (v < 100000) v = v * 10 + (*q - '0');
            x += en ? -v : v;
            s = q;
        }
    }
    if (e) *e = (char *)s;
    if (!m || x < -400) return neg ? -0.0 : 0.0;
    if (x > 400) {
        err_no = 34;
        return neg ? -__builtin_inf() : __builtin_inf();
    }
    long double p = 1, t = 10;
    for (i64 k = x < 0 ? -x : x; k; k >>= 1, t *= t)
        if (k & 1) p *= t;
    const double r = (double)(x < 0 ? (long double)m / p : (long double)m * p);
    return neg ? -r : r;
}
W(double, strtod, (const char *s, char **e)) {
    return strtod ? strtod(s, e) : to_num(s, e);
}
W(float, strtof, (const char *s, char **e)) {
    return (float)w_strtod(s, e);
}
W(double, atof, (const char *s)) {
    return w_strtod(s, 0);
}
static u32 seed = 1;
W(void, srand, (u32 s)) {
    seed = s;
}
W(i32, rand, ()) {
    seed = seed * 214013 + 2531011;
    return seed >> 16 & 0x7FFF;
}
W(void, qsort, (u8 * a, size_t n, size_t sz, MS i32 (*f)(const void *, const void *))) {
    auto sw = [&](size_t i, size_t j) {
        for (size_t k = 0; k < sz; k++) {
            u8 t = a[i * sz + k];
            a[i * sz + k] = a[j * sz + k];
            a[j * sz + k] = t;
        }
    }; // heap sort: no worst case
    auto down = [&](size_t i, size_t m) {
        for (;;) {
            size_t c = 2 * i + 1;
            if (c >= m) return;
            if (c + 1 < m && f(a + c * sz, a + (c + 1) * sz) < 0) c++;
            if (f(a + i * sz, a + c * sz) >= 0) return;
            sw(i, c);
            i = c;
        }
    };
    for (size_t i = n / 2; i--;) down(i, n);
    for (size_t m = n; m > 1;) {
        m--;
        sw(0, m);
        down(0, m);
    }
}
W(i64, _time64, (i64 * o)) {
    const i64 t = ns(0) / 1000000000;
    if (o) *o = t;
    return t;
}
#define M1(n)                                                                                                          \
    extern "C" double WEAK n(double);                                                                                  \
    W(double, n, (double x)) {                                                                                         \
        if (!n) win_missing(now, #n);                                                                                  \
        return n(x);                                                                                                   \
    }                                                                                                                  \
    extern "C" float WEAK n##f(float);                                                                                 \
    W(float, n##f, (float x)) {                                                                                        \
        if (!n##f) win_missing(now, #n "f");                                                                           \
        return n##f(x);                                                                                                \
    }
#define M2(n)                                                                                                          \
    extern "C" double WEAK n(double, double);                                                                          \
    W(double, n, (double x, double y)) {                                                                               \
        if (!n) win_missing(now, #n);                                                                                  \
        return n(x, y);                                                                                                \
    }                                                                                                                  \
    extern "C" float WEAK n##f(float, float);                                                                          \
    W(float, n##f, (float x, float y)) {                                                                               \
        if (!n##f) win_missing(now, #n "f");                                                                           \
        return n##f(x, y);                                                                                             \
    }
// with a way of our own (o: in x, y) when the system library does not hand it over; the float one comes from the double
// one then
#define M1O(n, o)                                                                                                      \
    extern "C" double WEAK n(double);                                                                                  \
    W(double, n, (double x)) {                                                                                         \
        if (n) return n(x);                                                                                            \
        return o;                                                                                                      \
    }                                                                                                                  \
    extern "C" float WEAK n##f(float);                                                                                 \
    W(float, n##f, (float x)) {                                                                                        \
        return n##f ? n##f(x) : (float)w_##n(x);                                                                       \
    }
#define M2O(n, o)                                                                                                      \
    extern "C" double WEAK n(double, double);                                                                          \
    W(double, n, (double x, double y)) {                                                                               \
        if (n) return n(x, y);                                                                                         \
        return o;                                                                                                      \
    }                                                                                                                  \
    extern "C" float WEAK n##f(float, float);                                                                          \
    W(float, n##f, (float x, float y)) {                                                                               \
        return n##f ? n##f(x, y) : (float)w_##n(x, y);                                                                 \
    }
#define MB(n)                                                                                                          \
    W(double, n, (double x)) {                                                                                         \
        return __builtin_##n(x);                                                                                       \
    }                                                                                                                  \
    W(float, n##f, (float x)) {                                                                                        \
        return __builtin_##n##f(x);                                                                                    \
    } // one instruction each
MB(floor) MB(ceil) MB(trunc) MB(rint) MB(nearbyint) W(double, round, (double x)) {
    return __builtin_trunc(x + __builtin_copysign(0.49999999999999994, x));
}
W(float, roundf, (float x)) {
    return __builtin_truncf(x + __builtin_copysignf(0.49999997f, x));
}
M1(sin)
M1(cos) M1(tan) M1(asin) M1(acos) M1(atan) M1(exp) M1(log) M2(pow) M2(atan2) M2(fmod) W(double, sqrt, (double x));
static double own_hypot(double x, double y) {
    x = __builtin_fabs(x);
    y = __builtin_fabs(y);
    if (x == __builtin_inf() || y == __builtin_inf()) return __builtin_inf();
    if (x < y) {
        const double t = x;
        x = y;
        y = t;
    }
    if (!(x > 0)) return x + y;
    y /= x;
    return x * w_sqrt(1 + y * y);
}
static double own_cbrt(double x) {
    if (x == 0 || x != x || x - x != 0) return x;
    const double a = __builtin_fabs(x);
    double r = pow(a, 1.0 / 3);
    r -= (r * r * r - a) / (3 * r * r);
    return __builtin_copysign(r, x);
}
static double own_log(double x, double by, double base) {
    const double r = log(x) * by, n = __builtin_rint(r);
    return __builtin_fabs(r - n) < 1e-9 && pow(base, n) == x ? n : r;
} // whole powers exactly
M1O(log2, own_log(x, 1.4426950408889634, 2))
M1O(log10, own_log(x, 0.4342944819032518, 10)) M1O(cbrt, own_cbrt(x)) M2O(hypot, own_hypot(x, y))
    M1O(sinh, __builtin_fabs(x) < 1e-3 ? x + x * x * x / 6 : (exp(x) - exp(-x)) / 2) M1O(cosh, (exp(x) + exp(-x)) / 2)
        M1O(tanh, __builtin_fabs(x) < 1e-3 ? x - x * x * x / 3
                  : __builtin_fabs(x) > 20 ? __builtin_copysign(1.0, x)
                                           : 1 - 2 / (exp(2 * x) + 1)) W(double, sqrt, (double x)) {
    __asm__("sqrtsd %0, %0" : "+x"(x));
    return x;
}
W(float, sqrtf, (float x)) {
    __asm__("sqrtss %0, %0" : "+x"(x));
    return x;
}
// printf family: every value lies in 8 bytes, one after the other
static size_t format(char *o, size_t room, const char *f, const u64 *a,
                     int w8 = 0) { // w8: called by a wide printf, wide text goes out as UTF-8 (2: %s means wide text)
    size_t n = 0;
    auto ch = [&](char c) {
        if (n < room) o[n] = c;
        n++;
    };
    for (; *f; f++) {
        if (*f != '%') {
            ch(*f);
            continue;
        }
        const char *spec = f++;
        bool left = false, zero = false, alt = false;
        char sign = 0;
        for (;; f++) {
            if (*f == '-')
                left = true;
            else if (*f == '0')
                zero = true;
            else if (*f == '#')
                alt = true;
            else if (*f == '+')
                sign = '+';
            else if (*f == ' ')
                sign = sign ? sign : ' ';
            else
                break;
        }
        i64 w = 0, p = -1;
        if (*f == '*') {
            w = (i32)*a++;
            f++;
            if (w < 0) left = true, w = -w;
        } else
            while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
        if (*f == '.') {
            f++;
            p = 0;
            if (*f == '*')
                p = (i32)*a++, f++;
            else
                while (*f >= '0' && *f <= '9') p = p * 10 + *f++ - '0';
        }
        if (w > 4096) w = 4096;
        if (p > 4096) p = 4096;
        int sz = 4;
        bool wide = false;
        for (;; f++) {
            if (*f == 'l') {
                if (f[1] == 'l')
                    sz = 8, f++;
                else
                    wide = true;
            } else if (*f == 'h') {
                sz = f[1] == 'h' ? 1 : 2;
                if (sz == 1) f++;
            } else if (*f == 'z' || *f == 'j' || *f == 't')
                sz = 8;
            else if (*f == 'I') {
                sz = 8;
                if (f[1] == '6')
                    f += 2;
                else if (f[1] == '3')
                    f += 2, sz = 4;
            } else if (*f == 'w')
                wide = true;
            else if (*f != 'L')
                break;
        }
        char t[420];
        const char *s = t;
        size_t k = 0, lead = 0;
        const char c = *f;
        if (!c) break;
        if (c == '%') {
            ch('%');
            continue;
        }
        if (c == 'c') {
            const wc g = (wc)*a++;
            if (w8 && g > 127)
                k = w_WideCharToMultiByte(65001, 0, &g, 1, t, 4, 0, 0);
            else
                t[0] = (char)g, k = 1;
            zero = false;
        } else if (w8 && ((c == 's' && (wide || (w8 == 2 && sz != 2))) || (c == 'S' && w8 == 1))) {
            const wc *q = (const wc *)*a++;
            if (!q) q = WNONE;
            size_t l = 0;
            while ((p < 0 || l < (size_t)p) && q[l]) l++;
            const size_t gap = (size_t)w > l ? w - l : 0;
            if (!left)
                for (size_t i = 0; i < gap; i++) ch(' ');
            char u[4];
            for (size_t i = 0; i < l;) {
                const i32 m = (q[i] & 0xFC00) == 0xD800 && i + 1 < l ? 2 : 1,
                          g = w_WideCharToMultiByte(65001, 0, q + i, m, u, 4, 0, 0);
                for (i32 e = 0; e < g; e++) ch(u[e]);
                i += m;
            }
            if (left)
                for (size_t i = 0; i < gap; i++) ch(' ');
            continue;
        } else if (((c == 's' && wide) || c == 'S') && !w8) {
            const wc *q = (const wc *)*a++;
            if (!q) q = WNONE;
            while (q[k] && k < sizeof t && (p < 0 || k < (size_t)p)) {
                t[k] = q[k] < 256 ? (char)q[k] : '?';
                k++;
            }
            zero = false;
        } else if (c == 's' || c == 'S') {
            s = (const char *)*a++;
            if (!s) s = "(null)";
            while ((p < 0 || k < (size_t)p) && s[k]) k++;
            zero = false;
        } else if (c == 'd' || c == 'i' || c == 'u' || c == 'x' || c == 'X' || c == 'o' || c == 'p') {
            u64 v = *a++;
            bool neg = false;
            if (c == 'p') sz = 8, p = 16;
            if (c == 'd' || c == 'i') {
                i64 q = sz == 8 ? (i64)v : sz == 4 ? (i32)v : sz == 2 ? (int16_t)v : (int8_t)v;
                neg = q < 0;
                v = neg ? 0 - (u64)q : q;
            } else if (sz < 8)
                v &= (1ull << sz * 8) - 1;
            const int base = c == 'x' || c == 'X' || c == 'p' ? 16 : c == 'o' ? 8 : 10;
            char r[70];
            int m = 0;
            const bool nz = v;
            while (v) r[m++] = (c == 'x' ? "0123456789abcdef" : "0123456789ABCDEF")[v % base], v /= base;
            if (p < 0 && !m) r[m++] = '0';
            if (p >= 0) zero = false;
            if (c == 'd' || c == 'i') {
                if (neg)
                    t[k++] = '-';
                else if (sign)
                    t[k++] = sign;
            }
            if (alt && nz && base == 16) t[k++] = '0', t[k++] = c;
            lead = k;
            for (i64 i = m; i < p && k < 300; i++) t[k++] = '0';
            while (m) t[k++] = r[--m];
        } else if ((c | 32) == 'f' || (c | 32) == 'e' || (c | 32) == 'g' || (c | 32) == 'a') {
            double v;
            memcpy(&v, a++, 8);
            const double x = v < 0 ? -v : v;
            if (p < 0) p = 6;
            if (snprintf) {
                char q[16];
                int j = 0;
                q[j++] = '%';
                if (alt) q[j++] = '#';
                if (sign) q[j++] = sign;
                q[j++] = '.';
                q[j++] = '*';
                q[j++] = c;
                q[j] = 0;
                const int g = snprintf(t, sizeof t, q, (int)(p > 60 ? 60 : p), v);
                k = g < 0 ? 0 : g < (int)sizeof t ? g : sizeof t - 1;
            } else if (!(x < 1e17)) {
                s = v != v ? "nan" : "big";
                k = 3;
            } else {
                if (p > 9) p = 9;
                u64 ten = 1;
                for (int i = 0; i < p; i++) ten *= 10;
                u64 in = (u64)x, fr = (u64)((x - (double)in) * (double)ten + 0.5);
                if (fr >= ten) in++, fr -= ten;
                if (v < 0) t[k++] = '-';
                char r[24];
                int m = 0;
                do r[m++] = '0' + in % 10;
                while (in /= 10);
                while (m) t[k++] = r[--m];
                if (p) {
                    t[k++] = '.';
                    for (int i = (int)p; i--;) {
                        t[k + i] = '0' + fr % 10;
                        fr /= 10;
                    }
                    k += p;
                }
            }
            lead = k && (t[0] == '-' || t[0] == '+' || t[0] == ' ');
        } else {
            while (spec <= f) ch(*spec++);
            continue;
        }
        const size_t pad = (size_t)w > k ? w - k : 0;
        if (!left && !zero)
            for (size_t i = 0; i < pad; i++) ch(' ');
        size_t i = 0;
        if (!left && zero) {
            for (; i < lead; i++) ch(s[i]);
            for (size_t j = 0; j < pad; j++) ch('0');
        }
        for (; i < k; i++) ch(s[i]);
        if (left)
            for (size_t j = 0; j < pad; j++) ch(' ');
    }
    return n;
}
W(i32, __stdio_common_vsprintf, (u64 opt, char *o, size_t room, const char *f, void *, const u64 *a)) {
    const size_t n = format(o, room, f, a);
    if (room) {
        if (n < room)
            o[n] = 0;
        else if (opt & 2 || !(opt & 1))
            o[room - 1] = 0;
    }
    return n < room || opt & 2 || !o ? (i32)n : -1;
} // 2: C99, the length it would have
W(i32, __stdio_common_vsprintf_s, (u64, char *o, size_t room, const char *f, void *, const u64 *a)) {
    const size_t n = format(o, room, f, a);
    if (n >= room) {
        if (room) o[0] = 0;
        err_no = 34;
        return -1;
    }
    o[n] = 0;
    return (i32)n;
}
W(i32, __stdio_common_vsnprintf_s, (u64, char *o, size_t room, size_t max, const char *f, void *, const u64 *a)) {
    const size_t n = format(o, room, f, a);
    const size_t m = max < room ? max : room - 1;
    if (!room) return -1;
    o[n < m ? n : m] = 0;
    return n <= m ? (i32)n : -1;
}
static void line(const char *s, size_t n) {
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r')) n--;
    if (n && now) host(now)->log(host(now)->ctx, VISE_LOG_INFO, {s, n});
}
W(i32, puts, (const char *s)) {
    line(s, len(s));
    return 0;
}
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
#include "files.h"
#pragma clang attribute pop
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
#include "text.h"
#include "seh.h"
#pragma clang attribute pop
#pragma clang attribute pop
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_ASSERT(x)
#define STBI_BREATH breath()
#define STBI_MALLOC(n) malloc(n)
#define STBI_REALLOC(p, n) 0
#define STBI_FREE(p) free(p)
#define abs __builtin_abs
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "stb_image.h"
#pragma clang diagnostic pop
#undef abs
#include "gfx.h"
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
#include "windows.h"
#include "more.h"
#ifdef VICEHOOK
#include "vh.h"
#endif
#pragma clang attribute pop
#define W(t, n, a) static MS t w_##n a
#include "k_environment.h"
#include "k_window.h"
#include "k_misc.h"
#include "k_rc.h"
#include "trio_stream.h"
#include "trio_title.h"
W(void, exit_lib, (H, u32 c)) {
    w_ExitThread(c);
}
W(u32, no_pad, (u32, void *)) {
    return 1167;
}
W(void, bad_assert, (const char *a, const char *f, u32)) {
    text t;
    end(t << "it found an error in itself: " << a << " in " << f);
}
W(const char *, strerror, (i32)) {
    return "error";
}
W(size_t, wcsnlen, (const wc *s, size_t n)) {
    size_t k = 0;
    while (k < n && s[k]) k++;
    return k;
}
W(i64, eight, ()) {
    return 8;
}
W(i32, strerror_s, (char *o, size_t n, i32)) {
    if (n) o[0] = 0;
    return 0;
}
W(size_t, mbrtowc, (wc * o, const char *s, size_t n, void *)) {
    if (!s) return 0;
    if (!n) return (size_t)-2;
    if (o) *o = (u8)*s;
    return *s != 0;
}
W(size_t, wcrtomb, (char *o, u16 c, void *)) {
    if (o) *o = c < 256 ? (char)c : '?';
    return 1;
}
W(i32, lstrlenW, (const wc *s)) {
    return (i32)wlen(s);
}
W(i32, lstrlenA, (const char *s)) {
    return (i32)len(s);
}
static const char *LOC[20];
W(const void *, localeconv, ()) {
    LOC[0] = ".";
    for (int i = 1; i < 10; i++) LOC[i] = "";
    memset(&LOC[10], 127, 16);
    return LOC;
}
W(size_t, HeapSizeG, (const void *p)) {
    return size(p);
}
struct entry {
    const char *name;
    void *at;
};
#define E(n) {#n, (void *)w_##n}
#define A(n, f) {#n, (void *)w_##f}
static const entry LIST[] = {
    E(CallWindowProcW),
    E(CancelIoEx),
    E(CombineRgn),
    E(CompareFileTime),
    E(CompareStringW),
    E(CreateRectRgn),
    E(EnumSystemLocalesW),
    E(EqualRect),
    E(EqualRgn),
    E(FindResourceW),
    E(FindWindowExW),
    E(GetClassLongPtrW),
    E(GetDateFormatW),
    E(GetFinalPathNameByHandleW),
    E(GetGUIThreadInfo),
    E(GetLocaleInfoW),
    E(GetLogicalDriveStringsW),
    E(GetMessageTime),
    E(GetMonitorInfoW),
    E(GetOverlappedResult),
    E(GetProcessTimes),
    E(GetPropW),
    A(GetRawInputData, kNoInput),
    A(GetThreadContext, kDenied),
    E(GetTimeFormatW),
    E(GetUserDefaultLCID),
    E(GetWindow),
    E(GetWindowDisplayAffinity),
    E(GetWindowLongW),
    E(GetWindowRgn),
    E(HeapQueryInformation),
    A(HidD_FreePreparsedData, kUnsupported),
    A(HidD_GetAttributes, kUnsupported),
    E(HidD_GetHidGuid),
    A(HidD_GetPreparsedData, kUnsupported),
    A(HidP_GetCaps, kHidCaps),
    E(IsValidLocale),
    A(K32GetMappedFileNameW, kUnsupported),
    A(K32QueryWorkingSetEx, kUnsupported),
    E(LoadResource),
    E(LockResource),
    E(MonitorFromWindow),
    A(OpenThread, kDenied),
    A(QueryDosDeviceW, kUnsupported),
    E(RegCloseKey),
    E(RegCreateKeyExA),
    E(RegOpenKeyExA),
    E(RegQueryValueExA),
    E(RegSetValueExA),
    A(RtlAddFunctionTable, kDenied),
    E(SetEnvironmentVariableA),
    E(SetEnvironmentVariableW),
    E(SetPropW),
    E(SetThreadDpiAwarenessContext),
    E(SetWindowDisplayAffinity),
    E(SetWindowRgn),
    A(SetupDiDestroyDeviceInfoList, kUnsupported),
    A(SetupDiEnumDeviceInterfaces, kUnsupported),
    A(SetupDiGetClassDevsW, kNoDevice),
    A(SetupDiGetDeviceInterfaceDetailW, kUnsupported),
    E(SizeofResource),
    A(SuspendThread, kNoInput),
    A(Thread32First, kNoMore),
    A(Thread32Next, kNoMore),
    A(WinHttpCloseHandle, kOffline),
    A(WinHttpConnect, kOffline),
    A(WinHttpOpen, kOffline),
    A(WinHttpOpenRequest, kOffline),
    A(WinHttpQueryHeaders, kOffline),
    A(WinHttpReadData, kOffline),
    A(WinHttpReceiveResponse, kOffline),
    A(WinHttpSendRequest, kOffline),
    A(WinHttpSetOption, kOffline),
    A(WinHttpSetTimeouts, kOffline),
    A(WriteProcessMemory, kDenied),
    E(GetLastError),
    E(SetLastError),
    E(GetProcessHeap),
    E(HeapAlloc),
    E(HeapFree),
    E(HeapReAlloc),
    E(HeapSize),
    E(HeapCreate),
    E(HeapDestroy),
    E(HeapValidate),
    E(LocalAlloc),
    E(LocalFree),
    A(GlobalAlloc, LocalAlloc),
    A(GlobalFree, LocalFree),
    E(VirtualAlloc),
    E(VirtualFree),
    E(VirtualProtect),
    E(VirtualQuery),
    E(FlushInstructionCache),
    E(GetSystemInfo),
    A(GetNativeSystemInfo, GetSystemInfo),
    E(QueryPerformanceCounter),
    E(QueryPerformanceFrequency),
    E(GetTickCount64),
    E(GetTickCount),
    E(GetSystemTimeAsFileTime),
    A(GetSystemTimePreciseAsFileTime, GetSystemTimeAsFileTime),
    E(GetCurrentProcess),
    E(GetCurrentProcessId),
    E(GetCurrentThread),
    E(GetCurrentThreadId),
    E(TlsAlloc),
    E(TlsGetValue),
    E(TlsSetValue),
    E(TlsFree),
    E(FlsAlloc),
    A(FlsGetValue, TlsGetValue),
    A(FlsSetValue, TlsSetValue),
    E(FlsFree),
    E(EnterCriticalSection),
    E(LeaveCriticalSection),
    E(DeleteCriticalSection),
    E(TryEnterCriticalSection),
    E(InitializeCriticalSectionAndSpinCount),
    E(InitializeCriticalSectionEx),
    E(InitializeCriticalSection),
    E(InitializeSRWLock),
    E(AcquireSRWLockExclusive),
    E(ReleaseSRWLockExclusive),
    E(TryAcquireSRWLockExclusive),
    E(AcquireSRWLockShared),
    E(ReleaseSRWLockShared),
    E(TryAcquireSRWLockShared),
    A(InitializeConditionVariable, InitializeSRWLock),
    E(WakeAllConditionVariable),
    A(WakeConditionVariable, WakeAllConditionVariable),
    E(SleepConditionVariableSRW),
    E(SleepConditionVariableCS),
    E(InitOnceExecuteOnce),
    E(InitializeSListHead),
    E(InterlockedFlushSList),
    E(InterlockedPushEntrySList),
    E(CreateEventW),
    E(CreateEventA),
    E(OpenEventW),
    E(CreateEventExW),
    E(CreateSemaphoreW),
    E(CreateSemaphoreA),
    E(CreateSemaphoreExW),
    E(CreateMutexW),
    E(CreateMutexA),
    E(SetEvent),
    E(ResetEvent),
    E(ReleaseSemaphore),
    E(ReleaseMutex),
    E(Sleep),
    E(WaitForSingleObject),
    E(WaitForSingleObjectEx),
    E(WaitForMultipleObjects),
    E(WaitForMultipleObjectsEx),
    E(SleepEx),
    E(CreateThread),
    E(ResumeThread),
    E(GetThreadPriority),
    E(GetExitCodeThread),
    E(ExitThread),
    A(_endthreadex, ExitThread),
    A(FreeLibraryAndExitThread, exit_lib),
    E(InitOnceBeginInitialize),
    E(InitOnceComplete),
    E(SetThreadPriority),
    E(_beginthreadex),
    E(ExitProcess),
    E(TerminateProcess),
    E(RaiseException),
    E(RtlUnwindEx),
    E(RtlUnwind),
    E(RtlVirtualUnwind),
    E(RtlCaptureContext),
    E(RtlLookupFunctionEntry),
    E(RtlPcToFileHeader),
    A(IsDebuggerPresent, none),
    E(UnhandledExceptionFilter),
    E(SetUnhandledExceptionFilter),
    E(AddVectoredExceptionHandler),
    E(RemoveVectoredExceptionHandler),
    E(IsProcessorFeaturePresent),
    E(GetStartupInfoW),
    A(EncodePointer, same_ptr),
    A(DecodePointer, same_ptr),
    E(GetModuleHandleA),
    E(GetModuleHandleW),
    E(GetModuleHandleExW),
    E(GetModuleHandleExA),
    E(LoadLibraryA),
    E(LoadLibraryW),
    E(LoadLibraryExA),
    E(LoadLibraryExW),
    A(FreeLibrary, one),
    E(DisableThreadLibraryCalls),
    E(GetModuleFileNameA),
    E(GetModuleFileNameW),
    E(GetProcAddress),
    E(GetCommandLineA),
    E(GetCommandLineW),
    E(GetEnvironmentStringsW),
    E(FreeEnvironmentStringsW),
    E(GetEnvironmentVariableA),
    E(GetEnvironmentVariableW),
    E(GetACP),
    A(GetOEMCP, GetACP),
    A(IsValidCodePage, one),
    E(GetCPInfo),
    E(MultiByteToWideChar),
    E(WideCharToMultiByte),
    E(LCMapStringW),
    E(LCMapStringEx),
    E(GetStringTypeW),
    E(OutputDebugStringA),
    E(OutputDebugStringW),
    E(MessageBoxA),
    E(MessageBoxW),
    A(GetStdHandle, none),
    A(SetStdHandle, one),
    A(GetConsoleMode, none),
    A(GetConsoleOutputCP, none),
    A(ReadConsoleW, none),
    A(WriteConsoleW, none),
    A(WriteConsoleA, none),
    A(AllocConsole, none),
    A(FreeConsole, none),
    E(GdiplusStartup),
    E(GdiplusShutdown),
    E(GdipCreateBitmapFromScan0),
    E(GdipLoadImageFromFile),
    E(SHCreateMemStream),
    E(GdipLoadImageFromStream),
    E(GetRawInputDeviceList),
    E(GetRawInputDeviceInfoW),
    E(GetThreadTimes),
    E(CreateFontA),
    E(EnumFontFamiliesExA),
    E(SetBkMode),
    E(SetTextColor),
    E(DrawTextA),
    E(PlaySoundA),
    E(CoInitializeEx),
    E(TerminateThread),

    E(GdipSaveImageToFile),
    E(GdipDisposeImage),
    E(GdipGetImageWidth),
    E(GdipGetImageHeight),
    E(GdipGetImageGraphicsContext),
    E(GdipDeleteGraphics),
    E(GdipSetInterpolationMode),
    E(GdipResetWorldTransform),
    E(GdipTranslateWorldTransform),
    E(GdipRotateWorldTransform),
    E(GdipScaleWorldTransform),
    E(GdipResetClip),
    E(GdipSetClipPath),
    E(GdipGraphicsClear),
    E(GdipCreatePen1),
    E(GdipDeletePen),
    E(GdipCreateSolidFill),
    E(GdipDeleteBrush),
    E(GdipCreatePath),
    E(GdipDeletePath),
    E(GdipClosePathFigure),
    E(GdipAddPathLine),
    E(GdipAddPathArc),
    E(GdipAddPathBezier),
    E(GdipFillPath),
    E(GdipDrawPath),
    E(GdipDrawLine),
    E(GdipFillRectangle),
    E(GdipCreateFontFamilyFromName),
    E(GdipDeleteFontFamily),
    E(GdipCreateFont),
    E(GdipDeleteFont),
    E(GdipCreateStringFormat),
    E(GdipDeleteStringFormat),
    E(GdipSetStringFormatFlags),
    E(GdipSetStringFormatAlign),
    E(GdipSetStringFormatLineAlign),
    E(GdipSetStringFormatTrimming),
    E(GdipDrawString),
    E(GdipMeasureString),
    E(GdipCreateImageAttributes),
    E(GdipDisposeImageAttributes),
    E(GdipSetImageAttributesWrapMode),
    E(GdipDrawImageRect),
    E(GdipDrawImageRectRect),
    E(CreateCompatibleDC),
    E(DeleteDC),
    E(GdiFlush),
    E(CreateDIBSection),
    E(SelectObject),
    A(DeleteObject, DeleteObjectK),
    E(RegisterClassW),
    E(RegisterClassExW),
    E(DefWindowProcW),
    E(CreateWindowExW),
    E(DestroyWindow),
    E(ShowWindow),
    E(SetWindowPos),
    E(GetWindowRect),
    E(GetClientRect),
    E(ClientToScreen),
    E(ScreenToClient),
    E(IsWindow),
    E(IsWindowVisible),
    E(IsIconic),
    E(GetForegroundWindow),
    E(SetForegroundWindow),
    E(GetClassNameW),
    E(GetWindowThreadProcessId),
    E(EnumWindows),
    E(SetLayeredWindowAttributes),
    E(UpdateLayeredWindow),
    E(UpdateLayeredWindowIndirect),
    E(PrintWindow),
    E(GetSystemMetrics),
    E(PostMessageW),
    E(PostThreadMessageW),
    E(SendMessageW),
    E(PostQuitMessage),
    E(PeekMessageW),
    E(GetMessageW),
    E(DispatchMessageW),
    E(MsgWaitForMultipleObjectsEx),
    E(MsgWaitForMultipleObjects),
    E(SetTimer),
    E(KillTimer),
    E(SetWindowLongPtrW),
    E(GetWindowLongPtrW),
    E(GetCursorPos),
    E(SetCursorPos),
    E(ClipCursor),
    E(GetClipCursor),
    E(LoadCursorW),
    E(SetCursor),
    E(SetCapture),
    E(GetCapture),
    E(ReleaseCapture),
    E(OpenClipboard),
    E(CloseClipboard),
    E(EmptyClipboard),
    E(SetClipboardData),
    E(GetClipboardData),
    E(IsClipboardFormatAvailable),
    A(GdipSetSmoothingMode, gr_mode),
    A(GdipSetPixelOffsetMode, gr_mode),
    A(GdipSetTextRenderingHint, gr_mode),
    A(GdipSetCompositingQuality, gr_mode),
    A(GetAsyncKeyState, none),
    A(GetKeyState, none),
    A(SetWindowsHookExW, none),
    A(SetWindowsHookExA, none),
    A(UnhookWindowsHookEx, one),
    A(CallNextHookEx, none),
    A(TranslateMessage, none),
    E(waveOutOpen),
    E(waveOutPrepareHeader),
    E(waveOutUnprepareHeader),
    E(waveOutWrite),
    E(waveOutReset),
    E(waveOutClose),
    E(PlaySoundW),
    E(CreateToolhelp32Snapshot),
    E(Module32FirstW),
    E(Module32NextW),
    E(ReadProcessMemory),
    E(CoTaskMemAlloc),
    E(CoTaskMemFree),
    E(SHGetKnownFolderPath),
    E(DragQueryFileW),
    E(XInputGetState),
    E(XInputGetCapabilities),
    A(XInputSetState, no_pad),
    E(malloc),
    E(free),
    E(calloc),
    E(realloc),
    E(_msize),
    E(_aligned_malloc),
    E(_aligned_free),
    E(_callnewh),
    E(_initialize_onexit_table),
    E(_register_onexit_function),
    E(_execute_onexit_table),
    E(_crt_atexit),
    A(_crt_at_quick_exit, _crt_atexit),
    E(_initterm),
    E(_initterm_e),
    A(_cexit, none),
    A(_c_exit, none),
    A(_seh_filter_dll, none),
    A(_configure_narrow_argv, none),
    A(_initialize_narrow_environment, none),
    A(_configthreadlocale, none),
    A(_set_invalid_parameter_handler, none),
    A(_set_new_mode, none),
    A(signal, none),
    E(_errno),
    A(abort, bad_end),
    A(exit, ExitProcess),
    A(_exit, ExitProcess),
    A(terminate, bad_end),
    A(_purecall, bad_end),
    A(_invalid_parameter_noinfo, none),
    A(_invalid_parameter_noinfo_noreturn, bad_end),
    A(__std_terminate, bad_end),
    E(_CxxThrowException),
    E(__CxxFrameHandler3),
    A(__CxxFrameHandler4, unwind4),
    E(__C_specific_handler),
    A(__std_type_info_destroy_list, none),
    A(__intrinsic_setjmpex, setjmp),
    A(__intrinsic_setjmp, setjmp),
    E(longjmp),
    E(memcpy),
    E(memmove),
    E(memset),
    E(memcmp),
    E(memchr),
    E(strlen),
    E(strnlen),
    E(wcslen),
    E(strcmp),
    E(strncmp),
    E(_stricmp),
    E(_strnicmp),
    E(strcpy),
    E(strcat),
    E(strncpy),
    E(strchr),
    E(strrchr),
    E(strstr),
    E(_strdup),
    E(isalpha),
    E(isdigit),
    E(isspace),
    E(isupper),
    E(islower),
    E(ispunct),
    E(isxdigit),
    E(isalnum),
    E(iscntrl),
    E(isprint),
    E(tolower),
    E(toupper),
    E(strtol),
    E(strtoul),
    E(strtoll),
    E(strtoull),
    A(_strtoi64, strtoll),
    A(_strtoui64, strtoull),
    E(atoi),
    A(atol, atoi),
    E(strtod),
    E(strtof),
    E(atof),
    E(srand),
    E(rand),
    E(qsort),
    E(_time64),
#define E2(n) E(n), E(n##f)
    E2(sin),
    E2(cos),
    E2(tan),
    E2(asin),
    E2(acos),
    E2(atan),
    E2(exp),
    E2(log),
    E2(log2),
    E2(log10),
    E2(floor),
    E2(ceil),
    E2(round),
    E2(trunc),
    E2(cbrt),
    E2(sinh),
    E2(cosh),
    E2(tanh),
    E2(pow),
    E2(atan2),
    E2(fmod),
    E2(hypot),
    E2(sqrt),
    E(CreateFileA),
    E(CreateFileW),
    E(ReadFile),
    E(WriteFile),
    E(GetFileSizeEx),
    E(GetFileSize),
    E(SetFilePointerEx),
    E(SetFilePointer),
    E(SetEndOfFile),
    E(FlushFileBuffers),
    E(GetFileType),
    E(GetFileAttributesA),
    E(GetFileAttributesW),
    E(SetFileAttributesA),
    E(SetFileAttributesW),
    E(GetFileAttributesExA),
    E(GetFileAttributesExW),
    E(GetFileInformationByHandle),
    E(GetFileInformationByHandleEx),
    E(SetFileInformationByHandle),
    E(DeleteFileA),
    E(DeleteFileW),
    E(CreateDirectoryA),
    E(CreateDirectoryW),
    E(RemoveDirectoryA),
    E(RemoveDirectoryW),
    E(MoveFileExA),
    E(MoveFileExW),
    E(MoveFileA),
    E(MoveFileW),
    E(CopyFileA),
    E(CopyFileW),
    E(GetFullPathNameA),
    E(GetFullPathNameW),
    E(GetCurrentDirectoryA),
    E(GetCurrentDirectoryW),
    E(FindFirstFileA),
    E(FindNextFileA),
    E(FindFirstFileW),
    E(FindNextFileW),
    E(FindFirstFileExW),
    E(FindClose),
    E(CreateFileMappingW),
    E(MapViewOfFile),
    E(UnmapViewOfFile),
    E(CloseHandle),
    E(GetPrivateProfileStringA),
    E(GetPrivateProfileStringW),
    E(GetPrivateProfileIntA),
    E(GetPrivateProfileIntW),
    E(GetPrivateProfileSectionNamesA),
    E(GetPrivateProfileSectionA),
    E(WritePrivateProfileStringA),
    E(WritePrivateProfileStringW),
    E(fopen),
    E(fopen_s),
    E(_fsopen),
    E(_wfopen),
    E(_wfopen_s),
    E(_wfsopen),
    E(fclose),
    E(fread),
    E(fwrite),
    E(fputs),
    E(fputc),
    E(fgetc),
    E(fgets),
    E(ungetc),
    E(fseek),
    E(_fseeki64),
    E(_ftelli64),
    E(ftell),
    E(fgetpos),
    E(fsetpos),
    E(rewind),
    E(feof),
    E(ferror),
    E(clearerr),
    E(remove),
    E(rename),
    E(_access),
    E(_waccess),
    E(_mkdir),
    E(__stdio_common_vfprintf),
    E(NtReadFile),
    E(NtWriteFile),
    E(RtlNtStatusToDosError),
    E(wcscmp),
    E(wcsncmp),
    E(towlower),
    E(towupper),
    E(iswctype),
    E(iswalpha),
    E(iswdigit),
    E(iswspace),
    E(iswupper),
    E(iswlower),
    E(iswpunct),
    E(iswxdigit),
    E(iswalnum),
    E(_wcsicmp),
    E(_wcsnicmp),
    E(wcscpy),
    E(wcscat),
    E(wcsncpy),
    E(wcschr),
    E(wcsrchr),
    E(wcsstr),
    E(_wcsdup),
    E(wmemcpy),
    E(wmemset),
    E(lstrcmpA),
    E(lstrcmpiA),
    E(lstrcmpW),
    E(lstrcmpiW),
    E(strcpy_s),
    E(strcat_s),
    E(strncpy_s),
    E(strncat_s),
    E(wcscpy_s),
    E(wcscat_s),
    E(wcsncpy_s),
    E(memcpy_s),
    E(memmove_s),
    E(strncat),
    E(strspn),
    E(strcspn),
    E(strpbrk),
    E(strtok_s),
    E(strtok),
    E(_strlwr),
    E(_strupr),
    E(bsearch),
    E(abs),
    E(llabs),
    E(atoll),
    E(wcstol),
    E(wcstoul),
    E(wcstoll),
    E(wcstoull),
    E(wcstod),
    E(wcstof),
    E(_wtoi),
    E(_wtof),
    E(_itoa_s),
    E(_itoa),
    E(_i64toa_s),
    E(_ui64toa_s),
    E(__stdio_common_vswprintf),
    E(__stdio_common_vswprintf_s),
    E(__stdio_common_vsnwprintf_s),
    E(__stdio_common_vfwprintf),
    E(__stdio_common_vsscanf),
    E(_gmtime64_s),
    E(_localtime64_s),
    E(_gmtime64),
    E(_localtime64),
    E(_mktime64),
    E(_mkgmtime64),
    E(_difftime64),
    E(clock),
    E(strftime),
    E(GetSystemTime),
    E(GetLocalTime),
    E(FileTimeToSystemTime),
    E(FileTimeToLocalFileTime),
    E(SystemTimeToFileTime),
    E(GetTimeZoneInformation),
    E(timeGetTime),
    E(GlobalLock),
    E(GlobalUnlock),
    E(ProcessPrng),
    E(BCryptGenRandom),
    E(rand_s),
    E(DebugBreak),
    E(WaitOnAddress),
    E(SetThreadStackGuarantee),
    E(exp2),
    E(exp2f),
    E(expm1),
    E(expm1f),
    E(log1p),
    E(log1pf),
    E(rint),
    E(rintf),
    E(nearbyint),
    E(nearbyintf),
    E(asinh),
    E(asinhf),
    E(acosh),
    E(acoshf),
    E(atanh),
    E(atanhf),
    E(erf),
    E(erff),
    E(tgamma),
    E(tgammaf),
    E(lgamma),
    E(lgammaf),
    E(fmin),
    E(fminf),
    E(fmax),
    E(fmaxf),
    E(fdim),
    E(fdimf),
    E(remainder),
    E(remainderf),
    E(nextafter),
    E(nextafterf),
    E(copysign),
    E(copysignf),
    E(fabs),
    E(fabsf),
    E(lround),
    E(lroundf),
    E(llround),
    E(llroundf),
    E(lrint),
    E(lrintf),
    E(modf),
    E(modff),
    E(frexp),
    E(ldexp),
    E(_dclass),
    E(_fdclass),
    E(_dsign),
    E(_fdsign),
    E(_finite),
    E(_isnan),
    A(SetFileTime, file_yes),
    A(LockFileEx, file_yes),
    A(LockFile, file_yes),
    A(UnlockFileEx, file_yes),
    A(UnlockFile, file_yes),
    A(WakeByAddressSingle, WakeByAddressAll),
    E(WakeByAddressAll),
    A(IsThreadAFiber, none),
    A(_hypot, hypot),
    A(hypot, hypot),
    A(_hypotf, hypotf),
    A(hypotf, hypotf),
    A(getc, fgetc),
    A(GlobalSize, HeapSizeG),
    E(__pctype_func),
    E(setlocale),
    E(_create_locale),
    E(strxfrm),
    E(wcsxfrm),
    E(iswprint),
    E(iswcntrl),
    E(mbtowc),
    E(mbrlen),
    E(mbsrtowcs),
    E(wcrtomb_s),
    E(SetWaitableTimer),
    E(CreateWaitableTimerExW),
    E(CreateWaitableTimerW),
    A(_free_locale, none),
    A(setbuf, none),
    A(AreFileApisANSI, one),
    A(GetLocaleInfoEx, none),
    A(_strcoll_l, strcmp),
    A(strcoll, strcmp),
    A(_wcscoll_l, wcscmp),
    A(wcscoll, wcscmp),
    A(_strxfrm_l, strxfrm),
    A(_wcsxfrm_l, wcsxfrm),
    A(_tolower_l, tolower),
    A(_toupper_l, toupper),
    A(_towlower_l, towlower),
    A(_towupper_l, towupper),
    A(_strftime_l, strftime),
    A(_strtod_l, strtod),
    A(_mbtowc_l, mbtowc),
    E(CancelWaitableTimer),
    A(_iswalpha_l, iswalpha),
    A(_iswcntrl_l, iswcntrl),
    A(_iswdigit_l, iswdigit),
    A(_iswlower_l, iswlower),
    A(_iswprint_l, iswprint),
    A(_iswpunct_l, iswpunct),
    A(_iswspace_l, iswspace),
    A(_iswupper_l, iswupper),
    A(_iswxdigit_l, iswxdigit),
    E(__acrt_iob_func),
    E(__stdio_common_vsprintf),
    E(__stdio_common_vsprintf_s),
    E(__stdio_common_vsnprintf_s),
    E(puts),
    A(fflush, none),
    A(setvbuf, none),
    A(_assert, bad_assert),
    E(strerror),
    A(putc, fputc),
    E(wcsnlen),
    E(localeconv),
    E(GetThreadId),
    E(SwitchToThread),
    E(RtlRestoreContext),
    A(___lc_codepage_func, GetACP),
    A(___mb_cur_max_func, one),
    A(GetActiveProcessorCount, eight),
    A(FormatMessageA, none),
    E(FormatMessageW),
    A(__sys_nerr, none),
    E(strerror_s),
    A(fputwc, fputc),
    E(mbrtowc),
    E(wcrtomb),
    E(lstrlenW),
    E(lstrlenA),
    A(_lock_file, none),
    A(_unlock_file, none),
    A(getenv, none),
#ifdef VICEHOOK
#define F(n, f) E(n),
#define L(n, s, f) {#n, (void *)(vh_stub + VSTUB * vh_n_##n)},
#include "vhlist.h"
#undef F
#undef L
#endif
};
MS void *w_GetProcAddress(H h, const char *n) {
    if (h == XPAD) {
        // VISL already returns the menu buttons. The system Guide key stays unavailable.
        if ((u64)n == 100) return (void *)w_XInputGetState;
        if ((u64)n > 0xFFFF && same(n, "XInputGetStateEx")) return (void *)w_XInputGetState;
        h = KERNEL;
    }
    if (h == KERNEL && (u64)n > 0xFFFF)
        for (auto &e : LIST) {
            const char *a = e.name, *b = n;
            while (*a && *a == *b) a++, b++;
            if (*a == *b) return e.at;
        }
    last_error = 127;
    return 0;
}
// a game command of the PC game, called the PC game's way: { given, back, how many, how many back }. The doors of
// payload/game.hpp come here
struct pcall_ {
    u64 *a, *r;
    u32 n, nr;
};
static MS void game_door(pcall_ *c, u64 id) {
    vise_native_ctx_v1 k;
    memset(&k, 0, sizeof k);
    k.size = sizeof k;
    if (!c || c->nr > VISE_NATIVE_MAX_RETURNS || (c->nr && !c->r)) return;
    // Some interaction queries reuse their result buffer between ticks. Copy
    // inputs first (the buffers can alias), then clear any unanswered cells.
    const bool valid = c->n <= VISE_NATIVE_MAX_ARGS && (!c->n || c->a);
    if (valid && c->n) memcpy(k.args, c->a, c->n * 8);
    if (c->nr) memset(c->r, 0, c->nr * 8);
    if (!valid) return;
    k.arg_count = c->n;
    if (host(now)->invoke_native(host(now)->ctx, id, &k) == VISE_OK && c->nr)
        memcpy(c->r, k.returns, (k.return_count < c->nr ? k.return_count : c->nr) * 8);
}
// ---- a picture packed into the mod: its bytes stayed on the disk, they are fetched for as long as the mod's own
// function reads them (fn = that function)
static const asi_art *art_at(u64 p, size_t n) {
    const asi_art *v = (const asi_art *)now->art;
    const u64 r = p - now->image;
    for (u32 i = 0; i < now->n_art; i++)
        if (r >= v[i].at && r - v[i].at < v[i].n && n <= v[i].at + (u64)v[i].n - r) return v + i;
    return 0;
}
static MS u64 art_door(void *out, const u8 *p, size_t n, MS u64 (*fn)(void *, const u8 *, size_t, u64)) {
    const asi_art *a = now && now->n_art && n > 0x8000 ? art_at((u64)p, n) : 0;
    if (!a) return fn(out, p, n, 0);
    u8 *b = (u8 *)malloc(n);
    size_t got = 0;
    const char *f = now->name;
    for (const char *s = f; *s; s++)
        if (*s == '/') f = s + 1;
    const u32 from = a->file + (u32)((u64)p - now->image - a->at);
    while (b && got < n) {
        const size_t k = n - got < (1u << 20) ? n - got : 1u << 20;
        char h[24];
        text t;
        t << f << "@";
        itoa_s(from + (u64)got, false, h, sizeof h, 16);
        t << h << "+";
        itoa_s((u64)k, false, h, sizeof h, 16);
        t << h;
        t.b[t.n] = 0;
        fetch_t *q = bring(t.b);
        const bool ok = q && q->b && q->n == k;
        if (ok) memcpy(b + got, q->b, k);
        if (q) {
            free(q->b);
            free(q);
        }
        if (!ok) break;
        got += k;
    }
    if (got < n) once(28, "a picture packed into it could not be read from its file");
    const u64 r = fn(out, got == n ? b : (const u8 *)"", got == n ? n : 0, 0);
    free(b);
    return r;
}
// ---- start and end of one .asi
static bool game_same(asi_desc *d, bool first) {
    asi_game *g = (asi_game *)d->game;
    for (u32 i = 0; i < g->n_same; i++) {
        if (g->same[i].n >> 31) {
            if (first && visl_read)
                visl_read(g->same[i].from, (void *)(g->base + g->same[i].place), g->same[i].n & ~0u >> 1);
            continue;
        }
        u8 b[256];
        if (visl_read && visl_read(g->same[i].from, b, g->same[i].n) &&
            memcmp((void *)(g->base + g->same[i].place), b, g->same[i].n))
            memcpy((void *)(g->base + g->same[i].place), b, g->same[i].n);
    }
    return true;
}
// functions of the PC game the mod hooks: when the first bytes of its piece change, the same function of this game is
// hooked, and each call goes through the mod the Windows way. hk = from the game, bk = the mod calls the original
static asi_desc *hk_of;
static struct {
    void *orig;
    u32 went;
    bool on, tried;
} hks[GAME_HOOKS];
typedef u64 (*six)(u64, u64, u64, u64, u64, u64);
typedef MS u64 (*six_ms)(u64, u64, u64, u64, u64, u64);
extern "C" void WEAK visl_each(void (*)(void *), void *);
extern "C" u64 WEAK visl_heap();
extern "C" u64 WEAK visl_program();
extern "C" int WEAK visl_pin(u32 *, u64);
static bool hk_new(const asi_game *g, u32 i) {
    return memcmp((const void *)(g->base + g->hook[i].place), g->hook[i].first, 16) != 0;
}
extern "C" int WEAK visl_enter();
extern "C" void WEAK visl_leave();
struct hk_ctx {
    u64 *in, *out;
    u32 n, nr;
    u64 more[13];
};
static u64 hk_in(u32 i, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    asi_desc *m = hk_of;
    const six o = (six)hks[i].orig;
    const asi_game *g = m ? (const asi_game *)m->game : 0;
    if (!g || m->dead || !visl_enter) return o(a, b, c, d, e, f);
    const asi_hook &k = g->hook[i];
    if (k.arg) {
        const u64 at[] = {a, b, c, d};
        if (*(const u32 *)at[k.arg - 1] != k.want) return o(a, b, c, d, e, f);
    }
    if (!hk_new(g, i)) return o(a, b, c, d, e, f);
    const int turn = visl_enter();
    if (!turn) return o(a, b, c, d, e, f);
    const u32 was = hks[i].went;
    volatile u64 r = 0;
    const six_ms go = (six_ms)(g->base + k.place);
    bool ok;
    if (k.flat) {
        const hk_ctx *x = (const hk_ctx *)a;
        if (x->n != k.flat || !x->out) {
            if (turn == 1) visl_leave();
            return o(a, b, c, d, e, f);
        }
        u64 v[4] = {};
        for (u32 q = 0; q < k.flat; q++) v[q] = x->in[q];
        if ((ok = run(m, [&] { r = go(v[0], v[1], v[2], v[3], 0, 0); }))) *x->out = (u32)r;
    } else
        ok = run(m, [&] { r = go(a, b, c, d, e, f); });
    const bool done = ok || hks[i].went != was;
    if (turn == 1) visl_leave();
    return done ? r : o(a, b, c, d, e, f); // it ended before it came to the original: the game still gets its call
}
static u64 hk_out(u32 i, u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    const asi_hook &k = ((const asi_game *)hk_of->game)->hook[i];
    if (k.flat >= HOOK_PIN) {
        if (visl_pin)
            visl_pin((u32 *)a, k.flat == HOOK_PIN ? b : 0);
        else if (k.flat == HOOK_PIN)
            *(u32 *)a = 0;
        return a;
    }
    hks[i].went++;
    const six o = (six)(hks[i].orig ? hks[i].orig : (void *)k.to);
    if (!k.flat) return o(a, b, c, d, e, f);
    u64 v[4] = {a, b, c, d}, r[4] = {};
    hk_ctx x = {};
    x.in = v;
    x.out = r;
    x.n = k.flat;
    x.nr = 1;
    o((u64)&x, 0, 0, 0, 0, 0);
    return r[0];
}
template <u32 I> static u64 hk(u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    return hk_in(I, a, b, c, d, e, f);
}
template <u32 I> static MS u64 bk(u64 a, u64 b, u64 c, u64 d, u64 e, u64 f) {
    return hk_out(I, a, b, c, d, e, f);
}
template <u32... I> struct hk_list {
    static constexpr six in[] = {hk<I>...};
    static constexpr six_ms out[] = {bk<I>...};
};
using hk_all = hk_list<0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23>;
static_assert(sizeof hk_all::in == GAME_HOOKS * 8, "");
// Making things: the mod comes by in every script that can, as the PC game lets it (asi_game.script). Its view of the
// script's heap: the places of three numbers differ, so it reads a small copy of them
static struct {
    u64 heap;
    u32 seen;
} tables_[GAME_TABLES];
static u32 tables_n;
static u64 table_of(const asi_game *g, u64 heap) {
    u32 at = 0;
    while (at < GAME_TABLES && tables_[at].heap != heap) at++;
    if (at == GAME_TABLES) {
        at = 0;
        for (u32 i = 1; i < GAME_TABLES; i++)
            if (tables_[i].seen < tables_[at].seen) at = i;
        tables_[at].heap = heap;
    }
    tables_[at].seen = ++tables_n;
    return g->base + g->script + 0x400 + at * 0x20;
}
static void tables_new(const asi_game *g) {
    for (u32 i = 0; i < GAME_TABLES; i++)
        if (const u64 h = tables_[i].heap) {
            struct {
                u64 rows;
                u32 n, size;
            } v = {};
            if (!visl_read || !visl_read(h + 0x1628, &v, 16) || v.size < 8 || v.size > 4096) memset(&v, 0, 16);
            memcpy((void *)(g->base + g->script + 0x400 + i * 0x20), &v, 16);
        }
}
static bool script_on(const asi_game *g) {
    const u64 h = visl_heap ? visl_heap() : 0;
    if (!h) return false;
    const u64 t = table_of(g, h) - 0x1610;
    memcpy((void *)(g->base + g->script + 0x200), &t, 8);
    tables_new(g);
    return true;
}
static MS u64 script_prog(void *) {
    return visl_program ? visl_program() : 0;
}
static void each_in(void *u) {
    asi_desc *d = (asi_desc *)u;
    const asi_game *g = (const asi_game *)d->game;
    if (d->dead || me || !script_on(g)) return;
    run(d, [&] { ((MS void (*)(u64))(d->image + g->step))(g->base); });
}
static void script_ready(asi_desc *d) {
    asi_game *g = (asi_game *)d->game;
    if (!g->script || !visl_each || !visl_heap || !visl_program || !visl_pin) return;
    const u64 p = g->base + g->script;
    const u64 f = (u64)script_prog, b = p + 0x200 - 0x1470;
    memcpy((void *)(p + 0x46), &f, 8);
    tls_script = b;
    u64 *t = *(u64 **)((u8 *)d + TEB_AT + 0x58);
    t[9] = b;
    script_on(g);
    visl_each(each_in, d);
}
static void hk_ready(asi_desc *d) {
    script_ready(d);
    asi_game *g = (asi_game *)d->game;
    hk_of = d;
    for (u32 i = 0; i < g->n_hook; i++) *(u64 *)(g->base + g->hook[i].slot) = (u64)hk_all::out[i];
}
static void hk_look(asi_desc *d) {
    asi_game *g = (asi_game *)d->game;
    for (u32 i = 0; i < g->n_hook; i++)
        if (!hks[i].tried && hk_new(g, i)) {
            hks[i].tried = true;
            vise_target_image_info_v1 t = {};
            t.size = sizeof t;
            vise_hook_desc_v1 k = {};
            k.size = sizeof k;
            if (host(d)->target_image(host(d)->ctx, &t) != VISE_OK) return;
            k.target_rva = (decltype(k.target_rva))(g->hook[i].to - t.base_address);
            k.detour = (void *)hk_all::in[i];
            k.original = &hks[i].orig;
            vise_handle_t o = {};
            hks[i].on = host(d)->register_hook(host(d)->ctx, &k, &o) == VISE_OK;
            text s;
            s << "it listens to the game's function ";
            s.hex(g->hook[i].to - t.base_address) << (hks[i].on ? "" : ": could not be done");
            host(d)->log(host(d)->ctx, hks[i].on ? VISE_LOG_INFO : VISE_LOG_WARN, {s.b, s.n});
            return;
        }
} // one a frame
static void game_tick(void *u, double) {
    asi_desc *d = (asi_desc *)u;
    if (!d->dead) {
        if (tls_script) script_on((const asi_game *)d->game);
        game_same(d, false);
        hk_look(d);
    }
}
extern "C" i32 asi_start(const vise_host_api_v1 *h, vise_plugin_info_v1 *inf, asi_desc *d) {
    static_assert(sizeof(vise_host_api_v1) <= sizeof d->table, "");
    d->host = h;
    vise_host_api_v1 t = {sizeof t, h->abi_major, h->abi_minor, d};
    void *f[] = {(void *)m_log,      (void *)m_tick,   (void *)m_untick,  (void *)m_cap,   (void *)m_ui,
                 (void *)m_unui,     (void *)m_native, (void *)m_iface,   (void *)m_name,  (void *)m_menu,
                 (void *)m_image,    (void *)m_sub,    (void *)m_unsub,   (void *)m_emit,  (void *)m_script,
                 (void *)m_unscript, (void *)m_wait,   (void *)m_hud,     (void *)m_unhud, (void *)m_key,
                 (void *)m_unkey,    (void *)m_pause,  (void *)m_unpause, (void *)m_page,  (void *)m_back,
                 (void *)m_hook,     (void *)m_unhook, (void *)m_readlog};
    static_assert(offsetof(vise_host_api_v1, log) + sizeof f == sizeof t, "VISE's list of functions has changed");
    memcpy((u8 *)&t + offsetof(vise_host_api_v1, log), f, sizeof f);
    memcpy(d->table, &t, sizeof t);
    for (u32 i = 0, at = 0; i < d->n_own; i++) {
        u32 k[2];
        memcpy(k, (u8 *)d->own + at, 8);
        asi_file *f = (asi_file *)malloc(sizeof *f);
        if (!f) break;
        memset(f, 0, sizeof *f);
        memcpy(f->name, (u8 *)d->own + at + 8, k[0] < sizeof f->name ? k[0] : sizeof f->name - 1);
        f->data = d->own + at + 8 + k[0];
        if (k[1] >> 31) {
            k[1] &= ~0u >> 1;
            memcpy(&f->full, (void *)f->data, 4);
            f->data += 4;
            f->n = k[1] - 4;
        } else
            f->n = k[1];
        f->next = (asi_file *)d->files;
        d->files = (u64)f;
        at += 8 + k[0] + k[1];
    }
#ifdef VICEHOOK
    const bool sh = d->vh == 3;
    if (d->vh && !vh_start(d)) {
        d->vh = 0;
        return VISE_ERR_OUT_OF_MEMORY;
    }
#endif
    if (d->game && (((asi_game *)d->game)->n_same || ((asi_game *)d->game)->n_hook || ((asi_game *)d->game)->script)) {
        vise_handle_t o;
        hk_ready(d);
        game_same(d, true);
        h->register_tick(h->ctx, game_tick, d, &o);
    }
    if (d->fonts) {
        now = d;
        wstate *s = ws();
        if (!s->hud.id) h->register_hud(h->ctx, hud_all, d, &s->hud);
        now = 0;
    } // the letters of its texts are read when the first mod draws: a menu may be painted before it is shown
    volatile i32 r = VISE_ERR_INTERNAL;
    typedef MS i32 (*dllmain)(u64, u32, void *);
    typedef MS void (*tlsfn)(u64, u32, void *);
    const bool ok = run(d, [&] {
        for (const u64 *p = (const u64 *)d->tls_calls; p && *p; p++) ((tlsfn)*p)(d->image, 1, 0);
        if (d->entry && !((dllmain)d->entry)(d->image, 1, 0)) end("its own start (DllMain) said no");
        d->in = 1;
        if (d->init) {
            r = ((MS i32 (*)(const void *, void *))d->init)(d->table, inf);
            return;
        }
        inf->name = {d->name, len(d->name)};
        inf->version = {"", 0};
        inf->author = {"its maker (for ViceHook)", 24};
        r = VISE_OK; // a ViceHook mod has only DllMain, and perhaps ViceHookOnLoad
#ifdef VICEHOOK
        if (sh) {
            in_call c(vs());
            inf->author = {"its maker (for ScriptHook VI)", 29};
            if (const i32 no = sh_load(d)) {
                char b[12];
                w__itoa(no, b, 10);
                text t;
                say(t << "it did not want to start (shvi_plugin_load gave " << b << ")", VISE_LOG_ERROR);
                r = no == -5 ? VISE_ERR_ABI_MISMATCH : VISE_ERR_INTERNAL;
            }
        } else if (d->load && d->vh) {
            in_call c(vs());
            ((vh_fn)(d->image + d->load))();
        }
#endif
    });
    return ok ? (i32)r : (i32)VISE_ERR_INTERNAL;
}
extern "C" void asi_stop(const vise_host_api_v1 *, void *, asi_desc *d) {
    if (tls_script && visl_each) visl_each(0, 0);
#ifdef VICEHOOK
    vh_leave(d);
#endif
    run(d, [&] {
        if (d->shut) ((MS void (*)(const void *))d->shut)(d->table);
    });
    run(d, [&] {
        if (d->in) {
            w__execute_onexit_table((table *)d->atexit);
            if (d->entry) ((MS i32 (*)(u64, u32, void *))d->entry)(d->image, 0, 0);
        }
    });
    for (thr *t = list(d), *n; t; t = n) {
        n = t->next;
        thr_free(t);
    }
    d->threads = 0;
#ifdef VICEHOOK
    vh_free(d);
#endif
    kdrop(d);
    drop_sections(d);
    drop_streams(d);
    windows_gone(d);
    seen_gone(d);
    opener_gone(d);
    jpg_gone(d);
    waves_gone(d);
    tell_gone(d);
    for (u32 i = 0; i < 256; i++)
        if (fls_by[i] == d) {
            fls_by[i] = 0;
            fls_end[i] = 0;
            fls0[i] = 0;
        }
    void *l[2] = {d->cbs, d->old};
    for (void *q : l)
        for (cb *b = (cb *)q; b;) {
            cb *n = b->next;
            free(b);
            b = n;
        }
    d->cbs = d->old = 0;
    d->dead = 1;
}
extern "C" __attribute__((visibility("default"), used))
const asi_win visl_win = {ASI_MAGIC,        sizeof LIST / sizeof *LIST,
                          (u64)asi_start,   (u64)asi_stop,
                          (u64)win_missing, (u64)LIST,
                          (u64)game_door,   (u64)art_door,
                          (u64)win_fast};
extern "C" __attribute__((visibility("default"))) i32 vise_plugin_init(const vise_host_api_v1 *,
                                                                       vise_plugin_info_v1 *) {
    return VISE_ERR_NOT_SUPPORTED;
}
#pragma clang attribute pop
