// ViceHook.dll for .asi mods, included by win.cpp when built with -DVICEHOOK (only sent when a mod asks for
// ViceHook.dll). Every name and how it is called: vhlist.h. Behaviour after VISE's ViceHook bridge (compat/vicehook, by
// letilav0, MIT). What is not written here is done by lib/visl_vh.luau with VISL's own commands, through visl_call
// (src/plug.h).
struct vh_cell {
    u32 t, n;
    u64 v;
}; // t: 0 nothing, 1 number, 2 yes / no, 3 text or bytes
extern "C" int WEAK visl_call(const char *name, const vh_cell *a, int n, vh_cell *o, int most);
extern "C" int WEAK visl_part(u32 canvas, const float *v);
extern "C" int WEAK visl_file(const char *path, void (*done)(void *, const void *, size_t), void *user);
struct visl_times {
    float mean, most;
    double all;
    u64 frames;
};
extern "C" int WEAK visl_time(const char *plugin, visl_times *o); // src/meter.h
extern "C" int WEAK visl_keys(u8 *o);
struct visl_mouse_t {
    float x, y;
    u32 buttons;
    i32 wheel;
};
extern "C" int WEAK visl_mouse(visl_mouse_t *o); // src/keys.h
extern "C" int WEAK visl_watch(u64 id, void (*fn)(void *, u64, const u64 *, i32, const u64 *),
                               void *user); // src/watch.h
