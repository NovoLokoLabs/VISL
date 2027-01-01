// VISL core: runs inside the game on the script thread (hook at the start of the script interpreter, RVA 0xF8ECA0).
// Luau (MIT, Roblox / Lua.org) with VISE's script commands (VISE by letilav0, MIT) in prelude.luau.
#include "lua.h"
#include "lualib.h"
#include "shared.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <time.h>
#include <stdarg.h>
#include <immintrin.h>
extern "C" {
extern vm_shared vm_shared_mem;
extern const unsigned char prelude_bc[];
extern const unsigned prelude_bc_len;
#ifdef VM_PC
void pc_native(uint32_t rva, void *ctx);
int pc_readable(uint64_t a, uint64_t n);
int pc_pad(void *out);
int pc_owned(void);
uint64_t pc_vmobj(uint32_t);
void *pc_skeleton(const char *);
extern uint64_t pc_comp, pc_body;
void *pc_texture(uint32_t, uint32_t);
uint8_t *pc_entity(uint64_t);
uint64_t *pc_tex_values();
void pc_sprite(void *, const uint64_t *, float, float);
uint32_t pc_game_frame();
uint64_t pc_heap();
void pc_strong(uint32_t *, uint64_t);
int64_t pc_us();
int pc_model(const char *, void *, uint32_t, bool, uint32_t *);
uint32_t pc_token();
void *pc_memdev(void);
void *pc_list(size_t);
void pc_unlist(void *);
#else
int sceAudioOutInit();
int sceAudioOutOpen(int, int, int, unsigned, unsigned, unsigned);
int sceAudioOutOutput(int, const void *);
int sceAudioOutClose(int);
int scePthreadCreate(void **, const void *, void *(*)(void *), void *, const char *);
int scePthreadDetach(void *);
int scePthreadSetprio(void *, int);
int scePadReadState(int, void *);
int sceKernelQueryMemoryProtection(void *, void **, void **, int *);
int sceKernelStat(const void *, void *);
#endif
int sceKernelOpen(const char *, int, int);
int pipe(int *);
long long sceKernelRead(int, void *, unsigned long long);
long long sceKernelWrite(int, const void *, unsigned long long);
long long sceKernelPread(int, void *, unsigned long long, long long);
int sceKernelClose(int);
}
#define S vm_shared_mem
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;
static lua_State *L;
static int r_start, r_stop, r_stopall, r_tick;
static i64 t_limit, t_last;
static u32 busy, last_fr;
struct mod {
    mod *next;
    u32 len;
    char name[96];
    char bc[1];
};
static mod *mods;

static i64 now_us() {
#ifdef VM_PC
    return pc_us();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (i64)t.tv_sec * 1000000 + t.tv_nsec / 1000;
#endif
}
// ---- log ring
static void logs(const char *s, size_t n) {
    u32 w = S.log_w;
    for (size_t i = 0; i < n && i < 1000; i++) S.log[w++ % LOG_SZ] = s[i] == '\n' || s[i] == '\r' ? ' ' : s[i];
    S.log[w++ % LOG_SZ] = '\n';
    __atomic_store_n(&S.log_w, w, __ATOMIC_RELEASE);
}
static void logz(const char *s) {
    logs(s, strlen(s));
}
extern "C" void vm_abort() {
    S.on = 0;
    S.faults++;
    logz("abort in the core: stopped");
    for (;;) {
    }
}
// ---- heap
#include "heap.h"
static u64 me();
static u64 holder;              // which thread this is; the thread that runs the scripts right now (while busy)
static volatile u32 h_lock;     // plugins may ask for memory on any thread
#define HEAP_MOST (96ull << 20) // what all mods together may take of the game's memory
static void heap_no(const char *why, u64 need) {
    static u32 said;
    if (said++ > 5) return;
    char w[160];
    u64 all = 0;
    for (u32 i = 0; i < S.more_n; i++) all += S.more_sz[i];
    snprintf(w, 160, "no memory for %u KB: %s (%u pieces, %u KB, %u KB in use)", (u32)(need >> 10), why, S.more_n,
             (u32)(all >> 10), S.heap_used >> 10);
    logz(w);
}
static bool heap_grow(u64 need) {
    if (__atomic_load_n(&holder, __ATOMIC_RELAXED) != me()) {
        heap_no("not on the thread of the scripts", need);
        return false;
    }
    if (S.more_n >= MORE_N || !S.grow_fn || S.grow_no) {
        heap_no(S.more_n >= MORE_N ? "no room for one more piece" : "the game said no before", need);
        return false;
    }
    u64 all = 0;
    for (u32 i = 0; i < S.more_n; i++) all += S.more_sz[i];
    if (all + need > HEAP_MOST) {
        static bool said;
        if (!said) logz("mods have taken 96 MB of the game's memory: no more, it would hurt the game");
        said = true;
        return false;
    }
    u64 n = need + 128, more = (all >> 22 > 6 ? 6 : all >> 22) << 20;
    if (more < 0x100000) more = 0x100000;
    if (n < more) n = more; // bigger pieces when a lot is wanted
    auto get = [&] {
        return ((void *(*)(void *, u64, u64))S.grow_fn)((void *)S.grow_self, n, 16);
    }; // on the script thread, as the game itself does it
    void *m = get();
    if (!m && n > 0x100000 && need + 128 < n) {
        n = need + 128 > 0x100000 ? need + 128 : 0x100000;
        m = get();
    }
    if (!m) {
        if (n > 0x100000) {
            heap_no("the game has no piece that big", need);
            return false;
        }
        S.grow_no = 1;
        logz("the game has no more memory for mods");
        return false;
    }
    S.more[S.more_n] = (u64)m;
    S.more_sz[S.more_n] = (u32)n;
    S.more_n++;
    piece_add((u64)m, n);
    return true;
}
static void *h_alloc1(size_t n) {
    u64 need = (n + 16 + 15) & ~15ull;
    if (need < 32) need = 32;
    if (void *q = heap_take(need)) return q;
    return heap_grow(need) ? heap_take(need) : 0;
}
static void *h_alloc(size_t n) {
    while (__atomic_exchange_n(&h_lock, 1, __ATOMIC_ACQUIRE)) __builtin_ia32_pause();
    void *p = n < (1ull << 40) ? h_alloc1(n) : 0;
    __atomic_store_n(&h_lock, 0, __ATOMIC_RELEASE);
    return p;
}
static void h_free(void *q) {
    if (!q) return;
    while (__atomic_exchange_n(&h_lock, 1, __ATOMIC_ACQUIRE)) __builtin_ia32_pause();
    heap_give(q);
    __atomic_store_n(&h_lock, 0, __ATOMIC_RELEASE);
}
static void *l_alloc(void *, void *p, size_t os, size_t ns) {
    if (!ns) {
        h_free(p);
        return 0;
    }
    void *q = h_alloc(ns);
    if (q && p) {
        memcpy(q, p, os < ns ? os : ns);
        h_free(p);
    }
    return q;
}
// ---- hashes
static u32 joaat(const char *s, size_t n, bool lower) {
    u32 h = 0;
    for (size_t i = 0; i < n; i++) {
        u8 c = s[i];
        if (lower && c >= 'A' && c <= 'Z') c += 32;
        h += c;
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
static u64 rotl(u64 x, int r) {
    return x << r | x >> (64 - r);
}
static u64 fmix(u64 k) {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdull;
    k ^= k >> 33;
    k *= 0xc4ceb9fe1a85ec53ull;
    return k ^ k >> 33;
}
static u64 mm3(const char *s, size_t n) { // MurmurHash3 x64 128, low half, text in lower case
    const u64 c1 = 0x87c37b91114253d5ull, c2 = 0x4cf5ad432745937full;
    u64 h1 = 0, h2 = 0, k1 = 0, k2 = 0;
    auto ch = [&](size_t i) -> u64 {
        u8 c = s[i];
        return c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? c + 32 : c;
    };
    size_t b = 0;
    for (; b + 16 <= n; b += 16) {
        k1 = k2 = 0;
        for (int i = 0; i < 8; i++) {
            k1 |= ch(b + i) << (8 * i);
            k2 |= ch(b + 8 + i) << (8 * i);
        }
        k1 *= c1;
        k1 = rotl(k1, 31);
        k1 *= c2;
        h1 ^= k1;
        h1 = rotl(h1, 27);
        h1 += h2;
        h1 = h1 * 5 + 0x52dce729;
        k2 *= c2;
        k2 = rotl(k2, 33);
        k2 *= c1;
        h2 ^= k2;
        h2 = rotl(h2, 31);
        h2 += h1;
        h2 = h2 * 5 + 0x38495ab5;
    }
    k1 = k2 = 0;
    size_t r = n - b;
    for (size_t i = 0; i < r; i++)
        if (i < 8)
            k1 |= ch(b + i) << (8 * i);
        else
            k2 |= ch(b + i) << (8 * (i - 8));
    if (r > 8) {
        k2 *= c2;
        k2 = rotl(k2, 33);
        k2 *= c1;
        h2 ^= k2;
    }
    if (r) {
        k1 *= c1;
        k1 = rotl(k1, 31);
        k1 *= c2;
        h1 ^= k1;
    }
    h1 ^= n;
    h2 ^= n;
    h1 += h2;
    h2 += h1;
    h1 = fmix(h1);
    h2 = fmix(h2);
    return h1 + h2;
}
static void push_hex(lua_State *l, u64 v) {
    char t[18];
    t[0] = '0';
    t[1] = 'x';
    for (int i = 0; i < 16; i++) t[2 + i] = "0123456789ABCDEF"[v >> (60 - 4 * i) & 15];
    lua_pushlstring(l, t, 18);
}
static bool parse_u64(const char *s, size_t n, u64 *o) {
    u64 v = 0;
    if (!n) return false;
    if (n > 2 && s[0] == '0' && (s[1] | 32) == 'x') {
        if (n > 18) return false;
        for (size_t i = 2; i < n; i++) {
            int c = s[i] | 32, d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (d < 0) return false;
            v = v << 4 | (u64)d;
        }
    } else
        for (size_t i = 0; i < n; i++) {
            if (s[i] < '0' || s[i] > '9') return false;
            u64 d = s[i] - '0';
            if (v > (~0ull - d) / 10) return false;
            v = v * 10 + d;
        }
    *o = v;
    return true;
}
#include "meter.h"
// ---- natives
static inline u32 rva_of(const vm_nat *n) {
    return n->rva & 0x7fffffffu;
}
static const vm_nat *nat_find(u64 key, u32 name) {
    const vm_nat *t = (const vm_nat *)S.nat;
    u32 a = 0, b = S.nat_n;
    while (a < b) {
        u32 m = (a + b) / 2;
        if (t[m].key < key)
            a = m + 1;
        else
            b = m;
    }
    for (; a < S.nat_n && t[a].key == key; a++)
        if (t[a].rva >> 31 == name) return &t[a];
    return 0;
}
static u64 fnv(const char *s, size_t n) {
    u64 h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ (u8)s[i]) * 0x100000001b3ull;
    return h;
}
static const vm_nat *nat_target(const char *s, size_t n) {
    u64 id;
    if (n > 2 && s[0] == '0' && (s[1] | 32) == 'x') return parse_u64(s, n, &id) ? nat_find(id, 0) : 0;
    return nat_find(fnv(s, n), 1);
}
#ifndef VM_PC
extern "C" void visl_past(void *ctx, const void *behind); // the first 8 bytes of the command (push rbp; mov rbp, rsp;
                                                          // push r15; push r14), then on behind them
__asm__(".text\n.globl visl_past\nvisl_past:\n\tpush %rbp\n\tmov %rsp, %rbp\n\tpush %r15\n\tpush %r14\n\tjmp *%rsi\n");
#endif
static bool readable(u64 a, u64 n) {
    if (a < 0x10000 || !n || a + n < a) return false;
#ifdef VM_PC
    return pc_readable(a, n);
#else
    // the system does not answer for memory of the game's streamer (scripts, models: 8002000d). There a call that takes
    // a file name tells: it says "bad address" (8002000e) instead of crashing. Asked at the start of each 16 KB page,
    // trusted only when it also says so for address 0x1000.
    static int t;
    alignas(16) u8 st[512];
    auto bad = [&](u64 p) { return (u32)sceKernelStat((void *)p, st) == 0x8002000Eu; };
    u64 e = a + n;
    while (a < e) {
        void *lo = 0, *hi = 0;
        int p = 0;
        if (!sceKernelQueryMemoryProtection((void *)a, &lo, &hi, &p)) {
            if (!(p & 3) || (u64)hi <= a) return false;
            a = (u64)hi;
            continue;
        } // 2 alone is how the PS5 names "read and write"
        if (!t) t = bad(0x1000) ? 1 : 2;
        if (t == 2 || bad(a & ~0x3FFFull)) return false;
        a = (a | 0x3FFF) + 1;
    }
    return true;
#endif
}
enum ty { I32, U32, BOOLT, F32, I64, U64, HND, V3, BUF, SBUF, STR, BAD };
static ty next_ty(const char *&p, const char *e) { // one type of "h,v3,i32"; moves p behind the comma
    while (p < e && *p == ' ') p++;
    const char *s = p;
    while (p < e && *p != ',') p++;
    const char *q = p;
    while (q > s && q[-1] == ' ') q--;
    if (p < e) p++;
    size_t n = q - s;
    static const struct {
        char n[8];
        u8 l, t;
    } T[] = {{"i32", 3, I32},    {"u32", 3, U32},   {"b", 1, BOOLT}, {"bool", 4, BOOLT},
             {"f32", 3, F32},    {"i64", 3, I64},   {"u64", 3, U64}, {"h", 1, HND},
             {"handle", 6, HND}, {"v3", 2, V3},     {"vec3", 4, V3}, {"buf", 3, BUF},
             {"buffer", 6, BUF}, {"sbuf", 4, SBUF}, {"str", 3, STR}, {"string", 6, STR}};
    for (auto &t : T)
        if (t.l == n && !memcmp(t.n, s, n)) return (ty)t.t;
    return BAD;
}
#define MAXC 32
static double num(lua_State *l, int i, double lo, double hi, const char *m) {
    double v = luaL_checknumber(l, i);
    if (!(v >= lo && v <= hi)) luaL_argerror(l, i, m);
    return v;
}
// ---- pictures: the game's own texture creator makes an empty one, the payload's blocks go straight into its memory
#include "sprite.h"
#define PIC_N 64                      // as many as VISE
#define PIC_KEY 0x5649534C00000000ull // "VISL" + number: the texture set the scripts name
struct pic_t {
    char name[96];
    u8 *tex;
    u32 w, h, got, total;
    float su, sv;
    bool ok, made, gone;
    u16 refs;
    u32 aw, ah;
};
static pic_t pics[PIC_N]; // the memory is kept until the game ends; without a name the place is free again. aw, ah:
                          // what was asked for
static void fit_again(u32 i);
static u8 *tex_make(u32 w, u32 h) {
#ifdef VM_PC
    return (u8 *)pc_texture(w, h);
#else
    const u64 B = S.base;
    volatile u32 *pool = (volatile u32 *)(B + 0xE3BEC40u); // draw records: size, count, used, most, free one. The game
                                                           // stops hard when none is left
    if (pool[0] != 32 || pool[4] >= pool[1] || pool[2] + 256 > pool[1]) {
        logz("the game has no room for another picture");
        return 0;
    }
    struct {
        u16 w, h, mips;
        u8 a, fmt, b, c, d, e, f, g, r[2];
    } desc = {(u16)w, (u16)h, 1, 1, 0x62, 0xFF, 0, 1, 0, 0, 0, {0, 0}};
    alignas(16) u8 extra[64] = {};
    return ((u8 * (*)(void *, void *, int, void *, int, int, void *, void *))(B + 0x1BCBCD0u))(0, &desc, 0, 0, 8, 0,
                                                                                               extra, 0);
#endif
}
static int
pic_slot(const char *name, u32 W, u32 H,
         bool larger) { // a free place with memory: one of the same size, a new one, else a larger one -> number | -1
    int same = -1, none = -1, big = -1;
    for (int i = 0; i < PIC_N; i++) {
        const pic_t &p = pics[i];
        if (p.name[0]) continue;
        if (!p.tex) {
            if (none < 0) none = i;
        } else if (p.w == W && p.h == H) {
            if (same < 0) same = i;
        } else if (larger && p.w >= W && p.h >= H && (big < 0 || (u64)p.w * p.h < (u64)pics[big].w * pics[big].h))
            big = i;
    }
    int i = same;
    if (i < 0 && none >= 0) {
        u8 *t = tex_make(W, H);
        if (t && *(u8 **)(t + 0x18)) {
            i = none;
            pics[i].tex = t;
            pics[i].w = W;
            pics[i].h = H;
            pics[i].refs = *(volatile u16 *)(t + 0x46);
        }
    }
    if (i < 0) i = big;
    if (i < 0) return -1;
    pic_t &p = pics[i];
    p.ok = p.made = p.gone = false;
    p.aw = W;
    p.ah = H;
    p.got = 0;
    p.total = 0;
    snprintf(p.name, sizeof p.name, "%s", name);
    return i;
}
static int pic_part() {
    pic_t *p = 0;
    for (auto &x : pics)
        if (x.name[0] && !strcmp(x.name, S.name)) p = &x;
    if (!S.off) {
        const u32 w = S.pic_w, h = S.pic_h;
        if (!w || !h || (w | h) & 63 || w > 2048 || h > 2048 || S.total != w * h) return -1;
        if (p && (p->w != w || p->h != h)) return -1;
        if (!p) {
            const int i = pic_slot(S.name, w, h, false);
            if (i < 0) return -1;
            p = &pics[i];
            p->total = S.total;
        }
        p->su = S.pic_su;
        p->sv = S.pic_sv;
        p->got = 0;
    }
    if (!p || p->got != S.off || S.total != p->total) return -1;
    memcpy(*(u8 **)(p->tex + 0x18) + S.off, (void *)S.mail, S.len);
    p->got += S.len;
    if (p->got == p->total) {
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        if (!p->ok) S.pics++;
        p->ok = true;
        fit_again((u32)(p - pics));
    }
    return 0;
}
static const pic_t *pic_of(u64 key) {
    const u64 i = key - PIC_KEY - 1;
    return i < PIC_N && pics[i].ok && !pics[i].gone ? &pics[i] : 0;
}
static int l_pic(lua_State *l) { // "Mod/lib/x.png" -> key | nil
    const char *n = luaL_checkstring(l, 1);
    for (u32 i = 0; i < PIC_N; i++)
        if (pics[i].ok && !strcmp(pics[i].name, n)) {
            pics[i].gone = false;
            push_hex(l, PIC_KEY + 1 + i);
            return 1;
        }
    lua_pushnil(l);
    return 1;
}
namespace bc {
#include "bc7.h"
#include "bc7q.h"
} // namespace bc
// Pictures a script makes itself. The pixels are kept and turned into the game's form a little every frame; until the
// first time is done the picture is not drawn.
static struct {
    u8 *px;
    u32 w, h, at;
    u64 *old;
    u32 live;
} mix[PIC_N]; // live: number of its canvas; old: a sum of every 4 x 4 block the picture shows, so only what differs is
              // made again
static const char *pixels_put(const char *name, u32 w, u32 h, const void *d, u64 &key) {
    if (strlen(name) >= sizeof pics[0].name) return "invalid_arg";
    if (w > 1024 || h > 1024) return "out_of_memory";
    const size_t n = (size_t)w * h * 4;
    const u32 W = (w + 63) & ~63u, H = (h + 63) & ~63u;
    u32 i = 0;
    while (i < PIC_N && (!pics[i].name[0] || strcmp(pics[i].name, name) || pics[i].aw != W || pics[i].ah != H)) i++;
    if (i == PIC_N) {
        const int k = pic_slot(name, W, H, true);
        if (k < 0) return "out_of_memory";
        i = (u32)k;
        pics[i].made = true;
    }
    if (!mix[i].px || mix[i].w != w || mix[i].h != h) {
        u8 *m = (u8 *)h_alloc(n);
        if (!m) return "out_of_memory";
        if (mix[i].px) h_free(mix[i].px);
        mix[i].px = m;
    }
    memcpy(mix[i].px, d, n);
    mix[i].w = w;
    mix[i].h = h;
    mix[i].at = 0;
    pics[i].su = (float)w / pics[i].w;
    pics[i].sv = (float)h / pics[i].h;
    key = PIC_KEY + 1 + i;
    return 0;
}
static int l_pixels(lua_State *l) { // name, width, height, points (RGBA) -> key | nil, why
    const char *name = luaL_checkstring(l, 1);
    const u32 w = (u32)num(l, 2, 1, 4096, "1..4096"), h = (u32)num(l, 3, 1, 4096, "1..4096");
    size_t n = 0;
    const char *d = (const char *)lua_tobuffer(l, 4, &n);
    if (!d) d = luaL_checklstring(l, 4, &n);
    u64 key = 0;
    const char *why = n != (size_t)w * h * 4 ? "invalid_arg" : pixels_put(name, w, h, d, key);
    if (why) {
        lua_pushnil(l);
        lua_pushstring(l, why);
        return 2;
    }
    push_hex(l, key);
    return 1;
}
#pragma clang attribute push(__attribute__((minsize)),                                                                 \
                             apply_to = function) // started once or a few times a frame: small instead of fast
