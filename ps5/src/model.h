enum {
    MAY_MAP = 1,
    MAY_SHOP = 2,
    MAY_STORY = 4,
    MAY_CRASH = 8,
    MAY_KIT = 16,
    MAY_HOLD = 32,
    MAY_ANIM = 64,
    MAY_PICT = 128,
    MAY_MENU = 256,
    MAY_SWAP = 512,
    MAY_SAVE = 1024,
    MAY_WATCH = 2048,
    MAY_PROW = 4096,
    MAY_MOUSE = 8192
};
// ---- mod models: the payload mails a .zdr / .ztyp in, the game loads it through its own streaming under a "memory:"
// path. Order and checks after VISE's stream_hook.cpp / object_spawn.cpp (letilav0, MIT). The bytes stay until the game
// ends: it may read them again.
enum { W_PED, W_CAR, W_OBJ }; // script task types of "create ..."
static const u64 TASK[3] = {0x50C400F33D4A0D55ull, 0xB160382E3F59FF92ull, 0x5A67CA801EB43EC7ull};
static const char *const WHAT[3] = {"people", "cars", "objects"};
#define MDL ((vm_mdl *)S.mdl)
static void logv(const char *f, ...) {
    char b[400];
    va_list a;
    va_start(a, f);
    int n = vsnprintf(b, sizeof b, f, a);
    va_end(a);
    if (n > 0) logs(b, n < 399 ? n : 399);
}
// what the game keeps each kind of file in: its ending on the PS5, the game's number for it, the version it wants (0:
// does not look), the store. Clips, graphs and bone masks (.zcd .mrf .zfd of a mod) go the same way as models; numbers
// read in the running game's data, 2026-12-29
static const struct {
    const char *end;
    u32 type, ver, store;
} KIND[] = {{".pdr", 2, 0xB1, 0xE792598u},
            {".ptyp", 0x4A, 0, 0xE6B73C0u},
            {".pcd", 0x43, 0x41, 0xE6B7988u},
            {".mrf", 0x40, 0, 0xE6C49D0u},
            {".pfd", 0x56, 6, 0xE6BDD10u}};