typedef MS void (*vh_fn)();
struct vvec {
    float x, y, z, w;
};
struct vent {
    u64 a, b;
};
enum { V_RECT, V_TEXT, V_LINE, V_POLY, V_IMG, V_FADE, V_CLIP, V_UNCLIP, V_MASK, V_UNMASK, V_STYLED, V_LAYER };
struct vdraw {
    u8 k, al, font, add;
    i32 id;
    float x, y, w, h, a, b, c, d;
    u32 c0, c1, at, n;
}; // at, n: its text or numbers in the list's store
struct vlist {
    vdraw *v;
    u32 n, cap;
    u8 *t;
    u32 tn, tcap;
};
struct vtex {
    u32 on, page, x, y, w, h;
    u8 want;
    char *path;
}; // on: 1 waits for its file (want 1: ask for it, 2: asked), 2 ready, 3 broken; page: number + 1
struct vpage {
    u32 canvas, w, h, x, y, row, dirty, shared;
    u8 *px;
};
struct vstyle {
    u32 size;
    i32 font;
    float px;
    u32 top, bottom;
    float line;
    u32 line_c;
    float sx, sy, blur;
    u32 shade;
    float track;
    i32 plain, al, fit;
    float gap;
};
struct vsub {
    i32 id;
    vise_handle_t h;
    MS void (*fn)(const char *, const char *, void *);
    void *ctx;
    asi_desc *d;
    vsub *next;
};
struct vscript {
    u32 trace; bool yielded;
    vh_fn fn;
    u32 tid;
    vscript *next;
    void *user;
    H mod;
};
#define V_LAYERS 128
#define V_TEX 256
struct vmod {
    asi_desc *d;
    vmod *next;
    u32 frame, in_cb, phone, tid;
    bool hud, stop, drew;
    vlist list;
    vlist *layer[V_LAYERS];
    u32 rec;
    vtex tex[V_TEX];
    vpage page[12];
    vstyle *style[64];
    u8 font[64];
    u32 font_key[64], fonts, files;
    vsub *subs;
    vscript *scripts;
    vh_fn gone[16];
    u32 n_gone;
    void *looks[32];
    void *kfn[8], *kuser[8];
    u8 kshvi;
    u8 held[32];
    bool keyed;
    i64 last;
    struct stick *ticks;
    u32 ticking;
    double spent;
};
#define W(t, n, a) static MS t w_##n a
static vmod *vmods;
static i32 vh_ids;
static vise_draw_api_v1 VD;
static vmod *vs() {
    return (vmod *)now->vh;
}
static bool fin(float f) {
    return f > -1e9f && f < 1e9f;
}
static i32 out8(char *o, i32 cap, const char *s, size_t n) {
    if (o && cap > 0) {
        const size_t k = n < (size_t)cap ? n : cap - 1;
        memcpy(o, s, k);
        o[k] = 0;
    }
    return (i32)n;
} // as much as fits, and how long it is
static i32 out8(char *o, i32 cap, const char *s) {
    return out8(o, cap, s, len(s));
}
static bool clean(const char *s, size_t most, bool none = false) {
    if (!s) return false;
    size_t n = 0;
    for (; s[n]; n++)
        if (n >= most || (u8)s[n] < 32 || s[n] == 127) return false;
    return n || none;
}
struct in_call {
    vmod *m;
    in_call(vmod *m) : m(m) {
        m->in_cb++;
    }
    ~in_call() {
        m->in_cb--;
    }
}; // a mod's own function is called: it cannot wait in there
template <class F> static bool vrun(asi_desc *d, F f) {
    vmod *m = (vmod *)d->vh;
    const u32 was = m->in_cb;
    m->in_cb++;
    const bool ok = run(d, f);
    m->in_cb = was;
    return ok;
}
// ---- the way to the Luau side
static bool vread(const void *p, void *o, size_t n) {
    return p && visl_read && visl_read((u64)p, o, n);
}
static double num(const vh_cell &c) {
    double d = 0;
    if (c.t == 1)
        memcpy(&d, &c.v, 8);
    else if (c.t == 2)
        d = c.v != 0;
    return d;
}
static vh_cell cell(double d) {
    vh_cell c = {1, 0, 0};
    memcpy(&c.v, &d, 8);
    return c;
}
static bool ends8(const char *s, const char *e) {
    const size_t a = len(s), b = len(e);
    return a > b && same(s + a - b, e);
}
static bool sound_name(const wc *w, char *o,
                       size_t room) { // a path as Windows has it -> the name in the mod's folder; a path that starts
                                      // elsewhere is tried from its later folders on
    path8 p(w);
    if (!p.b[0]) return false;
    const char *s = p.b;
    if (own_path(s, o, room) && *o && (look(o) || is_dir(o))) return true;
    for (; *s; s++)
        if ((*s == '/' || *s == '\\') && s[1] && own_path(s + 1, o, room) && *o && (look(o) || is_dir(o))) return true;
    return false;
}
static const struct {
    const char *name, *sig;
    char feature;
} VLUA[] = {
#define F(n, f)
#define L(n, s, f) {#n, s, f},
#include "vhlist.h"
#undef F
#undef L
};
static bool in_script();
static MS void w_scriptWait(u32 ms);
static asi_file *vfile(const char *s, char *o, size_t room);
extern "C" __attribute__((visibility("hidden"), used)) MS u64 vh_do(u32 which, const u64 *slot, const double *xmm) {
    const char *const name = VLUA[which].name, *s = VLUA[which].sig;
    const char back = *s++;
    vh_cell a[24], o[12];
    int n = 0, outs = 0, k = 0;
    char hex[8][20], path[160];
    u32 hx = 0;
    char *wavs = 0;
    struct {
        u8 kind;
        void *p;
        i32 cap;
    } to[8];
    memset(o, 0, sizeof o);
    auto fl = [&](int i) {
        float f;
        memcpy(&f, i < 4 ? (const void *)&xmm[i * 2] : (const void *)&slot[i], 4);
        return (double)f;
    };
    for (; *s; s++, k++) {
        vh_cell &c = a[n];
        c = {0, 0, 0};
        const u64 v = slot[k];
        switch (*s) {
        case 'z':
            continue;
        case 'i':
            c = cell((i32)v);
            break;
        case 'u':
            c = cell((u32)v);
            break;
        case 'l':
            c = cell((double)(i64)v);
            break;
        case 'p':
            c = cell((double)v);
            break;
        case 'f':
            c = cell(fl(k));
            break;
        case 'd': {
            double d;
            memcpy(&d, k < 4 ? (const void *)&xmm[k * 2] : &slot[k], 8);
            c = cell(d);
            break;
        }
        case 'q': {
            text t;
            t.hex(v);
            char *h = hex[hx++ & 7];
            memcpy(h, t.b, t.n + 1);
            c = {3, (u32)t.n, (u64)h};
            break;
        }
        case 's':
            if (v) c = {3, (u32)len((const char *)v), v};
            break;
        case 'w':
            if (sound_name((const wc *)v, path, sizeof path)) c = {3, (u32)len(path), (u64)path};
            break;
        case 'D':
            if (sound_name((const wc *)v, path, sizeof path) && (wavs = (char *)get(16384, false))) {
                u32 w = 0;
                for (asi_file *f = (asi_file *)now->files; f; f = f->next) {
                    const char *r;
                    if (f->gone || f->dir || !in_dir(f, path, &r) || !ends8(f->name, ".wav")) continue;
                    bool deep = false;
                    for (const char *q = r; *q; q++) deep |= *q == '/';
                    const u32 m = (u32)len(f->name);
                    if (deep || w + m + 1 > 16384) continue;
                    memcpy(wavs + w, f->name, m);
                    wavs[w + m] = '\n';
                    w += m + 1;
                }
                c = {3, w, (u64)wavs};
            }
            break;
        case 'M': {
            asi_file *f = v ? vfile((const char *)v, path, sizeof path) : 0;
            if (f) c = {3, (u32)len(path), (u64)path};
            a[++n] = cell(f && !f->full ? f->n : 0);
            a[++n] = cell(f && !f->full ? (double)f->data : 0);
            break;
        }
        case 'E':
            if (v) c = {3, 16, v};
            break;
        case 'B':
            if (v) c = {3, 12, v};
            break;
        case 'V':
        case 'P':
            if (v) c = {3, 12, v};
            break;
        case 'K': {
            const i32 m = (i32)slot[k + 1];
            if (v && m > 0 && m <= 4096) c = {3, (u32)m * 4, v};
            k++;
            break;
        }
        case 'T':
        case 'A': {
            const i32 m = (i32)slot[k + 1];
            to[outs++] = {(u8)*s, (void *)v, m};
            if (*s == 'T') {
                if (v && m > 0) *(char *)v = 0;
                k++;
                continue;
            }
            c = cell(v && m > 0 ? m : 0);
            k++;
            break;
        }
        case 'O':
            to[outs++] = {'O', (void *)v, 0};
            c = {2, 0, v != 0};
            break;
        }
        n++;
    }
    const bool waits = !vs()->in_cb && in_script() && can_leave();
    if (!waits && name[0] == 's' && name[1] == 'p' && name[2] == 'a') {
        once(29, "it makes a person, a car or a thing outside a script (scriptRegister): it is told no");
        return 0;
    }
    int r = visl_call ? visl_call(name, a, n, o, 12) : -1;
    if (wavs) put(wavs);
    while (r > 1 && o[0].t == 3 && o[0].n == 4) { // "wait" and a number: it takes some frames
        const vh_cell c = cell(num(o[1]));
        if (!waits) {
            memset(o, 0, sizeof o);
            return visl_call("drop", &c, 1, o, 1) > 0 ? (u64)(u32)(i64)num(o[0]) : 0;
        }
        w_scriptWait(0);
        memset(o, 0, sizeof o);
        r = visl_call("again", &c, 1, o, 12);
    }
    if (r < 1) return 0;
    for (int i = 0; i < outs && i + 1 < r; i++) {
        const vh_cell &c = o[i + 1];
        if (c.t != 3 || !to[i].p) continue;
        if (to[i].kind == 'T')
            out8((char *)to[i].p, to[i].cap, (const char *)c.v, c.n);
        else
            memcpy(to[i].p, (const void *)c.v, c.n);
    }
    const double d = num(o[0]);
    u64 v = 0;
    switch (back) {
    case 'i':
        return (u64)(u32)(i32)d;
    case 'u':
        return (u32)(i64)d;
    case 'l':
    case 'p':
        return (u64)(i64)d;
    case 'f': {
        const float f = (float)d;
        memcpy(&v, &f, 4);
        return v;
    }
    }
    return 0;
}
static double ask(const char *name, const vh_cell *a = 0, int n = 0) {
    vh_cell o[1] = {};
    return visl_call && visl_call(name, a, n, o, 1) > 0 ? num(o[0]) : 0;
}
enum {
#define F(n, f)
#define L(n, s, f) vh_n_##n,
#include "vhlist.h"
#undef F
#undef L
};
// one short entry for each of them: its number, then the common way. What came in registers goes where Windows keeps
// room for it, so all of it lies in a row
#define VSTUB 10
extern "C" {
extern const u8 vh_stub[] __attribute__((visibility("hidden")));
}
#define F(n, f)
#define L(n, s, f) "mov $(vh_no),%eax\nvh_no=vh_no+1\n.byte 0xe9\n.long vh_all-.-4\n"
__asm__(".text\n.p2align 4\n.globl vh_stub\n.hidden vh_stub\n.set vh_no,0\nvh_stub:\n"
#include "vhlist.h"
        "vh_all:\nmov %rcx,8(%rsp)\nmov %rdx,16(%rsp)\nmov %r8,24(%rsp)\nmov %r9,32(%rsp)\nlea 8(%rsp),%rdx\nsub "
        "$0x68,%rsp\nmovups %xmm0,0x20(%rsp)\nmovups %xmm1,0x30(%rsp)\nmovups %xmm2,0x40(%rsp)\nmovups "
        "%xmm3,0x50(%rsp)\nlea 0x20(%rsp),%r8\nmov %eax,%ecx\ncall vh_do\nmovq %rax,%xmm0\nadd $0x68,%rsp\nret\n");