#include "canvas.h"
#pragma clang attribute pop
static void pixels_tick() {
    static u32 turn;
    bool live = false;
    for (auto &x : mix) live |= x.px && x.live;
    const i64 stop =
        now_us() +
        (live ? 4000 : 1000); /* a window of a mod is seen in the frame it changes; pictures of scripts have time */
    const u32 t0 = turn;
    for (u32 q = 0; q < PIC_N; q++)
        if (const u32 i = (t0 + q) % PIC_N; mix[i].px) {
            pic_t &p = pics[i];
            const u32 bw = p.w / 4, n = bw * (p.h / 4), w = mix[i].w, h = mix[i].h;
            u8 *out = *(u8 **)(p.tex + 0x18);
            for (; mix[i].at < n; mix[i].at++) {
                if (!(mix[i].at & 63) && now_us() > stop) {
                    turn = (i + 1) % PIC_N;
                    return;
                }
                const u32 x = mix[i].at % bw, y = mix[i].at / bw;
                alignas(16) u8 b[64];
                if (x * 4 + 4 <= w && y * 4 + 4 <= h)
                    for (u32 j = 0; j < 4; j++)
                        memcpy(b + j * 16, mix[i].px + ((size_t)(y * 4 + j) * w + x * 4) * 4, 16);
                else
                    for (u32 j = 0; j < 16; j++) {
                        u32 X = x * 4 + (j & 3), Y = y * 4 + (j >> 2);
                        if (X >= w) X = w - 1;
                        if (Y >= h) Y = h - 1;
                        memcpy(b + j * 4, mix[i].px + ((size_t)Y * w + X) * 4, 4);
                    }
                if (mix[i].old) {
                    u64 s = 1, s2 = 2, v[2];
                    for (u32 j = 0; j < 64; j += 16) {
                        memcpy(v, b + j, 16);
                        s = (s ^ v[0]) * 0x9E3779B97F4A7C15ull;
                        s ^= s >> 29;
                        s2 = (s2 ^ v[1]) * 0xC2B2AE3D27D4EB4Full;
                        s2 ^= s2 >> 31;
                    }
                    s += s2 * 0x9E3779B97F4A7C15ull;
                    if (mix[i].old[mix[i].at] == s) continue;
                    mix[i].old[mix[i].at] = s;
                }
                uint64_t o[2];
                if (mix[i].live)
                    bc::quick((const __m128i *)b, o);
                else
                    bc::block(b, o);
                memcpy(out + (size_t)bc::place(x, y, bw) * 16, o, 16);
            }
            if (mix[i].live)
                canvas_done(i);
            else {
                h_free(mix[i].px);
                mix[i].px = 0;
            }
            __atomic_thread_fence(__ATOMIC_SEQ_CST);
            if (!p.ok) S.pics++;
            p.ok = true;
            fit_again(i);
        }
}
static int l_budget(lua_State *l) { // pieces on the game's list this frame, its room
#ifdef VM_PC
    lua_pushnumber(l, 0);
    return 1;
#endif
    const int i = *(volatile int *)(S.base + 0xE6B6FE8u);
    lua_pushnumber(l, i < 0 || i > 3 ? 0 : *(volatile u32 *)(S.base + 0xC342EE0u + (u64)i * 0x7D08u + 0x7D00));
    return 1;
}
static bool own_sprite(u32 rva, const u64 *a, int c, u64 *r) { // the two game commands that name a texture set
    if ((a[0] >> 32) != PIC_KEY >> 32) return false;
    if (rva == 0x6B84B30u) {
        r[0] = pic_of(a[0]) != 0;
        return true;
    }
    if (rva != 0x6B7F5F0u || c != 15) return false;
    const pic_t *p = pic_of(a[0]);
    if (!p) return true;
#ifdef VM_PC
    pc_sprite(p->tex, a, p->su, p->sv);
    S.sprites++;
#else
    void *lock = (void *)(S.base + 0xE6B6F10u);
    ((void (*)(void *))(S.base + 0x1050))(lock);
    S.sprites += sprite_put(S.base, p->tex, a, p->su, p->sv);
    ((void (*)(void *))(S.base + 0x1000))(lock);
#endif
    return true;
}
#include "model.h"
#pragma clang attribute push(__attribute__((minsize)),                                                                 \
                             apply_to = function) // started once or a few times a frame: small instead of fast
