// ---- mod textures (.dgtex): the payload makes one PS5 pool file of them (textures.hpp); here the game takes it in
// through its own function that adds a pool. Only the list comes from memory; the pixels stay on the disk: vm_tex_go
// stands in for the game's reader (RVA 0x8E0800), for our file only.
struct tex_pool {
    u32 id, z;
    u64 pos, size, time;
    i32 fd;
    u32 n;
    u64 sig, pool, pad;
}; // begins like the game's own file handle; the list follows. Never given back
typedef char tex_pool_64[sizeof(tex_pool) == 64 ? 1 : -1];
extern "C" __attribute__((section(".text.entry"), used)) void vm_tex_go(tex_pool *h, u64 off, u8 *to, u64 at,
                                                                        u64 size) {
#ifndef VM_PC
    ((void (*)(int))(S.base + 0x219A830u))(1); // the place for the pixels is on the shared list of orders: send it and
                                               // wait, as in vm_mem_go (the caller holds the lock)
#endif
    const i64 t = now_us();
    u64 n = 0;
    while (n < size) {
        const i64 k = sceKernelPread(h->fd, to + at + n, size - n, (i64)(off + n));
        if (k <= 0) {
            S.tex_err = k ? (u32)k : 1;
            __atomic_add_fetch(&S.tex_bad, 1, __ATOMIC_RELAXED);
            break;
        }
        n += (u64)k;
    }
    const u32 us = (u32)(now_us() - t);
    if (us > S.tex_us) S.tex_us = us;
    S.tex_bytes += n;
    __atomic_add_fetch(&S.tex_n, 1, __ATOMIC_RELAXED);
}
// where it is, for the log if the game stops in the middle of it
enum { TS_NONE, TS_LETTER, TS_OPEN, TS_COMPARE, TS_LOOK, TS_MOUNT, TS_ENTRY, TS_TABLE, TS_FIND, TS_DONE };
#define TSTEP(n) __atomic_store_n(&S.tex_step, (u32)(n), __ATOMIC_SEQ_CST)
#ifndef VM_PC
// the game takes memory from the pool of the running thread. A texture list lives as long as the game: it must come
// from the main one, as when the game adds its own lists
struct main_pool {
    u64 *at, was;
    bool on;
    main_pool(bool say = true) {
        u8 *t;
        __asm__("mov %%fs:0, %0" : "=r"(t));
        at = (u64 *)(t - 0x140);
        was = *at;
        const u64 m = *(u64 *)(S.base + 0xE7911A8u);
        on = t[-0xAD0] && m;
        if (say)
            logv("textures: thread pool %llx, main pool %llx%s", (unsigned long long)(t[-0xAD0] ? was : 0),
                 (unsigned long long)m,
                 !on        ? ""
                 : was == m ? ", the same"
                            : ", main one used");
        if (on) *at = m;
    }
    ~main_pool() {
        if (on) *at = was;
    }
};
#endif
static int tex_mount(tex_pool *h, u64 *V) { // V: the two values of the small stub in front of the reader
#ifndef VM_PC
    // never look at the game's code from in here: it may only run, reading it ends the game (2026-12-28). The payload
    // has checked it (tex_hook)
    const u64 B = S.base;
    u32 *cnt = (u32 *)(B + 0xE376BF0u);
    u64 *list = (u64 *)(B + 0xE376C00u), *dev = (u64 *)(B + 0xE376BE8u);
    const u8 *data = (u8 *)(h + 1);
    const u32 len = 16 + 24 * h->n;
    if (!(*(u8 *)(B + 0xE55D398u) & 1) || !*cnt || *cnt > 200 || !*dev) {
        logv("textures: the game's texture list is not as expected (%u)", *cnt);
        return -6;
    }
    TSTEP(TS_LOOK);
    u64 (*find)(u64) = (u64 (*)(u64))(B + 0x2917FA0u);
    const u64 *key = (const u64 *)(data + 16 + 16 * h->n);
    u32 had = 0;
    for (u32 i = 0; i < h->n; i++) had += find(key[i]) != 0;
    alignas(32) u8 e[0x200] = {};
    snprintf((char *)e, 0x90, "memory:$0x%llx,%u,0:/visltextures.ttpf", (unsigned long long)data, len);
    *(u32 *)(e + 0x90) = 0x1EB;
    main_pool mp;
    TSTEP(TS_MOUNT);
    const u32 was = *cnt;
    const u64 d0 = *dev;
    ((bool (*)(void *, void *))(B + 0x3817A40u))(0, e);
    *dev = d0;
    TSTEP(TS_ENTRY);
    if (*cnt != was + 1) {
        logv("textures: the game did not take the list (%u -> %u)", was, *cnt);
        return -7;
    }
    u8 *p = (u8 *)list[was];
    if (*(u32 *)(p + 0x20) != h->n || *(u64 *)(p + 8) != (u64)data) {
        logz("textures: the new list looks wrong, it is taken out again");
        p[0x30] = 0;
        *(u64 *)(p + 8) = ~0ull;
        return -8;
    }
    h->pool = (u64)p;
    V[1] = (u64)&vm_tex_go;
    __atomic_store_n(&V[0], (u64)h, __ATOMIC_SEQ_CST);
    __atomic_store_n((u64 *)(p + 8), (u64)h, __ATOMIC_SEQ_CST);
    // Loading a save: the game throws out every list behind the ones it started with, and stops when one of their
    // textures is still held (crash of 2026-12-28 19:19, function 0x6712070). The number it started with (low half of
    // 0xE556F48, good once 0xE556F4C is 1) goes up to ours: everything up to our list then stays in for good, like the
    // game's own. On the PS5 five of the game's lists sit in between (51 .. 55, ours is 56): the game adds them again
    // behind ours, and those go out as usual the next time
    u32 *start = (u32 *)(B + 0xE556F48u);
    if (*(volatile u8 *)(B + 0xE556F4Cu) != 1)
        logz("textures: the game has not counted its lists yet, ours will be among them");
    else {
        const u32 s0 = *start;
        if ((s0 & 0xFFFF) <= was && was - (s0 & 0xFFFF) <= 16) {
            *start = (s0 & 0xFFFF0000u) | (was + 1);
            logv("textures: the list stays in when a save is loaded (%u -> %u)", s0 & 0xFFFF, was + 1);
        } else
            logv(
                "textures: NOTE unexpected start of the lists (%u, ours is %u): do not load another save from the menu",
                s0 & 0xFFFF, was);
    }
    TSTEP(TS_TABLE);
    ((void (*)())(B + 0x84E06A0u))();
    TSTEP(TS_FIND); // the game's own "make the fast table again"
    u32 now = 0;
    for (u32 i = 0; i < h->n; i++) now += find(key[i]) != 0;
    logv("textures: %u in, the game finds %u of them (%u it had before), list %u of 255", h->n, now, had, was + 1);
    TSTEP(TS_DONE);
#endif
    return 0;
}
// The game drops a texture nobody holds: the suit went black, or stayed at its smallest version (2026-12-28). As VISE
// does (vise-textures, base_sets), but at the full level when they are small enough: a set of names is held through the
// game's own functions, as it holds its own. Level 0 = smallest version, 3 = all. hold(names, how many, level,
// priority, 0) -> set; is it loaded(number of the set)
static void tex_hold() {
#ifndef VM_PC
    static i64 next;
    static u64 owner;
    const i64 t = now_us();
    if (t < next) return;
    next = t + 250000;
    u64 *V = (u64 *)(S.base + VM_TEX_STUB + 0x60);
    if (V[0] <= 1) return;
    tex_pool *h = (tex_pool *)V[0];
    if (!h->pool) return;
    const u64 B = S.base, sets = *(u64 *)(B + 0xE556EA8u), first = *(u64 *)(B + 0xE556F70u);
    if (!sets || !first) return;
    if (owner && owner != sets) h->pad = 0;
    owner = sets;             // the game made its sets anew: ask again
    u32 *id = (u32 *)&h->pad; // [0] number of the last set, [1] 1 = said that it is loaded
    if (id[0]) {
        if (!id[1] && ((bool (*)(u32))(B + 0x695730u))(id[0])) {
            id[1] = 1;
            logz("textures: all held and loaded");
        }
        return;
    }
    const u32 cap = *(u32 *)(sets + 0xC), used = *(u32 *)(sets + 0x10), need = (h->n + 255) / 256;
    if (cap > 0xFFFF || used + need + 64 > cap) {
        static bool said;
        if (!said) logv("textures: no free set to hold them (%u of %u)", used, cap);
        said = true;
        return;
    }
    const u64 *key = (const u64 *)((u8 *)(h + 1) + 16 + 16 * h->n);
    const u32 level = h->size <= (64u << 20) ? 3 : 0;
    for (u32 i = 0; i < h->n; i += 256) {
        const u64 s = ((u64 (*)(const u64 *, u32, u32, u32, u32))(B + 0x17AC2F0u))(
            key + i, h->n - i < 256 ? h->n - i : 256, level, 0, 0);
        if (s) id[0] = (u32)((s - first) >> 4) + 1 | level << 29;
    }
    logv("textures: asked the game to hold %u at level %u (set %x, %u of %u in use)", h->n, level, id[0], used, cap);
#endif
}
static int
tex_part() { // letter: sig, size of the file, then the head of the pool (list + keys). 0 taken, 2 already there
    static tex_pool *in;
    static u32 got;
    if (!S.off) {
        if (S.total < 56 || S.total > (1u << 20) || !S.grow_fn) return -1;
        in = (tex_pool *)((void *(*)(void *, u64, u64))S.grow_fn)((void *)S.grow_self, 48 + S.total, 64);
        got = 0;
        if (!in) {
            logz("textures: the game has no memory left");
            return -1;
        }
        memset(in, 0, 48);
    }
    if (!in || S.off != got) return -1;
    memcpy((u8 *)in + 48 + S.off, (void *)S.mail, S.len);
    got += S.len;
    if (got < S.total) return 0;
    TSTEP(TS_LETTER);
    tex_pool *h = in;
    in = 0;
    const u64 sig = *(u64 *)((u8 *)h + 48), size = *(u64 *)((u8 *)h + 56);
    const u8 *data = (u8 *)(h + 1);
    h->sig = sig;
    h->pool = h->pad = 0;
    h->size = size;
    h->n = *(u32 *)(data + 8);
    if (*(u32 *)data != 0x46505445u || !h->n || S.total != 16 + 16 + 24ull * h->n) {
        logz("textures: the list is damaged");
        return -1;
    }
#ifdef VM_PC
    u64 *V = pc_tex_values();
#else
    u64 *V = (u64 *)(S.base + VM_TEX_STUB + 0x60);
#endif
    if (V[0] > 1) {
        V[1] = (u64)&vm_tex_go;
        const bool same = ((tex_pool *)V[0])->sig == sig;
        logz(same ? "textures: still in from before"
                  : "textures: others are in from before, the new ones come with the next start of the game");
        return same ? 2 : -9;
    }
    TSTEP(TS_OPEN);
    h->fd = sceKernelOpen(S.name, 0, 0);
    if (h->fd < 0) {
        logv("textures: the game may not open %s (%x)", S.name, (u32)h->fd);
        return -4;
    }
    TSTEP(TS_COMPARE);
    u8 b[256];
    for (u32 o = 0; o < 16 + 24 * h->n; o += sizeof b) {
        const u32 n = 16 + 24 * h->n - o < sizeof b ? 16 + 24 * h->n - o : (u32)sizeof b;
        if (sceKernelPread(h->fd, b, n, o) != (i64)n || memcmp(b, data + o, n)) {
            logz("textures: the file does not fit its list");
            return -5;
        }
    }
    return tex_mount(h, V);
}
// ---- the pixels of a mod in the place of one of the game's own textures (ViceHook's textureReplace, textureSwap*).
// The payload writes them into a file, in the form that texture has in its store (payload/repaint.hpp); every read of
// the game that lies inside such a texture is answered from there. The store itself is never changed, and with the last
// one gone nobody looks at the reads any more.
struct tex_swap {
    volatile u64 h;
    u64 off, size, first, last;
    i64 gone;
    u32 n;
    i32 fd;
    volatile u32 live, reads, bad;
};
enum {
    SWAPS = 32
}; // h: the game's file handle of the store. The list (2 KB of the game's memory) is made for the first one and stays
static tex_swap *volatile swaps;
static u8 *g_alloc(size_t n);
static u64 addr(lua_State *l, int i);
#ifdef VM_PC
extern "C" void pc_tex_game(void *, u64, u8 *, u64, u64);
extern u64 *pc_pools, pc_pool_n;
static bool can_close() {
    return true;
}
#define TEX_GAME pc_tex_game
#else
static bool can_close();
#define TEX_GAME ((void (*)(void *, u64, u8 *, u64, u64))(S.base + VM_TEX_STUB + VM_TEX_GAME))
#endif
extern "C" __attribute__((section(".text.entry"), used)) void vm_tex_swap(void *h, u64 off, u8 *to, u64 at, u64 size) {
    if (tex_swap *const list = swaps)
        for (u32 i = 0; i < SWAPS; i++) {
            tex_swap &w = list[i];
            if (__atomic_load_n(&w.live, __ATOMIC_ACQUIRE) != 1 || w.h != (u64)h || off < w.off || size > w.size ||
                off - w.off > w.size - size)
                continue;
#ifndef VM_PC
            ((void (*)(int))(S.base + 0x219A830u))(1); // as in vm_tex_go
#endif
            u64 n = 0;
            while (n < size) {
                const i64 k = sceKernelPread(w.fd, to + at + n, size - n, (i64)(off - w.off + n));
                if (k <= 0) break;
                n += (u64)k;
            }
            if (n == size) {
                __atomic_add_fetch(&w.reads, 1, __ATOMIC_RELAXED);
                return;
            }
            __atomic_add_fetch(&w.bad, 1, __ATOMIC_RELAXED);
            break; // not readable: the game's own then
        }
    TEX_GAME(h, off, to, at, size);
}
static u64 *tex_values() {
#ifdef VM_PC
    return pc_tex_values();
#else
    return (u64 *)(S.base + VM_TEX_STUB + 0x60);
#endif
}
static u64 swap_store(const tex_swap &w) { // the store in the game's list: as many textures, the same first and last
                                           // key -> its file handle | 0
#ifdef VM_PC
    const u64 *list = pc_pools;
    const u32 cnt = (u32)pc_pool_n;
#else
    const u64 *list = (const u64 *)(S.base + 0xE376C00u);
    const u32 cnt = *(volatile u32 *)(S.base + 0xE376BF0u);
#endif
    if (cnt > 255) return 0;
    for (u32 i = 0; i < cnt; i++) {
        const u8 *p = (const u8 *)list[i];
        if (!p || !p[0x30] || *(const u32 *)(p + 0x20) != w.n) continue;
        const u64 *key = *(const u64 *const *)(p + 0x10);
        if (key && key[0] == w.first && key[w.n - 1] == w.last) return *(const u64 *)(p + 8);
    }
    return 0;
}
static void swap_tick() { // the game may open its stores again; a file is closed two seconds after its last use
    if (!S.swap_want || !swaps) return;
    static i64 next;
    const i64 t = now_us();
    if (t < next) return;
    next = t + 500000;
    bool any = false;
    for (u32 i = 0; i < SWAPS; i++) {
        tex_swap &w = swaps[i];
        if (w.live == 1) {
            w.h = swap_store(w);
            any = true;
        } else if (w.live == 2 && t > w.gone) {
            if (can_close()) sceKernelClose(w.fd);
            w.live = 0;
        }
    }
    if (S.swap_in == 1) {
        u64 *V = tex_values();
        const u64 want = any ? (u64)&vm_tex_swap : 0;
        if (V[2] != want) __atomic_store_n(&V[2], want, __ATOMIC_SEQ_CST);
    }
}
static void swap_drop(u32 i) {
    if (!swaps) return;
    tex_swap &w = swaps[i];
    if (w.live == 1) {
        w.gone = now_us() + 2000000;
        __atomic_store_n(&w.live, 2u, __ATOMIC_SEQ_CST);
    }
}
static void swap_out() {
    for (u32 i = 0; i < SWAPS; i++) swap_drop(i);
    if (S.swap_in == 1) __atomic_store_n(&tex_values()[2], 0ull, __ATOMIC_SEQ_CST);
} // all mods end
static int l_texswap(lua_State *l) {
    // () -> hook (0 asked, 1 in, 2 refused), free for an order; (1, store, key, "Mod|picture.png" [, 0, bytes, address:
    // the picture is in memory]) or (2, store, "", "", place, bytes, address) orders -> its number | nil; (3, that
    // number) -> nil not yet | place in the list, 0 | nil, why; (4, place in the list) out -> true | false; (5, place
    // in the list) -> how often it was read, how often it could not be, is the store open | nil
    static u32 asked;
    static i64 since;
    const int op = (int)luaL_optinteger(l, 1, 0);
    if ((S.allow & MAY_SWAP) && (op == 1 || op == 2)) S.swap_want = 1;
    const u32 in = S.allow & MAY_SWAP ? S.swap_in : 2;
    const bool idle =
        S.sw_ack == S.sw_seq &&
        (!asked || now_us() - since > 30000000); // a mod that ended in between does not fetch what it ordered
    if (!op) {
        lua_pushnumber(l, in);
        lua_pushboolean(l, idle);
        return 2;
    }
    if (op <= 2) {
        const char *st = luaL_checkstring(l, 2), *f = luaL_optstring(l, 4, "");
        if (in == 2 || !idle || strlen(st) >= sizeof S.sw_store || strlen(f) >= sizeof S.sw_file) {
            lua_pushnil(l);
            return 1;
        }
        memcpy(S.sw_store, st, strlen(st) + 1);
        memcpy(S.sw_file, f, strlen(f) + 1);
        S.sw_kind = (u32)op;
        S.sw_key = op == 1 ? addr(l, 3) : 0;
        S.sw_off = op == 2 ? (u64)num(l, 5, 0, 1e15, "a place") : 0;
        S.sw_size = (u32)luaL_optnumber(l, 6, 0);
        S.sw_at = S.sw_size ? (u64)num(l, 7, 65536, 1.4e14, "an address") : 0;
        __atomic_store_n(&S.sw_seq, S.sw_seq + 1, __ATOMIC_SEQ_CST);
        asked = S.sw_seq;
        since = now_us();
        lua_pushnumber(l, asked);
        return 1;
    }
    if (op == 3) {
        lua_pushnil(l);
        if (asked != (u32)num(l, 2, 1, 4294967295., "an order")) {
            lua_pushnumber(l, -24);
            return 2;
        }
        if (S.sw_ack != S.sw_seq || (S.sw_res == 1 && !in)) return 1;
        asked = 0;
        if (S.sw_res != 1) {
            lua_pushnumber(l, (double)S.sw_res);
            return 2;
        }
        if (!swaps) {
            u8 *m = g_alloc(SWAPS * sizeof(tex_swap));
            if (!m) {
                lua_pushnumber(l, -25);
                return 2;
            }
            memset(m, 0, SWAPS * sizeof(tex_swap));
            __atomic_store_n(&swaps, (tex_swap *)m, __ATOMIC_SEQ_CST);
        }
        u32 i = 0;
        while (i < SWAPS && swaps[i].live) i++;
        if (i == SWAPS || in != 1) {
            lua_pushnumber(l, i == SWAPS ? -20 : -21);
            return 2;
        }
        tex_swap &w = swaps[i];
        for (u32 k = 0; k < SWAPS; k++)
            if (const tex_swap &o = swaps[k];
                o.live == 1 && o.off == S.sw_off && o.first == S.sw_first && o.n == S.sw_n) {
                lua_pushnumber(l, -22);
                return 2;
            }
        w.fd = sceKernelOpen(S.sw_file, 0, 0);
        if (w.fd < 0) {
            lua_pushnumber(l, -23);
            return 2;
        }
        w.off = S.sw_off;
        w.size = S.sw_size;
        w.first = S.sw_first;
        w.last = S.sw_last;
        w.n = S.sw_n;
        w.reads = w.bad = 0;
        w.h = swap_store(w);
        __atomic_store_n(&w.live, 1u, __ATOMIC_SEQ_CST);
        lua_pushnumber(l, i);
        lua_pushnumber(l, 0);
        return 2;
    }
    const u32 i = (u32)num(l, 2, 0, SWAPS - 1, "a place in the list");
    if (!swaps) {
        lua_pushnil(l);
        return 1;
    }
    if (op == 4) {
        const bool on = swaps[i].live == 1;
        swap_drop(i);
        lua_pushboolean(l, on);
        return 1;
    }
    if (swaps[i].live != 1) {
        lua_pushnil(l);
        return 1;
    }
    lua_pushnumber(l, swaps[i].reads);
    lua_pushnumber(l, swaps[i].bad);
    lua_pushboolean(l, swaps[i].h != 0);
    return 3;
}
