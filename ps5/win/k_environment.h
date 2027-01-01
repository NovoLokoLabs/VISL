// Plugin-local state only. No host environment, files or registry are exposed.
struct KEnv {
    wc key[96], value[512];
};
struct KReg {
    char key[160], name[96];
    u32 type, n;
    u8 bytes[512];
};
struct KKey {
    char name[160];
};
struct KRect {
    i32 a, b, c, d;
};
struct KRgn {
    bool used;
    KRect r;
    H window;
};
struct KProp {
    H h, value;
    u64 atom;
    wc key[64];
};
struct KState {
    asi_desc *owner;
    KEnv vars[24];
    KKey keys[12];
    KReg vals[24];
    KProp props[24];
    KRgn regions[48];
    H dpi;
    u64 start;
};
static KState *kslots[16];
static KState *kstate(bool init = true) {
    if (!now) return nullptr;
    KState **empty = nullptr;
    for (auto &s : kslots)
        if (s && s->owner == now)
            return s;
        else if (!s)
            empty = &s;
    if (!init || !empty) return nullptr;
    KState *s = (KState *)malloc(sizeof(KState));
    if (!s) return nullptr;
    memset(s, 0, sizeof *s);
    s->owner = now;
    s->dpi = (H)-1;
    w_GetSystemTimeAsFileTime(&s->start);
    return *empty = s;
}
static void kdrop(asi_desc *d) {
    for (auto &s : kslots)
        if (s && s->owner == d) {
            free(s);
            s = nullptr;
        }
}
static int kerr(u32 e) {
    last_error = e;
    return 0;
}
template <class C> static bool kwcopy(wc *out, size_t cap, const C *s) {
    if (!s) return false;
    for (size_t j = 0; j < cap; j++) {
        out[j] = sizeof(C) == 1 ? (u8)s[j] : (wc)s[j];
        if (!out[j]) return true;
    }
    return false;
}
template <class C> static u32 kenv(const C *key, const C *val, C *dst, u32 n, bool write) {
    wc name[96];
    if (!kwcopy(name, 96, key) || !name[0]) return kerr(87);
    for (wc *p = name; *p; p++)
        if (*p == '=') return kerr(87);
    auto *s = kstate(write);
    KEnv *e = nullptr;
    if (s)
        for (auto &a : s->vars) {
            if (!a.key[0]) {
                if (!e) e = &a;
                continue;
            }
            if (n_same(a.key, name)) {
                e = &a;
                break;
            }
        }
    if (write) {
        if (!e) return kerr(8);
        if (!val) {
            if (!e->key[0]) return kerr(203);
            *e = {};
            return 1;
        }
        wc v[512];
        if (!kwcopy(v, 512, val)) return kerr(203);
        kwcopy(e->key, 96, name);
        kwcopy(e->value, 512, v);
        return 1;
    }
    if (!e || !e->key[0]) return kerr(203);
    u32 m = (u32)wlen(e->value);
    last_error = 0;
    if (!dst || n <= m) return m + 1;
    for (u32 j = 0; j <= m; j++) dst[j] = (C)(sizeof(C) == 1 && e->value[j] > 255 ? '?' : e->value[j]);
    return m;
}
W(i32, SetEnvironmentVariableA, (const char *k, const char *v)) {
    return kenv<char>(k, v, nullptr, 0, true);
}
W(i32, SetEnvironmentVariableW, (const wc *k, const wc *v)) {
    return kenv<wc>(k, v, nullptr, 0, true);
}
W(u32, GetEnvironmentVariableA, (const char *k, char *o, u32 n)) {
    return kenv<char>(k, nullptr, o, n, false);
}
W(u32, GetEnvironmentVariableW, (const wc *k, wc *o, u32 n)) {
    return kenv<wc>(k, nullptr, o, n, false);
}
W(const wc *, GetEnvironmentStringsW, ()) {
    auto s = kstate(false);
    size_t n = 2;
    if (s)
        for (auto &e : s->vars)
            if (e.key[0]) n += wlen(e.key) + wlen(e.value) + 2;
    wc *out = (wc *)get(n * sizeof(wc), true);
    if (!out) return nullptr;
    wc *p = out;
    if (s)
        for (auto &e : s->vars)
            if (e.key[0]) {
                for (wc *c = e.key; *c; c++) *p++ = *c;
                *p++ = '=';
                for (wc *c = e.value; *c; c++) *p++ = *c;
                *p++ = 0;
            }
    p[0] = p[1] = 0;
    return out;
}
W(i32, FreeEnvironmentStringsW, (wc * p)) {
    if (p) put(p);
    return 1;
}
static KKey *kkey(KState *s, H h) {
    if (s)
        for (auto &k : s->keys)
            if (h == &k && k.name[0]) return &k;
    return nullptr;
}
static i32 kopen(H parent, const char *sub, H *out, u32 *created, bool create) {
    auto s = kstate();
    if (!s || !out) return 87;
    *out = nullptr;
    char path[160];
    auto k = kkey(s, parent);
    if (!k && ((u32)(u64)parent < 0x80000000u || (u32)(u64)parent > 0x80000006u)) return 6;
    int n = k ? snprintf(path, sizeof path, "%s\\%s", k->name, sub ? sub : "")
              : snprintf(path, sizeof path, "%u\\%s", (u32)(u64)parent, sub ? sub : "");
    if (n < 0 || n >= 160) return 234;
    KReg *empty = nullptr;
    bool exists = false;
    for (auto &v : s->vals) {
        if (!v.key[0])
            empty = &v;
        else if (same(v.key, path))
            exists = true;
    }
    if (!exists && !create) return 2;
    if (!exists && !empty) return 8;
    for (auto &a : s->keys)
        if (!a.name[0]) {
            if (!exists) {
                memcpy(empty->key, path, n + 1);
                empty->type = ~0u;
            }
            if (created) *created = exists ? 2 : 1;
            memcpy(a.name, path, n + 1);
            *out = &a;
            return 0;
        }
    return 8;
}
W(i32, RegCreateKeyExA, (H h, const char *n, u32, char *, u32, u32, H, H *out, u32 *c)) {
    return kopen(h, n, out, c, true);
}
W(i32, RegOpenKeyExA, (H h, const char *n, u32, u32, H *out)) {
    return kopen(h, n, out, nullptr, false);
}
W(i32, RegCloseKey, (H h)) {
    auto k = kkey(kstate(false), h);
    if (!k) return 6;
    *k = {};
    return 0;
}
W(i32, RegQueryValueExA, (H h, const char *n, H, u32 *t, u8 *data, u32 *sz)) {
    auto s = kstate(false);
    auto k = kkey(s, h);
    if (!k) return 6;
    for (auto &v : s->vals)
        if (v.type != ~0u && same(k->name, v.key) && same(v.name, n ? n : "")) {
            if (t) *t = v.type;
            if (!sz) return data ? 87 : 0;
            u32 cap = *sz;
            *sz = v.n;
            if (!data) return 0;
            if (cap < v.n) return 234;
            memcpy(data, v.bytes, v.n);
            return 0;
        }
    return 2;
}
W(i32, RegSetValueExA, (H h, const char *n, u32, u32 t, const u8 *data, u32 sz)) {
    auto s = kstate(false);
    auto k = kkey(s, h);
    if (!k) return 6;
    if (!n) n = "";
    if (len(n) >= 96 || sz > 512 || (!data && sz) || t == ~0u) return 87;
    KReg *e = nullptr;
    for (auto &v : s->vals) {
        if (!v.key[0])
            e = &v;
        else if (v.type != ~0u && same(k->name, v.key) && same(v.name, n)) {
            e = &v;
            break;
        }
    }
    if (!e) return 8;
    memcpy(e->key, k->name, len(k->name) + 1);
    memcpy(e->name, n, len(n) + 1);
    if (sz) memcpy(e->bytes, data, sz);
    e->type = t;
    e->n = sz;
    return 0;
}