#include "tex.h"
#pragma clang attribute pop
#include "vfs.h"
static u64 addr(lua_State *l, int i);
static u64 me() { // which thread this is
#ifdef VM_PC
    static thread_local char c;
    return (u64)&c;
#else
    u64 fs;
    __asm__("mov %%fs:0, %0" : "=r"(fs));
    return fs;
#endif
}
static lua_State *asker; // the script that is inside a game command right now
static int l_wish(lua_State *l) {
    lua_pushnumber(l, wish_state((u32)luaL_checkinteger(l, 1)));
    return 1;
}
static int l_box(lua_State *l) { // box, 4 bytes: a value box the game just handed out (its script heap, 2 MB at
                                 // 0xE7C5210), nothing else
    const u64 a = addr(l, 1);
    size_t n;
    const void *b = luaL_checkbuffer(l, 2, &n);
    u64 heap = 0;
    if (readable(S.base + 0xE7C5210u, 8)) heap = *(u64 *)(S.base + 0xE7C5210u);
    const bool ok = n == 4 && heap && !(a & 7) && a >= heap && a + 16 <= heap + 0x200000 && readable(a, 16);
    if (ok) memcpy((void *)(a + 8), b, 4);
    lua_pushboolean(l, ok);
    return 1;
}
// ---- the world: guarded writes and the game's lists of people, cars and objects
#ifndef VM_PC
enum {
#define X(n) I_##n,
    VM_IMPORTS(X)
#undef X
        I_COUNT
};
static_assert(I_COUNT <= 64, "imp[] is full");
// memory of the game's streamer, for which the system names no rights: what is there goes into a pipe and back to the
// same place. The system refuses with "bad address" when the place may not be written, instead of crashing. Only the
// last bytes of each 16 KB page asked for; the same page is asked once
static bool can_close() {
    return S.imp[I_sceKernelClose] != 0;
}
static bool can_write(u64 a, u32 n) {
    static u64 good[16];
    static u32 g, tries;
    const u64 page = a >> 14;
    if (!readable(a, n)) return false;
    for (u64 q : good)
        if (q == page) return true;
    static int fd[2] = {-1, -1};
    if (!S.imp[I_pipe] || !S.imp[I_sceKernelRead] || !S.imp[I_sceKernelWrite]) return false;
    if (fd[0] < 0) {
        if (tries++ >= 8 || pipe(fd)) {
            fd[0] = -1;
            return false;
        }
    }
    const u32 k = n < 8 ? n : 8;
    const bool ok =
        sceKernelWrite(fd[1], (const void *)a, k) == (long long)k && sceKernelRead(fd[0], (void *)a, k) == (long long)k;
    if (!ok) {
        fd[0] = -1;
        return false;
    } // the bytes may still be in this pipe: it is never used again (8 pipes at most), so nothing can wait in it
    good[g++ % 16] = page;
    return true;
}
#endif
static bool writable(
    u64 a,
    u64 n) { // the game's own data only: never its code or read-only data, never memory the system does not answer for
    if (a < 0x10000 || !n || (a >= S.base && a < S.base + 0xA3F0000u)) return false;
#ifdef VM_PC
    return pc_readable(a, n);
#else
    for (u64 e = a + n; a < e;) {
        void *lo = 0, *hi = 0;
        int p = 0;
        if (!sceKernelQueryMemoryProtection((void *)a, &lo, &hi, &p)) {
            if (!(p & 2) || (u64)hi <= a) return false;
            a = (u64)hi;
            continue;
        }
        const u64 end = (a | 0x3FFF) + 1;
        if (!can_write(a, (u32)((end < e ? end : e) - a))) return false;
        a = end;
    }
    return true;
#endif
}
static int l_poke(lua_State *l) { // address, buffer of 1..16 bytes -> written
    const u64 a = addr(l, 1);
    size_t n;
    const void *b = luaL_checkbuffer(l, 2, &n);
    const bool ok = n && n <= 16 && (a & 15) + n <= 16 && writable(a, n);
    if (ok) memcpy((void *)a, b, n);
    lua_pushboolean(l, ok);
    return 1;
}
struct glock {
    glock() {
        on(0x1050);
    }
    ~glock() {
        on(0x1000);
    }
    void on(u32 f) {
#ifndef VM_PC
        ((void (*)(void *))(S.base + f))((void *)(S.base + 0xE6B6F10u));
#endif
        (void)f;
    }
};
struct plist {
    u8 *mem;
    u32 stride, cap, used, more[3];
    u32 *slot;
    u32 mask;
};
static const plist *pool_of(int kind) { // 0 people, 1 cars, 2 objects
    static const u8 T[3] = {3, 2, 4};
    if (kind < 0 || kind > 2) return 0;
    const u64 at = S.base + 0xE799500u + T[kind] * 8;
    const plist *p = readable(at, 8) ? *(const plist **)at : 0;
    if (!readable((u64)p, sizeof *p) || p->stride < 0x80 || p->stride > 0x4000 || !p->cap || p->cap > 65536 || !p->mask)
        return 0;
    return readable((u64)p->mem, (u64)p->stride * p->cap) && readable((u64)p->slot, 4ull * p->cap) ? p : 0;
}
static bool ent_place(const u8 *e, float *o) {
    memcpy(o, e + 0x70, 12);
    i16 c[2];
    memcpy(c, e + 0x7C, 4);
    o[0] += 32.f * c[0];
    o[1] += 32.f * c[1];
    return o[0] == o[0] && o[1] == o[1] && o[2] == o[2];
}
static bool ent_handle(u8 *e, u64 *h) {
    h[0] = h[1] = 0;
#ifdef VM_PC
    h[0] = *(u64 *)(e + 0x40);
    h[1] = 0x55;
    return h[0] != 0;
#else
    ((void (*)(void *, void *, int))(S.base + 0x8962F0u))(e, h, 2);
    return h[0] && ((u8 * (*)(const void *))(S.base + 0x6CCC70u))(h) == e;
#endif
}
static int l_near(lua_State *l) { // kind [, x, y, z, radius, how many] -> how many there are, handles (16 bytes each,
                                  // nearest first when a place is given), size of the list
    static const u8 T[3] = {3, 2, 4};
    const int kind = (int)num(l, 1, 0, 2, "0 people, 1 cars, 2 objects");
    const int top = lua_gettop(l);
    const bool at = top > 2;
    float q[3] = {}, rr = 0;
    u32 most = 0;
    if (at) {
        for (int i = 0; i < 3; i++) q[i] = (float)num(l, 2 + i, -1e6, 1e6, "bad place");
        const float r = (float)num(l, 5, 0, 1e6, "bad radius");
        rr = r * r;
        most = (u32)num(l, 6, 0, 256, "0..256");
    }
    glock g;
    const plist *p = pool_of(kind);
    if (!p) {
        lua_pushnumber(l, -1);
        return 1;
    }
    if (top == 2) { // kind, true -> how many, all handles (4096 at most)
        u8 *b = 0;
        u32 m = 0;
        u64 h[2];
        const u32 room = p->cap < 4096 ? p->cap : 4096;
        b = (u8 *)lua_newbuffer(l, room * 16);
        for (u32 i = 0; i < p->cap && m < room; i++) {
            if ((p->slot[i] & p->mask) != p->mask) continue;
            u8 *e = p->mem + (u64)i * p->stride;
            if (e[0x30] == T[kind] && *(u64 *)(e + 0x20) && ent_handle(e, h)) memcpy(b + m++ * 16, h, 16);
        }
        lua_pushnumber(l, m);
        lua_insert(l, -2);
        return 2;
    }
    static struct {
        float d;
        u32 i;
    } best[256];
    u32 n = 0, all = 0;
    for (u32 i = 0; i < p->cap; i++) {
        if ((p->slot[i] & p->mask) != p->mask) continue;
        const u8 *e = p->mem + (u64)i * p->stride;
        if (e[0x30] != T[kind] || !*(u64 *)(e + 0x20)) continue;
        if (!at) {
            all++;
            continue;
        }
        float w[3];
        if (!ent_place(e, w)) continue;
        const float d = (w[0] - q[0]) * (w[0] - q[0]) + (w[1] - q[1]) * (w[1] - q[1]) + (w[2] - q[2]) * (w[2] - q[2]);
        if (!(d <= rr)) continue;
        all++;
        if (!most || (n == most && d >= best[n - 1].d)) continue;
        u32 k = n < most ? n++ : n - 1;
        while (k && best[k - 1].d > d) {
            best[k] = best[k - 1];
            k--;
        }
        best[k] = {d, i};
    }
    static u64 out[256 * 2];
    u32 m = 0;
    for (u32 k = 0; k < n; k++)
        if (ent_handle(p->mem + (u64)best[k].i * p->stride, out + m * 2)) m++;
    lua_pushnumber(l, all);
    if (m)
        memcpy(lua_newbuffer(l, m * 16), out, m * 16);
    else
        lua_pushnil(l);
    lua_pushnumber(l, p->cap);
    return 3;
}
// The game's car searches (closest, random in a circle or a box, by bumper) read the seat list of every car without
// looking if it has one: a car without one ends the game (seen on the console in GET_CLOSEST_VEHICLE, 0x6DD7A64). So
// VISL looks itself, and only gives cars with seats. The commands in NEED would fall the same way: nothing happens for
// such a car.
static bool car_seats(const u8 *e) {
#ifdef VM_PC
    return e[0x31] != 1;
#else
    return ((void *(*)(u32))(S.base + 0x29D0u))(*(const u32 *)(e + 0x9C)) != 0;
#endif
}
static u64 car_model(const u64 *h) {
    const u32 was = S.now_native;
    S.now_native = 0x6B5C1A0u; // a crash report names the command that runs
    alignas(32) u64 a[4] = {h[0], h[1]}, r[16] = {};
    struct {
        void *args, *ret;
        i32 argc, pad;
    } x = {a, r, 2, 0};
#ifdef VM_PC
    pc_native(0x6B5C1A0u, &x);
#else
    ((void (*)(void *))(S.base + 0x6B5C1A0u))(&x);
#endif
    S.now_native = was;
    return r[0];
}
static bool own_car(u32 rva, const u64 *a, int c, u64 *r) {
    enum { CLOSEST = 0x6D97290, CIRCLE = 0x6DAB360, BOX = 0x6DB7F30, BACK = 0x6DC1680, FRONT = 0x6DC23A0 };
    static const u32 NEED[] = {0x6AF16B0, 0x6AF2040, 0x6D36C40, 0x6D993B0,
                               0x6DA3FA0, 0x6DA41E0, 0x6DB1C30, 0x6DB8A60,
                               0x6DC3A20, 0x6DC8820, 0x6DC8980, /* the car comes second: */ 0x6AEC770,
                               0x6AEE3C0, 0x6AEF050, 0x6AF1830};
    const int FIRST = 11;
    const bool box = rva == BOX, near = rva == CLOSEST;
    static u32 told;
    if (rva == BACK || rva == FRONT) {
        if (told < 8) {
            told++;
            logz("a search for car bumpers would end the game on PS5: left out");
        }
        return true;
    }
    if (!near && !box && rva != CIRCLE) {
        for (int i = 0; i < (int)(sizeof NEED / sizeof *NEED); i++)
            if (NEED[i] == rva) {
                const int at = i < FIRST ? 0 : 2;
                if (c < at + 2 || !a[at]) return false;
                alignas(16) u64 h[2] = {a[at], a[at + 1]};
                glock g;
#ifdef VM_PC
                const u8 *e = pc_entity(h[0]);
#else
                const u8 *e = ((u8 * (*)(const void *))(S.base + 0x6CCC70u))(h);
#endif
                if (!e || e[0x30] != 2 || car_seats(e)) return false;
                if (told < 8) {
                    told++;
                    logv("game command %x: this car has no seats, left out", rva);
                }
                return true;
            }
        return false;
    }
    if (c < 5) return false;
    float q[4];
    for (int i = 0; i < 4; i++) memcpy(&q[i], box ? (const void *)&a[i] : (const void *)((const u8 *)a + i * 4), 4);
    float rr = 0;
    if (!box) {
        memcpy(&rr, &a[2], 4);
        rr *= rr;
    }
    const u64 want = box ? a[4] : a[3];
    static struct {
        float d;
        u64 h[2];
    } b[128];
    u32 n = 0;
    {
        glock g;
        const plist *p = pool_of(1);
        if (!p) return true;
        for (u32 i = 0; i < p->cap; i++) {
            if ((p->slot[i] & p->mask) != p->mask) continue;
            u8 *e = p->mem + (u64)i * p->stride;
            float w[3];
            if (e[0x30] != 2 || !*(u64 *)(e + 0x20) || !ent_place(e, w)) continue;
            float d = 0;
            if (box) {
                if ((w[0] < q[0] && w[0] < q[2]) || (w[0] > q[0] && w[0] > q[2]) || (w[1] < q[1] && w[1] < q[3]) ||
                    (w[1] > q[1] && w[1] > q[3]))
                    continue;
            } else {
                for (int k = 0; k < 3; k++) d += (w[k] - q[k]) * (w[k] - q[k]);
                if (!(d <= rr)) continue;
            }
            if (n == 128 && d >= b[n - 1].d) continue;
            u64 h[2];
            if ((!want && !car_seats(e)) || !ent_handle(e, h)) continue; // a model asked for by name may be a trailer
            u32 k = n < 128 ? n++ : n - 1;
            while (k && b[k - 1].d > d) {
                b[k] = b[k - 1];
                k--;
            }
            b[k].d = d;
            b[k].h[0] = h[0];
            b[k].h[1] = h[1];
        }
    }
    if (want) {
        u32 m = 0;
        for (u32 i = 0; i < n; i++)
            if (car_model(b[i].h) == want) {
                b[m++] = b[i];
                if (near) break;
            }
        n = m;
    }
    if (n) {
        const u32 k = near ? 0 : (u32)(now_us() / 7) % n;
        r[0] = b[k].h[0];
        r[1] = b[k].h[1];
    }
    return true;
}
static int l_entity(lua_State *l) { // handle -> address, id, kind | nil
    size_t n;
    const char *s = luaL_checklstring(l, 1, &n);
    if (n != 16) luaL_argerror(l, 1, "handle must be a 16-byte string");
    alignas(16) u64 h[2];
    memcpy(h, s, 16);
    u8 *e = 0;
    if (h[0]) {
        glock g;
#ifdef VM_PC
        e = pc_entity(h[0]);
#else
        e = ((u8 * (*)(const void *))(S.base + 0x6CCC70u))(h);
#endif
    }
    if (!e || !readable((u64)e, 0xA0)) {
        lua_pushnil(l);
        return 1;
    }
    lua_pushnumber(l, (double)(u64)e);
    lua_pushnumber(l, *(u32 *)(e + 0x9C));
    lua_pushnumber(l, e[0x30]);
    return 3;
}
// An object of the game's scripts by its number (as the phone's screens are kept) -> address | nil. Only reads.
static int l_vmobj(lua_State *l) {
    const u32 h = (u32)num(l, 1, 0, 4294967295., "a number");
    u64 o = 0;
#ifdef VM_PC
    o = pc_vmobj(h);
#else
    if (h >> 31) {
        u8 *fs;
        __asm__("mov %%fs:0, %0" : "=r"(fs));
        const u64 t = *(u64 *)(fs - 0x198), r = t + (h & 15) * 0x40 + 0x15A8;
        if (t && readable(r, 16)) {
            const u64 at = *(u64 *)r + (u64)(((h >> 4) & 0xFFFF) * *(u32 *)(r + 12));
            if (at > 0x10000 && readable(at, 8)) o = *(u64 *)at & 0xFFFFFFFFFFFFFFull;
        }
    }
#endif
    if (o < 0x10000 || !readable(o, 8))
        lua_pushnil(l);
    else
        lua_pushnumber(l, (double)o);
    return 1;
}
static int l_tel(lua_State *l) { // tel() -> 1 when the phone host has our apps, and the oldest thing the player did
                                 // there: app, what, row | nil
    lua_pushnumber(l, S.tel_state);
    const u32 r = S.tel_r;
    if (r == __atomic_load_n(&S.tel_w, __ATOMIC_ACQUIRE)) return 1;
    for (int i = 0; i < 3; i++) lua_pushnumber(l, S.tel_ev[r % 32][i]);
    __atomic_store_n(&S.tel_r, r + 1, __ATOMIC_RELEASE);
    return 4;
}
static int l_object(lua_State *l) { // number of an object as a door keeps it -> x, y, z | nil
    const u32 id = (u32)num(l, 1, 0, 4294967295.0, "bad number"), i = id & 0x1FFFF;
    glock g;
    const plist *p = i == 0x1FFFF ? 0 : pool_of(2);
    float w[3];
    const u8 *e = p && i < p->cap && (p->slot[i] & p->mask) == p->mask ? p->mem + (u64)i * p->stride : 0;
    if (!e || e[0x30] != 4 || (p->slot[i] & 0x7FE0000u) != (id & 0xFFFE0000u) || !ent_place(e, w)) {
        lua_pushnil(l);
        return 1;
    }
    for (float v : w) lua_pushnumber(l, v);
    return 3;
}
static int l_native(lua_State *l) {
    size_t tn, sn;
    const char *target = luaL_checklstring(l, 1, &tn), *sig = luaL_checklstring(l, 2, &sn);
    const char *ar = 0;
    for (size_t i = 0; i + 1 < sn; i++)
        if (sig[i] == '-' && sig[i + 1] == '>') {
            ar = sig + i;
            break;
        }
    if (!ar) luaL_argerror(l, 2, "native signature must contain '->'");
    alignas(32) u64 a[MAXC + 4];
    alignas(32) u64 r[16];
    memset(a, 0, sizeof a);
    memset(r, 0, sizeof r);
    struct {
        void *src, *use;
        size_t len;
    } cp[MAXC];
    int ncp = 0;
    int c = 0, i = 3, top = lua_gettop(l);
    for (const char *p = sig; p < ar;) {
        ty t = next_ty(p, ar);
        if (t == BAD) luaL_argerror(l, 2, "unknown type in native signature");
        if (c + 2 > MAXC) luaL_argerror(l, 2, "native signature exceeds slot capacity");
        if (i + (t == V3 ? 2 : 0) > top)
            luaL_errorL(l, "native signature expects more arguments than the %d given", top - 2);
        switch (t) {
        case I32:
            a[c++] = (u32)(i32)num(l, i++, -2147483648.0, 2147483647.0, "i32 argument out of range");
            break;
        case U32:
            a[c++] = (u32)num(l, i++, 0, 4294967295.0, "u32 argument out of range");
            break;
        case BOOLT:
            a[c++] = luaL_checkboolean(l, i++) != 0;
            break;
        case F32: {
            float f = (float)num(l, i++, -3.4e38, 3.4e38, "f32 argument must be finite");
            u32 w;
            memcpy(&w, &f, 4);
            a[c++] = w;
            break;
        }
        case I64:
        case U64:
            if (lua_type(l, i) == LUA_TSTRING) {
                size_t n;
                const char *s = lua_tolstring(l, i, &n);
                u64 v;
                bool neg = t == I64 && n && s[0] == '-';
                if (!parse_u64(s + neg, n - neg, &v)) luaL_argerror(l, i, "invalid u64 string");
                a[c++] = neg ? 0 - v : v;
            } else if (t == I64)
                a[c++] = (u64)(i64)num(l, i, -9.2233720368547e18, 9.2233720368547e18, "i64 argument out of range");
            else
                a[c++] = (u64)num(l, i, 0, 1.84467440737095e19, "u64 argument out of range");
            i++;
            break;
        case HND: {
            size_t n;
            const char *s = luaL_checklstring(l, i, &n);
            if (n != 16) luaL_argerror(l, i, "handle must be a 16-byte string");
            memcpy(&a[c], s, 16);
            c += 2;
            i++;
            break;
        }
        case V3: {
            float f[4] = {0, 0, 0, 0};
            for (int k = 0; k < 3; k++) f[k] = (float)num(l, i + k, -3.4e38, 3.4e38, "vec3 argument must be finite");
            memcpy(&a[c], f, 16);
            c += 2;
            i += 3;
            break;
        }
        case BUF:
        case SBUF: { // the game wants 16-byte aligned vectors, a Luau buffer is only 8-byte aligned
            size_t n;
            u8 *b = (u8 *)luaL_checkbuffer(l, i, &n), *use = 0;
            if (!n) luaL_argerror(l, i, "buf argument must not be empty");
            u64 off = t == SBUF ? 8 : 0;
            for (int k = 0; k < ncp; k++)
                if (cp[k].src == b) use = (u8 *)cp[k].use;
            if (use && ((u64)use & 15) != off) luaL_argerror(l, i, "one buffer passed as buf and sbuf");
            if (!use) {
                if (((u64)b & 15) == off)
                    use = b;
                else {
                    luaL_checkstack(l, 1, "native buf argument");
                    u64 m = (u64)lua_newbuffer(l, n + 15 + off);
                    use = (u8 *)(((m + 15) & ~15ull) + off);
                    memcpy(use, b, n);
                }
                cp[ncp].src = b;
                cp[ncp].use = use;
                cp[ncp++].len = n;
            }
            a[c++] = (u64)use;
            i++;
            break;
        }
        case STR: {
            if (lua_type(l, i) != LUA_TSTRING) luaL_typeerrorL(l, i, "string");
            size_t n;
            const char *s = lua_tolstring(l, i, &n);
            luaL_checkstack(l, 1, "native str argument");
            char *b = (char *)lua_newbuffer(l, n + 1);
            memcpy(b, s, n);
            b[n] = 0;
            a[c++] = (u64)b;
            i++;
            break;
        }
        default:
            break;
        }
    }
    if (i != top + 1) luaL_errorL(l, "native signature expects %d arguments, got %d", i - 3, top - 2);
    ty rt[8];
    int nr = 0;
    for (const char *p = ar + 2, *e = sig + sn; p < e;) {
        ty t = next_ty(p, e);
        if (t == BAD || t == BUF || t == SBUF || nr == 8) luaL_argerror(l, 2, "bad return type in native signature");
        rt[nr++] = t;
    }
    static const char *const MK[3] = {"VISE::_CREATE_PED", "VISE::_CREATE_VEHICLE", "VISE::_CREATE_OBJECT"};
    const bool give =
        !strcmp(target, "VISE::_GIVE_ITEM_TO_PED"); // VISE's own commands: 1 = on its way, and the number to ask with
    int make = 0;
    while (make < 3 && strcmp(target, MK[make])) make++;
    const vm_nat *n = make < 3 || give ? 0 : nat_target(target, tn);
    if (!n && make == 3 && !give) {
        if (*target == 1) luaL_errorL(l, "vise.native.interface_call failed: %s", target + 1);
        luaL_errorL(l, "native %s is not on PS5", target);
    }
    struct {
        void *args, *ret;
        i32 argc, pad;
    } ctx = {a, r, c, 0};
    if (make < 3)
        r[0] = (r[1] = wish_new(make, a, c)) != 0;
    else if (give)
        r[0] = gift_new(a, c);
    else {
        lua_State *const was = asker;
        asker = l;
        S.now_native = rva_of(n);
        if (!own_sprite(rva_of(n), a, c, r) && !own_car(rva_of(n), a, c, r))
#ifdef VM_PC
            pc_native(rva_of(n), &ctx);
#else
        // The phone host hooks two commands and does its own work in there, made for the game's script threads. In a
        // call of ours that work crashed the game (2026-12-29, its list rows inside GET_ENTITY_COORDS): ours start
        // behind the hook. tel_past: the payload saw that the code behind it is the one we know
        {
            const u32 f = rva_of(n), way = f == 0x6B5D2E0u ? 1 : f == 0x6D604F0u ? 2 : 0;
            if (S.tel_past & way)
                visl_past(&ctx, (const void *)(S.base + f + 8));
            else
                ((void (*)(void *))(S.base + f))(&ctx);
        }
#endif
        S.now_native = 0;
        asker = was;
    }
    for (int k = 0; k < ncp; k++)
        if (cp[k].use != cp[k].src) memcpy(cp[k].src, cp[k].use, cp[k].len);
    luaL_checkstack(l, 3 * nr + 1, "native return stack");
    int s = 0, out = 0;
    for (int k = 0; k < nr; k++, out++) {
        float f[4];
        switch (rt[k]) {
        case I32:
            lua_pushnumber(l, (i32)r[s++]);
            break;
        case U32:
            lua_pushnumber(l, (u32)r[s++]);
            break;
        case BOOLT:
            lua_pushboolean(l, (u32)r[s++] != 0);
            break;
        case F32:
            memcpy(f, &r[s++], 4);
            lua_pushnumber(l, f[0]);
            break;
        case I64:
            lua_pushnumber(l, (double)(i64)r[s++]);
            break;
        case U64:
            push_hex(l, r[s++]);
            break;
        case HND:
            lua_pushlstring(l, (char *)&r[s], 16);
            s += 2;
            break;
        case V3:
            memcpy(f, &r[s], 16);
            s += 2;
            for (int q = 0; q < 3; q++) lua_pushnumber(l, f[q]);
            out += 2;
            break;
        case STR: {
            u64 p = r[s++];
            size_t q = 0;
            while (q < 4096 && readable(p + q, 1) && ((char *)p)[q]) q++;
            if (p && readable(p, 1))
                lua_pushlstring(l, (char *)p, q);
            else
                lua_pushnil(l);
            break;
        }
        default:
            lua_pushnil(l);
        }
    }
    return out;
}
static int l_resolve(lua_State *l) { // name -> "0x..." id: the id entry has the same address
    if (!lua_gettop(l)) {
        lua_pushnumber(l, S.nat_n);
        return 1;
    } // no name: how many there are
    size_t n;
    const char *s = luaL_checklstring(l, 1, &n);
    const vm_nat *t = nat_target(s, n);
    if (!t) {
        lua_pushnil(l);
        return 1;
    }
    const vm_nat *a = (const vm_nat *)S.nat;
    for (u32 i = 0; i < S.nat_n; i++)
        if (a[i].rva == rva_of(t)) {
            push_hex(l, a[i].key);
            return 1;
        }
    lua_pushnil(l);
    return 1;
}
static u64 addr(lua_State *l, int i) {
    u64 v = 0;
    if (lua_type(l, i) == LUA_TSTRING) {
        size_t n;
        const char *s = lua_tolstring(l, i, &n);
        if (!parse_u64(s, n, &v)) luaL_argerror(l, i, "invalid address");
    } else
        v = (u64)num(l, i, 0, 9.0e15, "invalid address");
    return v;
}
static int l_read(lua_State *l) {
    u64 a = addr(l, 1);
    u32 n = (u32)num(l, 2, 1, 4096, "size must be 1..4096");
    if (!readable(a, n))
        lua_pushnil(l);
    else
        memcpy(lua_newbuffer(l, n), (void *)a, n);
    return 1;
}
static int l_rows(lua_State *l) { // list of addresses, how many, size -> the things themselves one after the other |
                                  // nil (asks the system once per 16 KB, not once per thing)
    const u64 list = addr(l, 1);
    const u32 n = (u32)num(l, 2, 1, 16384, "1..16384"), size = (u32)num(l, 3, 1, 256, "1..256");
    if (!readable(list, n * 8ull)) {
        lua_pushnil(l);
        return 1;
    }
    u8 *out = (u8 *)lua_newbuffer(l, (size_t)n * size);
    enum { GOOD = 8192 };
    u64 *good = (u64 *)lua_newbuffer(l, GOOD * 8);
    memset(good, 0, GOOD * 8);
    for (u32 i = 0; i < n; i++) {
        const u64 a = ((const u64 *)list)[i];
        for (u64 p = a >> 14; p <= (a + size - 1) >> 14; p++)
            if (good[p % GOOD] != p) {
                if (a < 0x10000 || !readable(a, size)) {
                    lua_pushnil(l);
                    return 1;
                }
                good[p % GOOD] = p;
            }
        memcpy(out + (size_t)i * size, (const void *)a, size);
    }
    lua_pop(l, 1);
    return 1;
}
static int l_owners(lua_State *l) { // where the table of mission scripts is -> buffer of { number (8), the first 0x3C
                                    // bytes of each script's record } for those with a mission (+0x10) | nil
    const u64 t = addr(l, 1);
    if (!readable(t, 16)) {
        lua_pushnil(l);
        return 1;
    }
    const u32 g = *(const u32 *)t;
    const u64 at = *(const u64 *)(t + 8);
    if (!g || g > 4096 || (at & 7) || !readable(at, g * 0x110ull)) {
        lua_pushnil(l);
        return 1;
    }
    enum { GOOD = 1024, ROW = 0x44 };
    u64 *good = (u64 *)lua_newbuffer(l, GOOD * 8);
    memset(good, 0, GOOD * 8);
    u32 n = 0;
    u8 *out = 0;
    for (int go = 0; go < 2; go++) { // first how many, then the things; nothing that appears in between is taken
        u32 c = 0;
        if (go) {
            if (!n) {
                lua_newbuffer(l, 0);
                return 1;
            }
            out = (u8 *)lua_newbuffer(l, (size_t)n * ROW);
            memset(out, 0, (size_t)n * ROW);
        }
        for (u32 i = 0; i < g; i++) {
            const u8 *q = (const u8 *)(at + i * 0x110ull);
            for (u32 k = 0; k < 16; k++) {
                if (q[k] >= 128) continue;
                const u64 p = *(const u64 *)(q + 24 + k * 16);
                if (!p || (p & 7)) continue;
                bool ok = true;
                for (u64 z = p >> 14; z <= (p + 0x3B) >> 14; z++)
                    if (good[z % GOOD] != z) {
                        if (!readable(p, 0x3C)) {
                            ok = false;
                            break;
                        }
                        good[z % GOOD] = z;
                    }
                if (!ok || !*(const u32 *)(p + 0x10)) continue;
                if (go) {
                    if (c >= n) return 1;
                    memcpy(out + c * ROW, q + 16 + k * 16, 8);
                    memcpy(out + c * ROW + 8, (const void *)p, 0x3C);
                }
                c++;
            }
        }
        if (!go) n = c;
    }
    return 1;
}
static int l_read_string(lua_State *l) {
    u64 a = addr(l, 1);
    u32 n = 0;
    while (n < 4096) {
        if (((a + n) & 4095) == 0 || !n)
            if (!readable(a + n, 1)) {
                if (!n) {
                    lua_pushnil(l);
                    return 1;
                }
                break;
            }
        if (!((char *)a)[n]) break;
        n++;
    }
    lua_pushlstring(l, (char *)a, n);
    return 1;
}
#ifdef VM_PC
static int l_why(lua_State *l) {
    lua_pushstring(l, readable(addr(l, 1), 1) ? "pc: yes" : "pc: no");
    return 1;
}
#else
// what the system says about an address; asks only, reads nothing
static int l_why(lua_State *l) {
    const u64 a = addr(l, 1);
    void *lo = 0, *hi = 0;
    int p = 0;
    alignas(16) static u8 st[512];
    const u32 q = (u32)sceKernelQueryMemoryProtection((void *)a, &lo, &hi, &p),
              s = (u32)sceKernelStat((void *)(a & ~0x3FFFull), st), z = (u32)sceKernelStat((void *)0x1000, st);
    char b[160];
    snprintf(b, sizeof b, "%s: asked %x, rights %x, %llx..%llx, by name %x (nothing there: %x)",
             readable(a, 8) ? "yes" : "NO", q, p, (unsigned long long)(u64)lo, (unsigned long long)(u64)hi, s, z);
    lua_pushstring(l, b);
    return 1;
}
#endif
__attribute__((used, section(".text.entry"))) static int l_gone(lua_State *l) {
    luaL_errorL(l, "not in this version of the game yet");
    return 0;
} // the payload puts it where a function needs a place it did not find
static int l_joaat(lua_State *l) {
    size_t n;
    const char *s = luaL_checklstring(l, 1, &n);
    lua_pushnumber(l, joaat(s, n, true));
    return 1;
}
static int l_joaat_lit(lua_State *l) {
    size_t n;
    const char *s = luaL_checklstring(l, 1, &n);
    lua_pushnumber(l, joaat(s, n, false));
    return 1;
}
static int l_mm3(lua_State *l) {
    size_t n;
    const char *s = luaL_checklstring(l, 1, &n);
    push_hex(l, mm3(s, n));
    return 1;
}
static int l_log(lua_State *l) {
    size_t n;
    const char *s = luaL_checklstring(l, 1, &n);
    logs(s, n);
    return 0;
}
static int l_now(lua_State *l) {
    size_t n;
    const char *s = luaL_checklstring(l, 1, &n);
    if (n > 47) n = 47;
    memcpy(S.now_mod, s, n);
    S.now_mod[n] = 0;
    if (lua_toboolean(l, 2))
        mt_gone(s, false);
    else
        mt_who(s, false);
    return 0;
}
static int l_ticks(lua_State *l) {
    lua_pushnumber(l, S.ticks);
    return 1;
}
extern "C" int visl_pad(u8 *o) { // the controller as the system gives it, 256 bytes; 0: none, or the PS menu has it
    alignas(16) u8 d[256];
    memset(d, 0, sizeof d);
    bool ok;
#ifdef VM_PC
    ok = pc_pad(d);
#else
    ok = S.pad_ok && !scePadReadState(S.pad_handle, d) && d[0x4C]; // +0x4C connected
#endif
    u32 b;
    memcpy(&b, d, 4);
    if (b & 0x80000000u) ok = false; // the system has the pad (PS menu)
    memcpy(o, d, 256);
    return ok;
}
static int l_pad(lua_State *l) {
    u8 d[256];
    const bool ok = visl_pad(d);
    u32 b;
    memcpy(&b, d, 4);
    lua_pushboolean(l, ok);
    lua_pushnumber(l, b & 0x1FFFFF);
    for (int i = 4; i < 10; i++) lua_pushnumber(l, d[i]);
    return 8;
}
static mod *mod_find(const char *n) {
    for (mod *m = mods; m; m = m->next)
        if (!strcmp(m->name, n)) return m;
    return 0;
}
static int l_load(lua_State *l) { // name, env -> function | nil, error
    const char *n = luaL_checklstring(l, 1, 0);
    mod *m = mod_find(n);
    if (!m) {
        lua_pushnil(l);
        lua_pushfstring(l, "%s.luau is not in the mods folder", n);
        return 2;
    }
    char ch[112];
    snprintf(ch, sizeof ch, "=%s.luau", n);
    if (luau_load(l, ch, m->bc, m->len, 2)) {
        lua_pushnil(l);
        lua_insert(l, -2);
        return 2;
    }
    return 1;
}
static int l_text(lua_State *l) {
    mod *m = mod_find(luaL_checklstring(l, 1, 0));
    if (m)
        lua_pushlstring(l, m->bc, m->len);
    else
        lua_pushnil(l);
    return 1;
}
static int l_out(lua_State *l) { // name, text -> true when the payload can take it now
    size_t nn, n;
    const char *name = luaL_checklstring(l, 1, &nn), *t = luaL_checklstring(l, 2, &n);
    if (S.out_seq != __atomic_load_n(&S.out_ack, __ATOMIC_ACQUIRE) || n > VM_OUTSZ || nn > 95 || !S.out) {
        lua_pushboolean(l, 0);
        return 1;
    }
    memcpy((void *)S.out, t, n);
    memcpy(S.out_name, name, nn + 1);
    S.out_len = (u32)n;
    __atomic_store_n(&S.out_seq, S.out_seq + 1, __ATOMIC_RELEASE);
    lua_pushboolean(l, 1);
    return 1;
}
// ---- sound: orders to the payload; the speaker thread runs in the game and only copies the ring to the sound output
#ifndef VM_PC
static i16 *wv;
static u32 wv_w, wv_r; // sound a plugin makes itself: 48 kHz, two sides
enum { WV_N = 16384 };
static void *speaker(void *) {
    static const short quiet[512] = {0};
    static i16 both[512];
    sceAudioOutInit();
    int h = sceAudioOutOpen(0xFF, 0, 0, 256, 48000, 1);
    S.snd_err = h;
    if (h >= 0) {
        S.snd_state = 2;
        while (__atomic_load_n(&S.snd_run, __ATOMIC_ACQUIRE)) {
            u32 r = S.pcm_r;
            bool have = __atomic_load_n(&S.pcm_w, __ATOMIC_ACQUIRE) - r >= 256;
            const void *out = have ? (const void *)(S.pcm + r % PCM_N * 4) : quiet;
            if (__atomic_load_n(&wv_w, __ATOMIC_ACQUIRE) - wv_r >= 256) {
                const i16 *a = (const i16 *)out, *b = wv + wv_r % WV_N * 2;
                for (int i = 0; i < 512; i++) {
                    const int v = a[i] + b[i];
                    both[i] = (i16)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
                }
                __atomic_store_n(&wv_r, wv_r + 256, __ATOMIC_RELEASE);
                out = both;
            }
            if (sceAudioOutOutput(h, out) < 0) break;
            if (have) __atomic_store_n(&S.pcm_r, r + 256, __ATOMIC_RELEASE);
        }
        sceAudioOutOutput(h, 0);
        sceAudioOutClose(h);
    }
    __atomic_store_n(&S.snd_state, h >= 0 ? 0 : 3, __ATOMIC_RELEASE);
    return 0;
}
#endif
static bool snd_start() {
#ifndef VM_PC
    if (!S.snd_state) {
        void *t = 0;
        S.snd_run = 1;
        S.snd_state = 1;
        if (scePthreadCreate(&t, 0, speaker, 0, "visl sound")) {
            S.snd_state = 3;
            S.snd_err = -1;
            return false;
        }
        scePthreadSetprio(t, 300);
        scePthreadDetach(t);
    }
#endif
    return true;
}
extern "C" int visl_pcm(const i16 *d,
                        u32 n) { // pieces of 256 frames, taken whole -> n; nothing given: how many wait to be heard
#ifdef VM_PC
    return 0;
#else
    if (!d) return (int)(wv_w - __atomic_load_n(&wv_r, __ATOMIC_ACQUIRE));
    if (n != 256 || !S.snd_ok || S.snd_state == 3 || wv_w - __atomic_load_n(&wv_r, __ATOMIC_ACQUIRE) > WV_N - 256)
        return 0;
    if (!wv && !(wv = (i16 *)h_alloc(WV_N * 4))) return 0;
    memcpy(wv + wv_w % WV_N * 2, d, 1024);
    __atomic_store_n(&wv_w, wv_w + 256, __ATOMIC_RELEASE);
    return snd_start() ? 256 : 0;
#endif
}
extern "C" int visl_read(u64 a, void *o, size_t n) {
    if (a < 0x10000 || n > 1u << 30 || !readable(a, n)) return 0;
    memcpy(o, (void *)a, n);
    return 1;
}
static u32 snd_ids;
static int l_snd(lua_State *l) { // op, id, x, y, z, volume, near, far, path -> id | nil
    u32 op = (u32)luaL_checkinteger(l, 1), id = (u32)luaL_optinteger(l, 2, 0), w = S.snd_w;
    size_t n = 0;
    const char *p = luaL_optlstring(l, 9, "", &n);
    if (!S.snd_ok || S.snd_state == 3 || n > 151 || w - __atomic_load_n(&S.snd_r, __ATOMIC_ACQUIRE) >= SND_N) {
        lua_pushnil(l);
        return 1;
    }
    if (op == SND_PLAY || op == SND_LOOP) {
        id = ++snd_ids;
        if (!snd_start()) {
            lua_pushnil(l);
            return 1;
        }
    }
    vm_snd &c = S.snd[w % SND_N];
    c.op = op;
    c.id = id;
    float *f = &c.x;
    for (int i = 0; i < 6; i++) f[i] = (float)luaL_optnumber(l, 3 + i, 0);
    c.flat = lua_isnoneornil(l, 3);
    c.pad = (u32)(luaL_optnumber(l, 10, 1) * 65536);
    memcpy(c.path, p, n + 1);
    __atomic_store_n(&S.snd_w, w + 1, __ATOMIC_RELEASE);
    lua_pushnumber(l, id);
    return 1;
}
static int l_snd_on(lua_State *l) { // id -> still playing (or not started yet)
    u32 id = (u32)luaL_checkinteger(l, 1);
    bool on = id && id <= snd_ids && id > __atomic_load_n(&S.snd_last, __ATOMIC_ACQUIRE);
    for (u32 i = 0; i < VOICE_N && !on; i++) on = id && S.snd_live[i] == id;
    lua_pushboolean(l, on);
    return 1;
}
// ---- poses (vise.anim.pose). Data layout after VISE's anim_pose.cpp (MIT); the PS5 frame records are 10 bytes per
// bone.
struct pbone {
    u16 i;
    u8 f, named /* 0 no, else its share: 255 = all */;
    u32 name, name2;
    float r[4], p[3], s[3], r0[4], p0[3];
}; // f: 1 turn, 2 place, 4 size, 8: r0, p0 = the model's own, for a place the game left empty
enum { PMEM_N = 1024 };
struct pmem {
    float put[3][4], was[3][4];
}; // per bone: what we wrote last, what the game had there
struct psnap {
    u32 cloth, n, add;
    i64 until;
    float w;
    u64 state, comp;
    pbone b[192];
};
struct plim {
    u32 i, name, name2;
    float r[4], p[3];
}; // a small bone that must not run away (muscles of the arms), see limits()
struct pped {
    volatile u32 ver;
    u32 cloth, n;
    volatile u64 state, alt[2];
    i64 until;
    float w;
    u32 add;
    char h[16];
    u32 parts;
    u64 part[32];
    u32 shape[32];
    pbone b[192];
    volatile u64 comp, body, wrote;
    volatile u32 fins;
    pmem mem[PMEM_N];
    volatile u32 cur;
    psnap side[4];
    volatile u32 lim_n;
    volatile float pin;
    float lim_deg, lim_m;
    plim lim[256];
}; // comp: the animation of this character, body: where the game keeps { skeleton, finished frame } of what is drawn,
   // wrote: the last frame a pose went into   // part: the player only, see twin()   // until 0: stays