static int kind_of(const char *n) {
    const size_t l = strlen(n);
    for (int i = 0; i < 5; i++) {
        const size_t e = strlen(KIND[i].end);
        if (l > e && !strcmp(n + l - e, KIND[i].end)) return i;
    }
    return -1;
}
static int model_add(vm_mdl &m, int kind) { // -> 0, and m.idx = its streaming number
    const bool typ = kind == 1;
#ifdef VM_PC
    return pc_model(m.name, (void *)m.data, m.len, typ, &m.idx);
#else
    const u64 B = S.base;
    const u32 type = KIND[kind].type, ver = KIND[kind].ver;
    u8 *raw = *(u8 **)(B + 0xE758090u), *mod = *(u8 **)(B + 0xE555D70u + type * 8);
    if (!raw || *(u64 *)raw != B + 0xA3DCE90u) {
        logz("models: the game's file streamer is not as expected");
        return -2;
    }
    if ((u64)mod != B + KIND[kind].store || *(u32 *)(mod + 0x30) != type || *(u32 *)(mod + 0x2C) != ver) {
        logv("models: store %x is not as expected (%llx)", type, (unsigned long long)mod);
        return -3;
    }
    const u32 cap = *(u32 *)(mod + 0x10), cap2 = *(u32 *)(mod + 0x44), used = *(u32 *)(mod + 0x48);
    if (cap != cap2 || used >= cap) {
        logv("models: store %x has no room (%u of %u / %u)", type, used, cap, cap2);
        return -4;
    }
    char path[200];
    snprintf(path, sizeof path, "memory:$0x%llx,%u,0:/%s", (unsigned long long)m.data, m.len, m.name);
    const u16 e = ((u16 (*)(void *, const char *, int, int))(B + 0x135C480u))(raw, path, 1, 0xFF);
    if (e == 0xFFFF) {
        logv("models: %s: the game does not open it", m.name);
        return -5;
    }
    void **vt = *(void ***)raw;
    const int t = ((int (*)(void *, u32))vt[0x2B8 / 8])(raw, e);
    if (t != (int)type) {
        logv("models: %s: seen as type %x", m.name, t);
        return -6;
    }
    void **mv = *(void ***)mod;
    const bool wide = ((u8 *)mv)[-0x15] & 1;
    struct {
        u32 kind, pad;
        u64 hash;
    } key = {wide ? 4u : 3u, 0, 0};
    key.hash = wide ? ((u64 (*)(void *, u32))vt[0x2B0 / 8])(raw, e) : ((u32 (*)(void *, u32))vt[0x2A8 / 8])(raw, e);
    void *lock = (void *)(B + 0xE6B6F10u);
    ((void (*)(void *))(B + 0x1050))(lock);
    int r = 0;
    if ((((u32 (*)(void *, void *))mv[0x18 / 8])(mod, &key) & 0x3FFFFF) != 0x3FFFFF)
        r = -7;
    else {
        const u32 i = ((u32 (*)(u32))(B + 0x8ADCB80u))(e);
        if ((i & 0xFFFFFFF) == 0xFFFFFFF)
            r = -8;
        else {
            m.idx = i;
            if (typ) {
                struct {
                    u64 ext;
                    u32 z, idx;
                } q = {0x671EA456BA67AFB2ull, 0, i};
                ((void (*)(void *, void *, void *))(B + 0x66F0E80u))(0, 0, &q);
            }
        }
    }
    ((void (*)(void *))(B + 0x1000))(lock);
    if (r)
        logv("models: %s: %s", m.name, r == -7 ? "the game already has a file with this name" : "the game refused it");
    else
        logv("models: %s is in, number %u, %u of %u used", m.name, m.idx, used + 1, cap);
    return r;
#endif
}
static int model_part() { // 0 taken, 2 it was already there
    size_t n = strlen(S.name);
    if (n < 5 || n >= sizeof MDL[0].name) return -1;
    const int kind = kind_of(S.name);
    if (kind < 0 || (kind > 1 && !(S.allow & MAY_ANIM))) return -1;
    vm_mdl *m = 0;
    for (u32 i = 0; i < S.mdl_n; i++)
        if (!strcmp(MDL[i].name, S.name)) m = &MDL[i];
    if (!S.off) {
        if (m && m->idx) return 2;
        if (S.total < 32 || *(u32 *)S.mail != (kind == 3 ? 0x45566F4Du : 0x38435352u)) {
            logv("models: %s is not a game file", S.name);
            return -1;
        }
        if (m && m->len != S.total) return -1;
        if (!m) {
            if (S.mdl_n >= MDL_N || !S.grow_fn) {
                logv("models: the list is full (%u files), %s stays out", MDL_N, S.name);
                return -1;
            }
            void *d = ((void *(*)(void *, u64, u64))S.grow_fn)((void *)S.grow_self, S.total, 16);
            if (!d) {
                logz("models: the game has no memory left");
                return -1;
            }
            m = &MDL[S.mdl_n];
            memcpy(m->name, S.name, sizeof m->name);
            m->data = (u64)d;
            m->len = S.total;
            m->idx = 0;
            S.mdl_n++;
        }
        m->got = 0;
    }
    if (!m || m->idx || m->len != S.total || m->got != S.off) return -1;
    memcpy((u8 *)m->data + S.off, (void *)S.mail, S.len);
    m->got += S.len;
    return m->got < m->len ? 0 : model_add(*m, kind);
}
static int l_own_file(lua_State *l) { // n -> name, number, length | n, from, bytes -> those bytes | nil: no such file,
                                      // or it is not in the game
    const u32 i = (u32)num(l, 1, 0, MDL_N, "a number");
    if (i >= S.mdl_n || !MDL[i].idx) {
        lua_pushnil(l);
        if (i < S.mdl_n) {
            lua_pushboolean(l, true);
            return 2;
        }
        return 1;
    }
    const vm_mdl &m = MDL[i];
    if (lua_isnoneornil(l, 2)) {
        lua_pushstring(l, m.name);
        lua_pushnumber(l, m.idx);
        lua_pushnumber(l, m.len);
        return 3;
    }
    const u32 at = (u32)num(l, 2, 0, m.len, "inside the file"), n = (u32)num(l, 3, 0, m.len - at, "inside the file");
    memcpy(lua_newbuffer(l, n), (u8 *)m.data + at, n);
    return 1;
}
// The game's own "memory:" reader starts to copy at once. The place for the file was only written on the game's shared
// list of memory orders by then, and that list goes out with the next read from the disk: the copy ran into memory that
// was not there yet (crash of 2026-12-28). So: "start reading" of that reader (slot 0x248 of its function table) comes
// here first, the game's own "send the list and wait" runs, then the real one.
extern "C" __attribute__((section(".text.entry"), used)) bool vm_mem_go(void *dev, u8 *list) {
    const u64 B = S.base;
    void *lock = (void *)(B + 0xDF607B0u);
    u8 *fs;
    __asm__("mov %%fs:0, %0" : "=r"(fs));
    const i64 t = now_us();
    ((void (*)(void *))(B + 0x1050))(lock);
    *(volatile u64 *)(B + 0xDF607D0u) = *(u64 *)(fs - 0x10);
    ((void (*)(int))(B + 0x219A830u))(1);
    ((void (*)(void *))(B + 0x1000))(lock);
    const u32 us = (u32)(now_us() - t);
    if (us > S.mem_us) S.mem_us = us;
    __atomic_add_fetch(&S.mem_n, 1, __ATOMIC_RELAXED);
    return ((bool (*)(void *, u8 *))(B + 0x83FF820u))(dev, list);
}
// a "create ..." needs a number out of the running script's own table of tasks; small scripts do not have that task (0)
static u32 make_token(u8 *th, int kind) {
#ifdef VM_PC
    return pc_token();
#else
    static struct {
        u64 prog, at;
        u32 tok, kind;
    } had[64];
    static u32 next;
    static u8 said;
    const u64 type = TASK[kind];
    u8 *fs;
    __asm__("mov %%fs:0, %0" : "=r"(fs));
    if (!th || *(u8 **)(fs - 0x180) != th) return 0;
    u8 *f = *(u8 **)(th + 0x48);
    int k = 0;
    for (; k < 64 && !*(u64 *)(f + 0x18); k++) f -= 0x38;
    if (k == 64) return 0;
    const u64 p = *(u64 *)(f + 8);
    if (!p) return 0;
    for (auto &h : had)
        if (h.prog == p && h.kind == (u32)kind) {
            if (!h.tok || (readable(h.at, 8) && *(u64 *)h.at == type)) return h.tok;
            h.prog = 0;
        } // still the same script there?
    if (!readable(p + 0x144, 12)) return 0;
    const u32 n = *(u32 *)(p + 0x144);
    const u64 t = *(u64 *)(p + 0x148);
    u32 seen = 0, tok = 0;
    u64 at = 0;
    if (n && n <= 256 && readable(t, n * 24))
        for (u32 i = 0; i < n && !tok; i++) {
            const u64 mod = *(u64 *)(t + i * 24);
            const u32 a = *(u32 *)(t + i * 24 + 16), b = *(u32 *)(t + i * 24 + 20);
            if (b <= a || b - a > 200000 || !readable(mod + 0x30, 8)) continue;
            const u64 rec = *(u64 *)(mod + 0x30);
            if (!readable(rec, (u64)(b - a) * 0x88)) continue;
            for (u32 j = 0; j < b - a; j++, seen++)
                if (*(u64 *)(rec + j * 0x88ull + 0x10) == type && a + j) {
                    tok = a + j;
                    at = rec + j * 0x88ull + 0x10;
                    break;
                }
        }
    had[next++ % 64] = {p, at, tok, (u32)kind};
    if (tok || !(said >> kind & 1))
        if (next < 200)
            logv("%s: script %u: task number %u (%u tables, %u tasks looked at)", WHAT[kind], next, tok, n, seen);
    if (tok) said |= 1 << kind;
    return tok;
#endif
}
static void game_cmd(u32 rva, u64 *a, int c, u64 *r) {
    struct {
        void *args, *ret;
        i32 argc, pad;
    } x = {a, r, c, 0};
    const u32 was = S.now_native;
    S.now_native = rva;
#ifdef VM_PC
    pc_native(rva, &x);
#else
    ((void (*)(void *))(S.base + rva))(&x);
#endif
    S.now_native = was;
}
// The game's script heap may throw a task away while it still runs. VISE holds what a give or a create hands back until
// it is finished; the same here, with the game's own two functions (0x3DF5C10 makes a strong handle, 0xA4E110 lets it
// go), a minute each. Off with "hold" in off.txt.
static struct {
    u32 w[4];
    u64 heap;
    i64 until;
} tasks_held[32];
static u64 script_heap() {
#ifdef VM_PC
    return pc_heap();
#else
    u8 *fs;
    __asm__("mov %%fs:0, %0" : "=r"(fs));
    return *(u64 *)(fs - 0x198);
#endif
}
static void strong(u32 *w, u64 task) {
#ifdef VM_PC
    pc_strong(w, task);
#else
    if (task)
        ((void (*)(void *, u64))(S.base + 0x3DF5C10u))(w, task);
    else
        ((void (*)(void *))(S.base + 0xA4E110u))(w);
#endif
}
static bool hold_room() { // a full table would stop the game: ask first
    const u64 h = script_heap();
    if (!h) return false;
    const i64 now = now_us();
    for (auto &x : tasks_held)
        if (x.w[0] && x.heap == h && now > x.until) {
            strong(x.w, 0);
            x.w[0] = 0;
        }
    const u64 head = __atomic_load_n((u64 *)(h + 0x1620), __ATOMIC_ACQUIRE);
    if (!(~head & 0xFFFF00000000ull)) return false;
    for (auto &x : tasks_held)
        if (!x.w[0]) return true;
    return false;
}
static void hold(u64 task) {
    if (!(S.allow & MAY_HOLD) || task < 0x10000 || !hold_room()) return;
    for (auto &x : tasks_held)
        if (!x.w[0]) {
            memset(x.w, 0, sizeof x.w);
            strong(x.w, task);
            x.heap = script_heap();
            x.until = now_us() + 60000000;
            return;
        }
}
static int make_it(int kind, const u64 *in,
                   u32 tok) { // 1 made, 0 the model is not ready (asked for), -1 the game said no
    alignas(32) u64 r[16] = {};
    alignas(32) u64 q[4] = {in[0]};
    game_cmd(0x6CD0CD0u, q, 1, r);
    if (!(r[0] & 0xFF)) {
        r[0] = 0;
        game_cmd(0x6CD1E10u, q, 1, r);
        return 0;
    }
    alignas(32) u64 a[3][14] = {
        {in[0], in[1], in[2], in[3], 1, 0, 1, 0, 0, (u32)-15793149, 1, 0, 0, tok},
        {in[0], 0, 0, 0xFFFFFFFF00000000ull, in[1], in[2], in[3], 0x10100, 0, 0, 0xBF80000000000000ull, 0, 0, tok},
        {in[0], in[1], in[2], 0, 1, 0, in[3], 0, 0, 0, tok}}; // cells as in VISE's tracked_spawn.cpp
    static const u32 fn[3] = {0x6C59CB0u, 0x6D98BF0u, 0x6C18150u};
    memset(r, 0, sizeof r);
    game_cmd(fn[kind], a[kind], kind == W_OBJ ? 11 : 14, r);
    hold(r[0]);
    return r[0] ? 1 : -1;
}
// A model that only a request holds is there for ONE frame (seen on the console, the game's own props too), so the
// object is made in that very frame: what a mod asks for waits here and is looked at every frame.
static struct wish {
    u64 in[4];
    i64 until;
    u32 tries, id;
    int last, kind, state;
    char who[24];
} wishes[48]; // the suit has 32 parts; state: 1 waiting, 2 the game took it, 3 given up
static u32 wish_n, wish_ids;
static bool making;
static bool owned(u8 *th);
static void
wish_tick(u8 *th, u32 fr) { // comes by for every script; the first one that can make this kind does it, once a frame
    static u32 done[3];
    if (!wish_n) return;
    for (int kind = 0; kind < 3; kind++) {
        if (done[kind] == fr) continue;
        bool any = false;
        for (wish &w : wishes) any |= w.state == 1 && w.kind == kind;
        if (!any) continue;
        const u32 tok = make_token(th, kind);
        if (!tok || !owned(th)) continue;
        done[kind] = fr;
        for (wish &w : wishes) {
            if (w.state != 1 || w.kind != kind) continue;
            memcpy(S.now_mod, w.who, sizeof w.who);
            making = true;
            w.last = make_it(kind, w.in, tok);
            making = false;
            w.tries++;
            S.now_mod[0] = 0; // the crash warning names the mod that asked
            if (w.last == 1) {
                logv("%s: made after %u frames", WHAT[kind], w.tries);
                w.state = 2;
                wish_n--;
            }
        }
    }
}
// A plugin that makes things itself, as mods for the PC game do: it is called once a frame in every script that can
// make something (win/win.cpp, fixes/<Mod>.game line `script`). Off with "hold" in off.txt: without a strong handle the
// game could throw the task away.
static void (*each_fn)(void *);
static void *each_u;
extern "C" void visl_each(void (*fn)(void *), void *u) {
    each_fn = 0;
    each_u = u;
    each_fn = fn;
}
extern "C" u64 visl_heap() {
    return S.allow & MAY_HOLD ? script_heap() : 0;
}
extern "C" u64 visl_program() { // of the script that runs now
#ifdef VM_PC
    return 0;
#else
    u8 *fs;
    __asm__("mov %%fs:0, %0" : "=r"(fs));
    u8 *th = *(u8 **)(fs - 0x180);
    if (!th) return 0;
    u8 *f = *(u8 **)(th + 0x48);
    int k = 0;
    for (; k < 64 && !*(u64 *)(f + 0x18); k++) f -= 0x38;
    return k == 64 ? 0 : *(u64 *)(f + 8);
#endif
}
// A hold belongs to the heap of the script it was made in, and a mod may let it go while another script runs: then it
// waits here until one of its own heap comes by.
static struct {
    u32 w[4];
    u64 heap;
    bool gone;
} pins[64];
static u32 pins_gone;
extern "C" int visl_pin(u32 *w, u64 task) { // 4 words; task 0: let go. 1 done
    const u64 h = script_heap();
    if (!task) {
        if (!w[0]) return 1;
        for (auto &p : pins)
            if (p.w[0] == w[0] && !p.gone && p.heap == h) {
                p.w[0] = 0;
                strong(w, 0);
                w[0] = 0;
                return 1;
            }
        for (auto &p : pins)
            if (p.w[0] == w[0] && !p.gone) {
                p.gone = true;
                pins_gone++;
                break;
            }
        w[0] = 0;
        return 1; // one that is not ours is left alone
    }
    memset(w, 0, 16);
    if (task < 0x10000 || !(S.allow & MAY_HOLD) || !h || !(~*(volatile u64 *)(h + 0x1620) & 0xFFFF00000000ull))
        return 0;
    for (auto &p : pins)
        if (!p.w[0]) {
            strong(w, task);
            if (!w[0]) return 0;
            memcpy(p.w, w, 16);
            p.heap = h;
            p.gone = false;
            return 1;
        }
    return 0;
}
static __attribute__((noinline)) void pins_tick() {
    if (!pins_gone) return;
    const u64 h = script_heap();
    for (auto &p : pins)
        if (p.w[0] && p.gone && p.heap == h) {
            strong(p.w, 0);
            p.w[0] = 0;
            pins_gone--;
        }
}
static void each_tick(u8 *th) {
    if (!(S.allow & MAY_HOLD)) return;
    if (owned(th)) pins_tick();
    if (!each_fn) return;
    for (int k = 0; k < 3; k++)
        if (make_token(th, k)) {
            if (owned(th)) each_fn(each_u);
            return;
        }
}
// VISE::_GIVE_ITEM_TO_PED: an item for anyone, by the game's own command, with the task number of cars as in VISE's
// item_give.cpp
static struct gift {
    u64 a[10];
    i64 until;
    char who[24];
} gifts[16];
static u32 gift_n;
static bool gift_new(const u64 *a, int c) {
    const u64 fit = c > 4 ? (u32)a[4] : 2;
    const u32 item = (u32)a[2], n = (u32)a[3];
    if (c < 4 || c > 5 || !(a[0] | a[1]) || !item || !n || n > 65535 || fit > 3) return false;
    if (!(S.allow & MAY_HOLD)) {
        static bool said;
        if (!said) logv("giving an item needs the word hold in off.txt");
        said = true;
        return false;
    }
    static const u64 F[4] = {0, 1 | 1ull << 32, 1 | 2ull << 32, 2};
    for (gift &g : gifts)
        if (!g.until) {
            const u64 v[10] = {a[0], a[1], 0, 0, item, n | 0xFFFFFFFF00000000ull, 0xE4DF46D5ull << 32, F[fit], 0, 0};
            memcpy(g.a, v, sizeof v);
            memcpy(g.who, S.now_mod, sizeof g.who);
            g.who[23] = 0;
            g.until = now_us() + 3500000;
            gift_n++;
            return true;
        }
    return false;
}
static void gift_tick(u8 *th) {
    if (!gift_n) return;
    const u32 tok = make_token(th, W_CAR);
    const bool can = tok && owned(th) && hold_room();
    const i64 now = now_us();
    for (gift &g : gifts)
        if (g.until && (can || now > g.until)) {
            if (can) {
                alignas(32) u64 a[14], r[16] = {};
                memcpy(a, g.a, 80);
                a[9] = tok;
                memcpy(S.now_mod, g.who, sizeof g.who);
                game_cmd(0x6D860F0u, a, 10, r);
                S.now_mod[0] = 0;
                hold(r[0]);
                logv("item %x: %s", (u32)a[4], r[0] >= 0x10000 ? "given" : "the game refused it");
            } else
                logv("item %x: given up, no script can give it", (u32)g.a[4]);
            g.until = 0;
            gift_n--;
            if (can) return; // one a frame, a give takes the game long
        }
}
static void wish_old() {
    if (wish_n)
        for (wish &w : wishes)
            if (w.state == 1 && now_us() > w.until) {
                logv("%s: given up after %u frames: %s", WHAT[w.kind], w.tries,
                     !w.tries ? "no script can make them"
                     : w.last ? "the game refused it"
                              : "the model never got ready");
                w.state = 3;
                wish_n--;
            }
}
static u32 wish_new(int kind, const u64 *in,
                    int c) { // model, x y z, [objects: moving; else heading] -> number of the wish, 0 no
    if (c < 3 || !in[0]) return 0;
    float v[4];
    memcpy(v, in + 1, 12);
    memcpy(v + 3, in + 3, 4);
    for (int i = 0; i < 3; i++)
        if (!(fabsf(v[i]) < (i < 2 ? 32768.f : 2700.f))) return 0;
    if (kind != W_OBJ && (c < 4 || !(fabsf(v[3]) < 1e6f))) return 0;
    wish *f = 0;
    const u64 n[4] = {in[0], in[1], in[2] & 0xFFFFFFFFull, kind != W_OBJ ? (u32)in[3] : c > 3 && in[3] ? 1ull : 0};
    for (wish &w : wishes) {
        if (w.state == 1) {
            if (w.kind == kind && !memcmp(w.in, n, sizeof n)) return w.id;
        } else if (!f || w.id < f->id)
            f = &w;
    }
    if (!f) return 0;
    memcpy(f->in, n, sizeof n);
    f->until = now_us() + 3500000;
    f->tries = 0;
    f->last = 0;
    f->kind = kind;
    f->state = 1;
    f->id = ++wish_ids;
    memcpy(f->who, S.now_mod, sizeof f->who);
    f->who[23] = 0;
    wish_n++;
    return f->id;
}
static int wish_state(u32 id) {
    for (wish &w : wishes)
        if (id && w.id == id) return w.state;
    return 0;
}
