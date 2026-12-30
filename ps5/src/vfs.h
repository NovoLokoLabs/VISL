// ---- game files replaced by a mod: <mod>/mods/<place>/<path> stands in for the game's <place>:/<path>, as VISE's
// vise-vfs does it (letilav0, MIT). No code of the game is changed: the game keeps a list of places and who has their
// files, the newest is asked first. VISL puts one more on that list. It says "not here" for everything a mod does not
// bring; for the others it hands on to the game's own reader for files in memory ("memory:").
struct vfile {
    u64 key, data, base;
    u32 len, hits;
    char path[96];
}; // 128; key 0 = free place, written last
struct vplace {
    char *name;
    u16 ro, len;
    u32 pad;
    i32 cap, n;
    u64 *list;
}; // the game's list entry
#define VT_PRE 0x20
#define VT_LEN 0x290
#define VF_N 1024u // places in the table, half of them at most in use
struct vfs_t {
    u64 *vt, rest[7];
    u64 table[(VT_PRE + VT_LEN) / 8];
    void *real;
    u32 n, other_n;
    u64 sig;
    char other[8][128];
    vfile f[VF_N];
}; // begins as a device of the game; never given back
typedef char vfs_sizes[sizeof(vplace) == 32 && sizeof(vfile) == 128 ? 1 : -1];
#define VFS ((vfs_t *)S.vfs)
static u64 vhash(const char *p, u64 *base) { // small letters, / for \, no double /; "x:/a" and "x:a" are the same
    const u64 F = 14695981039346656037ull, P = 1099511628211ull;
    u64 h = F, b = F;
    char last = 0;
    for (; *p; p++) {
        char c = *p;
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c == '/' && (last == '/' || last == ':')) continue;
        h = (h ^ (u8)c) * P;
        b = c == '/' || c == ':' ? F : (b ^ (u8)c) * P;
        last = c;
    }
    if (base) *base = b;
    return h ? h : 1;
}
static vfile *vfind(vfs_t *v, const char *p, bool note) {
    u64 b;
    const u64 h = vhash(p, &b);
    for (u32 i = 0, k = (u32)h; i < VF_N; i++, k++) {
        vfile &f = v->f[k % VF_N];
        const u64 q = __atomic_load_n(&f.key, __ATOMIC_ACQUIRE);
        if (q == h) return &f;
        if (!q) break;
    }
    if (note && __atomic_load_n(&v->other_n, __ATOMIC_RELAXED) < 8)
        for (auto &f : v->f)
            if (f.key && f.base == b) { // the same file name in another folder: tells in the log when a mod's folders
                                        // are not the game's
                for (u32 i = 0; i < v->other_n && i < 8; i++)
                    if (!strcmp(v->other[i], p)) return 0;
                const u32 i = __atomic_fetch_add(&v->other_n, 1, __ATOMIC_RELAXED);
                if (i < 8) {
                    u32 k = 0;
                    for (; k < 127 && p[k]; k++) v->other[i][k] = p[k];
                    v->other[i][k] = 0;
                }
                break;
            }
    return 0;
}
static bool vname(vfs_t *v, const char *p, char *out, size_t n) { // the name the game's memory reader understands
    const vfile *f = vfind(v, p, false);
    if (!f) {
        if (memcmp(p, "memory:", 7)) return false;
        size_t k = 0;
        for (; k + 1 < n && p[k]; k++) out[k] = p[k];
        out[k] = 0;
        return true;
    }
    const char *b = f->path;
    for (const char *q = b; *q; q++)
        if (*q == '/' || *q == ':') b = q + 1;
    snprintf(out, n, "memory:$0x%llx,%u,0:/%s", (unsigned long long)f->data, f->len, b);
    return true;
}
static void vhit(vfs_t *v, const char *p) {
    if (vfile *f = vfind(v, p, false)) __atomic_add_fetch(&f->hits, 1, __ATOMIC_RELAXED);
}
#define VREAL(at) (*(u64 *)(*(u64 *)v->real + (at)))
static i64 vd_open(vfs_t *v, const char *p, int ro, int a, int b) {
    char n[256];
    if (!ro || !vname(v, p, n, sizeof n)) return -1;
    vhit(v, p);
    return ((i64 (*)(void *, const char *, int, int, int))VREAL(0x10))(v->real, n, ro, a, b);
}
static i64 vd_bulk(vfs_t *v, const char *p, u64 *off) {
    char n[256];
    if (!vname(v, p, n, sizeof n)) return -1;
    vhit(v, p);
    return ((i64 (*)(void *, const char *, u64 *))VREAL(0x30))(v->real, n, off);
}
static u64 vd_size(vfs_t *v, const char *p) {
    char n[256];
    return vname(v, p, n, sizeof n) ? ((u64 (*)(void *, const char *))VREAL(0xF8))(v->real, n) : 0;
}
static u64 vd_time(vfs_t *v, const char *p) {
    char n[256];
    return vname(v, p, n, sizeof n) ? ((u64 (*)(void *, const char *))VREAL(0x108))(v->real, n) : 0;
}
static char *vd_fix(vfs_t *v, char *to, int size, const char *p) {
    char n[256];
    if (size <= 0) return to;
    if (!vname(v, p, n, sizeof n)) {
        int k = 0;
        for (; k + 1 < size && p[k]; k++) to[k] = p[k];
        to[k] = 0;
        return to;
    }
    vhit(v, p);
    int k = 0;
    for (; k + 1 < size && n[k]; k++) to[k] = n[k];
    to[k] = 0;
    return to;
}
static u32 vd_attr(vfs_t *v, const char *p) {
    return vfind(v, p, true) ? 0x80u : 0xFFFFFFFFu;
}
// the game's list: held as the game holds it
static void vlock(bool in) {
#ifndef VM_PC
    ((void (*)(void *))(S.base + (in ? 0x1050u : 0x1000u)))((void *)(S.base + 0xDF5FF60u));
#endif
}
static int vplace_of(const vplace *m, int n,
                     const char *p) { // the longest name the path begins with, as the game looks it up
    int at = -1;
    u32 best = 0;
    for (int i = 0; i < n; i++) {
        const u32 l = m[i].len;
        if (l <= best || !m[i].name) continue;
        u32 k = 0;
        for (; k < l; k++) {
            char a = m[i].name[k], b = p[k];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a == '\\') a = '/';
            if (b == '\\') b = '/';
            if (a != b || !a) break;
        }
        if (k == l) {
            best = l;
            at = i;
        }
    }
    return at;
}
static void vtake(vplace &e, void *dev) {
    int k = 0;
    for (int i = 0; i < e.n; i++)
        if (e.list[i] != (u64)dev) e.list[k++] = e.list[i];
    __atomic_store_n(&e.n, k, __ATOMIC_RELEASE);
}
static bool vplaces(vplace *&m, int &n) {
    n = *(i32 *)(S.base + 0xDF5FF54u);
    m = *(vplace **)(S.base + 0xDF5FF58u);
    if (!m || n <= 0 || n > 4096) return false;
    return true;
}
static u64 vsig(const vplace *m, int n) {
    u64 h = (u64)n;
    for (int i = 0; i < n; i++)
        h = (h ^ (u64)m[i].name ^ ((u64)(u32)m[i].n << 48) ^ (m[i].n > 0 ? m[i].list[m[i].n - 1] : 0)) *
            1099511628211ull;
    return h ? h : 1;
}
static void vfs_tick() { // ours stays on top of every place it has a file for; the game adds places all the time
    vfs_t *v = VFS;
    if (!v || !v->n) return;
    vplace *m;
    int n;
    static u8 want[4096];
    int fresh = 0;
    u32 out = 0;
    static u32 out_was = ~0u;
    static u8 said;
    char first[96] = "", lost[96] = "";
    bool full = false;
    vlock(true);
    if (vplaces(m, n) && vsig(m, n) != v->sig) {
        memset(want, 0, (size_t)n);
        for (auto &f : v->f)
            if (f.key) {
                const int i = vplace_of(m, n, f.path);
                if (i < 0 || m[i].n <= 0) {
                    if (!out++) memcpy(lost, f.path, 96);
                } else
                    want[i] = 1;
            }
        for (int i = 0; i < n; i++)
            if (want[i] && m[i].list[m[i].n - 1] != (u64)v) {
                vplace &e = m[i];
                vtake(e, v);
                if (e.n >= e.cap) {
#ifdef VM_PC
                    u64 *l = (u64 *)pc_list((size_t)(e.n + 4) * 8);
#else
                    main_pool mp(false);
                    u64 *l = ((u64 * (*)(u64, u64))(S.base + 0x5D0100u))((u64)(e.n + 4) * 8, 8);
#endif
                    if (!l) {
                        full = true;
                        continue;
                    }
                    memcpy(l, e.list, (size_t)e.n * 8);
                    u64 *old = e.list;
                    e.list = l;
                    e.cap = e.n + 4;
#ifdef VM_PC
                    pc_unlist(old);
#else
                    ((void (*)(void *))(S.base + 0x3A4CA0u))(old);
#endif
                }
                e.list[e.n] = (u64)v;
                __atomic_store_n(&e.n, e.n + 1, __ATOMIC_RELEASE);
                if (!fresh++) {
                    u32 k = 0;
                    for (; k < 95 && k < e.len; k++) first[k] = e.name[k];
                    first[k] = 0;
                }
            }
        v->sig = full ? 0 : vsig(m, n);
    } else
        out = out_was;
    vlock(false);
    if (fresh) logv("files: in front of %d place%s of the game (%s ...)", fresh, fresh == 1 ? "" : "s", first);
    if (out != out_was && out) logv("files: %u have no place in the game yet, the first is %s", out, lost);
    out_was = out;
    S.vfs_in = 1;
    static u8 told[VF_N];
    static u32 lines; // every file once when the game takes it
    u32 used = 0;
    for (u32 i = 0; i < VF_N; i++)
        if (v->f[i].key && v->f[i].hits) {
            used++;
            if (!told[i] && lines < 60) {
                told[i] = 1;
                lines++;
                logv("files: the game opened %s from a mod", v->f[i].path);
            }
        }
    S.vfs_used = used;
    for (; said < 8 && said < v->other_n; said++)
        logv("files: the game asked for the same file name elsewhere: %s", v->other[said]);
}
static void vfs_out() {
    vfs_t *v = VFS;
    if (!v || !S.vfs_in) return;
    vplace *m;
    int n;
    vlock(true);
    if (vplaces(m, n))
        for (int i = 0; i < n; i++) vtake(m[i], v);
    v->sig = 0;
    vlock(false);
    S.vfs_in = 0;
    v->n = 0;
}
static vfs_t *vfs_new() {
    vfs_t *v = (vfs_t *)((void *(*)(void *, u64, u64))S.grow_fn)((void *)S.grow_self, sizeof(vfs_t), 16);
    if (!v) return 0;
    memset(v, 0, sizeof *v);
    const u64 T = S.base + 0xA2901B8u;
#ifdef VM_PC
    v->real = pc_memdev();
#else
    v->real = ((void *(*)(const char *, int))(S.base + 0x1C9D9E0u))("memory:$0x10,16,0:/x", 1);
#endif
    if (!v->real || *(u64 *)v->real != T) {
        logz("files: the game's reader for files in memory is not as expected");
        return 0;
    }
    memcpy(v->rest, (u8 *)v->real + 8, 8);
    memcpy(v->table, (void *)(T - VT_PRE), sizeof v->table);
    u64 *t = v->table + VT_PRE / 8;
    v->vt = t;
    t[0x10 / 8] = (u64)vd_open;
    t[0x30 / 8] = (u64)vd_bulk;
    t[0xF8 / 8] = (u64)vd_size;
    t[0x108 / 8] = (u64)vd_time;
    t[0x148 / 8] = (u64)vd_fix;
    t[0x170 / 8] = (u64)vd_attr;
#ifndef VM_PC
    t[0x248 / 8] = (u64)vm_mem_go;
#endif
    return v;
}
static int vfs_part() { // a file on its way in, name = its path in the game; 0 taken, 2 there already
    static vfile in;
    const size_t l = strlen(S.name);
    if (l < 4 || !strchr(S.name, ':') || !S.grow_fn) return -1;
    if (!S.off) {
        if (!S.vfs && !(S.vfs = (u64)vfs_new())) return -3;
        if (vfind(VFS, S.name, false)) return 2;
        if (VFS->n >= VF_N / 2) return -4;
        void *d = ((void *(*)(void *, u64, u64))S.grow_fn)((void *)S.grow_self, S.total, 16);
        if (!d) {
            logz("files: the game has no memory left");
            return -5;
        }
        memset(&in, 0, sizeof in);
        memcpy(in.path, S.name, sizeof in.path);
        in.path[95] = 0;
        in.data = (u64)d;
    }
    if (!in.data || strcmp(in.path, S.name) || in.len != S.off) return -1;
    memcpy((u8 *)in.data + S.off, (void *)S.mail, S.len);
    in.len += S.len;
    if (in.len < S.total) return 0;
    const u64 h = vhash(in.path, &in.base);
    u32 k = (u32)h;
    while (VFS->f[k % VF_N].key) k++;
    vfile &f = VFS->f[k % VF_N];
    memcpy(&f, &in, sizeof f);
    in.data = 0;
    __atomic_store_n(&f.key, h, __ATOMIC_RELEASE);
    VFS->n++;
    VFS->sig = 0;
    return 0;
}