#include "pose_lease.h"
#define PPED_N 16
static_assert(PPED_N <= 16, "pose token has four slot bits");
static pped *volatile ppeds[PPED_N];
static u32 volatile pped_on; // never given back: a worker may be reading
static void qnorm(float *q) {
    float d = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    if (!(d > 0)) {
        q[0] = q[1] = q[2] = 0;
        q[3] = 1;
        return;
    }
    d = 1 / __builtin_sqrtf(d);
    if (q[3] < 0) d = -d;
    for (int i = 0; i < 4; i++) q[i] *= d;
}
static void qslerp(float *a, const float *to, float t) {
    float b[4];
    memcpy(b, to, 16);
    qnorm(a);
    qnorm(b);
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (d < 0) {
        d = -d;
        for (float &x : b) x = -x;
    }
    float u = 1 - t, v = t;
    if (d < 0.9995f) {
        const double th = acos((double)d), s = sin(th), p = u * th, q = v * th;
        u = (float)(sin(p) / s);
        v = (float)(sin(q) / s);
    }
    for (int i = 0; i < 4; i++) a[i] = a[i] * u + b[i] * v;
    qnorm(a);
}
static bool unset(const float *f) {
    const u32 *u = (const u32 *)f;
    return (u[0] & u[1] & u[2] & u[3]) == 0xFFFFFFFFu;
}
static u32 bone_count(const u8 *st) {
    u32 n = 0, g = *(u32 *)(st + 0x14);
    if (g > 64) return 0;
    for (u32 i = 0; i < g; i++) n += *(u16 *)(*(u8 **)(st + 0x18 + i * 8) + 0x6C);
    return n;
}
struct frame_in {
    float *f;
    void *key;
    void *cache;
};
// Without the ready table (the player's frame has none) the game goes by the bone's name, as 0x848BFE0: the frame's
// list = { name, kind, -, float index }, 12 bytes each, sorted by kind and name; a part of the skeleton has a map name
// -> bone at +0x20 (room +0x18, filled +0x1C; empty: the name is the number itself).
enum : u32 { CH_TURN = 0x98E1750Cu, CH_PLACE = 0xF791A95Fu, CH_SIZE = 0x7AAA9F60u };
// Every bone of a character is in there twice, by a short name (16 bit) and a long one (seen on the console, 560 bones
// and 1120 names): the frame uses one of them, so keep both.
static bool bone_name(const u8 *st, u32 bone, u32 *name, u32 *name2) {
    const u32 g = *(u32 *)(st + 0x14);
    if (g > 64) return false;
    for (u32 k = 0; k < g; k++) {
        const u8 *part = *(u8 **)(st + 0x18 + k * 8);
        const u32 n = *(u16 *)(part + 0x6C);
        if (bone >= n) {
            bone -= n;
            continue;
        }
        if (!*(u32 *)(part + 0x1C)) {
            *name = *name2 = bone;
            return true;
        }
        const u32 room = *(u32 *)(part + 0x18), *map = *(u32 **)(part + 0x20);
        if (!map || room > 65536) return false;
        u32 n2 = 0;
        for (u32 i = 0; i < room && n2 < 2; i++)
            if (map[i * 2] != ~0u && map[i * 2 + 1] == bone) {
                if (!n2++)
                    *name = *name2 = map[i * 2];
                else if (map[i * 2] > *name)
                    *name = map[i * 2];
                else
                    *name2 = map[i * 2];
            } // the long one first
        return n2 != 0;
    }
    return false;
}
static float *channel(const frame_in *in, u32 kind, u32 name) {
    const u8 *list = *(u8 **)in->key;
    const u64 want = (u64)kind << 32 | name;
    u32 a = 0, b = *(u32 *)((u8 *)in->key + 0x30);
    if (!list || b > 65536) return 0;
    while (a < b) {
        const u32 m = (a + b) / 2;
        u64 v;
        memcpy(&v, list + m * 12u, 8);
        if (v == want) return in->f + *(u16 *)(list + m * 12u + 10);
        if (v < want)
            a = m + 1;
        else
            b = m;
    }
    return 0;
}
static float *channel(const frame_in *in, u32 kind, const pbone &b) {
    float *f = channel(in, kind, b.name);
    return f || b.name2 == b.name ? f : channel(in, kind, b.name2);
}
// A worker may come by while the script writes the next pose. VISE gives its workers a finished copy (PoseSnapshot), so
// here: the script fills the next of four copies and then switches over, nobody waits. Until 0.5.9 a worker read what
// was just being written (turns of one bone on another) or left that frame out (the game's own movement flashed
// through): hands jumping now and then.
static void pose_give(pped *P) {
    const u32 to = (P->cur + 1) & 3;
    psnap *o = &P->side[to];
    o->cloth = P->cloth;
    o->n = P->n;
    o->add = P->add;
    o->until = P->until;
    o->w = P->w;
    o->state = P->state;
    o->comp = P->comp;
    memcpy(o->b, P->b, P->n * sizeof(pbone));
    __atomic_store_n(&P->cur, to, __ATOMIC_RELEASE);
}
static const psnap *pose_take(const pped *P) {
    const psnap *o = &P->side[__atomic_load_n(&P->cur, __ATOMIC_ACQUIRE) & 3];
    return o->state && o->n && !(o->until && now_us() > o->until) ? o : 0;
}
template <class T> static void pose_bone(const T *P, const pbone &b, float *turn, float *place, float *size) {
    const float w = b.named ? P->w * b.named * (1 / 255.f) : P->w; // named: also this bone's own share, 255 = all of it
    if ((b.f & 1) && turn) {
        float *q = turn;
        if (!unset(q)) {
            if (P->add) {
                float d[4] = {0, 0, 0, 1}, o[4];
                qslerp(d, b.r, w);
                o[0] = q[3] * d[0] + q[0] * d[3] + q[1] * d[2] - q[2] * d[1];
                o[1] = q[3] * d[1] - q[0] * d[2] + q[1] * d[3] + q[2] * d[0];
                o[2] = q[3] * d[2] + q[0] * d[1] - q[1] * d[0] + q[2] * d[3];
                o[3] = q[3] * d[3] - q[0] * d[0] - q[1] * d[1] - q[2] * d[2];
                qnorm(o);
                memcpy(q, o, 16);
            } else
                qslerp(q, b.r, w);
            __atomic_add_fetch(&S.pose_bones, 1, __ATOMIC_RELAXED);
        }
    }
    for (int j = 1; j < 3; j++) {
        float *q = j == 1 ? place : size;
        const float *v = j == 1 ? b.p : b.s;
        if ((b.f & (1 << j)) && q && !unset(q))
            for (int i = 0; i < 3; i++) q[i] += P->add ? v[i] * w : (v[i] - q[i]) * w;
    }
}
// The body on the screen is not always filled through the skeleton the game's getter gives: four of the player's size
// go by, each with its own copy of the parts (2026-12-28, 0.5.4 / 0.5.6). One whose parts all have the same size and as
// many names is the same body. Only for the player: other characters share their model, a pose for one would move them
// all.
static u32 twin(const pped *P, const u8 *st) { // 0 no, 1 the same parts, 2 the same shape
    if (!P->parts || P->parts > 32 || *(u32 *)(st + 0x14) != P->parts) return 0;
    if (!memcmp(st + 0x18, P->part, P->parts * 8)) return 1;
    for (u32 i = 0; i < P->parts; i++) {
        const u8 *q = *(u8 **)(st + 0x18 + i * 8);
        if (!q || (*(u16 *)(q + 0x6C) | *(u32 *)(q + 0x1C) << 16) != P->shape[i]) return 0;
    }
    return 2;
}
template <class T> static u32 pose_named(const T *P, const frame_in *in) { // -> bones found in the frame's own list
    u32 hit = 0;
    for (u32 k = 0; k < P->n && k < 192; k++) {
        const pbone &b = P->b[k];
        if (!b.named) continue;
        float *t = b.f & 1 ? channel(in, CH_TURN, b) : 0, *p = b.f & 2 ? channel(in, CH_PLACE, b) : 0,
              *s = b.f & 4 ? channel(in, CH_SIZE, b) : 0;
        hit += (t && !unset(t)) || (p && !unset(p)) || (s && !unset(s));
        pose_bone(P, b, t, p, s);
    }
    return hit;
}
template <class T> static void pose_write(const T *P, float *f, const u8 *rec, u32 n) {
    for (u32 k = 0; k < P->n && k < 192; k++) {
        const pbone &b = P->b[k];
        if (b.i >= n) continue;
        const u16 *c =
            (const u16 *)(rec + b.i * 10u); // place, turn, size: float index, top bit = no channel of its own
        pose_bone(P, b, c[1] & 0x8000 ? 0 : f + c[1], c[0] & 0x8000 ? 0 : f + c[0], c[2] & 0x8000 ? 0 : f + c[2]);
    }
}
static void pose_on(frame_in *in, u8 *st, int way) { // a finished frame on its way to the skeleton st
    if (!st) return;
    volatile vm_shared::vm_sk *sk = 0;
    if (S.pose_nb && bone_count(st) == S.pose_nb)
        for (volatile vm_shared::vm_sk &q : S.pose_sk) {
            u64 z = 0;
            if (q.st == (u64)st ||
                __atomic_compare_exchange_n(&q.st, &z, (u64)st, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) ||
                z == (u64)st) {
                sk = &q;
                break;
            }
        } // who else is as big, for the log
    if (sk) {
        __atomic_add_fetch(way == 0 ? &sk->first : way == 1 ? &sk->later : &sk->alone, 1, __ATOMIC_RELAXED);
        if (in->cache) __atomic_add_fetch(&sk->table, 1, __ATOMIC_RELAXED);
    }
    for (u32 k = 0; k < PPED_N; k++) {
        pped *P = ppeds[k];
        if (!P || !P->state || P->fins) continue;
        const bool own = P->state == (u64)st || P->alt[0] == (u64)st || P->alt[1] == (u64)st;
        const u32 tw = own ? 1 : twin(P, st);
        if (!tw) continue;
        if (sk) sk->same = tw;
        if (!in->f || !in->key) {
            __atomic_add_fetch(&S.pose_why[1], 1, __ATOMIC_RELAXED);
            continue;
        }
        const psnap *s = pose_take(P);
        if (!s) continue;
        if (!in->cache) {
            const u32 got = pose_named(s, in);
            if (got) {
                __atomic_add_fetch(&S.pose_hits, 1, __ATOMIC_RELAXED);
                S.pose_why[3] = got << 16 | P->n;
                __atomic_add_fetch(&S.pose_way[own ? 1 : 3], 1, __ATOMIC_RELAXED);
                if (got > S.pose_got[!own]) S.pose_got[!own] = got;
                if (sk && got > sk->got) sk->got = got;
            } else
                __atomic_add_fetch(&S.pose_why[1], 1, __ATOMIC_RELAXED);
            continue;
        }
        void **node = 0;
        ((void (*)(void *, void ***, void *, u8 *))(S.base + 0x51C810u))(in->cache, &node, in->key,
                                                                         st); // where each bone lives in this frame
        if (!node) continue;
        pose_write(s, in->f, (const u8 *)node + 0x20, bone_count(st));
        __atomic_sub_fetch((u16 *)((u8 *)node[1] + 8), 1, __ATOMIC_ACQ_REL);
        __atomic_add_fetch(&S.pose_hits, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&S.pose_way[own ? 0 : 2], 1, __ATOMIC_RELAXED);
    }
}
extern "C" void vm_fk(u8 *g, frame_in *in,
                      const u8 *mode) { // g: the last steps of one character, in: its finished frame
    __atomic_add_fetch(&S.pose_calls, 1, __ATOMIC_RELAXED);
    if (!pped_on || !S.on) return;
    const u32 had = S.pose_hits; // mode[0] = 1 (the player): the game fills the skeleton later, out of this same frame,
                                 // so the pose goes in here as well
    i32 n = *(i32 *)(g + 0xC);
    if (n <= 0 || n > 256) return;
    for (i32 i = 0; i < n; i++) {
        u8 *unit = *(u8 **)(g + 0x10 + i * 8);
        if (unit && (*(u64 **)unit)[3] == S.base + 0x84A0180u) pose_on(in, *(u8 **)(unit + 0x60), mode[0] ? 1 : 0);
    } // the step that fills a skeleton
    if (mode[0] && S.pose_hits != had) __atomic_add_fetch(&S.pose_why[0], 1, __ATOMIC_RELAXED);
}
// The place VISE takes on the PC (its eval_pose: skeleton, frame, records). On the PS5 the last step does not fill the
// player's body; the job 0x895FF50 ends in 0x4C56A0 when a character's frame is ready, 0x4F5C810 hands that same frame
// to the body (0xB8F080, body +0x168 = { skeleton, frame }) and everything that is drawn reads its bones out of it, the
// clothes too.
#ifdef VM_PC
#define FRAME_KIND 0u
#else
#define FRAME_KIND (*(u8 *)(S.base + 0xE67C9B8u))
#endif
static frame_in *finished(const u8 *comp) { // as 0x4C5898
    const u8 *t = comp + 0x18 + FRAME_KIND * 6u;
    for (int i = 0; i < 6; i++)
        if (t[i] != 0x1E) {
            const u8 *unit = t[i] < 0x1E ? *(u8 **)(comp + 0xA0 + t[i] * 8u) : 0;
            return unit ? *(frame_in **)(unit + 0x18) : 0;
        }
    return 0;
}
static bool frame_ok(const frame_in *in) {
    return in && in->f && in->key;
}
// The game works out muscles and rolling bones itself, from the arms. With arms it does not know from its own
// animations some jump to a wrong turn (up to 120 degrees off), and while a pose fades in they still belong to the old
// one. After VI-Emotes' reset_arm_helpers (MIT): never further than so many degrees and metres from the model's own,
// and right there during a fade.
static float *limit_start(pmem *m, int j, float *c, float *t, u32 z) {
    memcpy(t, c, z);
    if (m) {
        if (!memcmp(t, m->put[j], z))
            memcpy(t, m->was[j], z);
        else
            memcpy(m->was[j], t, z);
    }
    return t;
}
static void limits(pped *P, const frame_in *in, u32 nb, float w) {
    const u32 n = __atomic_load_n(&P->lim_n, __ATOMIC_ACQUIRE);
    if (!n || n > 256 || w <= 0) return;
    const float pin = P->pin, cone = P->lim_deg * 0.0087266463f, far_ = P->lim_m;
    u32 held = 0;
    for (u32 k = 0; k < n; k++) {
        const plim &b = P->lim[k];
        if (b.i >= nb) continue;
        pbone nm = {};
        nm.name = b.name;
        nm.name2 = b.name2;
        pmem *m = b.i < PMEM_N ? P->mem + b.i : 0;
        float t[4];
        if (float *c = channel(in, CH_TURN, nm))
            if (!unset(c)) {
                limit_start(m, 0, c, t, 16);
                float o[4];
                memcpy(o, t, 16);
                qnorm(o);
                const float d = __builtin_fabsf(o[0] * b.r[0] + o[1] * b.r[1] + o[2] * b.r[2] + o[3] * b.r[3]),
                            a = d >= 1 ? 0 : (float)acos((double)d);
                float u = a > cone ? 1 - cone / a : 0;
                held += u > 0;
                u += (1 - u) * pin;
                if (u > 0) {
                    qslerp(o, b.r, u * w);
                    memcpy(t, o, 16);
                }
                if (m) memcpy(m->put[0], t, 16);
                memcpy(c, t, 16);
            }
        if (float *c = channel(in, CH_PLACE, nm))
            if (!unset(c)) {
                limit_start(m, 1, c, t, 12);
                const float d[3] = {t[0] - b.p[0], t[1] - b.p[1], t[2] - b.p[2]},
                            l = __builtin_sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                float u = l > far_ ? 1 - far_ / l : 0;
                held += u > 0;
                u += (1 - u) * pin;
                if (u > 0)
                    for (int i = 0; i < 3; i++) t[i] -= d[i] * u * w;
                if (m) memcpy(m->put[1], t, 12);
                memcpy(c, t, 12);
            }
    }
    __atomic_add_fetch(&S.lim_calls, 1, __ATOMIC_RELAXED);
    if (held > S.lim_held) S.lim_held = held;
}
template <class T>
static void pose_frame(const T *P, const frame_in *in, u8 *st, u32 *want, u32 *came, pmem *put = 0,
                       const u8 *rec = 0) { // came = 0: the pose goes in; else: how much of it is in there
    void **node = 0;
    const u32 nb = bone_count(st);
    if (!rec && in->cache) {
        ((void (*)(void *, void ***, void *, u8 *))(S.base + 0x51C810u))(in->cache, &node, in->key, st);
        if (node) rec = (const u8 *)node + 0x20;
    }
    for (u32 k = 0; k < P->n && k < 192; k++) {
        const pbone &b = P->b[k];
        float *c[3] = {};
        if (b.i >= nb) continue;
        if (rec) {
            const u16 *r = (const u16 *)(rec + b.i * 10u);
            c[0] = r[1] & 0x8000 ? 0 : in->f + r[1];
            c[1] = r[0] & 0x8000 ? 0 : in->f + r[0];
            c[2] = r[2] & 0x8000 ? 0 : in->f + r[2];
        } else if (b.named) {
            if (b.f & 1) c[0] = channel(in, CH_TURN, b);
            if (b.f & 2) c[1] = channel(in, CH_PLACE, b);
            if (b.f & 4) c[2] = channel(in, CH_SIZE, b);
        }
        const bool in_there = c[0] && !unset(c[0]);
        if (!came) {
            *want += in_there || ((b.f & 2) && c[1] && !unset(c[1])) || ((b.f & 4) && c[2] && !unset(c[2]));
            // the game comes by about three times for one frame: a channel that still carries our value starts again
            // from what the game had there, else a half faded pose goes in three times
            float t[3][4];
            const u32 z[3] = {16, 12, 12};
            pmem *m = put && b.i < PMEM_N ? put + b.i : 0;
            bool on[3];
            for (int j = 0; j < 3; j++) {
                on[j] = c[j] && (b.f & (1 << j)) && ((b.f & 8) || !unset(c[j]));
                if (on[j]) {
                    memcpy(t[j], c[j], z[j]);
                    if (m) {
                        if (!memcmp(t[j], m->put[j], z[j]))
                            memcpy(t[j], m->was[j], z[j]);
                        else
                            memcpy(m->was[j], t[j], z[j]);
                    }
                }
            }
            // "empty" in a frame = the model's own value. People who only stand often have that for the place of the
            // hips' parent: left out, they danced with their hips at standing height, above the ground
            if (b.f & 8) {
                if (on[0] && unset(t[0])) {
                    memcpy(t[0], b.r0, 16);
                    __atomic_add_fetch(&S.fill_turn, 1, __ATOMIC_RELAXED);
                }
                if (on[1]) {
                    const u32 *u = (const u32 *)t[1];
                    if ((u[0] & u[1] & u[2]) == ~0u) {
                        memcpy(t[1], b.p0, 12);
                        __atomic_add_fetch(&S.fill_place, 1, __ATOMIC_RELAXED);
                        if (((u32 *)c[1])[3] == ~0u) c[1][3] = 0;
                    }
                    t[1][3] = 0;
                }
            }
            pose_bone(P, b, on[0] ? t[0] : 0, on[1] ? t[1] : 0, on[2] ? t[2] : 0);
            for (int j = 0; j < 3; j++)
                if (on[j]) {
                    if (m) memcpy(m->put[j], t[j], z[j]);
                    memcpy(c[j], t[j], z[j]);
                }
        } else if (b.f & 1) {
            ++*want;
            if (in_there) {
                const float *q = c[0];
                *came += __builtin_fabsf(q[0] * b.r[0] + q[1] * b.r[1] + q[2] * b.r[2] + q[3] * b.r[3]) > 0.9995f;
            }
        }
    }
    if (node) __atomic_sub_fetch((u16 *)((u8 *)node[1] + 8), 1, __ATOMIC_ACQ_REL);
}
extern "C" void vm_fin(const u8 *o) { // any worker thread
    if (!pped_on || !S.on) return;
    const u8 *comp = *(u8 **)(o + 8);
    if (!comp) return;
    for (u32 k = 0; k < PPED_N; k++) {
        pped *P = ppeds[k];
        if (!P || !P->state || P->comp != (u64)comp) continue;
        const psnap *s = pose_take(P);
        if (!s || s->comp != (u64)comp) continue;
        frame_in *in = finished(comp);
        if (!frame_ok(in)) {
            __atomic_add_fetch(&S.fin_none, 1, __ATOMIC_RELAXED);
            continue;
        }
        u32 got = 0;
        pose_frame(s, in, (u8 *)s->state, &got, 0, P->mem);
        limits(P, in, bone_count((u8 *)s->state), s->w);
        P->wrote = (u64)in;
        __atomic_add_fetch(&P->fins, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&S.pose_hits, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&S.fin_n, 1, __ATOMIC_RELAXED);
        if (in->cache) __atomic_add_fetch(&S.fin_table, 1, __ATOMIC_RELAXED);
        S.fin_got = got << 16 | s->n;
    }
}
// The clothes (RVA 0x894FB40, on the PC 0x48B0590) are worked out BEFORE the body's frame is finished, out of the
// animation's own frame: job +0x28 floats, +0x30 their list, +0x38 owner; owner +0x98 = the character's steps, as in
// vm_fk. Without this a shirt follows the animation the pose replaced. Way: VISE's skeleton notes and VI-Emotes (both
// MIT). Only for poses that ask for it.
extern "C" void vm_cloth(const u8 *job) { // any worker thread
    __atomic_add_fetch(&S.cloth_calls, 1, __ATOMIC_RELAXED);
    if (!pped_on || !S.on || !S.cloth_want) return;
    frame_in in = {*(float **)(job + 0x28), *(void **)(job + 0x30), 0};
    const u8 *own = *(u8 **)(job + 0x38);
    if (!frame_ok(&in) || !own) return;
    const u8 *g = *(u8 **)(own + 0x98);
    if (!g) return;
    const i32 n = *(i32 *)(g + 0xC);
    if (n <= 0 || n > 256) return;
    for (i32 i = 0; i < n; i++) {
        const u8 *unit = *(u8 **)(g + 0x10 + i * 8);
        if (!unit || (*(u64 **)unit)[3] != S.base + 0x84A0180u) continue;
        const u64 st = *(u64 *)(unit + 0x60);
        if (!st) continue;
        for (u32 k = 0; k < PPED_N; k++) {
            pped *P = ppeds[k];
            if (!P || !P->state || (P->state != st && P->alt[0] != st && P->alt[1] != st)) continue;
            const psnap *s = pose_take(P);
            if (!s || !s->cloth || s->add) continue;
            // where each bone lives in this frame: the game keeps the table it used last at owner +0x88 and looks it up
            // again itself when it belongs to another frame (0x8951DB1); its first number says for which
            const u64 *t = *(u64 **)(own + 0x88);
            const u64 M = 0x9DDFEA08EB382D69ull, b = *(u64 *)(st + 0x1B8);
            u64 q = ((*(u64 *)((u8 *)in.key + 0x28) + 0x651E95C4D06FBFB1ull) ^ b) * M;
            q = ((q >> 47) ^ b ^ q) * M;
            q = ((q >> 47) ^ q) * M;
            if (!t || t[0] != q || *(u16 *)((u8 *)t + 0x1C) != 4 ||
                *(u32 *)((u8 *)t + 0x18) < bone_count((u8 *)st) * 10u) {
                __atomic_add_fetch(&S.cloth_miss, 1, __ATOMIC_RELAXED);
                continue;
            }
            u32 got = 0;
            pose_frame(s, &in, (u8 *)st, &got, 0, P->mem, (const u8 *)t + 0x20);
            limits(P, &in, bone_count((u8 *)st), s->w);
            __atomic_add_fetch(&S.cloth_n, 1, __ATOMIC_RELAXED);
            S.cloth_got = got << 16 | s->n;
        }
    }
}
#ifdef VM_PC
extern "C" void vm_ev(frame_in *in, u8 *st, void *other) { // PC test only: one skeleton step
    __atomic_add_fetch(&S.pose_why[2], 1, __ATOMIC_RELAXED);
    if (pped_on && S.on && in && !other) pose_on(in, st, 2);
}
#endif
static u8 *skeleton(const char *h, u64 *alt, u64 *comp,
                    u64 *body) { // script handle -> skeleton, the way the game's bone commands do it
#ifdef VM_PC
    alt[0] = alt[1] = 0;
    *comp = pc_comp;
    *body = pc_body;
    return (u8 *)pc_skeleton(h);
#else
    alignas(16) char c[16];
    memcpy(c, h, 16);
    alt[0] = alt[1] = *comp = *body = 0;
    if (!*(u64 *)c) return 0;
    u64 B = S.base;
    void *lock = (void *)(B + 0xE6B6F10u);
    u8 *r = 0;
    ((void (*)(void *))(B + 0x1050))(lock);
    u8 *e = ((u8 * (*)(void *))(B + 0x6CCC70u))(c);
    if (e) {
        u64 *vt = *(u64 **)e;
        if (((u8 (*)(void *, u32))vt[2])(e, 0x9423CDDBu)) r = ((u8 * (*)(void *)) vt[0xB0 / 8])(e);
        if (r) { // the getter prefers the physics body's skeleton; the animation may fill the model's own or the
                 // creature's
            u8 *d = 0;
            if ((e[0x30] & 0xFE) == 2) {
                d = ((u8 * (*)(u32))(B + 0x11450u))(*(u32 *)(e + 0x9C));
                if (d) d = *(u8 **)(d + 0x18);
            }
            if (!d && (e[0xB0] & 0x10)) d = *(u8 **)(e + 0x38);
            auto fits = [&](u64 p) -> u64 {
                if (p < 0x10000 || (p & 7) || !readable(p, 8)) return 0;
                const u64 q = *(u64 *)p;
                return q > 0x10000 && !(q & 7) && readable(q, 0x1E0) && *(u32 *)(q + 0x14) - 1 < 64 &&
                               bone_count((u8 *)q) == bone_count(r)
                           ? q
                           : 0;
            };
            if (d) {
                alt[0] = fits((u64)d + 0x190);
                if (const u64 q = fits((u64)d + 0x168)) {
                    *body = (u64)d + 0x168;
                    r = (u8 *)q;
                }
            }
            {
                const u64 q = ((u64 (*)(u32))(B + 0x4D3E50u))(*(u32 *)(e + 0x9C));
                if (q > 0x10000 && !(q & 7) && readable(q, 0x38)) {
                    const u64 m = *(u64 *)(q + 0x30);
                    if (m > 0x10000 && !(m & 7) && readable(m, 0x198)) *comp = m;
                }
            }
            u64 q = *(u64 *)(e + 0xF0);
            if (q > 0x10000) alt[1] = fits(q + 0x10);
        }
    }
    ((void (*)(void *))(B + 0x1000))(lock);
    return r;
#endif
}
static bool vec(lua_State *l, int t, const char *k, const char *names, float *o,
                float def) { // t[k] = { x = , y = , .. } -> o; false: not there
    lua_getfield(l, t, k);
    bool ok = false;
    if (lua_istable(l, -1)) {
        ok = true;
        for (int i = 0; names[i]; i++) {
            char n[2] = {names[i], 0};
            lua_getfield(l, -1, n);
            o[i] = lua_isnumber(l, -1) ? (float)lua_tonumber(l, -1) : def;
            lua_pop(l, 1);
            if (!(o[i] - o[i] == 0)) luaL_errorL(l, "pose: numbers must be finite");
        }
    } else if (lua_isnumber(l, -1)) {
        ok = true;
        for (int i = 0; names[i]; i++) o[i] = (float)lua_tonumber(l, -1);
    }
    lua_pop(l, 1);
    return ok;
}
static int bad(lua_State *l, const char *m) {
    lua_pushboolean(l, 0);
    lua_pushstring(l, m);
    return 2;
}
static int pped_find(const char *h) { // a place for this character's pose
    int at = -1;
    for (int i = 0; i < PPED_N && at < 0; i++)
        if (ppeds[i] && ppeds[i]->state && !memcmp(ppeds[i]->h, h, 16)) at = i;
    for (int i = 0; i < PPED_N && at < 0; i++)
        if (!ppeds[i] || !ppeds[i]->state || (ppeds[i]->until && now_us() > ppeds[i]->until)) at = i;
    if (at >= 0 && ppeds[at] && memcmp(ppeds[at]->h, h, 16)) ppeds[at]->lim_n = 0;
    if (at >= 0 && !ppeds[at]) {
        pped *p = (pped *)h_alloc(sizeof(pped));
        if (!p) return -2;
        memset(p, 0, sizeof *p);
        memset(p->mem, 0xFF, sizeof p->mem);
        __atomic_store_n(&ppeds[at], p, __ATOMIC_RELEASE);
    }
    return at;
}
static pbone pose_new[192]; // where l_pose and visl_pose write a new list down before pose_put takes it: both only on
                            // the thread of the scripts, neither calls the other