#undef F
#undef L
// ---- scripts that wait: each has its own stack (threads.h) and gets its turn once a frame
static MS u32 vh_script(void *p) {
    vscript *s = (vscript *)p;
    s->tid = my_id();
    if (s->trace) { text t; say(t << "[Core 1] Kerosene script entered " << (s->trace==1 ? "UI" : "worker")); }
    ((MS void (*)(void *))s->fn)(s->user);
    s->tid = 0;
    s->fn = 0;
    return 0;
}
static bool in_script() {
    if (!me || !now || !now->vh) return false;
    for (vscript *s = vs()->scripts; s; s = s->next)
        if (s->tid == my_id()) return true;
    return false;
}
static bool vh_add(H m, vh_fn fn, void *user) {
    vscript *s = (vscript *)get(sizeof(vscript), true);
    if (!s) return false;
    s->fn = fn;
    s->user = user;
    s->mod = m;
    s->next = vs()->scripts;
    if (same(now->name,"Kerosene/Kerosene.asi")) {
        s->trace=s->next ? 2 : 1;
        text t; say(t << "[Core 1] Kerosene script registered " << (s->trace==1 ? "UI" : "worker"));
    }
    vs()->scripts = s;
    H h = thr_new((void *)vh_script, s, 0, 0);
    if (h) {
        evn(h)->t->script = 1;
        ev_close(h);
    } else
        s->fn = 0;
    return h != 0;
}
W(void, scriptRegister, (H m, vh_fn fn)) {
    if (m && fn) vh_add(m, fn, 0);
}
W(void, scriptRegisterAdditionalThread, (H m, vh_fn fn)) {
    w_scriptRegister(m, fn);
}
static void vh_stop(H only) {
    for (vscript *s = vs()->scripts; s; s = s->next)
        if (!only || s->mod == only)
            for (thr *t = list(now); t; t = t->next)
                if (t->script && t->arg == s && t != me) t->state = 2;
    if (in_script())
        for (vscript *s = vs()->scripts; s; s = s->next)
            if (s->tid == my_id() && (!only || s->mod == only)) vs()->stop = true;
}
W(void, scriptUnregister, (H m)) {
    if (m) vh_stop(0);
}
struct vwait {
    vmod *m;
    u32 frame;
    i64 at;
};
static bool waited(void *p) {
    const vwait *w = (vwait *)p;
    return w->m->frame != w->frame && us() >= w->at;
}
static void layer_done();
W(void, scriptWait, (u32 ms)) {
    vmod *m = vs();
    if (m->in_cb || !can_leave()) {
        if (me && !m->in_cb) return;
        once(20, "scriptWait only works in a script (scriptRegister): the wait is left out");
        return;
    }
    if (!in_script()) {
        w_Sleep(ms ? ms : 1);
        return;
    }
    if (me && me->script && me->arg && same(now->name,"Kerosene/Kerosene.asi")) {
        for (auto *s=m->scripts; s; s=s->next)
            if (s==me->arg && s->trace && !s->yielded) {
                s->yielded=true;
                text t; say(t << "[Core 1] Kerosene first wait " << (s->trace==1 ? "UI" : "worker"));
                break;
            }
    }
    layer_done();
    vwait w = {m, m->frame, us() + (i64)ms * 1000 - 500};
    block(waited, &w, -1);
    if (m->stop) {
        m->stop = false;
        w_ExitThread(0);
    }
}
W(void, unloadHandlerRegister, (H m, vh_fn fn)) {
    vmod *v = vs();
    if (!m || !fn) return;
    for (u32 i = 0; i < v->n_gone; i++)
        if (v->gone[i] == fn) return;
    if (v->n_gone < 16) v->gone[v->n_gone++] = fn;
}
// ---- game commands
static struct {
    u64 id;
    u32 n;
    u64 a[VISE_NATIVE_MAX_ARGS], r[16];
} vnat;
W(void, nativeInit, (u64 id)) {
    vnat.id = id;
    vnat.n = 0;
    memset(vnat.r, 0, sizeof vnat.r);
}
W(void, nativePush64, (u64 v)) {
    if (vnat.n < VISE_NATIVE_MAX_ARGS) vnat.a[vnat.n++] = v;
}
W(u64 *, nativeCall, ()) {
    memset(vnat.r, 0, sizeof vnat.r);
    vise_native_ctx_v1 k;
    memset(&k, 0, sizeof k);
    k.size = sizeof k;
    k.arg_count = vnat.n;
    memcpy(k.args, vnat.a, vnat.n * 8);
    if (vnat.id && host(now)->invoke_native(host(now)->ctx, vnat.id, &k) == VISE_OK)
        memcpy(vnat.r, k.returns, k.return_count * 8);
    return vnat.r;
}
static vh_cell hexed(u64 v, text &t) {
    t.hex(v);
    return {3, (u32)t.n, (u64)t.b};
}
W(i32, nativeExists, (u64 id)) {
    if (!id) return 0;
    text t;
    const vh_cell a = hexed(id, t);
    return ask("nativeExists", &a, 1) != 0;
}
W(i32, nativeWatch, (u64 id, void *fn)) {
    struct look {
        asi_desc *d;
        MS void (*fn)(u64, const u64 *, i32, const u64 *);
    };
    vmod *m = vs();
    if (!fn || !visl_watch || !in_script()) return 0;
    look *l = 0;
    for (auto &q : m->looks)
        if (!q || ((look *)q)->fn == fn) {
            if (!q) {
                q = malloc(sizeof(look));
                if (q) *(look *)q = {now, (MS void (*)(u64, const u64 *, i32, const u64 *))fn};
            }
            l = (look *)q;
            break;
        }
    return l && visl_watch(
                    id,
                    [](void *u, u64 id, const u64 *a, i32 n, const u64 *r) {
                        look *l = (look *)u;
                        if (l->d->vh && !l->d->dead) vrun(l->d, [&] { l->fn(id, a, n, r); });
                    },
                    l);
}
// ---- keys and the controller
struct vpad {
    u16 b;
    u8 lt, rt;
    i16 lx, ly, rx, ry;
};
static bool vpad_get(vpad *p) {
    u32 s[4];
    if (w_XInputGetState(0, s)) {
        memset(p, 0, sizeof *p);
        return false;
    }
    memcpy(p, s + 1, sizeof *p);
    return true;
}
W(i32, getPadState, (vpad * o)) {
    return o && vpad_get(o);
}
W(i32, getPadKind, ()) {
    vpad p;
    return vpad_get(&p) ? 2 : 0;
}
W(i32, getMouseState, (u32 * o)) {
    u32 n = 0;
    if (!vread(o, &n, 4) || n < 24) return 0;
    memset(o + 1, 0, 20);
    visl_mouse_t p;
    if (!visl_mouse || !visl_mouse(&p) || !ask("gameInView")) return 0;
    memcpy(o + 1, &p.x, 8);
    o[3] = 1;
    if (!ask("pad_blocked")) {
        o[4] = p.buttons;
        o[5] = (u32)p.wheel;
    }
    return 1;
}
static bool pad_key(const vpad &p, i32 k) {
    static const u16 M[16] = {0x1000, 0x2000, 0x4000, 0x8000, 0x200, 0x100, 0, 0, 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80};
    k -= 0xC3;
    if (k == 6) return p.lt > 30;
    if (k == 7) return p.rt > 30;
    if (k < 16) return (p.b & M[k]) != 0;
    const i16 v[8] = {p.ly, p.ly, p.lx, p.lx, p.ry, p.ry, p.rx, p.rx};
    const i32 x = v[k - 16];
    static const u8 UP[8] = {1, 0, 1, 0, 1, 0, 1, 0};
    return UP[k - 16] ? x > 16000 : x < -16000;
}
W(i32, keyIsDown, (i32 k)) {
    if (k < 1 || k > 254 || ask("pad_blocked")) return 0;
    vpad p;
    if (k >= 0xC3 && k <= 0xDA) return vpad_get(&p) && pad_key(p, k);
    if (k < 7 && k != 3) {
        visl_mouse_t m;
        return visl_mouse && visl_mouse(&m) && (m.buttons & (k == 1 ? 1 : k == 2 ? 2 : k == 4 ? 4 : 0));
    }
    u8 b[256];
    return visl_keys && visl_keys(b) && b[k];
}
// keyboardHandlerRegister: once a frame, for each key that went down or up since the last one: a keyboard's keys, and
// the controller's buttons as VK_GAMEPAD_*
static void keys_now(u8 *b) {
    if (!visl_keys || !visl_keys(b)) memset(b, 0, 256);
    vpad p;
    const bool pad = vpad_get(&p);
    for (i32 k = 0xC3; k <= 0xDA; k++) b[k] = pad && pad_key(p, k);
    for (int i = 0; i < 8; i++) b[i] = 0;
}                            // the mouse's buttons are no keys
static u8 scan_code(u32 k) { // where the key is on a keyboard (MapVirtualKey); the controller has none
    static const char ROW[] =
        "\x02"
        "1234567890\xbd\xbb\x08\x09QWERTYUIOP\xdb\xdd\x0d\x11"
        "ASDFGHJKL\xba\xde\xc0\x10\xdcZXCVBNM\xbc\xbe\xbf\xa1\x6a\x12 "
        "\x14\x70\x71\x72\x73\x74\x75\x76\x77\x78\x79\x90\x91\x24\x26\x21\x6d\x25\x0c\x27\x6b\x23\x28\x22\x2d\x2e";
    if (k == 0x1B) return 1;
    if (k == 0x7A || k == 0x7B) return (u8)(0x57 + k - 0x7A);
    if (k == 0xA0) k = 16;
    if (k == 0xA2 || k == 0xA3) k = 17;
    if (k == 0xA4 || k == 0xA5) k = 18;
    if (k == 0x6F) k = 0xBF;
    static const u8 NUM[10] = {0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49};
    if (k >= 0x60 && k <= 0x69) return NUM[k - 0x60];
    if (k == 0x6E) return 0x53;
    if (k == 0x5B) return 0x5B;
    if (k == 0x5C) return 0x5C;
    for (u32 i = 1; i < sizeof ROW - 1; i++)
        if ((u8)ROW[i] == k) return (u8)(i + 1);
    return 0;
}
typedef MS void (*key_fn)(u32 key, u16 repeats, u8 scan, i32 extended, i32 alt, i32 was, i32 up);
W(void, keyboardHandlerRegister, (void *fn)) {
    vmod *m = vs();
    if (!fn) return;
    for (void *f : m->kfn)
        if (f == fn) return;
    for (void *&f : m->kfn)
        if (!f) {
            f = fn;
            return;
        }
    once(22, "more than 8 keyboard handlers in one mod: the rest hears nothing");
}
static void keys_for(void *fn, void *user) {
    vmod *m = vs();
    w_keyboardHandlerRegister(fn);
    for (int i = 0; i < 8; i++)
        if (fn && m->kfn[i] == fn) {
            m->kuser[i] = user;
            m->kshvi |= 1 << i;
        }
} // ScriptHook VI: (key, down, user)
W(void, keyboardHandlerUnregister, (void *fn)) {
    if (fn)
        for (int i = 0; i < 8; i++)
            if (vs()->kfn[i] == fn) {
                vs()->kfn[i] = 0;
                vs()->kshvi &= ~(1 << i);
            }
}
W(void, blockGameKey, (i32)) {} // the game does nothing with a keyboard on a PS5: there is nothing to keep from it
static i32 vkey1;
W(void, requestPluginReload, ()); // setHookKey: this key loads the mods again
static void keys_tick(asi_desc *d, vmod *m) {
    bool any = vkey1 != 0;
    for (void *f : m->kfn) any |= f != 0;
    if (!any) {
        m->keyed = false;
        return;
    }
    u8 b[256];
    keys_now(b);
    int here = -1;
    const bool alt = b[18];
    if (!m->keyed) {
        m->keyed = true;
        memset(m->held, 0, sizeof m->held);
        for (int k = 0; k < 256; k++) m->held[k / 8] |= (u8)(b[k] << k % 8);
        return;
    } // a key held already is no new one
    for (u32 k = 1; k < 255; k++) {
        u8 &q = m->held[k / 8];
        const u8 bit = (u8)(1 << k % 8);
        const bool was = q & bit;
        if (was == (b[k] != 0)) continue;
        q ^= bit;
        if (here < 0) here = ask("gameInView") ? ask("pad_blocked") ? 1 : 2 : 0;
        if (!here || (here == 1 && b[k])) continue;
        if ((i32)k == vkey1) {
            vmod *a = vmods;
            while (a && a->d->dead) a = a->next;
            if (a == m && b[k]) w_requestPluginReload();
            continue;
        }
        void *f[8];
        memcpy(f, m->kfn, sizeof f);
        for (int i = 0; i < 8; i++)
            if (void *g = f[i]; g && !d->dead)
                vrun(d, [&] {
                    if (m->kshvi >> i & 1)
                        ((MS void (*)(u32, i32, void *))g)(k, b[k] != 0, m->kuser[i]);
                    else
                        ((key_fn)g)(k, 1, scan_code(k), 0, alt, was, !b[k]);
                });
    }
}
W(i32, keyToText, (u32 k, char *o, i32 cap)) {
    char c = 0;
    if (k >= 'A' && k <= 'Z')
        c = (char)(k + 32);
    else if ((k >= '0' && k <= '9') || k == ' ')
        c = (char)k;
    else if (k >= 0x60 && k <= 0x69)
        c = (char)(k - 0x30);
    else {
        static const u8 K[] = {0xBA, ';',  0xBB, '=',  0xBC, ',',  0xBD, '-',  0xBE, '.',  0xBF,
                               '/',  0xC0, '`',  0xDB, '[',  0xDC, '\\', 0xDD, ']',  0xDE, '\'',
                               0x6A, '*',  0x6B, '+',  0x6D, '-',  0x6E, '.',  0x6F, '/'};
        for (u32 i = 0; i < sizeof K; i += 2)
            if (K[i] == k) c = (char)K[i + 1];
    }
    return out8(o, cap, &c, c != 0);
}
// ---- memory. Reading asks the system first. Writing: the mod's own memory, and the game's data that can be written;
// never its code
W(i32, memRead, (const void *at, void *o, size_t n)) {
    if (!n) return 1;
    return o && n <= 64u << 20 && vread(at, o, n);
}
W(i32, memWrite, (void *at, const void *in, size_t n)) {
    if (!n) return 1;
    if (!at || !in || n > 1u << 20) return 0;
    if (mine(at) && mine((u8 *)at + n - 1)) {
        memcpy(at, in, n);
        return 1;
    }
    u8 old[16];
    for (int go = 0; go < 2; go++)
        for (size_t i = 0; i < n;) {
            const u64 a = (u64)at + i;
            size_t k = 16 - (a & 15);
            if (k > n - i) k = n - i;
            if (!vread((void *)a, old, k)) return 0;
            const vh_cell c[2] = {cell((double)a), {3, (u32)k, go ? (u64)in + i : (u64)old}};
            if (!ask("poke", c, 2)) return 0;
            i += k;
        }
    return 1; // first every place is tried with what it holds
}
W(void *, getGameBase, ()) {
    once(0, "it asked where the game's Xbox code is: that is not on a PS5");
    return 0;
}
W(void *, getGameImage, (size_t *n)) {
    if (n) *n = 0;
    return w_getGameBase();
}
W(u32, getGameVersion, ()) {
    return 0;
}
W(i32, gameImageSet, (void *, u64)) {
    return 0;
}
W(void *, patternFind, (const char *, i32 *n)) {
    if (n) *n = 0;
    return 0;
}
W(void *, gameFn, (const char *)) {
    return 0;
}
W(i32, hookInstall, (H, void *, void *, void **o, const void *, i32)) {
    if (o) *o = 0;
    once(1, "it wants to change the game's Xbox code (hookInstall): not possible, it is told so");
    return 0;
}
W(i32, hookRemove, (i32)) {
    return 0;
}
W(i32, presentRegister, (void *, void *)) {
    once(23, "it wants to draw with DirectX (presentRegister): there is none, it is told so");
    return 0;
}
W(i32, presentUnregister, (i32)) {
    return 0;
}
W(i32, presentSeen, ()) {
    return 0;
}
// ---- the mod's settings and its log: <mod>.ini and <mod>.log in its own folder
struct own_name {
    char b[120];
    own_name(const char *ending) {
        const char *s = now->name;
        for (const char *q = s; *q; q++)
            if (*q == '/') s = q + 1;
        u32 n = 0;
        while (s[n] && n < 100) {
            b[n] = s[n];
            n++;
        }
        while (n && b[n] != '.') n--;
        if (!n)
            while (b[n] && n < 100) n++;
        memcpy(b + n, ending, 5);
    }
};
static bool own_abs(const char *p, const char *ending) {
    char n[160];
    return clean(p, 390) && ends8(p, ending) && ((p[0] && p[1] == ':') || p[0] == '\\' || p[0] == '/') &&
           own_path(p, n, sizeof n) && *n;
}
static bool ini_find(const char *file, const char *sec, const char *key, slice *v) {
    if (!key || !*key) return false;
    ini i(file);
    const bool top = !sec || !*sec;
    if (!top) {
        if (!i.find(sec, key)) return false;
    } else
        for (;;) {
            if (!i.step() || i.how == 's') return false;
            if (i.how == 'v' && eq(i.k, key)) break;
        }
    *v = i.v;
    return true;
}
static i32 cfg_text(const char *file, const char *s, const char *k, const char *d, char *o, i32 cap) {
    slice v;
    if (file && ini_find(file, s, k, &v)) return out8(o, cap, v.s, v.n);
    if (!d) {
        out8(o, cap, "", 0);
        return -1;
    }
    return out8(o, cap, d);
}
static bool cfg_set(const char *file, const char *s, const char *k, const char *v) {
    if (!clean(k, 255) || !clean(v, 4096, true) || !clean(s ? s : "", 255, true)) return false;
    if (s && *s) return w_WritePrivateProfileStringA(s, k, v, file) != 0;
    fhand *h = f_open(file, 3, 4);
    if (!h) return false;
    const char *a = 0, *b = 0;
    {
        ini i(file);
        while (i.step() && i.how != 's')
            if (i.how == 'v' && eq(i.k, k)) {
                a = i.line;
                b = i.next;
                break;
            }
    } // no section: the lines before the first one
    const char *t = (const char *)h->f->data;
    const size_t n = h->f->n, x = a ? a - t : 0, y = a ? b - t : 0, m = len(k) + len(v) + 3;
    char *q = (char *)get(n + m, false);
    bool ok = q != 0;
    if (ok) {
        memcpy(q, t, x);
        size_t p = x;
        memcpy(q + p, k, len(k));
        p += len(k);
        q[p++] = '=';
        memcpy(q + p, v, len(v));
        p += len(v);
        q[p++] = '\r';
        q[p++] = '\n';
        memcpy(q + p, t + y, n - y);
        p += n - y;
        h->pos = 0;
        ok = f_write(h, q, p) == p;
        if (ok) {
            change c;
            ok = resize(h->f, p);
        }
        put(q);
    }
    f_close(h);
    return ok;
}
static double to_float(const char *s, char **e) {
    return w_strtod(s, e);
}
W(i32, configGetInt, (const char *s, const char *k, i32 d)) {
    own_name f(".ini");
    char b[64], *e;
    if (cfg_text(f.b, s, k, 0, b, sizeof b) < 1) return d;
    const bool hex = b[0] == '0' && low(b[1]) == 'x';
    const i64 v = hex ? (i64)sig(b, 0, 16, INT64_MIN, INT64_MAX) : (i64)to_float(b, &e);
    return !hex && e == b ? d : (i32)v;
}
W(float, configGetFloat, (const char *s, const char *k, float d)) {
    own_name f(".ini");
    char b[64], *e;
    if (cfg_text(f.b, s, k, 0, b, sizeof b) < 1) return d;
    const float v = (float)to_float(b, &e);
    return e == b ? d : v;
}
W(i32, configGetBool, (const char *s, const char *k, i32 d)) {
    own_name f(".ini");
    char b[16];
    if (cfg_text(f.b, s, k, 0, b, sizeof b) < 1) return d;
    for (const char *y : (const char *[]){"1", "true", "yes", "on"})
        if (same(b, y)) return 1;
    for (const char *y : (const char *[]){"0", "false", "no", "off"})
        if (same(b, y)) return 0;
    return d;
}
W(i32, configGetString, (const char *s, const char *k, const char *d, char *o, i32 cap)) {
    own_name f(".ini");
    return cfg_text(f.b, s, k, d, o, cap);
}
W(i32, configSet, (const char *s, const char *k, const char *v)) {
    own_name f(".ini");
    return cfg_set(f.b, s, k, v);
}
static i32 cfg_rev(const char *p) {
    char n[160];
    asi_file *f = own_path(p, n, sizeof n) ? look(n) : 0;
    return f ? (i32)f->rev + 1 : 0;
}
W(i32, configVersion, ()) {
    own_name f(".ini");
    return cfg_rev(f.b);
}
W(i32, configGetStringIn, (const char *p, const char *s, const char *k, const char *d, char *o, i32 cap)) {
    return cfg_text(own_abs(p, ".ini") ? p : 0, s, k, d, o, cap);
}
W(i32, configSetIn, (const char *p, const char *s, const char *k, const char *v)) {
    return own_abs(p, ".ini") && cfg_set(p, s, k, v);
}
W(i32, configVersionIn, (const char *p)) {
    return own_abs(p, ".ini") ? cfg_rev(p) : 0;
}
static bool log_add(const char *file, const char *s) {
    if (!s) return false;
    size_t n = len(s);
    if (n > 4096) return false;
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r')) n--;
    fhand *h = f_open(file, 3, 4, true);
    if (!h) return false;
    if (h->f->n > 400u << 10) {
        const u32 k = 200u << 10;
        change c;
        if (resize(h->f, h->f->n)) {
            memmove((void *)h->f->data, (u8 *)h->f->data + h->f->n - k, k);
            h->f->n = k;
        }
    } // the older half goes when it gets long
    u16 t[8];
    w_GetLocalTime(t);
    char b[32] = "[0000-00-00 00:00:00] ";
    auto two = [&](int at, u32 v) {
        b[at] = (char)('0' + v / 10 % 10);
        b[at + 1] = (char)('0' + v % 10);
    };
    two(1, t[0] / 100);
    two(3, t[0]);
    two(6, t[1]);
    two(9, t[3]);
    two(12, t[4]);
    two(15, t[5]);
    two(18, t[6]);
    const bool ok = f_write(h, b, 22) == 22 && f_write(h, s, n) == n && f_write(h, "\r\n", 2) == 2;
    f_close(h);
    return ok;
}
W(i32, modLog, (const char *s)) {
    own_name f(".log");
    return log_add(f.b, s);
}
W(i32, modLogIn, (const char *p, const char *s)) {
    return own_abs(p, ".log") && log_add(p, s);
}
W(void, logLine, (const char *s)) {
    if (s) {
        text t;
        say(t << s);
    }
}
// ---- about ViceHook and its mods
W(u32, getHookVersion, ()) {
    return 0x2200;
}
W(i32, getPluginCount, ()) {
    i32 n = 0;
    for (vmod *m = vmods; m; m = m->next) n++;
    return n;
}
static vmod *vat(i32 i) {
    vmod *m = vmods;
    while (m && i-- > 0) m = m->next;
    return i < 0 || m ? m : 0;
}
static const char *vname(vmod *m) {
    const char *s = m->d->name;
    for (const char *q = s; *q; q++)
        if (*q == '/') s = q + 1;
    return s;
}
W(i32, getPluginInfo, (i32 i, char *o, i32 cap, u32 *err)) {
    vmod *m = i < 0 ? 0 : vat(i);
    if (!m) return -1;
    if (err) *err = 0;
    return out8(o, cap, vname(m));
}
W(float, getPluginTime, (i32 i, float *most)) {
    vmod *m = i < 0 ? 0 : vat(i);
    visl_times t;
    const bool ok = m && !m->d->dead && visl_time && visl_time(m->d->name, &t);
    if (most) *most = ok ? t.most : -1;
    return ok ? t.mean : -1;
} // of the whole mod folder: ms in a frame, mean of a second; most: the last 2 to 4 seconds
// setPerfLog: every 10 seconds one line, as VISE's bridge has it, and each mod's part of it
static bool perf;
static i64 perf_at;
static u64 perf_n;
static void tenths(text &t, double v) {
    char b[12];
    const i32 k = v > 2e8 ? 2000000000 : (i32)(v * 10 + .5);
    w__itoa(k / 10, b, 10);
    t << b << ".";
    w__itoa(k % 10, b, 10);
    t << b;
}
W(void, setPerfLog, (i32 on)) {
    if (perf == (on != 0)) return;
    perf = on != 0;
    perf_at = 0;
    text t;
    say(t << (perf ? "perf: on (a mod asked), every 10 s" : "perf: off (a mod asked)"));
}
static void perf_tick(vmod *m) {
    vmod *a = vmods;
    while (a && a->d->dead) a = a->next;
    if (!perf || m != a || !visl_time) return;
    const i64 at = us();
    if (perf_at && at - perf_at < 10000000) return;
    const bool tell = perf_at != 0;
    u64 n = perf_n;
    double sum = 0;
    text each;
    for (vmod *v = vmods; v; v = v->next) {
        auto folder = [](const char *s) {
            u32 k = 0;
            while (s[k] && s[k] != '/') k++;
            return k;
        };
        const char *s = v->d->name;
        const u32 k = folder(s);
        bool had = false;
        for (vmod *q = vmods; q != v; q = q->next) had |= folder(q->d->name) == k && !memcmp(q->d->name, s, k);
        visl_times t;
        if (had || !visl_time(s, &t)) continue; // two of one folder have one time
        n = t.frames;
        const double d = t.all < v->spent ? t.all : t.all - v->spent;
        v->spent = t.all;
        if (n <= perf_n) continue;
        char name[64];
        memcpy(name, s, k);
        name[k] = 0;
        sum += d;
        each << (each.n ? ", " : ": ") << name << " ";
        tenths(each, d / (double)(n - perf_n));
    }
    if (tell && n > perf_n) {
        text t;
        t << "[ViceHook] bridge tick ";
        tenths(t, sum / (double)(n - perf_n));
        char b[12];
        w__itoa((i32)(n - perf_n), b, 10);
        say(t << " us/frame (" << b << " frames)" << each.b);
    }
    perf_n = n;
    perf_at = at;
}
W(i32, getPluginNeeds, (i32, char *o, i32 cap)) {
    return out8(o, cap, "", 0);
}
W(i32, getModAside, (const char *, char *o, i32 cap)) {
    out8(o, cap, "", 0);
    return 0;
}
W(i32, turnPluginOn, (const char *)) {
    return 0;
}
W(void, requestPluginReload, ()) {
    ask("requestPluginReload");
}
W(void, pluginsReload, ()) {
    w_requestPluginReload();
}
W(i32, getHookKey, (i32 k)) {
    return k < 0 || k > 1 ? -1 : k ? vkey1 : 0;
}
W(i32, setHookKey, (i32 k, i32 v)) {
    if (k < 0 || k > 1 || v < 0 || v > 254 || v == 0xC0) return 0;
    if (!k) return v == 0;
    vkey1 = v;
    return 1;
}
W(i32, captureScreen, (const char *, i32)) {
    return 0;
}
W(i32, captureScreenState, (i32)) {
    return -1;
}
W(i32, supportBundle, (char *o, i32 cap)) { // a plain .zip in the mod's folder: what is running, its settings, its log
    if (o && cap > 0) *o = 0;
    if (o && cap <= 0) return 0;
    text t;
    t << "ViceHook mods on PS5 (VISL)\r\nmods:";
    for (vmod *m = vmods; m; m = m->next) t << " " << vname(m);
    t << "\r\n";
    own_name a(".ini"), b(".log");
    struct {
        const char *n;
        const u8 *p;
        u32 k, crc, at;
    } f[3] = {{"info.txt", (const u8 *)t.b, (u32)t.n, 0, 0}};
    u32 n = 1;
    for (const char *q : (const char *[]){a.b, b.b})
        if (asi_file *g = look(q)) f[n++] = {q, (const u8 *)g->data, g->n, 0, 0};
    static const char Z[] = "ViceHook-support.zip";
    fhand *h = f_open(Z, 3, 2);
    if (!h) return 0;
    bool ok = true;
    auto w = [&](const void *p, size_t k) { ok &= f_write(h, p, k) == k; };
    u32 dir = 0, end_ = 0;
    for (int go = 0; go < 2; go++) {
        if (go) dir = (u32)h->pos;
        for (u32 i = 0; i < n; i++) {
            auto &x = f[i];
            const u16 l = (u16)len(x.n);
            if (!go) {
                x.crc = crc_of(x.p, x.k);
                x.at = (u32)h->pos;
            }
            const u32 sg = go ? 0x02014B50 : 0x04034B50;
            const u16 v[7] = {20, 20, 0, 0, 0, 0x21, 0};
            w(&sg, 4);
            w(go ? v : v + 1, go ? 12 : 10);
            w(&x.crc, 4);
            w(&x.k, 4);
            w(&x.k, 4);
            w(&l, 2);
            static const u8 O[16] = {};
            w(O, 2);
            if (go) {
                w(O, 10);
                w(&x.at, 4);
            }
            w(x.n, l);
            if (!go) w(x.p, x.k);
        }
    }
    end_ = (u32)h->pos - dir;
    const u32 sg = 0x06054B50, no = 0;
    const u16 c = (u16)n;
    w(&sg, 4);
    w(&no, 4);
    w(&c, 2);
    w(&c, 2);
    w(&end_, 4);
    w(&dir, 4);
    w(&no, 2);
    f_close(h);
    if (ok && o) {
        char full[300];
        u32 k = w_GetModuleFileNameA(0, full, 260);
        while (k && full[k - 1] != '\\') k--;
        memcpy(full + k, Z, sizeof Z);
        out8(o, cap, full);
    }
    return ok;
}
#include "vhdraw.h"
#include "shvi.h"
#undef W