static void pose_put(pped *P, const char *h, u8 *st, const u64 *alt, u64 comp, u64 body, const pbone *nw, u32 n,
                     float w, bool add, double ttl, bool player,
                     u32 cloth) { // the finished list of bones: from here on the workers use it
    const u32 nb = bone_count(st);
    if (P->state == (u64)st && P->w > 0.95f && !P->add && body &&
        P->body == body) { // did the last pose reach what is drawn? out of the very frame the body holds
        const u64 f = *(u64 *)(body + 8);
        const frame_in *in = (const frame_in *)f;
        if (f > 0x10000 && !(f & 7) && readable(f, 0x40) && frame_ok(in) && readable((u64)in->f, 16)) {
            u32 want = 0, came = 0;
            pose_frame(P, in, st, &want, &came);
            S.draw_n++;
            S.draw_same += P->wrote == f;
            S.draw_last = came << 16 | want;
            if (want && (came << 16 | want) >= S.draw_came) S.draw_came = came << 16 | want;
        }
    }
    __atomic_add_fetch(&P->ver, 1, __ATOMIC_ACQ_REL);
    memcpy(P->b, nw, n * sizeof(pbone));
    P->cloth = cloth;
    P->n = n;
    P->w = w;
    P->add = add;
    P->until = ttl > 0 ? now_us() + (i64)(ttl * 1000) : 0;
    memcpy(P->h, h, 16);
    P->alt[0] = alt[0];
    P->alt[1] = alt[1];
    if (P->comp != comp || P->state != (u64)st) P->fins = 0;
    P->comp = comp;
    P->body = body;
    {
        const u32 g = *(u32 *)(st + 0x14);
        P->parts = player && g <= 32 ? g : 0;
        if (P->parts) memcpy(P->part, st + 0x18, g * 8);
        for (u32 i = 0; i < P->parts; i++) {
            const u8 *q = *(u8 **)(st + 0x18 + i * 8);
            P->shape[i] = *(u16 *)(q + 0x6C) | *(u32 *)(q + 0x1C) << 16;
        }
    }
    P->state = (u64)st;
    pose_give(P);
    __atomic_add_fetch(&P->ver, 1, __ATOMIC_ACQ_REL);
    S.pose_st[0] = (u64)st;
    S.pose_st[1] = alt[0];
    S.pose_st[2] = alt[1];
    S.pose_nb = nb;
    pped_on = 1;
    S.pose_want = 1;
    if (cloth) S.cloth_want = 1;
}
static int l_pose(
    lua_State *l) { // ped, { [bone] = row }, weight, additive, ttl, keep the other bones, is it the player -> ok, why
    size_t hn;
    const char *h = luaL_checklstring(l, 1, &hn);
    luaL_checktype(l, 2, LUA_TTABLE);
    if (hn != 16) return bad(l, "ped must be a handle");
    float w = (float)num(l, 3, 0, 1, "weight must be 0..1");
    bool add = lua_toboolean(l, 4);
    double ttl = num(l, 5, 0, 3.0e10, "ttl must be 0 or more");
    u64 alt[2], comp, body;
    u8 *st = skeleton(h, alt, &comp, &body);
    if (!st) return bad(l, "ped_not_found");
    u32 nb = bone_count(st);
    if (!nb) return bad(l, "ped has no skeleton");
    const int at = pped_find(h);
    if (at < 0) return bad(l, at == -2 ? "no memory" : "too many peds with a pose");
    pbone *const nw = pose_new;
    u32 n = 0;
    pped *P = ppeds[at];
    // Optional short additive lease. Never displace a live script/plugin pose.
    const bool guarded = lua_gettop(l) >= 8;
    if (guarded) {
        if (!add || !(ttl > 0 && ttl <= 250) || lua_toboolean(l, 6)) return bad(l, "invalid lease");
        const double token = num(l, 8, 0, 68719476736., "invalid lease token");
        const bool live = P->state && (!P->until || P->until >= now_us());
        const bool same = P->state == (u64)st && !memcmp(P->h, h, 16);
        if (!pose_available(at, P->ver, live, P->add, same, token)) return bad(l, "pose_busy");
    }
    if (lua_toboolean(l, 6) && P->state && !memcmp(P->h, h, 16)) {
        n = P->n;
        memcpy(nw, P->b, n * sizeof(pbone));
    }
    lua_pushnil(l);
    while (lua_next(l, 2)) {
        if (!lua_istable(l, -1)) return bad(l, "a table for each bone expected");
        int row = lua_gettop(l);
        lua_getfield(l, row, "bone");
        int src = lua_isnil(l, -1) ? row - 1 : row + 1;
        if (lua_type(l, src) != LUA_TNUMBER) return bad(l, "bone_not_found");
        double bi = lua_tonumber(l, src);
        lua_pop(l, 1);
        if (!(bi >= 0 && bi < nb)) return bad(l, "bone_out_of_range");
        pbone b = {};
        b.i = (u16)bi;
        if (vec(l, row, "rot", "xyzw", b.r, 0)) {
            b.f |= 1;
            qnorm(b.r);
        }
        if (vec(l, row, "pos", "xyz", b.p, 0)) b.f |= 2;
        if (vec(l, row, "scale", "xyz", b.s, 1)) b.f |= 4;
        if (!b.f) return bad(l, "a bone needs rot, pos or scale");
        u32 k = 0;
        while (k < n && nw[k].i != b.i) k++;
        if (k == 192) return bad(l, "too many bones");
        if (k < n && P->state == (u64)st && nw[k].named) {
            b.named = 255;
            b.name = nw[k].name;
            b.name2 = nw[k].name2;
        } else {
            bool f = false;
            if (P->state == (u64)st)
                for (u32 q = 0; q < P->n && !f; q++)
                    if (P->b[q].i == b.i && P->b[q].named) {
                        b.named = 255;
                        b.name = P->b[q].name;
                        b.name2 = P->b[q].name2;
                        f = true;
                    }
            if (!f) b.named = bone_name(st, b.i, &b.name, &b.name2) ? 255 : 0;
        }
        nw[k] = b;
        if (k == n) n++;
        lua_pop(l, 1);
    }
    if (!n) return bad(l, "pose batch is empty");
    pose_put(P, h, st, alt, comp, body, nw, n, w, add, ttl, lua_toboolean(l, 7), 0);
    lua_pushboolean(l, 1);
    if (guarded) {
        lua_pushnumber(l, pose_token(at, P->ver));
        return 2;
    }
    return 1;
}
// ---- bones and poses for native plugins (payload: visl.h). Script thread only.
#ifdef VM_PC
static bool plug_here() {
    return true;
}
#else
static bool plug_here() {
    return __atomic_load_n(&busy, __ATOMIC_ACQUIRE) && __atomic_load_n(&holder, __ATOMIC_RELAXED) == me();
}
#endif
struct visl_bone {
    i32 parent;
    u32 name, name2, has;
    float rot[4], pos[3], now_rot[4], now_pos[3];
}; // has: 1 turn, 2 place in the frame of now
struct visl_row {
    u32 bone, name, name2, f;
    float rot[4], pos[3];
}; // f: 1 turn, 2 place, bits 8-15: how much less than the whole pose's weight
extern "C" int visl_bones(const void *ped, visl_bone *o,
                          int most) { // -> how many bones; the model's own pose and the one of now
    if (!plug_here()) return -1;
    u64 alt[2], comp, body;
    u8 *st = skeleton((const char *)ped, alt, &comp, &body);
    if (!st) return 0;
    const u32 nb = bone_count(st), g = *(u32 *)(st + 0x14);
    if (!o || (int)nb > most) return (int)nb;
    const i32 own = *(i32 *)(st + 0x1D0);
    const short *p0 = nb ? *(short **)(*(u8 **)(st + 0x18) + 0x40) : 0, *p1 = *(short **)(st + 0x198);
    frame_in *in = comp ? finished((u8 *)comp) : 0;
    if (!frame_ok(in)) in = 0;
    u32 b = 0;
    for (u32 k = 0; k < g; k++) {
        const u8 *part = *(u8 **)(st + 0x18 + k * 8);
        const u32 n = *(u16 *)(part + 0x6C);
        const float *d = *(float **)(part + 0x28);
        if (n && !d) return -2;
        for (u32 i = 0; i < n; i++, b++) {
            visl_bone &v = o[b];
            memcpy(v.rot, d + i * 20, 16);
            memcpy(v.pos, d + i * 20 + 4, 12);
            memcpy(v.now_rot, v.rot, 28);
            const short *q = (i32)b < own ? p0 : p1;
            v.parent = q ? q[(i32)b < own ? b : b - own] : -1;
            v.name = v.name2 = 0;
            v.has = k ? 0 : 8;
        }
    }
    for (u32 k = 0, at = 0; k < g; k++) {
        const u8 *part = *(u8 **)(st + 0x18 + k * 8);
        const u32 n = *(u16 *)(part + 0x6C), room = *(u32 *)(part + 0x18),
                  *map = *(u32 **)(part + 0x20); // both names of each bone, one walk (bone_name)
        if (!*(u32 *)(part + 0x1C))
            for (u32 i = 0; i < n; i++) o[at + i].name = o[at + i].name2 = i, o[at + i].has |= 4;
        else if (map && room <= 65536)
            for (u32 i = 0; i < room; i++)
                if (map[i * 2] != ~0u && map[i * 2 + 1] < n) {
                    visl_bone &v = o[at + map[i * 2 + 1]];
                    const u32 m = map[i * 2];
                    if (!(v.has & 4))
                        v.name = v.name2 = m, v.has |= 4;
                    else if (m > v.name)
                        v.name = m;
                    else
                        v.name2 = m;
                }
        at += n;
    }
    if (in)
        for (u32 i = 0; i < nb; i++) {
            visl_bone &v = o[i];
            if (!(v.has & 4)) continue;
            pbone k = {};
            k.name = v.name;
            k.name2 = v.name2;
            const float *r = channel(in, CH_TURN, k), *p = channel(in, CH_PLACE, k);
            if (r && !unset(r)) memcpy(v.now_rot, r, 16), v.has |= 1;
            if (p) {
                v.has |= 2;
                if (!unset(p)) memcpy(v.now_pos, p, 12);
            }
        }
    return (int)nb;
}
static const float *own_pose(const u8 *st, u32 bone) {
    const u32 g = *(u32 *)(st + 0x14);
    for (u32 k = 0; k < g && k < 64; k++) {
        const u8 *part = *(u8 **)(st + 0x18 + k * 8);
        const u32 n = *(u16 *)(part + 0x6C);
        if (bone < n) {
            const float *d = *(float **)(part + 0x28);
            return d ? d + bone * 20 : 0;
        }
        bone -= n;
    }
    return 0;
}
extern "C" int visl_pose(const void *ped, const visl_row *r, int n, float w, double ttl_ms,
                         int player) { // n = 0: the pose is over. 0 = fine
    if (!plug_here()) return -1;
    const char *h = (const char *)ped;
    if (!n) {
        for (auto P : ppeds)
            if (P && P->state && !memcmp(P->h, h, 16)) {
                P->state = 0;
                P->n = 0;
                pose_give(P);
            }
        return 0;
    }
    if (!r || n < 0 || n > 192 || !(w >= 0 && w <= 1) || !(ttl_ms >= 0 && ttl_ms < 1e9)) return -2;
    u64 alt[2], comp, body;
    u8 *st = skeleton(h, alt, &comp, &body);
    if (!st) return -3;
    const u32 nb = bone_count(st);
    const int at = pped_find(h);
    if (at < 0) return -4;
    pbone *const nw = pose_new;
    for (int i = 0; i < n; i++) {
        if (r[i].bone >= nb) return -5;
        for (int k = 0; k < 7; k++)
            if (!((&r[i].rot[0])[k] - (&r[i].rot[0])[k] == 0)) return -6;
        pbone &b = nw[i];
        memset(&b, 0, sizeof b);
        b.i = (u16)r[i].bone;
        b.f = r[i].f & 3;
        const u32 less = r[i].f >> 8 & 255;
        b.named = (u8)(255 - (less > 254 ? 254 : less));
        b.name = r[i].name;
        b.name2 = r[i].name2;
        memcpy(b.r, r[i].rot, 16);
        memcpy(b.p, r[i].pos, 12);
        if (b.f & 1) qnorm(b.r);
        if (const float *d = own_pose(st, b.i)) {
            memcpy(b.r0, d, 16);
            memcpy(b.p0, d + 4, 12);
            b.f |= 8;
        }
    }
    pose_put(ppeds[at], h, st, alt, comp, body, nw, (u32)n, w, false, ttl_ms, player != 0, 1);
    return 0;
}
extern "C" int visl_limit(const void *ped, const visl_row *r, int n, float deg, float metres, float pin) {
    if (!plug_here()) return -1;
    if (n < 0 || n > 256 || !(pin >= 0 && pin <= 1) || !(deg >= 0 && deg <= 180) || !(metres >= 0 && metres < 10))
        return -2;
    pped *P = 0;
    for (auto q : ppeds)
        if (q && q->state && !memcmp(q->h, ped, 16)) P = q;
    if (!P) return -3;
    P->pin = pin;
    if (!r) return 0;
    __atomic_store_n(&P->lim_n, 0, __ATOMIC_RELEASE);
    P->lim_deg = deg;
    P->lim_m = metres;
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < 7; k++)
            if (!((&r[i].rot[0])[k] - (&r[i].rot[0])[k] == 0)) return -6;
        plim &b = P->lim[i];
        b.i = r[i].bone;
        b.name = r[i].name;
        b.name2 = r[i].name2;
        memcpy(b.r, r[i].rot, 16);
        qnorm(b.r);
        memcpy(b.p, r[i].pos, 12);
    }
    __atomic_store_n(&P->lim_n, (u32)n, __ATOMIC_RELEASE);
    return 0;
}
extern "C" u32 visl_pose_seen(const void *ped) {
    for (auto P : ppeds)
        if (P && !memcmp(P->h, ped, 16)) return P->fins;
    return 0;
}
extern "C" int visl_turn(const void *ped, u32 name, u32 name2,
                         float *q) { // one bone's turn in the last finished frame, cheap: 1 = there
    if (!plug_here()) return -1;
    u64 alt[2], comp, body;
    u8 *st = skeleton((const char *)ped, alt, &comp, &body);
    if (!st || !comp) return 0;
    frame_in *in = finished((u8 *)comp);
    if (!frame_ok(in)) return 0;
    pbone k = {};
    k.name = name;
    k.name2 = name2;
    const float *r = channel(in, CH_TURN, k);
    if (!r || unset(r)) return 0;
    memcpy(q, r, 16);
    return 1;
}
extern "C" void visl_pose_more(u32 *o) {
    o[0] = S.lim_calls;
    o[1] = S.lim_held;
    o[2] = S.fill_turn;
    o[3] = S.fill_place;
    S.lim_held = 0;
}
extern "C" void visl_pose_state(u32 *o) {
    const u32 v[9] = {S.fin_n,       S.fin_got, S.draw_n,    S.draw_same, S.draw_came,
                      S.cloth_calls, S.cloth_n, S.cloth_got, S.cloth_miss};
    memcpy(o, v, sizeof v);
}
static int l_bone_n(lua_State *l) { // ped -> how many bones | -1
    size_t hn;
    const char *h = luaL_checklstring(l, 1, &hn);
    u64 alt[2], comp, body;
    u8 *st = hn == 16 ? skeleton(h, alt, &comp, &body) : 0;
    lua_pushnumber(l, st ? (double)bone_count(st) : -1);
    return 1;
}
static int l_pose_off(lua_State *l) { // ped, bone | nil -> true when there was one
    size_t hn;
    const char *h = luaL_checklstring(l, 1, &hn);
    bool had = false;
    int one = lua_isnumber(l, 2) ? (int)lua_tonumber(l, 2) : -1;
    for (auto P : ppeds)
        if (P && P->state && hn == 16 && !memcmp(P->h, h, 16)) {
            __atomic_add_fetch(&P->ver, 1, __ATOMIC_ACQ_REL);
            if (one < 0) {
                P->state = 0;
                P->n = 0;
                had = true;
            } else {
                for (u32 k = 0; k < P->n; k++)
                    if (P->b[k].i == one) {
                        P->b[k] = P->b[--P->n];
                        had = true;
                        break;
                    }
                if (!P->n) P->state = 0;
            }
            pose_give(P);
            __atomic_add_fetch(&P->ver, 1, __ATOMIC_ACQ_REL);
        }
    lua_pushboolean(l, had);
    return 1;
}
// ---- who may appear: the game's three "make a person / a car" commands come by here first (imp.S), after VISE's
// spawn_intercept.cpp
static int r_who = LUA_NOREF;
static int l_who(lua_State *l) { // function | nil: asked for everyone from now on
    if (r_who != LUA_NOREF) {
        lua_unref(l, r_who);
        r_who = LUA_NOREF;
    }
    if (lua_isfunction(l, 1)) {
        r_who = lua_ref(l, 1);
        S.spawn_want = 1;
    }
    return 0;
}
static int l_who_stats(lua_State *l) {
    const u32 v[8] = {S.spawn_in,      S.spawn_seen[0], S.spawn_no[0],  S.spawn_new[0],
                      S.spawn_seen[1], S.spawn_no[1],   S.spawn_new[1], S.spawn_skip};
    for (u32 x : v) lua_pushnumber(l, x);
    return 8;
}
struct cells {
    u64 *a, *r;
    i32 n;
};
extern "C" int vm_spawn(cells *x, int car) { // -> 1: blocked, the command must not run
    if (!S.on || x->n < (car ? 7 : 4) || r_who == LUA_NOREF || !L)
        return 0; // n < 0: the game only asks for the command's name
    const bool ours = (making || asker) && __atomic_load_n(&holder, __ATOMIC_RELAXED) == me();
    if (!ours && __atomic_exchange_n(&busy, 1, __ATOMIC_ACQUIRE)) {
        __atomic_add_fetch(&S.spawn_skip, 1, __ATOMIC_RELAXED);
        return 0;
    }
    if (!ours) __atomic_store_n(&holder, me(), __ATOMIC_RELAXED);
    lua_State *l = !ours || making || !asker ? L : asker;
    const int top = lua_gettop(l);
    int no = 0;
    S.spawn_seen[car]++;
    char mod[48];
    memcpy(mod, S.now_mod, 48);
    const u32 nat = S.now_native;
    const i64 lim = t_limit;
    t_limit = now_us() + 10000;
    float v[4];
    memcpy(v, x->a + (car ? 4 : 1), 12);
    memcpy(v + 3, x->a + (car ? 6 : 3), 4);
    if (lua_checkstack(l, 12)) {
        lua_getref(l, r_who);
        lua_pushnumber(l, car);
        push_hex(l, x->a[0]);
        for (float f : v) lua_pushnumber(l, f == f && fabsf(f) < 1e9f ? f : 0);
        lua_pushboolean(l, ours);
        if (lua_pcall(l, 7, 1, 0)) {
            S.faults++;
            const char *e = lua_tostring(l, -1);
            logz("ERROR in a spawn filter:");
            if (e) logz(e);
        } else if (lua_type(l, -1) == LUA_TBOOLEAN && !lua_toboolean(l, -1)) {
            no = 1;
            S.spawn_no[car]++;
        } else if (lua_type(l, -1) == LUA_TSTRING) {
            size_t n;
            const char *s = lua_tolstring(l, -1, &n);
            u64 m;
            alignas(32) u64 q[4] = {}, r[16] = {};
            if (parse_u64(s, n, &m) && m && m != x->a[0]) { // a car in place of a person would end the game: ask it
                                                            // first; and have the model loaded, as VISE does
                if (!S.now_mod[0]) memcpy(S.now_mod, "a spawn filter", 15);
                q[0] = m;
                game_cmd(car ? 0x6CD29B0u : 0x6CD2250u, q, 1, r);
                if (r[0] & 0xFF) {
                    r[0] = 0;
                    game_cmd(0x6CD0CD0u, q, 1, r);
                    if (!(r[0] & 0xFF)) game_cmd(0x6CD1E10u, q, 1, r);
                    x->a[0] = m;
                    S.spawn_new[car]++;
                } else {
                    static u32 said;
                    if (said++ < 8)
                        logv("spawn: model %016llx is not a %s: left as it was", (unsigned long long)m,
                             car ? "car" : "person");
                }
            }
        }
    }
    lua_settop(l, top);
    t_limit = lim;
    memcpy(S.now_mod, mod, 48);
    S.now_native = nat;
    if (no && x->r) x->r[0] = 0;
    if (!ours) __atomic_store_n(&holder, 0, __ATOMIC_RELAXED), __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
    return no;
}
static void on_interrupt(lua_State *l, int gc) {
    if (gc < 0 && now_us() > t_limit) {
        t_limit = now_us() + 20000;
        luaL_errorL(l, "script ran too long without WAIT");
    }
}
// ---- life
#ifndef VM_PC
extern "C" {
extern void (*__init_start[])();
extern void (*__init_end[])();
} // startup functions of Luau (size class table)
static void ctors() {
    for (void (**f)() = __init_start; f < __init_end; f++) (*f)();
}
#else
static void ctors() {}
#endif
// ---- money: the game's own functions for its inventory. 0 the wallet, 1 the bank, 2 the bank's second account (only
// reading); the amount 0 reads, above 0 adds (exact dollars), below 0 takes
struct mstack {
    u64 a[2], id[2];
    long long amount;
    u64 b;
    u32 used, c;
};
// ---- the game's words, after VISE's text_labels.cpp (MIT): the entry of a label = { class, words }; the game reads
// the words anew each time, so a mod's words are lent by turning that pointer. Looked up again for every change, under
// the game's own lock; our words are never given back, somebody may still be reading them.
struct tentry {
    const u64 *cls;
    const char *words;
};
static struct lbl {
    u32 id;
    const char *ours, *was;
} *lbls;
static u32 lbl_n;
static char *lbl_words;
static u32 lbl_used;
enum { LBL_MAX = 1024, LBL_ROOM = 256 << 10 };
#ifdef VM_PC
extern "C" tentry *pc_label(u32 id);
extern "C" tentry *vm_text(u32 id);
struct label_lock {
    ~label_lock() {}
};
static tentry *label_at(u32 id) {
    tentry *e = pc_label(id);
    return e ? e : vm_text(id);
}
static bool label_plain(const tentry *) {
    return true;
}
#else
struct label_lock {
    label_lock() {
        ((void (*)(void *))(S.base + 0x1050u))((void *)(S.base + 0xE76B330u));
    }
    ~label_lock() {
        ((void (*)(void *))(S.base + 0x1000u))((void *)(S.base + 0xE76B330u));
    }
};
static tentry *label_at(u32 id) {
    u64 any = 0xFFFFFFFF00000000ull;
    return ((tentry * (*)(u64 *, u32, bool, void *))(S.base + 0x1F6B340u))(&any, id, true, 0);
}
static bool label_plain(const tentry *e) {
    return readable((u64)e->cls, 24) && e->cls[2] == S.base + 0x8BCDBE0u;
} // its "give me the words": other kinds of entries look different
#endif
// labels the game does not have (names of a mod's own things): the hook at the game's lookup (RVA 0x1F6B340) asks here
// only when the game itself found nothing. Any thread; rows are only ever added.
struct newlbl {
    tentry e;
    u64 zero[6];
    u32 id, pad;
};
enum { NEW_N = 512 };
static newlbl *news;
static u32 news_n;
extern "C" tentry *vm_text(u32 id) {
    newlbl *t = __atomic_load_n(&news, __ATOMIC_ACQUIRE);
    if (!t || !id) return 0;
    for (u32 i = id * 0x9E3779B1u >> 23, k = 0; k < NEW_N; k++, i = (i + 1) % NEW_N) {
        const u32 v = __atomic_load_n(&t[i].id, __ATOMIC_ACQUIRE);
        if (v == id) return t[i].pad ? 0 : &t[i].e;
        if (!v) return 0;
    }
    return 0;
}
static const char *label_keep(const char *w, size_t n) {
    if (!lbl_words) {
        if (!S.grow_fn || __atomic_load_n(&holder, __ATOMIC_RELAXED) != me())
            lbl_words = (char *)h_alloc(LBL_ROOM);
        else
            lbl_words = (char *)((void *(*)(void *, u64, u64))S.grow_fn)((void *)S.grow_self, LBL_ROOM, 16);
        if (!lbl_words) return 0;
    } // a piece of its own: it stays when VISL is changed for a newer one
    for (u32 a = 0; a < lbl_used;) {
        const size_t k = strlen(lbl_words + a);
        if (k == n && !memcmp(lbl_words + a, w, n)) return lbl_words + a;
        a += k + 1;
    }
    if (n + 1 > LBL_ROOM - lbl_used) return 0;
    char *o = lbl_words + lbl_used;
    memcpy(o, w, n);
    o[n] = 0;
    lbl_used += n + 1;
    return o;
}
static int l_newlabel(lua_State *l) { // label, words -> bool: words for a label the game does not have
    const u32 id = (u32)num(l, 1, 1, 4294967295., "a label");
    size_t n;
    if (lua_isnoneornil(l, 2)) {
        if (tentry *e = vm_text(id)) ((newlbl *)e)->pad = 1;
        lua_pushboolean(l, 1);
        return 1;
    }
    const char *w = luaL_checklstring(l, 2, &n);
    if (!n || n > 511 || strlen(w) != n || S.text_in == 2) {
        lua_pushboolean(l, 0);
        return 1;
    }
    const char *o = label_keep(w, n);
    if (!o) {
        lua_pushboolean(l, 0);
        return 1;
    }
    if (!news) {
        const size_t z = NEW_N * sizeof(newlbl);
        newlbl *t = !S.grow_fn || __atomic_load_n(&holder, __ATOMIC_RELAXED) != me()
                        ? (newlbl *)h_alloc(z)
                        : (newlbl *)((void *(*)(void *, u64, u64))S.grow_fn)((void *)S.grow_self, z, 16);
        if (!t) {
            lua_pushboolean(l, 0);
            return 1;
        }
        memset(t, 0, z);
        __atomic_store_n(&news, t, __ATOMIC_RELEASE);
    }
    for (u32 k = 0; k < NEW_N; k++)
        if (news[k].id == id) {
            __atomic_store_n(&news[k].e.words, o, __ATOMIC_RELEASE);
            news[k].pad = 0;
            lua_pushboolean(l, 1);
            return 1;
        }
    if (news_n >= NEW_N * 3 / 4) {
        lua_pushboolean(l, 0);
        return 1;
    }
    u32 i = id * 0x9E3779B1u >> 23;
    while (news[i].id) i = (i + 1) % NEW_N;
    news[i].e = {(const u64 *)(S.base + 0xA3B7D20u), o};
    __atomic_store_n(&news[i].id, id, __ATOMIC_RELEASE);
    news_n++;
    S.text_want = 1;
    lua_pushboolean(l, 1);
    return 1;
}
static int l_label(lua_State *l) { // what, label, words : 0 the game's own words, 1 lend words, 2 give back, 3 once a
                                   // second: the game may have read its texts anew
    const int op = (int)num(l, 1, 0, 3, "0..3");
    if (op == 3) {
        if (lbl_n) {
            label_lock k;
            for (u32 i = 0; i < lbl_n; i++) {
                tentry *e = label_at(lbls[i].id);
                if (!e || !label_plain(e)) continue;
                if (e->words != lbls[i].ours) {
                    lbls[i].was = e->words;
                    __atomic_store_n(&e->words, lbls[i].ours, __ATOMIC_RELEASE);
                }
            }
        }
        lua_pushnumber(l, lbl_n);
        return 1;
    }
    const u32 id = (u32)num(l, 2, 0, 4294967295., "a label");
    u32 at = 0;
    while (at < lbl_n && lbls[at].id != id) at++;
    const char *w = 0;
    size_t n = 0;
    if (op == 1) {
        w = luaL_checklstring(l, 3, &n);
        if (!n || n > 511 || strlen(w) != n) {
            lua_pushboolean(l, 0);
            return 1;
        }
    }
    if (op == 1 && !lbls && !(lbls = (lbl *)h_alloc(LBL_MAX * sizeof(lbl)))) {
        lua_pushboolean(l, 0);
        return 1;
    }
    static char got[2048];
    got[0] = 0;
    size_t gn = 0;
    bool ok = false;
    {
        label_lock k;
        tentry *e = label_at(id);
        if (e && label_plain(e)) {
            if (op == 0) {
                const char *s = at < lbl_n && e->words == lbls[at].ours ? lbls[at].was : e->words;
                if (s) {
                    while (gn < sizeof got - 1 && s[gn]) gn++;
                    memcpy(got, s, gn);
                    ok = gn && !s[gn];
                }
            } else if (op == 1) {
                if ((at < lbl_n || lbl_n < LBL_MAX) && e->words)
                    if (const char *o = label_keep(w, n)) {
                        if (at == lbl_n)
                            lbls[lbl_n++] = {id, 0, e->words};
                        else if (e->words != lbls[at].ours)
                            lbls[at].was = e->words;
                        lbls[at].ours = o;
                        __atomic_store_n(&e->words, o, __ATOMIC_RELEASE);
                        ok = true;
                    }
            } else if (at < lbl_n) {
                if (e->words == lbls[at].ours) __atomic_store_n(&e->words, lbls[at].was, __ATOMIC_RELEASE);
                ok = true;
            }
        }
        if (op == 2 && at < lbl_n) {
            lbls[at] = lbls[--lbl_n];
        }
    }
    if (op == 0) {
        if (!ok) return 0;
        lua_pushlstring(l, got, gn);
        return 1;
    }
    lua_pushboolean(l, ok);
    return 1;
}
// ---- words on the game's own screen, after VISE (MIT): 1 objective, 2 the words of a button prompt, 3 hint box, 4 GPS
// route to a point or somebody, 5 GPS route to a blip
#ifdef VM_PC
extern "C" u32 pc_hud(int what, const char *a, const char *b, const float *f, const u32 *u);
#endif
static int l_hud(lua_State *l) {
    const int what = (int)num(l, 1, 1, 5, "1..5");
    const char *a = "", *b = "";
    float f[4] = {};
    u32 u[5] = {};
    u64 who[2] = {};
    u32 id = 0;
    size_t n;
    const auto U = [&](int i) { return (u32)num(l, i, 0, 4294967295., "a number"); };
    const auto F = [&](int i) { return (float)num(l, i, -1e6, 1e6, "a number"); };
    if (what <= 3) {
        a = luaL_checklstring(l, 2, &n);
        if (n > 255 || strlen(a) != n) luaL_argerror(l, 2, "at most 255 bytes");
    }
    if (what == 1) {
        b = luaL_optstring(l, 3, "");
    } // the objective a mod already has up: only that one, or none at all, is written over
    if (what == 2) u[0] = U(3);
    if (what == 3) {
        b = luaL_checklstring(l, 3, &n);
        if (!n || n > 255 || strlen(b) != n) luaL_argerror(l, 3, "1..255 bytes");
        f[0] = F(4);
        for (int i = 0; i < 4; i++) u[i] = U(5 + i);
    }
    if (what >= 4)
        for (int i = 0; i < 3; i++) u[i] = U(2 + i);
    if (what == 4) {
        for (int i = 0; i < 3; i++) f[i] = F(5 + i);
        const char *h = luaL_checklstring(l, 8, &n);
        if (n != 16) luaL_argerror(l, 8, "a handle (16 bytes)");
        memcpy(who, h, 16);
    }
    if (what == 5) u[3] = U(5);
#ifdef VM_PC
    id = pc_hud(what, a, b, f, u);
#else
    const u64 B = S.base;
    void *const lock = (void *)(B + 0xE6B6F10u);
    if (what <= 3) {
        ((void (*)(void *))(B + 0x1050u))(lock);
        if (what == 1) {
            u8 *m = *(u8 **)(B + 0xC31FCE0u);
            if (m && readable((u64)m + 0x130, 0x408)) {
                const char *has = (const char *)m + 0x130;
                if (!has[0] || (b[0] && !memcmp(has, b, strlen(b) + 1))) {
                    ((void (*)(void *, const char *))(B + 0x327A5C0u))(m, a);
                    id = 1;
                }
            }
        } else if (what == 2) {
            ((void (*)(u32, const char *))(B + 0x38780C0u))(u[0], a);
            id = 1;
        } else if (void *man = *(void **)(B + 0xC31F9C0u))
            if (u8 *m = ((u8 * (*)(u64))(B + 0x6B700u))(0xE8)) {
                void *none = 0;
                ((void (*)(void *, u32, void *, void *))(B + 0x21CB260u))(m, 7, &none, 0);
                *(u64 *)m = B + 0xA0E6050u;
                *(u64 *)(m + 0x10) = B + 0xA0E35C0u;
                memset(m + 0x4C, 0, 0x1C);
                for (u32 o = 0x68; o < 0xE8; o += 16) {
                    *(u64 *)(m + o) = B + 0xA0E6120u;
                    *(u32 *)(m + o + 8) = 0;
                    *(u16 *)(m + o + 12) = 0;
                }
                void (*const text)(void *, const char *) = (void (*)(void *, const char *))(B + 0x21FE9B0u);
                if (a[0]) text(m + 0x50, a);
                text(m + 0x60, b);
                memcpy(m + 0x2C, u, 16);
                *(float *)(m + 0x44) = f[0];
                *(u32 *)(m + 0x40) = 7;
                id = ((u32 (*)(void *, u32, void *))(B + 0x21CC510u))(man, 7, m);
            }
        ((void (*)(void *))(B + 0x1000u))(lock);
    } else { // the game's own two commands, with the record its scripts give them; it copies the target while starting
        alignas(16) u8 rec[0x40];
        memset(rec, 0, sizeof rec);
        u64 cell = (u64)rec;
        u64 args[2] = {(u64)&cell, 0}, ret[2] = {};
        struct {
            void *a, *r;
            i32 n, pad;
        } c = {args, ret, 1, 0};
        const u64 type[3] = {0, 0, what == 4 ? 0x97EAD593B2EF6F44ull : 0x9AC0DF4C4726D556ull};
        alignas(16) struct {
            u64 pad;
            const u64 *type;
            u64 v[4];
        } to = {0, type, {}};
        if (what == 4) {
            memcpy(&to.v[0], f, 12);
            to.v[2] = who[0];
            to.v[3] = who[1];
        } else
            to.v[0] = u[3] | 5ull << 32;
        ((void (*)(void *))(B + 0x6B4DEA0u))(&c);
        *(u32 *)(rec + 8) = u[0];
        if (u[1]) *(u32 *)(rec + 0x1C) = u[1];
        if (u[2]) *(u32 *)(rec + 0x20) = u[2];
        *(u64 *)(rec + 0x28) = 0;
        *(const void **)(rec + 0x30) = &to.type;
        args[0] = (u64)&cell;
        ((void (*)(void *))(B + 0x6B4CF20u))(&c);
        id = 1;
    }
#endif
    lua_pushnumber(l, id);
    return 1;
}
static const void *
inv_place(u32 place) { // the game's description of a place in an inventory (wallet, bank, a kind of clothes)
    const u64 cat = *(u64 *)(S.base + 0xDCEDB10u);
    if (!readable(cat + 0xB0, 10)) return 0;
    const u8 *it = *(const u8 **)(cat + 0xB0);
    const u32 cnt = *(u16 *)(cat + 0xB8);
    if (cnt && readable((u64)it, cnt * 0x20ull))
        for (u32 i = 0; i < cnt; i++)
            if (*(const u32 *)(it + i * 0x20) == place) return it + i * 0x20 + 8;
    return 0;
}
#ifndef VM_PC
static bool inv_put(void *inv, u32 item, long long n, const void *def) {
    const u64 B = S.base;
    bool ok = false;
    // VISE's pay_credit / bank_credit, on the PS5 0x36FC1E0: where it fits (0x20D8740), one change per place, booked
    // together. Exact dollars
    alignas(16) static struct {
        u32 cap, count;
        mstack *list;
        mstack own[4];
    } fit;
    memset(&fit, 0, sizeof fit);
    fit.cap = 4;
    fit.list = fit.own;
    const u32 WHY = 0xBC9403C8u;
    if (def &&
        ((bool (*)(void *, u32, long long, void *, const void *, void *))(B + 0x20D8740u))(inv, item, n, &fit, def,
                                                                                           0) &&
        fit.list && fit.count && fit.count <= 64) {
        long long room = 0;
        for (u32 i = 0; i < fit.count; i++) {
            const mstack &k = fit.list[i];
            if (k.used && k.a[0] && k.a[1] && k.amount > 0) room += k.amount;
        }
        void *tx = room >= n ? ((void *(*)(void *, int, u32, int))(B + 0x20D84B0u))(inv, 0, WHY, 0) : 0;
        if (tx) {
            struct id16 {
                u64 a, b;
            };
            const id16 none = *(const id16 *)(B + 0xDCECE20u);
            for (u32 i = 0; i < fit.count; i++) {
                const mstack &k = fit.list[i];
                if (!k.used || !k.a[0] || !k.a[1] || k.amount <= 0) continue;
                alignas(32) static u8 ch[0x200];
                memset(ch, 0, sizeof ch);
                ((void (*)(void *, u32, long long, const void *, u32, u32, u32, id16, u64, u32))(B + 0x56C4C30u))(
                    ch, item, k.amount, &k, k.used, 0, WHY, none, 0, 1);
                ((void (*)(void *, void *, u32))(B + 0x56C4F00u))(tx, ch, 0);
                ((void (*)(void *))(B + 0x20D4BE0u))(ch);
            }
            const bool any = *(const u32 *)((const u8 *)tx + 0x16C) != 0;
            ok = any && ((bool (*)(void *, void *))(B + 0x1EC3C60u))(inv, tx);
            if (!ok) {
                if (any) ((void (*)(void *))(B + 0x3A19EA0u))(tx);
                ((void (*)(void *))(B + 0x20D4FF0u))(tx);
            }
        }
        logv("item %08X: %lld asked, %u places, room %lld, booked %d", item, n, fit.count, room, (int)ok);
    } else
        logv("item %08X has no place for %lld (known %d, places %u)", item, n, (int)!!def, fit.count);
    if (fit.list && fit.list != fit.own) ((void (*)(void *))(B + 0x3A4CA0u))(fit.list);
    return ok;
}
static void *inv_of(u32 who) {
    const u64 part = ((u64 (*)(u32))(S.base + 0x1ADFF60u))(who);
    void *inv = part && readable(part + 0x18, 8) ? *(void **)(part + 0x18) : 0;
    return inv && readable((u64)inv, 0x20) ? inv : 0;
}
#endif
#ifdef VM_PC
extern "C" bool pc_give(u32 who, u32 item, u32 place);
extern "C" const u8 *pc_inv(u32 who);
#endif
static int l_give(lua_State *l) { // the player's number, item -> added. The places its kind may go to are in the game's
                                  // list; which one has room is the game's own check
    const u32 who = (u32)num(l, 1, 0, 4294967295., "the player's number"),
              item = (u32)num(l, 2, 1, 4294967295., "an item");
    const u64 cat = *(u64 *)(S.base + 0xDCEDB10u);
    bool ok = false;
    if (!readable(cat, 0x120)) {
        lua_pushboolean(l, 0);
        return 1;
    }
    auto find = [](const u8 *at, u32 n, u32 row, u32 key) -> const u8 * {
        if (!n || !readable((u64)at, (u64)n * row)) return 0;
        u32 lo = 0, hi = n;
        while (lo < hi) {
            const u32 m = (lo + hi) / 2;
            if (*(const u32 *)(at + m * row) < key)
                lo = m + 1;
            else
                hi = m;
        }
        return lo < n && *(const u32 *)(at + lo * row) == key ? at + lo * row : 0;
    };
    const u8 *rec = find(*(const u8 **)(cat + 0x58), *(u16 *)(cat + 0x60), 0x68, item),
             *kind = rec ? find(*(const u8 **)(cat + 8), *(u16 *)(cat + 0x10), 0x38, *(const u32 *)(rec + 0x14)) : 0;
    const u32 *way = kind ? *(const u32 **)(kind + 8) : 0;
    const u32 n = kind ? *(const u16 *)(kind + 0x10) : 0;
    if (n && n <= 256 && readable((u64)way, n * 8ull))
        for (u32 i = 0; i < n && !ok; i++)
            if (const void *def = inv_place(way[i * 2 + 1])) {
#ifdef VM_PC
                (void)def;
                ok = pc_give(who, item, way[i * 2 + 1]);
#else
                void *inv = inv_of(who);
                if (!inv) break;
                ok = inv_put(inv, item, 1, def);
#endif
            }
    lua_pushboolean(l, ok);
    return 1;
}
// ---- the game's sorted tables (items, looks, prices), after VISE's native_items.cpp (MIT): a changed copy takes the
// table's place, first the pointer, then the count. All of it is the game's own memory, a piece for each record: when
// the game empties a table it gives every piece back itself. Our own old copies go back after ten seconds
#ifdef VM_PC
static u8 *g_alloc(size_t n) {
    return (u8 *)h_alloc(n);
}
static void g_free(void *p) {
    h_free(p);
}
#else
static u8 *g_alloc(size_t n) {
    return ((u8 * (*)(u64))(S.base + 0x6B700u))(n);
}
static void g_free(void *p) {
    ((void (*)(void *))(S.base + 0x3A4CA0u))(p);
}
#endif
static struct old_t {
    u8 *at;
    i64 when;
} olds[64];
struct mine_t {
    u64 head;
    u8 *at;
};
static mine_t mines[16];
static u32 blk_all;
enum { BLK_MAX = 4 << 20 };
static void olds_tick() {
    const i64 t = now_us();
    for (auto &o : olds)
        if (o.at && t - o.when > 10000000) {
            u8 *p = o.at;
            o.at = 0;
            g_free(p);
        }
}
static u8 *block(u32 n) {
    if (blk_all + n > BLK_MAX) return 0;
    u8 *p = g_alloc(n);
    if (p) blk_all += n;
    return p;
} // for things the game keeps
static int l_block(lua_State *l) {
    size_t n;
    const void *d = luaL_checkbuffer(l, 1, &n);
    u8 *p = n && n <= 1 << 20 ? block((u32)n) : 0;
    if (!p) {
        lua_pushnil(l);
        return 1;
    }
    memcpy(p, d, n);
    lua_pushnumber(l, (double)(u64)p);
    return 1;
}
static int l_table(lua_State *l) { // where pointer + count (u16) + room (u16) are, bytes of a row, rows in order (the
                                   // key is the first u32) [, take these out] -> done
    const u64 head = addr(l, 1);
    const u32 row = (u32)num(l, 2, 4, 256, "4..256");
    size_t bytes;
    const u8 *add = (const u8 *)luaL_checkbuffer(l, 3, &bytes);
    const bool out = lua_toboolean(l, 4);
    const u32 k = (u32)(bytes / row);
    auto no = [&](const char *why) {
        lua_pushboolean(l, 0);
        lua_pushstring(l, why);
        return 2;
    };
    if (!k || bytes % row) return no("bad rows");
    if (!readable(head, 12)) return no("cannot be read");
    if (!writable(head, 12)) return no("cannot be written");
    const u8 *was = *(const u8 **)head;
    const u16 n = *(const u16 *)(head + 8), room = *(const u16 *)(head + 10);
    if (!n || !readable((u64)was, (u64)n * row) || (u32)n + k > 0xFFFF) return no("its rows cannot be read");
    auto key = [&](const u8 *p) { return *(const u32 *)p; };
    for (u32 i = 1; i < k; i++)
        if (key(add + (i - 1) * row) >= key(add + i * row)) return no("rows not in order");
    u32 slot = 0;
    while (slot < 64 && olds[slot].at) slot++;
    u32 m = 0;
    while (m < 16 && mines[m].head && mines[m].head != head) m++;
    if (slot == 64 || m == 16) return no("too many changes at once");
    u8 *now = g_alloc(((size_t)n + k) * row);
    if (!now) return no("no memory");
    u32 c = 0, a = 0;
    for (u32 i = 0; i < n || a < k;) {
        const bool have = i < n, more = a < k;
        const u32 x = have ? key(was + (size_t)i * row) : 0, y = more ? key(add + a * row) : 0;
        if (have && (!more || x < y)) {
            memcpy(now + (size_t)c++ * row, was + (size_t)i++ * row, row);
            continue;
        }
        if (have && x == y) i++;
        if (!out) memcpy(now + (size_t)c++ * row, add + a * row, row);
        a++;
    }
    const u16 cc = (u16)c, rr = room >= n ? cc : room;
    if (cc < n) {
        __atomic_store_n((u16 *)(head + 8), cc, __ATOMIC_SEQ_CST);
    }
    __atomic_store_n((u8 **)head, now, __ATOMIC_SEQ_CST);
    __atomic_store_n((u16 *)(head + 8), cc, __ATOMIC_SEQ_CST);
    __atomic_store_n((u16 *)(head + 10), rr, __ATOMIC_SEQ_CST);
    if (mines[m].head == head && mines[m].at == was) olds[slot] = {(u8 *)was, now_us()};
    mines[m] = {head, now};
    lua_pushboolean(l, 1);
    return 1;
}
static int l_places(lua_State *l) { // a catalog, { key, place } pairs in the order of the keys -> done. The catalog is
                                    // { +0x10 room u32, +0x14 count u32, +0x18 -> places u32, counted from [0xE67DAC0]
                                    // }, the key is at +0x1C of what a place shows
    const u64 cat = addr(l, 1);
    size_t bytes;
    const u32 *add = (const u32 *)luaL_checkbuffer(l, 2, &bytes);
    const u32 k = (u32)(bytes / 8);
    auto no = [&](const char *why) {
        lua_pushboolean(l, 0);
        lua_pushstring(l, why);
        return 2;
    };
    if (!k || k > 1024 || bytes % 8) return no("bad rows");
    for (u32 i = 1; i < k; i++)
        if (add[i * 2 - 2] >= add[i * 2]) return no("rows not in order");
    const u64 db = *(const u64 *)(S.base + 0xE67DAC0u);
    if (!db || (cat & 7) || !readable(cat, 0x28) || !writable(cat + 0x10, 16)) return no("cannot be read");
    const u8 *c = (const u8 *)cat;
    const u32 room = *(const u32 *)(cat + 0x10), n = *(const u32 *)(cat + 0x14);
    const u32 *was = *(const u32 **)(cat + 0x18);
    if (c[0x20] != 1 || c[0x21] == 1 || !n || n > room || n >= 1 << 20 || ((u64)was & 3) ||
        !readable((u64)was, (u64)n * 4))
        return no("not ready");
    u32 slot = 0;
    while (slot < 64 && olds[slot].at) slot++;
    u32 m = 0;
    while (m < 16 && mines[m].head && mines[m].head != cat) m++;
    if (slot == 64 || m == 16) return no("too many changes at once");
    u32 *now = (u32 *)g_alloc(((size_t)n + k) * 4);
    if (!now) return no("no memory");
    u32 from = 0, to = 0;
    for (u32 i = 0; i < k; i++) {
        u32 lo = 0, hi = n;
        bool same = false;
        while (lo < hi) {
            const u32 mid = (lo + hi) / 2, o = was[mid];
            if (!o || !readable(db + o + 0x1C, 4)) {
                g_free(now);
                return no("a row cannot be read");
            }
            const u32 key = *(const u32 *)(db + o + 0x1C);
            if (key == add[i * 2]) same = true;
            if (key < add[i * 2])
                lo = mid + 1;
            else
                hi = mid;
        }
        if (lo < from) {
            g_free(now);
            return no("the game's rows are not in order");
        }
        memcpy(now + to, was + from, (size_t)(lo - from) * 4);
        to += lo - from;
        from = lo + (same ? 1 : 0);
        now[to++] = add[i * 2 + 1];
    }
    memcpy(now + to, was + from, (size_t)(n - from) * 4);
    to += n - from;
    __atomic_store_n((u64 *)(cat + 0x18), (u64)now, __ATOMIC_SEQ_CST);
    __atomic_store_n((u32 *)(cat + 0x14), to, __ATOMIC_SEQ_CST);
    __atomic_store_n((u32 *)(cat + 0x10), to,
                     __ATOMIC_SEQ_CST); // who reads takes the count first, then where: never more rows than there are
    if (mines[m].head == cat && mines[m].at == (const u8 *)was) olds[slot] = {(u8 *)was, now_us()};
    mines[m] = {cat, (u8 *)now};
    lua_pushboolean(l, 1);
    return 1;
}
static int l_items(lua_State *l) { // the player's number -> { item, ... } of everything the player owns | nil
    const u32 who = (u32)num(l, 1, 0, 4294967295., "the player's number");
#ifdef VM_PC
    const u8 *inv = pc_inv(who);
#else
    const u8 *inv = (const u8 *)inv_of(who);
#endif
    // boxes hang off it (+0x78 .. +0xD8): { class, list, count u16 }; each thing points at its row in the game's item
    // list (+0x38), the number is at +8 there. Seen on the PS5 2026-12-29
    if (!inv || !readable((u64)inv, 0xE0)) {
        lua_pushnil(l);
        return 1;
    }
    lua_newtable(l);
    int c = 0;
    for (u32 o = 0x78; o <= 0xD8; o += 8) {
        const u8 *box = *(const u8 *const *)(inv + o);
        if (((u64)box & 7) || !readable((u64)box, 0x18)) continue;
        const u8 *const *at = *(const u8 *const *const *)(box + 8);
        const u32 n = *(const u16 *)(box + 0x10);
        if (!n || n > 4096 || ((u64)at & 7) || !readable((u64)at, n * 8ull)) continue;
        for (u32 i = 0; i < n && c < 4096; i++) {
            const u8 *it = at[i];
            if (((u64)it & 7) || !readable((u64)it, 0x40)) continue;
            const u8 *def = *(const u8 *const *)(it + 0x38);
            if (((u64)def & 7) || !readable((u64)def, 12)) continue;
            lua_pushnumber(l, *(const u32 *)(def + 8));
            lua_rawseti(l, -2, ++c);
        }
    }
    return 1;
}
static int l_parts(lua_State *l) { // a car's id -> { part id, ... } of its model | nil
    const u32 id = (u32)num(l, 1, 0, 4294967295., "a car's id"), type = id >> 17 & 31;
    const u8 *T = (const u8 *)(S.base + 0xE76F6F0u + type * 0x238u);
    lua_pushnil(l);
    if (!readable((u64)T, 0x70)) return 1;
    const u32 n = *(const u32 *)(T + 0x14);
    const u8 col = T[0x4D];
    const u16 *ix = *(const u16 *const *)(T + 0x20);
    const u8 *pool = *(const u8 *const *)(T + 0x30);
    if (!n || n > 4096 || col == 0xFF || col >= n) return 1;
    const u64 at = (u64)(ix + (u64)(id & 0x1FFFF) * n + col);
    if (!readable(at, 2) || !readable((u64)pool + col * 16u, 16)) return 1;
    const u16 k = *(const u16 *)at;
    const u8 *first = *(const u8 *const *)(pool + col * 16u);
    const u32 size = *(const u32 *)(pool + col * 16u + 8);
    if (k == 0xFFFF || size < 0x158 || size > 0x100000) return 1;
    const u8 *rec = first + (u64)k * size;
    if (!readable((u64)rec + 0x14C, 12)) return 1;
    const u32 c = *(const u32 *)(rec + 0x14C);
    const u8 *row = *(const u8 *const *)(rec + 0x150);
    if (c > 4096 || (c && !readable((u64)row, c * 0x20ull))) return 1;
    lua_newtable(l);
    for (u32 i = 0; i < c; i++) {
        const u32 *p = *(const u32 *const *)(row + i * 0x20ull);
        lua_pushnumber(l, readable((u64)p, 4) ? *p : 0);
        lua_rawseti(l, -2, (int)i + 1);
    }
    return 1;
}
static int l_scan(lua_State *l) { // a kind (its record), heap 0 old / 1 young, from -> { object, ... }, from where next
                                  // | nil. The memory of the game's scripts, 1 MB a call, looking only
    const u64 kind = addr(l, 1);
    const int which = (int)num(l, 2, 0, 1, "0..1");
    const u32 from = (u32)num(l, 3, 0, 16777216., "a place"), size = which ? 2u << 20 : 16u << 20,
              end = from + (1u << 20) < size ? from + (1u << 20) : size;
    const u64 at = S.base + (which ? 0xE7C5210u : 0xE7C5280u);
    const u64 heap = readable(at, 8) ? *(const u64 *)at : 0;
    lua_newtable(l);
    int c = 0;
    if (!heap || (heap & 7) || (from & 0x3FFF)) return 1;
    for (u32 o = from; o < end; o += 0x4000) {
        if (!readable(heap + o, 0x4000)) continue;
        const u64 *q = (const u64 *)(heap + o);
        for (u32 i = 0; i < 0x800; i++)
            if ((q[i] & 0xFFFFFFFFFFFFFFull) == kind && c < 256) {
                lua_pushnumber(l, (double)(u64)(q + i));
                lua_rawseti(l, -2, ++c);
            }
    }
    if (end < size)
        lua_pushnumber(l, end);
    else
        lua_pushnil(l);
    return 2;
}
struct cb32 {
    u64 q[4];
};                                  // a call-back of the game (32 bytes, handed over by value); all zero = none
static int l_outfit(lua_State *l) { // 0, collection -> bool | 1, model hi, model lo, outfit -> 12 bytes | nil : asks
                                    // the game to load clothes, as its own commands do (script side = 6)
    const int op = (int)num(l, 1, 0, 1, "0..1");
    const u32 a = (u32)num(l, 2, 0, 4294967295., "a number");
    const cb32 none = {};
#ifdef VM_PC
    (void)none;
    if (!op) {
        lua_pushboolean(l, a == 0x10001);
        return 1;
    }
    if (num(l, 4, 0, 4294967295., "an outfit") != 77) {
        lua_pushnil(l);
        return 1;
    }
    lua_pushlstring(l, "\x4D\0\0\0\1\0\0\0\x25\0\3\xFF", 12);
    return 1;
#else
    if (!op) {
        lua_pushboolean(l, (((u8 (*)(u32, u32, cb32, cb32))(S.base + 0x5C48470u))(a, 6, none, none) & 1) != 0);
        return 1;
    }
    const u64 model = (u64)a << 32 | (u32)num(l, 3, 0, 4294967295., "a model");
    const u32 fit = (u32)num(l, 4, 0, 4294967295., "an outfit");
    alignas(16) u8 id[16] = {};
    alignas(16) u64 ctx[2] = {};
    bool took = false;
    void *lock = (void *)(S.base + 0xE6B6F10u);
    ((void (*)(void *))(S.base + 0x1050u))(lock);
    const u8 *set = ((const u8 *(*)(u64))(S.base + 0x2D4D5B0u))(model);
    const u32 n = set ? *(const u32 *)(set + 4) : 0;
    const u8 *row = n ? *(const u8 **)(set + 8) : 0;
    for (u32 i = 0; row && n <= 4096 && i < n && !took; i++)
        if (*(const u32 *)(row + i * 0x20ull) == fit) {
            ((void (*)(void *, u64, u32, u32))(S.base + 0x5C2F670u))(id, model, fit, 1);
            took = ((void *(*)(void *, u32, void *, cb32, cb32))(S.base + 0x1907E80u))(id, 6, ctx, none, none) != 0;
            break;
        }
    ((void (*)(void *))(S.base + 0x1000u))(lock);
    if (took)
        lua_pushlstring(l, (const char *)id, 12);
    else
        lua_pushnil(l);
    return 1;
#endif
}
static int l_launch(lua_State *l) { // script, entry, buffer | nil -> number of the new thread (0 = refused): starts one
                                    // of the game's loaded scripts, as START_NEW_SCRIPT_WITH_NAME_HASH does
    const u32 script = (u32)num(l, 1, 1, 4294967295., "a script"), entry = (u32)num(l, 2, 0, 4294967295., "an entry");
    size_t n = 0;
    const void *b = lua_isnoneornil(l, 3) ? 0 : luaL_checkbuffer(l, 3, &n);
    if (n & 7 || n > 65536) {
        lua_pushnumber(l, 0);
        return 1;
    }
#ifdef VM_PC
    lua_pushnumber(l, script == 0x17CA1D94 ? 500 + n + entry : 0);
    return 1;
#else
    void *own = 0;
    if (n) {
        own = g_alloc(n);
        if (!own) {
            lua_pushnumber(l, 0);
            return 1;
        }
        memcpy(own, b, n);
    }
    struct {
        u64 zero, entry, at, count;
    } packet = {0, entry, (u64)own, n >> 3};
    void *lock = (void *)(S.base + 0xE6B6F10u);
    ((void (*)(void *))(S.base + 0x1050u))(lock);
    const u32 thread = (*(u32(**)(u32, void *))(S.base + 0xAB66A40u))(script, &packet);
    ((void (*)(void *))(S.base + 0x1000u))(lock);
    if (packet.at) g_free((void *)packet.at);
    lua_pushnumber(l, thread);
    return 1;
#endif
}
static int l_sets(lua_State *l) { // 0 lists that hold this item, 1 nodes with this key : -> { address, ... }, { number
                                  // of the set, ... } | nil (not loaded)
    const int what = (int)num(l, 1, 0, 1, "0..1");
    const u32 want = (u32)num(l, 2, 1, 4294967295., "a hash");
    const u64 db = *(const u64 *)(S.base + 0xDCEF3D0u);
    if (!readable(db + 0x10, 12)) {
        lua_pushnil(l);
        return 1;
    }
    const u8 *rec = *(const u8 **)(db + 0x10);
    const u32 n = *(const u16 *)(db + 0x18);
    if (!n || n >= 4096 || !readable((u64)rec, n * 0x28ull)) {
        lua_pushnil(l);
        return 1;
    }
    enum { GOOD = 4096 };
    u64 *good = (u64 *)lua_newbuffer(l, GOOD * 8);
    memset(good, 0, GOOD * 8);
    auto ok = [&](const void *p, u64 size) {
        const u64 a = (u64)p;
        if (a < 0x10000 || a >> 47 || (a & 7)) return false;
        for (u64 q = a >> 14; q <= (a + size - 1) >> 14; q++)
            if (good[q % GOOD] != q) {
                if (!readable(q << 14 < a ? a : q << 14, 8)) return false;
                good[q % GOOD] = q;
            }
        return true;
    };
    lua_newtable(l);
    lua_newtable(l);
    int found = 0;
    u32 budget = 65536;
    u32 set = 0;
    auto put = [&](const u8 *at) {
        if (found >= 1024) return;
        found++;
        lua_pushnumber(l, (double)(u64)at);
        lua_rawseti(l, -3, found);
        lua_pushnumber(l, set);
        lua_rawseti(l, -2, found);
    };
    auto list = [&](const u8 *h) {
        const u8 *e = *(const u8 **)h;
        const u32 c = *(const u16 *)(h + 8);
        if (!c || c >= 4096 || !ok(e, c * 0x18ull)) return;
        for (u32 i = 0; i < c; i++)
            if (*(const u32 *)(e + i * 0x18) == want) {
                put(h);
                return;
            }
    };
    auto walk = [&](auto &self, const u8 *node, int deep) -> void {
        if (deep >= 10 || !budget || !ok(node, 0x38)) return;
        budget--;
        if (what) {
            if (*(const u32 *)node == want) put(node);
        } else
            list(node + 0x28);
        const u8 *const *kids = *(const u8 *const **)(node + 0x18);
        const u32 c = *(const u16 *)(node + 0x20);
        if (!c || c >= 4096 || !ok(kids, c * 8ull)) return;
        for (u32 i = 0; i < c; i++) self(self, kids[i], deep + 1);
    };
    for (; set < n; set++) {
        const u8 *r = rec + set * 0x28;
        if (!what) list(r + 0x18);
        const u8 *const *top = *(const u8 *const **)(r + 8);
        const u32 c = *(const u16 *)(r + 0x10);
        if (!c || c >= 4096 || !ok(top, c * 8ull)) continue;
        for (u32 i = 0; i < c; i++) walk(walk, top[i], 1);
    }
    return 2;
}
static int l_money(lua_State *l) {
    const int which = (int)num(l, 1, 0, 2, "0..2");
    const double want = luaL_checknumber(l, 2);
    if ((which == 2 && want) || !(want >= -100000000. && want <= 300000.) || (!which && want > 100000.)) {
        lua_pushnil(l);
        return 1;
    }
    long long n = (long long)want;
#ifdef VM_PC
    static long long pc[3] = {1000, 5000, 0};
    if (pc[which] + n < 0) {
        lua_pushnil(l);
        return 1;
    }
    pc[which] += n;
    lua_pushnumber(l, (double)(n ? n : pc[which]));
    return 1;
#else
    static const u32 PLACE[3] = {0x96F2DE61u, 0x545AA73Au, 0x3CC9BCDCu};
    const u32 CASH = 0x7C407083u, SPENT = 0x518E5C1Cu;
    const u64 B = S.base;
    long long res = 0;
    bool ok = false;
    {
        void *inv = 0;
        const u32 who = (u32)num(l, 3, 0, 4294967295., "the player's number");
        inv = inv_of(who);
        if (inv && readable((u64)inv, 0x20)) {
            const long long have = ((long long (*)(const void *, u32, u32))(B + 0x1ADDB30u))(inv, CASH, PLACE[which]);
            if (!n) {
                res = have;
                ok = true;
            } else {
                const void *def = inv_place(PLACE[which]);
                if (n > 0) {
                    ok = inv_put(inv, CASH, n, def);
                    res = n;
                } else if (have >= -n) {
                    alignas(16) static struct {
                        u32 cap, count;
                        mstack *list;
                        mstack own[4];
                    } plan;
                    memset(&plan, 0, sizeof plan);
                    plan.cap = 4;
                    plan.list = plan.own;
                    if (def && ((bool (*)(void *, u32, long long, void *, const void *, int))(B + 0x56C4210u))(
                                   inv, CASH, -n, &plan, def, 0)) {
                        void *tx = ((void *(*)(void *, int, u32, int))(B + 0x20D84B0u))(inv, 0, SPENT, 0);
                        int did = 0;
                        if (tx) {
                            for (u32 i = 0; i < plan.count; i++) {
                                const mstack &k = plan.list[i];
                                if (!k.used || k.amount <= 0) continue;
                                static struct {
                                    u64 type, x, reason, id[2];
                                    long long amount;
                                    u64 kind;
                                } w;
                                w = {B + 0xA25D680u, 0, SPENT, {k.id[0], k.id[1]}, k.amount, CASH};
                                ((void (*)(void *, const void *, int))(B + 0x56C4680u))(tx, &w, 0);
                                did++;
                            }
                            ok = did && ((bool (*)(void *, void *))(B + 0x1EC3C60u))(inv, tx);
                            if (!ok) {
                                ((void (*)(void *))(B + 0x3A19EA0u))(tx);
                                ((void (*)(void *))(B + 0x20D4FF0u))(tx);
                            }
                        }
                        res = n;
                    }
                    if (plan.list && plan.list != plan.own) ((void (*)(void *))(B + 0x3A4CA0u))(plan.list);
                }
            }
        }
    }
    if (ok)
        lua_pushnumber(l, (double)res);
    else
        lua_pushnil(l);
    return 1;
#endif
}
#pragma clang attribute push(__attribute__((minsize)),                                                                 \
                             apply_to = function) // started once or a few times a frame: small instead of fast
#include "plug.h"
#include "hold.h"
#include "prow.h"
#pragma clang attribute pop
#define OWN_STACK 0x40000u
static u8 *own_stack;
#include "marks.h"
static int l_boot(lua_State *l) {
    luaL_openlibs(l);
    lua_newtable(l);
    static const luaL_Reg F[] = {{"native", l_native},
                                 {"resolve", l_resolve},
                                 {"read", l_read},
                                 {"read_string", l_read_string},
                                 {"joaat", l_joaat},
                                 {"joaat_lit", l_joaat_lit},
                                 {"mm3_64", l_mm3},
                                 {"log", l_log},
                                 {"ticks", l_ticks},
                                 {"now", l_now},
                                 {"text", l_text},
                                 {"out", l_out},
                                 {"snd", l_snd},
                                 {"snd_on", l_snd_on},
                                 {"pic", l_pic},
                                 {"pose", l_pose},
                                 {"pose_off", l_pose_off},
                                 {"pad", l_pad},
                                 {"load", l_load},
                                 {"wish", l_wish},
#ifdef VM_PC
                                 {"box", l_box}, // writes into the game's script heap: only when asked for
#endif
                                 {"poke", l_poke},
                                 {"bone_n", l_bone_n},
                                 {"near", l_near},
                                 {"rows", l_rows},
                                 {"owners", l_owners},
                                 {"entity", l_entity},
                                 {"object", l_object},
                                 {"tel", l_tel},
                                 {"vmobj", l_vmobj},
                                 {"why", l_why},
                                 {"pixels", l_pixels},
                                 {"canvas", l_canvas},
                                 {"plug_hud", l_plug_hud},
                                 {"budget", l_budget},
                                 {"give", l_give},
                                 {"block", l_block},
                                 {"table", l_table},
                                 {"places", l_places},
                                 {"sets", l_sets},
                                 {"items", l_items},
                                 {"parts", l_parts},
                                 {"scan", l_scan},
                                 {"newlabel", l_newlabel},
                                 {"outfit", l_outfit},
                                 {"launch", l_launch},
                                 {"money", l_money},
                                 {"label", l_label},
                                 {"hud", l_hud},
                                 {"may", l_may},
                                 {"prows", l_prows},
                                 {"scene", l_scene},
                                 {"texswap", l_texswap},
                                 {"mrows", l_mrows},
                                 {"rowpic", l_rowpic},
                                 {"raster_font", l_raster_font},
                                 {"raster", l_raster},
                                 {"texset", l_texset},
                                 {"mark", l_mark},
                                 {"hold", l_hold},
                                 {"phrows", l_phrows},
                                 {"mark_swap", l_mark_swap},
                                 {"shop_items", l_shop_items},
                                 {"shop_seen", l_shop_seen},
                                 {"own_items", l_own_items},
                                 {"own_pays", l_own_pays},
                                 {"own_file", l_own_file},
                                 {"racks", l_racks},
                                 {"setrow", l_setrow},
                                 {"quiet", l_quiet},
                                 {"letters", l_letters},
                                 {"gfont", l_gfont},
                                 {"pict", l_pict},
                                 {"visit", l_visit},
                                 {"engine", l_engine},
                                 {"glass", l_glass},
                                 {"bend", l_bend},
                                 {"thrown", l_thrown},
                                 {"who", l_who},
                                 {"plug_want", l_plug_want},
                                 {"plug_event", l_plug_event},
                                 {"who_stats", l_who_stats},
                                 {"door", l_door}};
    for (auto &f : F) {
        lua_pushcfunction(l, f.func, f.name);
        lua_setfield(l, -2, f.name);
    }
    lua_pushnumber(l, (double)S.base);
    lua_setfield(l, -2, "base");
    lua_newtable(l); // what scripts see: safe libraries only
    static const char *const G[] = {
        "assert", "error",  "ipairs",       "next",         "pairs",    "pcall",    "rawequal", "rawget", "rawlen",
        "rawset", "select", "setmetatable", "getmetatable", "tonumber", "tostring", "type",     "typeof", "unpack",
        "xpcall", "math",   "string",       "table",        "bit32",    "buffer",   "utf8",     "vector", "_VERSION"};
    for (auto g : G) {
        lua_getglobal(l, g);
        if (lua_istable(l, -1)) lua_setreadonly(l, -1, true);
        lua_setfield(l, -2, g);
    }
    lua_setreadonly(l, -1, true);
    lua_setfield(l, -2, "G");
    if (luau_load(l, "=prelude", (const char *)prelude_bc, prelude_bc_len, 0)) lua_error(l);
    lua_insert(l, -2);
    lua_call(l, 1, 5);
    r_emit = lua_ref(l, -1);
    lua_pop(l, 1);
    r_tick = lua_ref(l, -1);
    lua_pop(l, 1);
    r_stopall = lua_ref(l, -1);
    lua_pop(l, 1);
    r_stop = lua_ref(l, -1);
    lua_pop(l, 1);
    r_start = lua_ref(l, -1);
    lua_pop(l, 1);
    return 0;
}
static bool call(int ref, const char *s, double n,
                 int kind) { // kind 0 none, 1 string, 2 number; true when the function gave true
#ifdef VM_PC
    t_limit = now_us() + (kind == 1 ? 2000000 : 600000); // many tests share the PC
#else
    t_limit = now_us() + (kind == 1 ? 400000 : 60000);
#endif
    lua_getref(L, ref);
    if (kind == 1)
        lua_pushstring(L, s);
    else if (kind == 2)
        lua_pushnumber(L, n);
    bool ok = lua_pcall(L, kind ? 1 : 0, 1, 0) == 0, r = false;
    if (!ok) {
        S.faults++;
        const char *e = lua_tostring(L, -1);
        logz("core error:");
        if (e) logz(e);
    } else
        r = lua_toboolean(L, -1);
    lua_settop(L, 0);
    return ok && (r || kind != 1);
}
static void mail() {
    u32 q = __atomic_load_n(&S.seq, __ATOMIC_ACQUIRE);
    if (q == S.ack) return;
    S.name[sizeof S.name - 1] = 0;
    int r = -1;
    static mod *in; // a module on its way in, in parts
    if (S.op == OP_PUT && S.len && S.len <= S.mail_cap && S.off <= S.total && S.len <= S.total - S.off &&
        S.total <= (8u << 20)) {
        if (!S.off) {
            if (in) h_free(in);
            in = (mod *)h_alloc(sizeof(mod) + S.total);
            if (in) {
                in->len = 0;
                memcpy(in->name, S.name, sizeof in->name);
            }
        }
        mod *m = in;
        if (!m || m->len != S.off || strcmp(m->name, S.name))
            r = -1;
        else if (memcpy(m->bc + S.off, (void *)S.mail, S.len), m->len += S.len, m->len < S.total)
            r = 0;
        else {
            in = 0;
            for (mod **p = &mods; *p; p = &(*p)->next)
                if (!strcmp((*p)->name, S.name)) {
                    mod *o = *p;
                    *p = o->next;
                    h_free(o);
                    break;
                }
            m->next = mods;
            mods = m;
            r = 0;
        }
    } else if (S.op == OP_PIC && S.len && S.len <= S.mail_cap && S.off <= S.total && S.len <= S.total - S.off)
        r = pic_part();
    else if (S.op == OP_MODEL && S.len && S.len <= S.mail_cap && S.off <= S.total && S.len <= S.total - S.off &&
             S.total <= (32u << 20))
        r = model_part();
    else if (S.op == OP_TEX && S.len && S.len <= S.mail_cap && S.off <= S.total && S.len <= S.total - S.off)
        r = tex_part();
    else if (S.op == OP_START)
        r = call(r_start, S.name, 0, 1) ? 0 : -1;
    else if (S.op == OP_STOP)
        r = call(r_stop, S.name, 0, 1) ? 0 : -1;
    else if (S.op == OP_STOP_ALL)
        r = call(r_stopall, 0, 0, 0) ? 0 : -1, plugs_stop(), hold_end(), flow_leave(), swap_out(), vfs_out(), gf_stop();
    else if (S.op == OP_FILE)
        r = file_part();
    else if (S.op == OP_VFS && S.len && S.len <= S.mail_cap && S.off <= S.total && S.len <= S.total - S.off &&
             S.total <= (32u << 20))
        r = vfs_part();
    else if (S.op == OP_PLUG && !S.len)
        r = plug_out(S.name);
    else if (S.op == OP_PLUG && S.len == sizeof(vm_plug_in))
        r = plug_start(S.name, (const vm_plug_in *)S.mail);
    S.result = r;
    __atomic_store_n(&S.ack, q, __ATOMIC_RELEASE);
}
// The game hangs what a command loads on the owner of the running script and does not look whether there is one:
// without it the first effect of a flight was the end of the game (2026-12-28 18:46, 0x28D1370 with 0).
static bool owned(u8 *th) {
#ifdef VM_PC
    return pc_owned();
#else
    u8 *fs;
    __asm__("mov %%fs:0, %0" : "=r"(fs));
    return *(u8 **)(fs - 0x180) == th && ((u64 (*)())(S.base + 0x28D14D0u))() != 0;
#endif
}
// One frame of the mods. The game runs its scripts on several threads with stacks of their own size, and one command
// alone can take 35 KB ("closest car"): so the mods get a stack of their own.
static i64 f_t0;
static void frame() {
    const i64 t0 = f_t0;
#ifndef VM_PC
    S.stack_lo = (u64)__builtin_frame_address(0);
#endif
    if (!L) {
        L = lua_newstate(l_alloc, 0);
        if (L) {
            lua_callbacks(L)->interrupt = on_interrupt;
            t_limit = t0 + 1000000;
            lua_pushcfunction(L, l_boot, "boot");
            if (lua_pcall(L, 0, 0, 0)) {
                const char *e = lua_tostring(L, -1);
                logz("boot failed:");
                logz(e ? e : "?");
                S.on = 0;
            } else
                logz("VISL core ready");
            lua_settop(L, 0);
        } else {
            logz("no memory for Luau");
            S.on = 0;
        }
        t_last = t0;
    }
    if (S.on) {
        mt_begin(t0);
        mail();
        pixels_tick();
        fit_tick();
        gf_tick();
        olds_tick();
        mrows_tick();
        tex_hold();
        swap_tick();
        vfs_tick();
        wish_old();
        double dt = (double)(t0 - t_last) / 1000.0;
        t_last = t0;
        if (dt < 0) dt = 0;
        if (dt > 250) dt = 250;
        plugs_events();
        call(r_tick, 0, dt, 2);
        plugs_tick(t0);
        hold_tick(now_us(), dt);
        const i64 t1 = now_us();
        mt_end(t1);
        S.ticks++;
        S.last_us = (u32)(t1 - t0);
        if (S.last_us > S.max_us) S.max_us = S.last_us;
    }
}
#ifndef VM_PC
static __attribute__((noinline)) void on_stack(void (*fn)(), u8 *top) {
    __asm__ volatile("mov %%rsp, %%rbx\n\tmov %1, %%rsp\n\tcall *%0\n\tmov %%rbx, %%rsp"
                     :
                     : "r"(fn), "r"(top)
                     : "rbx", "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "memory", "cc", "xmm0",
                       "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
                       "xmm12", "xmm13", "xmm14", "xmm15");
}
static void stack_note(u64 sp) { // how big the game's stacks are where scripts run: every new one once in the log
    static struct {
        u64 lo, hi;
    } st[12];
    static u32 n;
    for (u32 i = 0; i < n; i++)
        if (sp >= st[i].lo && sp < st[i].hi) return;
    if (n == 12) return;
    void *lo = 0, *hi = 0;
    int pr = 0;
    if (sceKernelQueryMemoryProtection((void *)sp, &lo, &hi, &pr)) return;
    st[n].lo = (u64)lo;
    st[n].hi = (u64)hi;
    n++;
    S.stack_room = (u32)(sp - (u64)lo);
    logv("the game's stack %u: %u KB free of %u KB", n, S.stack_room >> 10, (u32)(((u64)hi - (u64)lo) >> 10));
}
#endif
// the script that carries us has ended (or the game started it anew): no reason to wait for it
static bool pin_ended() {
#ifdef VM_PC
    return false;
#else
    const u8 *t = (const u8 *)S.pin;
    if (!readable((u64)t, 0x18) || t[0x10] != 1) return true;
    const u64 i = *(const u64 *)(t + 8);
    return !readable(i + 0x350, 4) || *(const u32 *)(i + 0x350) != S.pin_id;
#endif
}
extern "C" void vm_tick(u8 *th, u32 id) {
    if (!__atomic_load_n(&S.on, __ATOMIC_ACQUIRE) || S.magic != VM_MAGIC) return;
    __atomic_add_fetch(&S.visits, 1, __ATOMIC_RELAXED);
    if (th[0x10] != 1) return;
#ifndef VM_PC
    {
        const u8 *info = *(u8 **)(th + 8);
        id = info ? *(const u32 *)(info + 0x350) : 0;
    } // as the game's own id getter 0x28D14D0
#endif
    if (!id || id == 0xFFFFFFFFu) return; // the script must be running
    if (__atomic_exchange_n(&busy, 1, __ATOMIC_ACQUIRE)) {
        S.busy_skips++;
        return;
    } // a native may run scripts itself
    __atomic_store_n(&holder, me(), __ATOMIC_RELAXED);
#ifdef VM_PC
    u32 fr = pc_game_frame();
#else
    u32 fr =
        *(volatile u32 *)(S.base + 0xE799614u); // the game's frame counter: one up every frame, in slow motion too (its
                                                // clock hardly moves then); stands still while paused (0x113F19F)
#endif
    int k = 0;
    for (; k < 32 && S.seen[k].thread && !(S.seen[k].thread == (u64)th && S.seen[k].id == id); k++) {
    }
    if (k < 32) {
        S.seen[k].thread = (u64)th;
        S.seen[k].id = id;
        S.seen[k].visits++;
    }
    // one game script carries us: the same one every frame; another takes over when it was gone for 15 frames
    bool mine = S.pin == (u64)th && S.pin_id == id;
    static u32 lost;
    if (mine && fr != last_fr && !owned(th)) {
        mine = false;
        S.pin = 0;
        if (lost++ < 20) logv("script %u has no owner any more: another one carries the mods now", id);
        __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
        return;
    }
    if (!mine && (!S.pin || fr - S.pin_fr > 15 || (fr - S.pin_fr > 2 && pin_ended())) && owned(th)) {
        if (S.pin && lost < 20) {
            lost++;
            logv("script %u is gone: script %u carries the mods now", S.pin_id, id);
        }
        S.pin = (u64)th;
        S.pin_id = id;
        mine = true;
    }
    if (mine) {
        S.pin_fr = fr;
    }
    if (mine && fr != last_fr) {
        f_t0 = now_us();
#ifdef VM_PC
        if (S.on) {
            if (!L) heap_init();
            frame();
        }
#else
        stack_note((u64)__builtin_frame_address(0));
        if (S.on && !own_stack) {
            ctors();
            heap_init();
            own_stack = (u8 *)h_alloc(OWN_STACK);
            if (own_stack) {
                S.stack_end = (u64)own_stack;
                *(u64 *)own_stack = 0x4B434154534C5349ull;
            } else {
                logz("no memory for the mods' own stack: core stays off");
                S.on = 0;
            }
        }
        if (S.on) {
            on_stack(frame, (u8 *)((u64)(own_stack + OWN_STACK) & ~63ull));
            if (*(u64 *)own_stack != 0x4B434154534C5349ull) {
                S.on = 0;
                S.faults++;
                logz("the mods' own stack was too small: stopped");
            }
        }
#endif
        last_fr = fr;
    }
    if (S.on) {
        wish_tick(th, fr);
        gift_tick(th);
        each_tick(th);
        visit(th);
    }
    __atomic_store_n(&holder, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
}
