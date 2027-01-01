// gdi32 and gdiplus for .asi mods: drawn by the processor into the mod's own pictures. Letters are the ones of VISE's
// ui_kit (Roboto) whatever font is asked for.
struct visl_glyph {
    i32 w, h;
    float xoff, adv;
    const u8 *a;
    i32 sw, sh;
};
extern "C" int WEAK visl_letter(int weight, u32 code, float size, visl_glyph *o);
enum { G_BMP = 0x31504D42, G_GR, G_PEN, G_BRUSH, G_PATH, G_FAM, G_FONT, G_FMT, G_ATTR, G_DC, G_DIB, G_TITLE };
static inline float ab(float v) {
    return __builtin_fabsf(v);
}
static inline float fl(float v) {
    return __builtin_floorf(v);
}
static inline float mn(float a, float b) {
    return a < b ? a : b;
}
static inline float mx(float a, float b) {
    return a > b ? a : b;
}
extern "C" {
float sinf(float);
float cosf(float);
float atan2f(float, float);
}
struct gimg {
    u32 kind;
    i32 w, h, stride;
    u32 fmt;
    u8 *px;
    bool own;
};
struct gmat {
    float a, b, c, d, x, y;
}; // x' = a x + c y + x, y' = b x + d y + y
struct ggr {
    u32 kind;
    gimg *im;
    gmat m;
    u8 *clip;
    i32 inter;
};
struct gpen {
    u32 kind, argb;
    float w;
};
struct gbrush {
    u32 kind, argb;
};
struct gfam {
    u32 kind, face;
};
struct gfont {
    u32 kind, face;
    float size;
    u32 selected;
};
struct gfmt {
    u32 kind, flags, al, line, trim;
};
struct gattr {
    u32 kind, wrap, color;
};
struct gpath {
    u32 kind, mode, n, cap;
    float *p;
    bool open;
}; // x, y, 1 = begins a figure, 1 = closed (on the last point)
struct gdib {
    u32 kind;
    i32 w, h, stride, bits;
    bool up;
    u8 *px;
};
struct gdc {
    u32 kind;
    gdib *sel;
    gfont *font;
    u32 color;
    i32 mode;
};
static gfont TITLE0={G_TITLE,0,16.f};
template <class T> static T *g_new(u32 k) {
    T *t = (T *)get(sizeof(T), true);
    if (t) t->kind = k;
    return t;
}
template <class T> static T *g_is(void *p, u32 k) {
    return (u64)p > 0x100000 && (i64)p > 0 && size(p) == sizeof(T) && ((T *)p)->kind == k ? (T *)p : 0;
}
template <class T> static i32 g_del(void *p, u32 k) {
    T *t = g_is<T>(p, k);
    if (!t) return 2;
    t->kind = 0;
    put(t);
    return 0;
}
static gmat mul(const gmat &p, const gmat &q) {
    return {p.a * q.a + p.b * q.c, p.a * q.b + p.b * q.d,       p.c * q.a + p.d * q.c,
            p.c * q.b + p.d * q.d, p.x * q.a + p.y * q.c + q.x, p.x * q.b + p.y * q.d + q.y};
} // first p, then q
static inline void on(const gmat &m, float x, float y, float &u, float &v) {
    u = m.a * x + m.c * y + m.x;
    v = m.b * x + m.d * y + m.y;
}
static bool inverse(const gmat &m, gmat &o) {
    const float d = m.a * m.d - m.b * m.c;
    if (ab(d) < 1e-9f) return false;
    const float k = 1 / d;
    o = {m.d * k, -m.b * k, -m.c * k, m.a * k, (m.c * m.y - m.d * m.x) * k, (m.b * m.x - m.a * m.y) * k};
    return true;
}
enum { F24 = 0x21808, F32 = 0x22009, FA = 0x26200A, FP = 0xE200B };
static inline u32 bytes_of(u32 f) {
    return f == F24 ? 3 : 4;
}
static inline void mix_in(const gimg *m, i32 x, i32 y, u32 r, u32 g, u32 b,
                          u32 a) { // straight colour over what is there; bytes are b g r a
    u8 *p = m->px + (i64)y * m->stride + (i64)x * bytes_of(m->fmt);
    if (!a) return;
    if (a >= 255) {
        p[0] = (u8)b;
        p[1] = (u8)g;
        p[2] = (u8)r;
        if (m->fmt != F24) p[3] = 255;
        return;
    }
    const u32 i = 255 - a;
    if (m->fmt == FA) {
        const u32 da = p[3] * i, oa = a * 255 + da;
        if (!oa) return;
        p[0] = (u8)((b * a * 255 + p[0] * da) / oa);
        p[1] = (u8)((g * a * 255 + p[1] * da) / oa);
        p[2] = (u8)((r * a * 255 + p[2] * da) / oa);
        p[3] = (u8)((oa + 127) / 255);
        return;
    }
    p[0] = (u8)((b * a + p[0] * i + 127) / 255);
    p[1] = (u8)((g * a + p[1] * i + 127) / 255);
    p[2] = (u8)((r * a + p[2] * i + 127) / 255);
    if (m->fmt != F24) p[3] = (u8)(a + (p[3] * i + 127) / 255);
}
static inline void point(const gimg *m, i32 x, i32 y, float *o) { // premultiplied r g b a, 0..255
    x = x < 0 ? 0 : x >= m->w ? m->w - 1 : x;
    y = y < 0 ? 0 : y >= m->h ? m->h - 1 : y;
    const u8 *p = m->px + (i64)y * m->stride + (i64)x * bytes_of(m->fmt);
    const float a = m->fmt == FA || m->fmt == FP ? p[3] : 255, k = m->fmt == FA ? a / 255 : 1;
    o[0] = p[2] * k;
    o[1] = p[1] * k;
    o[2] = p[0] * k;
    o[3] = a;
}
static inline void put_px(ggr *g, i32 x, i32 y, u32 argb, float cov) {
    u32 a = (u32)((argb >> 24) * cov + 0.5f);
    if (g->clip) a = (a * g->clip[(size_t)y * g->im->w + x] + 127) / 255;
    mix_in(g->im, x, y, argb >> 16 & 255, argb >> 8 & 255, argb & 255, a);
}
// ---- filled shapes: 8 lines in every point's height, exact in the width
struct edges {
    float *e;
    u32 n, cap;
    bool bad;
    edges() {
        e = 0;
        n = cap = 0;
        bad = false;
    }
    ~edges() {
        free(e);
    }
    void add(float a, float b, float c, float d) {
        if (b == d) return;
        if (n == cap) {
            const u32 k = cap ? cap * 2 : 128;
            float *q = (float *)malloc(k * 16);
            if (!q) {
                bad = true;
                return;
            }
            if (e) {
                memcpy(q, e, n * 16);
                free(e);
            }
            e = q;
            cap = k;
        }
        float *q = e + n++ * 4;
        q[0] = a;
        q[1] = b;
        q[2] = c;
        q[3] = d;
    }
};
struct no_run {
    bool operator()(i32, i32, i32) const {
        return false;
    }
};
template <class F, class R = no_run>
static void fill(const edges &E, bool winding, i32 W_, i32 H_, F f,
                 R run = R()) { // run(x, y, n): n points that are full, false = one by one
    if (!E.n) return;
    float y0 = 1e9f, y1 = -1e9f;
    for (u32 i = 0; i < E.n * 4; i += 4) {
        y0 = mn(y0, mn(E.e[i + 1], E.e[i + 3]));
        y1 = mx(y1, mx(E.e[i + 1], E.e[i + 3]));
    }
    if (!(y0 < H_) || !(y1 > 0)) return;
    const i32 a = y0 < 0 ? 0 : (i32)y0, b = y1 >= H_ ? H_ : (i32)y1 + 1;
    float *cov = (float *)malloc((W_ + 2) * 8), *const dif = cov + W_ + 2;
    if (cov) memset(cov, 0, (W_ + 2) * 8); /* dif: where full points begin and end, in eighths */
    struct hit {
        float x;
        i32 d;
    } *h = (hit *)malloc((E.n + 1) * (sizeof(hit) + 8) + (b - a + 1) * 4);
    if (!cov || !h) {
        free(cov);
        free(h);
        return;
    }
    u32 *const row = (u32 *)(h + E.n + 1), *const next = row + E.n + 1, *const from = next + E.n + 1, rows = 0;
    for (i32 y = a; y <= b; y++)
        from[y - a] = ~0u; // the edges by the height they begin at; row = those at the height that is drawn
    for (u32 i = E.n; i--;) {
        const float *q = E.e + i * 4, t = mn(q[1], q[3]);
        if (!(t < b) || !(mx(q[1], q[3]) > a)) continue;
        const i32 k = t <= a ? 0 : (i32)t - a;
        next[i] = from[k];
        from[k] = i;
    }
    for (i32 y = a; y < b && y < H_; y++) {
        i32 lo = W_, hi = -1;
        {
            u32 k = 0;
            for (u32 i = 0; i < rows; i++) {
                const float *q = E.e + row[i] * 4;
                if (mx(q[1], q[3]) > y) row[k++] = row[i];
            }
            rows = k;
        }
        for (u32 i = from[y - a]; i != ~0u; i = next[i]) row[rows++] = i;
        for (int s = 0; s < 8; s++) {
            const float at = y + (s + 0.5f) / 8;
            u32 n = 0;
            for (u32 w = 0; w < rows; w++) {
                const float *q = E.e + row[w] * 4;
                const bool up = q[1] < q[3];
                if (up ? at < q[1] || at >= q[3] : at < q[3] || at >= q[1]) continue;
                const float x = q[0] + (at - q[1]) * (q[2] - q[0]) / (q[3] - q[1]);
                u32 k = n++;
                while (k && h[k - 1].x > x) {
                    h[k] = h[k - 1];
                    k--;
                }
                h[k] = {x, up ? 1 : -1};
            }
            i32 in = 0;
            for (u32 i = 0; i + 1 < n; i++) {
                in += winding ? h[i].d : 1;
                if (winding ? !in : !(in & 1)) continue;
                const float p = mx(h[i].x, 0), q = mn(h[i + 1].x, (float)W_);
                if (q <= p) continue;
                const i32 l = (i32)p, r = (i32)q;
                if (l < lo) lo = l;
                if (r > hi) hi = r;
                if (l == r)
                    cov[l] += (q - p) / 8;
                else {
                    cov[l] += (l + 1 - p) / 8;
                    dif[l + 1] += 0.125f;
                    dif[r] -= 0.125f;
                    cov[r] += (q - r) / 8;
                }
            }
        }
        if (hi >= W_) hi = W_ - 1;
        {
            float s = 0;
            for (i32 x = lo; x <= hi; x++) {
                s += dif[x];
                cov[x] += s;
            }
        }
        for (i32 x = lo; x <= hi && x < W_; x++) {
            if (cov[x] >= 1) {
                i32 z = x + 1;
                while (z <= hi && z < W_ && cov[z] >= 1) z++;
                if (!run(x, y, z - x))
                    for (i32 k = x; k < z; k++) f(k, y, 1.f);
                x = z - 1;
                continue;
            }
            if (cov[x] > 0.002f) f(x, y, mn(cov[x], 1));
        }
        if (hi >= lo) {
            memset(cov + lo, 0, (hi - lo + 2) * 4);
            memset(dif + lo, 0, (hi - lo + 2) * 4);
        }
    }
    free(cov);
    free(h);
}
static void paint(ggr *g, const edges &E, bool winding, u32 argb) {
    const bool plain = argb >> 24 == 255 && !g->clip && g->im->fmt != F24;
    fill(
        E, winding, g->im->w, g->im->h, [&](i32 x, i32 y, float v) { put_px(g, x, y, argb, v); },
        [&](i32 x, i32 y, i32 n) {
            if (!plain) return false;
            u8 *p = g->im->px + (i64)y * g->im->stride + (i64)x * 4;
            const __m128i v = _mm_set1_epi32((i32)argb);
            i32 i = 0;
            for (; i + 4 <= n; i += 4) _mm_storeu_si128((__m128i *)(p + i * 4), v);
            for (; i < n; i++) memcpy(p + i * 4, &argb, 4);
            return true;
        });
}
static void path_edges(const gpath *p, const gmat &m, edges &E) {
    float fx = 0, fy = 0, px = 0, py = 0;
    bool any = false;
    for (u32 i = 0; i < p->n; i++) {
        const float *q = p->p + i * 4;
        float x, y;
        on(m, q[0], q[1], x, y);
        if (q[2] != 0 || !any) {
            if (any) E.add(px, py, fx, fy);
            fx = x;
            fy = y;
            any = true;
        } else
            E.add(px, py, x, y);
        px = x;
        py = y;
    }
    if (any) E.add(px, py, fx, fy);
}
static void poly(edges &E, const gmat &m, const float *q, u32 n) {
    float s = 0, d[16];
    for (u32 i = 0; i < n; i++) on(m, q[i * 2], q[i * 2 + 1], d[i * 2], d[i * 2 + 1]);
    for (u32 i = 0; i < n; i++) {
        const u32 k = (i + 1) % n;
        s += d[i * 2] * d[k * 2 + 1] - d[k * 2] * d[i * 2 + 1];
    }
    for (u32 i = 0; i < n; i++) {
        const u32 k = (i + 1) % n;
        if (s > 0)
            E.add(d[i * 2], d[i * 2 + 1], d[k * 2], d[k * 2 + 1]);
        else
            E.add(d[k * 2], d[k * 2 + 1], d[i * 2], d[i * 2 + 1]);
    }
}
static bool dir_of(const float *a, const float *b, float &x, float &y) {
    x = b[0] - a[0];
    y = b[1] - a[1];
    const float l = __builtin_sqrtf(x * x + y * y);
    if (l < 1e-6f) return false;
    x /= l;
    y /= l;
    return true;
}
static void joint(edges &E, const gmat &m, const float *a, const float *b, const float *c, float r) {
    float x0, y0, x1, y1;
    if (!dir_of(a, b, x0, y0) || !dir_of(b, c, x1, y1)) return;
    const float turn = x0 * y1 - y0 * x1, dot = x0 * x1 + y0 * y1;
    if (ab(turn) < 1e-4f) return;
    const float s = turn > 0 ? -r : r; // the outer side; a pointed corner as long as it is not too long
    const float ax = b[0] - y0 * s, ay = b[1] + x0 * s, bx = b[0] - y1 * s, by = b[1] + x1 * s;
    const float t = __builtin_sqrtf(mx(0, (1 - dot) / mx(1e-6f, 1 + dot)));
    if (dot > -0.98f) {
        const float k = t * r;
        const float q[8] = {b[0], b[1], ax, ay, ax + x0 * k, ay + y0 * k, bx, by};
        poly(E, m, q, 4);
    } else {
        const float q[6] = {b[0], b[1], ax, ay, bx, by};
        poly(E, m, q, 3);
    }
}
static void stroke(const gpath *p, const gmat &m, float w, edges &E) {
    const float sc = __builtin_sqrtf(ab(m.a * m.d - m.b * m.c));
    if (w * sc < 1) w = sc > 1e-6f ? 1 / sc : 1;
    const float r = w / 2;
    for (u32 i = 0; i < p->n;) {
        u32 z = i + 1;
        while (z < p->n && p->p[z * 4 + 2] == 0) z++;
        const u32 n = z - i;
        const float *q = p->p + i * 4;
        const bool shut = q[(n - 1) * 4 + 3] != 0;
        auto at = [&](u32 k) { return q + (k % n) * 4; };
        for (u32 k = 0; k + 1 < n + shut; k++) {
            const float *a = at(k), *b = at(k + 1);
            float x, y;
            if (!dir_of(a, b, x, y)) continue;
            const float v[8] = {a[0] - y * r, a[1] + x * r, b[0] - y * r, b[1] + x * r,
                                b[0] + y * r, b[1] - x * r, a[0] + y * r, a[1] - x * r};
            poly(E, m, v, 4);
            if (k + 2 < n || shut) joint(E, m, a, b, at(k + 2), r);
        }
        i = z;
    }
}
// ---- a rectangle with something in it (a letter, a picture), turned and scaled as wanted; f(u, v 0..1, color) -> how
// solid
template <class F> static void box(ggr *g, float x, float y, float w, float h, F f) {
    if (w == 0 || h == 0) return;
    const gmat m = mul({w, 0, 0, h, x, y}, g->m);
    gmat inv;
    if (!inverse(m, inv)) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; i++) {
        float u, v;
        on(m, i & 1, i >> 1, u, v);
        x0 = mn(x0, u);
        x1 = mx(x1, u);
        y0 = mn(y0, v);
        y1 = mx(y1, v);
    }
    const i32 a = (i32)mx(0, fl(x0)), b = (i32)mx(0, fl(y0)), c = (i32)mn(g->im->w, fl(x1) + 1),
              d = (i32)mn(g->im->h, fl(y1) + 1);
    for (i32 j = b; j < d; j++)
        for (i32 i = a; i < c; i++) {
            float u, v;
            on(inv, i + 0.5f, j + 0.5f, u, v);
            if (u < 0 || v < 0 || u >= 1 || v >= 1) continue;
            u32 col;
            const float k = f(u, v, col);
            if (k > 0) put_px(g, i, j, col, k);
        }
}
static float letter_at(const visl_glyph &q, float x, float y) {
    x -= 0.5f;
    y -= 0.5f;
    const i32 a = (i32)fl(x), b = (i32)fl(y);
    const float p = x - a, r = y - b;
    auto v = [&](i32 i, i32 j) { return i < 0 || j < 0 || i >= q.sw || j >= q.sh ? 0.f : (float)q.a[j * q.sw + i]; };
    return ((v(a, b) * (1 - p) + v(a + 1, b) * p) * (1 - r) + (v(a, b + 1) * (1 - p) + v(a + 1, b + 1) * p) * r) / 255;
}
// a letter that is not turned: which source rows and columns a point is made of is the same along its row and column,
// so each is worked out once. Exactly what box() with letter_at() gives
struct taps {
    i32 at[4];
    float k[4];
};
static void taps_of(taps &t, float p, float d, bool small) {
    for (i32 i = 0; i < 2; i++) {
        const float x = (small ? i ? p + d : p - d : p) - 0.5f;
        const i32 a = (i32)fl(x);
        const float r = x - a, w = small ? 0.5f : i ? 0.f : 1.f;
        t.at[i * 2] = a;
        t.at[i * 2 + 1] = a + 1;
        t.k[i * 2] = (1 - r) * w;
        t.k[i * 2 + 1] = r * w;
    }
}
static bool letter_box(ggr *g, const visl_glyph &q, float x, float y, u32 argb, float dx, float dy, bool small) {
    const gmat m = mul({(float)q.w, 0, 0, (float)q.h, x, y}, g->m);
    gmat inv;
    if (m.b != 0 || m.c != 0 || m.a <= 0 || m.d <= 0 || q.sw > 1000 || q.sw < 1 || !inverse(m, inv)) return false;
    const i32 a = (i32)mx(0, fl(m.x)), b = (i32)mx(0, fl(m.y)), c = (i32)mn(g->im->w, fl(m.x + m.a) + 1),
              d = (i32)mn(g->im->h, fl(m.y + m.d) + 1);
    if (a >= c || b >= d) return true;
    if (c - a > 256) return false;
    taps X[256];
    float line[1004];
    i32 n0 = c, n1 = a;
    for (i32 i = a; i < c; i++) {
        const float u = inv.a * (i + 0.5f) + inv.x;
        if (u < 0 || u >= 1) continue;
        if (i < n0) n0 = i;
        n1 = i + 1;
        taps &t = X[i - a];
        taps_of(t, u * q.sw, dx, small);
        for (i32 &z : t.at) z = z < 0 || z >= q.sw ? 0 : z + 1;
    } // line[0] = nothing there
    line[0] = 0;
    for (i32 j = b; j < d; j++) {
        const float v = inv.d * (j + 0.5f) + inv.y;
        if (v < 0 || v >= 1) continue;
        taps t;
        taps_of(t, v * q.sh, dy, small);
        for (i32 i = 1; i <= q.sw; i++) line[i] = 0;
        bool any = false;
        for (i32 z = 0; z < 4; z++) {
            if (t.k[z] <= 0 || t.at[z] < 0 || t.at[z] >= q.sh) continue;
            const u8 *s = q.a + (size_t)t.at[z] * q.sw;
            const float k = t.k[z] / 255;
            any = true;
            for (i32 i = 0; i < q.sw; i++) line[i + 1] += s[i] * k;
        }
        if (any)
            for (i32 i = n0; i < n1; i++) {
                const taps &h = X[i - a];
                const float k =
                    line[h.at[0]] * h.k[0] + line[h.at[1]] * h.k[1] + line[h.at[2]] * h.k[2] + line[h.at[3]] * h.k[3];
                if (k > 0) put_px(g, i, j, argb, k);
            }
    }
    return true;
}
// Xbox button names -> those of the PS5, for a mod with "buttons ps" in its .game file. E001.. = cross, circle, square,
// triangle (drawn below)
struct ps_text {
    wc b[320];
    const wc *s;
    u32 n;
    static bool in(const wc *s, u32 n, const char *w) {
        u32 i = 0;
        while (i < n && w[i] && s[i] == (wc)w[i]) i++;
        return i == n && !w[i];
    }
    void put(const char *w, wc c) {
        if (w)
            while (*w && n < 319) b[n++] = (wc)*w++;
        else if (n < 319)
            b[n++] = c;
    }
    void opens() {
        put("L3 + ", 0);
        put(0, 0x2190);
    }
    ps_text(const wc *t, u32 k) {
        s = t;
        n = k;
        if (!(now->screen >> 31) || !k || k > 250) return;
        auto word = [&](u32 i) {
            u32 e = i;
            while (e < k && ((t[e] | 32) >= 'a' && (t[e] | 32) <= 'z')) e++;
            return e - i;
        };
        if (k == 1 && (*t == 'H' || *t == 'h')) {
            n = 0;
            opens();
            s = b;
            return;
        } // its key: what opens it here
        static const char *const X[] = {"LB", "RB", "LT", "RT", "LS", "RS", "View", "Start", "A", "B", "X", "Y"},
                                 *const P[] = {"L1", "R1", "L2", "R2", "L", "R", "Touchpad", "Options"};
        bool plus = false, all = k <= 24, any = false, tells = false;
        for (u32 i = 0; i < k; i++) plus |= t[i] == '+';
        for (u32 i = 0; i < k;) {
            const u32 m = word(i);
            if (!m) {
                if (t[i] >= '0' && t[i] <= '9') all = false;
                i++;
                continue;
            }
            bool is = false;
            for (u32 q = 0; q < 12; q++)
                if (in(t + i, m, X[q]) && (q != 7 || plus)) is = true;
            all &= is;
            any |= is;
            if (in(t + i, m, "View") && k > 12 && i > 5 &&
                (in(t + i - 6, 5, "press") || in(t + i - 6, 5, "Press") || in(t + i - 4, 3, "and") ||
                 (i > 6 && in(t + i - 7, 6, "Choose"))))
                tells = true;
            i += m;
        }
        const bool hold = k > 12 && in(t, 5, "Hold ") && in(t + 6 + (t[5] == 'V' ? 3 : 0), 8, " to open");
        if (hold) {
            n = 0;
            put("Press ", 0);
            opens();
            for (u32 i = 6 + (t[5] == 'V' ? 3 : 0); i < k; i++) put(0, t[i]);
            s = b;
            return;
        }
        if (!(all && any) && !tells) return;
        n = 0;
        for (u32 i = 0; i < k;) {
            const u32 m = word(i);
            if (!m) {
                put(0, t[i++]);
                continue;
            }
            i32 is = -1;
            for (u32 q = 0; q < 12; q++)
                if (in(t + i, m, X[q])) is = q;
            if (tells) {
                if (is == 6)
                    opens();
                else if (is == 7)
                    put("Options", 0);
                else
                    for (u32 j = 0; j < m; j++) put(0, t[i + j]);
            } else if (is == 6)
                opens();
            else if (is >= 8)
                put(0, (wc)(0xE001 + is - 8));
            else if (is == 4 || is == 5)
                put(plus ? is == 4 ? "L3" : "R3" : P[is], 0);
            else
                put(P[is], 0);
            i += m;
        }
        s = b;
    }
};
static inline bool own_sign(u32 c) {
    return (c >= 0xE001 && c <= 0xE004) || c == 0x2190 || c == 0x2192;
} // left and right: the letters have no such signs
static void ps_shape(ggr *g, u32 c, float x, float y, float r, float w, u32 argb) { // around x, y
    float p[25 * 4];
    u32 n = 0;
    auto at = [&](float a, float b, bool first) {
        float *q = p + n++ * 4;
        q[0] = x + a * r;
        q[1] = y + b * r;
        q[2] = first;
        q[3] = 0;
    };
    if (c > 3) {
        const float s = c == 0x2190 - 0xE001u ? -1 : 1;
        at(-1.1f * s, 0, true);
        at(1.1f * s, 0, false);
        at(0.35f * s, -0.7f, true);
        at(1.1f * s, 0, false);
        at(0.35f * s, 0.7f, false);
        c = 0;
    } else if (c == 0) {
        at(-0.85f, -0.85f, true);
        at(0.85f, 0.85f, false);
        at(0.85f, -0.85f, true);
        at(-0.85f, 0.85f, false);
    } else if (c == 1)
        for (int i = 0; i < 24; i++) at(cosf(i * 0.2617994f), sinf(i * 0.2617994f), !i);
    else if (c == 2) {
        at(-0.85f, -0.85f, true);
        at(0.85f, -0.85f, false);
        at(0.85f, 0.85f, false);
        at(-0.85f, 0.85f, false);
    } else {
        at(0, -1, true);
        at(1, 0.75f, false);
        at(-1, 0.75f, false);
    }
    if (c) p[(n - 1) * 4 + 3] = 1;
    const gpath a = {G_PATH, 1, n, n, p, false};
    edges E;
    stroke(&a, g->m, w, E);
    if (!E.bad) paint(g, E, true, argb);
}
static float wide(const gfont *f, const wc *s, u32 n) {
    float w = 0;
    for (u32 i = 0; i < n; i++) {
        if (own_sign(s[i])) {
            w += f->size * 0.8f;
            continue;
        }
        visl_glyph q;
        if (visl_letter && visl_letter(f->face, s[i], f->size, &q)) w += q.adv;
    }
    return w;
}
struct row_t {
    u32 at, n;
    float w;
    bool dots;
};
static u32 rows_of(const gfont *f, const wc *s, u32 n, const gfmt *t, float w, row_t *o,
                   u32 most) { // lines: at line ends and, when there is a width, between words
    u32 k = 0, i = 0;
    const bool wrap = w > 0 && !(t && t->flags & 0x1000);
    while (i < n && k < most) {
        u32 e = i;
        while (e < n && s[e] != '\n' && s[e] != '\r') e++;
        u32 a = i;
        for (;;) {
            u32 z = e;
            float l = wide(f, s + a, z - a);
            bool dots = false;
            if (wrap && l > w && k + 1 < most) {
                u32 q = a, good = a;
                float c = 0;
                while (q < e) {
                    const float v = wide(f, s + q, 1);
                    if (c + v > w && q > a) break;
                    c += v;
                    q++;
                    if (q < e && s[q] == ' ') good = q;
                }
                z = good > a ? good : q;
                l = wide(f, s + a, z - a);
            } else if (w > 0 && l > w && t && t->trim) {
                const wc D[3] = {'.', '.', '.'};
                const float d = t->trim >= 3 ? wide(f, D, 3) : 0;
                while (z > a && l + d > w) l -= wide(f, s + --z, 1);
                l += d;
                dots = d > 0;
            }
            o[k++] = {a, z - a, l, dots};
            if (z >= e || k == most || dots || (t && t->trim && !wrap)) break;
            a = z;
            while (a < e && s[a] == ' ') a++;
            if (a >= e) break;
        }
        i = e;
        if (i < n && s[i] == '\r') i++;
        if (i < n && s[i] == '\n') i++;
    }
    return k;
}
static u32 wlen(const wc *s, i32 n) {
    if (n >= 0) return n;
    u32 k = 0;
    while (s[k]) k++;
    return k;
}
static void write_text(ggr *g, const wc *s, u32 n, const gfont *f, const float *box_, const gfmt *t, u32 argb) {
    row_t r[64];
    const u32 k = rows_of(f, s, n, t, box_[2], r, 64);
    const float lh = f->size * 1.2f, all = k * lh;
    float y = box_[1];
    if (t && box_[3] > 0) y += t->line == 1 ? (box_[3] - all) / 2 : t->line == 2 ? box_[3] - all : 0;
    for (u32 i = 0; i < k; i++, y += lh) {
        if (box_[3] > 0 && i && y + lh > box_[1] + box_[3] + lh * 0.5f && !(t && t->flags & 0x4000) && !(t && t->line))
            break;
        float x = box_[0];
        if (t) x += t->al == 1 ? (box_[2] - r[i].w) / 2 : t->al == 2 ? box_[2] - r[i].w : 0;
        for (u32 j = 0; j < r[i].n + (r[i].dots ? 3 : 0); j++) {
            visl_glyph q;
            const u32 c = j < r[i].n ? s[r[i].at + j] : '.';
            if (own_sign(c)) {
                ps_shape(g, c - 0xE001, x + f->size * 0.4f, y + lh * 0.5f, f->size * 0.34f, f->size * 0.13f, argb);
                x += f->size * 0.8f;
                continue;
            }
            if (!visl_letter || !visl_letter(f->face, c, f->size, &q)) continue;
            if (q.a && q.w > 0 && q.h > 0) {
                const float sx = (float)q.sw, sy = (float)q.sh, dx = sx / q.w * 0.25f, dy = sy / q.h * 0.25f;
                const bool small = q.sw > q.w * 1.4f;
                if (!letter_box(g, q, x + q.xoff, y, argb, dx, dy, small))
                    box(g, x + q.xoff, y, (float)q.w, (float)q.h, [&](float u, float v, u32 &col) {
                        col = argb;
                        const float a = u * sx, b = v * sy;
                        return small ? (letter_at(q, a - dx, b - dy) + letter_at(q, a + dx, b - dy) +
                                        letter_at(q, a - dx, b + dy) + letter_at(q, a + dx, b + dy)) /
                                           4
                                     : letter_at(q, a, b);
                    });
            }
            x += q.adv;
        }
    }
}
// a picture made smaller, not turned: every point is the average of what it covers, each source point is read once
typedef float f4 __attribute__((vector_size(16)));
static bool draw_less(ggr *g, const gimg *s, float x, float y, float w, float h, float sx, float sy, float sw,
                      float sh) {
    if (ab(g->m.b) > 1e-6f || ab(g->m.c) > 1e-6f || g->m.a <= 0 || g->m.d <= 0 || w <= 0 || h <= 0 || sx < 0 ||
        sy < 0 || sx + sw > s->w + 0.01f || sy + sh > s->h + 0.01f)
        return false;
    const float X = x * g->m.a + g->m.x, Y = y * g->m.d + g->m.y, W = w * g->m.a, H = h * g->m.d, du = sw / W,
                dv = sh / H;
    if (du < 1.2f || dv < 1.2f) return false;
    const i32 a = (i32)mx(0, fl(X + 0.5f)), b = (i32)mx(0, fl(Y + 0.5f)), c = (i32)mn(g->im->w, fl(X + W + 0.5f)),
              d = (i32)mn(g->im->h, fl(Y + H + 0.5f));
    if (a >= c || b >= d) return true;
    const i32 n = c - a;
    f4 *row = (f4 *)malloc(((size_t)n + 1) * 16 * 2 + 16);
    if (!row) return false;
    f4 *R = (f4 *)(((u64)row + 15) & ~15ull), *L = R + n;
    i32 have = -1;
    const float ex = sx + sw, ey = sy + sh;
    for (i32 j = b; j < d; j++) {
        breath();
        float v0 = mx(sy, sy + (j - Y) * dv), v1 = mn(ey, sy + (j + 1 - Y) * dv);
        for (i32 i = 0; i < n; i++) R[i] = f4{};
        float all = 0;
        for (i32 q = (i32)fl(v0); q < v1 && q < s->h; q++) {
            const float k = mn(v1, q + 1.f) - mx(v0, (float)q);
            if (k <= 0) continue;
            all += k;
            if (have != q) {
                have = q;
                const u8 *p = s->px + (i64)q * s->stride;
                const u32 f = s->fmt;
                for (i32 i = 0; i < n; i++) {
                    const float u0 = mx(sx, sx + (a + i - X) * du), u1 = mn(ex, sx + (a + i + 1 - X) * du);
                    f4 t = {};
                    float ks = 0;
                    for (i32 z = (i32)fl(u0); z < u1 && z < s->w; z++) {
                        const float kk = mn(u1, z + 1.f) - mx(u0, (float)z);
                        if (kk <= 0) continue;
                        ks += kk;
                        f4 e;
                        if (f == F24) {
                            const u8 *o = p + z * 3;
                            e = f4{(float)o[2], (float)o[1], (float)o[0], 255};
                        } else {
                            const u8 *o = p + z * 4;
                            const float al = f == F32 ? 255.f : o[3];
                            e = f4{(float)o[2], (float)o[1], (float)o[0], al};
                            if (f == FA) {
                                const float m = al / 255;
                                e *= f4{m, m, m, 1};
                            }
                        }
                        t += e * f4{kk, kk, kk, kk};
                    }
                    if (ks > 0) {
                        const float r = 1 / ks;
                        t *= f4{r, r, r, r};
                    }
                    L[i] = t;
                }
            }
            const f4 K = {k, k, k, k};
            for (i32 i = 0; i < n; i++) R[i] += L[i] * K;
        }
        if (all <= 0) continue;
        const float r = 1 / all;
        for (i32 i = 0; i < n; i++) {
            const f4 c4 = R[i] * f4{r, r, r, r};
            if (c4[3] < 0.5f) continue;
            const float t = 255 / c4[3];
            auto q = [](float v) { return v > 255 ? 255u : (u32)(v + 0.5f); };
            put_px(g, a + i, j, q(c4[3]) << 24 | q(c4[0] * t) << 16 | q(c4[1] * t) << 8 | q(c4[2] * t), 1.f);
        }
    }
    free(row);
    return true;
}
static void draw_img(ggr *g, const gimg *s, float x, float y, float w, float h, float sx, float sy, float sw,
                     float sh) {
    if (g->inter != 5 && draw_less(g, s, x, y, w, h, sx, sy, sw, sh)) return;
    const float sc = __builtin_sqrtf(ab(g->m.a * g->m.d - g->m.b * g->m.c));
    const float k = mx(ab(sw / (w * sc + 1e-6f)), ab(sh / (h * sc + 1e-6f)));
    const i32 n = k > 4 ? 4 : k > 1.2f ? (i32)(k + 0.99f) : 1;
    const bool plain =
        g->inter == 5 || (n == 1 && ab(k - 1) < 1e-3f && ab(g->m.b) < 1e-6f &&
                          ab(x + g->m.x - fl(x + g->m.x)) < 1e-3f && ab(y + g->m.y - fl(y + g->m.y)) < 1e-3f);
    const float du = sw / (w * sc + 1e-6f), dv = sh / (h * sc + 1e-6f);
    box(g, x, y, w, h, [&](float u, float v, u32 &col) {
        float c[4] = {};
        const float px = sx + u * sw, py = sy + v * sh;
        if (plain)
            point(s, (i32)fl(px), (i32)fl(py), c);
        else {
            for (i32 j = 0; j < n; j++)
                for (i32 i = 0; i < n; i++) {
                    const float a = px + ((i + 0.5f) / n - 0.5f) * du - 0.5f,
                                b = py + ((j + 0.5f) / n - 0.5f) * dv - 0.5f;
                    const i32 X = (i32)fl(a), Y = (i32)fl(b);
                    const float p = a - X, q = b - Y;
                    float e[4][4];
                    point(s, X, Y, e[0]);
                    point(s, X + 1, Y, e[1]);
                    point(s, X, Y + 1, e[2]);
                    point(s, X + 1, Y + 1, e[3]);
                    for (int z = 0; z < 4; z++)
                        c[z] += (e[0][z] * (1 - p) + e[1][z] * p) * (1 - q) + (e[2][z] * (1 - p) + e[3][z] * p) * q;
                }
            for (float &z : c) z /= n * n;
        }
        if (c[3] < 0.5f) return 0.f;
        const float t = 255 / c[3];
        auto q = [](float v) { return v > 255 ? 255u : (u32)(v + 0.5f); };
        col = q(c[3]) << 24 | q(c[0] * t) << 16 | q(c[1] * t) << 8 | q(c[2] * t);
        return 1.f;
    });
}
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
// ---- PNG
struct bits {
    const u8 *p, *e;
    u32 v, n;
    bool bad;
    u32 get(u32 k) {
        while (n < k) {
            if (p >= e) {
                bad = true;
                return 0;
            }
            v |= (u32)*p++ << n;
            n += 8;
        }
        const u32 r = v & ((1u << k) - 1);
        v >>= k;
        n -= k;
        return r;
    }
};
struct huff {
    u16 num[16], sym[288];
    void make(const u8 *l, u32 n) {
        u16 at[16];
        memset(num, 0, sizeof num);
        for (u32 i = 0; i < n; i++) num[l[i]]++;
        num[0] = 0;
        at[1] = 0;
        for (int i = 1; i < 15; i++) at[i + 1] = at[i] + num[i];
        for (u32 i = 0; i < n; i++)
            if (l[i]) sym[at[l[i]]++] = (u16)i;
    }
    u32 get(bits &b) const {
        i32 code = 0, first = 0, at = 0;
        for (int i = 1; i < 16; i++) {
            code |= b.get(1);
            if (b.bad) return 0;
            const i32 c = num[i];
            if (code - c < first) return sym[at + code - first];
            at += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        b.bad = true;
        return 0;
    }
};
static const u16 LB[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                           31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258},
                 DB[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                           193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const u8 LX[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static bool inflate(const u8 *p, size_t n, u8 *o, size_t want) {
    if (n < 6) return false;
    bits b = {p + 2, p + n, 0, 0, false};
    size_t k = 0;
    huff *H1 = (huff *)malloc(2 * sizeof(huff)), *H2 = H1 + 1;
    if (!H1) return false;
    bool last = false, ok = true;
    while (!last && ok && !b.bad) {
        last = b.get(1);
        const u32 t = b.get(2);
        u8 l[320];
        if (t == 0) {
            b.v = b.n = 0;
            if (b.e - b.p < 4) {
                ok = false;
                break;
            }
            const u32 c = b.p[0] | b.p[1] << 8;
            b.p += 4;
            if ((size_t)(b.e - b.p) < c || c > want - k) {
                ok = false;
                break;
            }
            memcpy(o + k, b.p, c);
            b.p += c;
            k += c;
            continue;
        }
        if (t == 3) {
            ok = false;
            break;
        }
        if (t == 1) {
            memset(l, 8, 144);
            memset(l + 144, 9, 112);
            memset(l + 256, 7, 24);
            memset(l + 280, 8, 8);
            H1->make(l, 288);
            memset(l, 5, 30);
            H2->make(l, 30);
        } else {
            const u32 a = b.get(5) + 257, d = b.get(5) + 1, c = b.get(4) + 4;
            static const u8 Z[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            memset(l, 0, 19);
            for (u32 i = 0; i < c; i++) l[Z[i]] = (u8)b.get(3);
            H1->make(l, 19);
            u32 i = 0;
            while (i < a + d && !b.bad) {
                const u32 s = H1->get(b);
                if (s < 16) {
                    l[i++] = (u8)s;
                    continue;
                }
                u32 r = s == 16 ? 3 + b.get(2) : s == 17 ? 3 + b.get(3) : 11 + b.get(7);
                const u8 v = s == 16 && i ? l[i - 1] : 0;
                if (i + r > a + d) {
                    ok = false;
                    break;
                }
                while (r--) l[i++] = v;
            }
            if (!ok || a > 286) {
                ok = false;
                break;
            }
            u8 q[32];
            memcpy(q, l + a, d > 32 ? 32 : d);
            H1->make(l, a);
            H2->make(q, d > 30 ? 30 : d);
        }
        for (;;) {
            const u32 s = H1->get(b);
            if (b.bad) break;
            if (s < 256) {
                if (k >= want) {
                    ok = false;
                    break;
                }
                o[k++] = (u8)s;
                continue;
            }
            if (s == 256) break;
            if (s > 285) {
                ok = false;
                break;
            }
            u32 c = LB[s - 257] + b.get(LX[s - 257]);
            const u32 ds = H2->get(b);
            if (ds > 29) {
                ok = false;
                break;
            }
            const u32 d = DB[ds] + b.get(ds < 4 ? 0 : ds / 2 - 1);
            if (d > k || c > want - k) {
                ok = false;
                break;
            }
            while (c--) {
                o[k] = o[k - d];
                k++;
            }
        }
    }
    ok = ok && !b.bad && k == want;
    free(H1);
    return ok;
}
static u32 be(const u8 *p) {
    return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
static gimg *img_new(i32 w, i32 h, u32 fmt) {
    if (w < 1 || h < 1 || w > 8192 || h > 8192) return 0;
    gimg *m = g_new<gimg>(G_BMP);
    if (!m) return 0;
    m->w = w;
    m->h = h;
    m->fmt = fmt;
    m->stride = (w * bytes_of(fmt) + 3) & ~3;
    m->own = true;
    const size_t n = (size_t)m->stride * h;
    m->px = (u8 *)malloc(n);
    if (!m->px) {
        put(m);
        return 0;
    }
    memset(m->px, 0, n);
    return m;
}
static void img_del(gimg *m) {
    if (m->own) free(m->px);
    m->kind = 0;
    put(m);
}
// JPEG: stb_image (public domain, win/jpeg). It takes a while: the turn goes back to the game now and then
static void *volatile jpg_by;
static void jpg_gone(void *d) {
    if (jpg_by == d) jpg_by = 0;
}
static gimg *jpg_read(const u8 *p, size_t n) {
    if (n < 4 || p[0] != 0xFF || p[1] != 0xD8 || n > 1u << 24) return 0;
    int w = 0, h = 0, c = 0;
    if (!stbi_info_from_memory(p, (int)n, &w, &h, &c) || w < 1 || h < 1 || w > 4096 || h > 4096) return 0;
    // one at a time: a big one needs three times its size while it is made, and a mod may want seven at once
    while (jpg_by && can_leave()) block([](void *) { return !jpg_by; }, 0, 1000000);
    const bool mine = !jpg_by;
    if (mine) jpg_by = now;
    u8 *q = stbi_load_from_memory(p, (int)n, &w, &h, &c, 3);
    if (mine) jpg_by = 0;
    if (!q) return 0;
    const u32 row = (u32)w * 3;
    for (u8 *s = q, *e = q + (size_t)row * h; s < e; s += 3) {
        const u8 r = s[0];
        s[0] = s[2];
        s[2] = r;
    }
    gimg *m = img_new(row & 3 ? w : 1, row & 3 ? h : 1, F24);
    if (!m) {
        free(q);
        return 0;
    }
    if (!(row & 3)) {
        free(m->px);
        m->px = q;
        m->w = w;
        m->h = h;
        m->stride = row;
        return m;
    } // as it is
    for (i32 y = 0; y < h; y++) memcpy(m->px + (size_t)y * m->stride, q + (size_t)y * row, row);
    free(q);
    return m;
}
static gimg *png_read(const u8 *p, size_t n) {
    if (n < 45 || be(p) != 0x89504E47 || be(p + 12) != 0x49484452) return 0;
    const i32 w = be(p + 16), h = be(p + 20);
    const u32 bd = p[24], ct = p[25];
    static const u8 CH[7] = {1, 0, 3, 1, 2, 0, 4};
    if (ct > 6 || !CH[ct] || p[28] || (bd != 8 && !((ct == 3 || ct == 0) && bd < 8)) || w < 1 || h < 1 || w > 8192 ||
        h > 8192)
        return 0;
    const u32 ch = CH[ct];
    const size_t row = ((size_t)w * ch * bd + 7) / 8;
    u8 pal[1024];
    memset(pal, 255, sizeof pal);
    u8 *z = (u8 *)malloc(n), *raw = (u8 *)malloc((row + 1) * h);
    size_t zn = 0;
    gimg *m = z && raw ? img_new(w, h, FA) : 0;
    if (!m) {
        free(z);
        free(raw);
        return 0;
    }
    for (size_t at = 8; at + 12 <= n;) {
        const u32 k = be(p + at), t = be(p + at + 4);
        if (k > n - at - 12) break;
        const u8 *q = p + at + 8;
        if (t == 0x49444154) {
            memcpy(z + zn, q, k);
            zn += k;
        }
        if (t == 0x504C5445)
            for (u32 i = 0; i < k / 3 && i < 256; i++) memcpy(pal + i * 4, q + i * 3, 3);
        if (t == 0x74524E53 && ct == 3)
            for (u32 i = 0; i < k && i < 256; i++) pal[i * 4 + 3] = q[i];
        at += 12 + k;
    }
    bool ok = inflate(z, zn, raw, (row + 1) * h);
    const u32 bpp = ch * bd / 8 ? ch * bd / 8 : 1;
    for (i32 y = 0; ok && y < h; y++) {
        u8 *r = raw + (row + 1) * y, f = *r++;
        const u8 *u = y ? r - row - 1 : 0;
        if (f > 4) {
            ok = false;
            break;
        }
        for (size_t i = 0; i < row; i++) {
            const i32 a = i >= bpp ? r[i - bpp] : 0, b = u ? u[i] : 0, c = u && i >= bpp ? u[i - bpp] : 0;
            i32 v = 0;
            if (f == 1)
                v = a;
            else if (f == 2)
                v = b;
            else if (f == 3)
                v = (a + b) / 2;
            else if (f == 4) {
                const i32 e = a + b - c;
                const i32 pa = e > a ? e - a : a - e, pb = e > b ? e - b : b - e, pc = e > c ? e - c : c - e;
                v = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            }
            r[i] = (u8)(r[i] + v);
        }
        u8 *o = m->px + (i64)y * m->stride;
        for (i32 x = 0; x < w; x++, o += 4) {
            const u8 *q = r + (size_t)x * ch;
            if (ct == 6) {
                o[0] = q[2];
                o[1] = q[1];
                o[2] = q[0];
                o[3] = q[3];
            } else if (ct == 2) {
                o[0] = q[2];
                o[1] = q[1];
                o[2] = q[0];
                o[3] = 255;
            } else if (ct == 4) {
                o[0] = o[1] = o[2] = q[0];
                o[3] = q[1];
            } else {
                u32 v = bd == 8 ? q[0] : r[(size_t)x * bd / 8] >> (8 - bd - x * bd % 8) & ((1u << bd) - 1);
                if (ct == 3) {
                    const u8 *c = pal + v * 4;
                    o[0] = c[2];
                    o[1] = c[1];
                    o[2] = c[0];
                    o[3] = c[3];
                } else {
                    o[0] = o[1] = o[2] = (u8)(v * 255 / ((1u << bd) - 1));
                    o[3] = 255;
                }
            }
        }
    }
    free(z);
    free(raw);
    if (!ok) {
        img_del(m);
        return 0;
    }
    return m;
}
static gimg *bmp_read(const u8 *p, size_t n) {
    if (n < 54 || p[0] != 'B' || p[1] != 'M') return 0;
    u32 off;
    i32 w, h;
    u16 bc;
    u32 comp;
    memcpy(&off, p + 10, 4);
    memcpy(&w, p + 18, 4);
    memcpy(&h, p + 22, 4);
    memcpy(&bc, p + 28, 2);
    memcpy(&comp, p + 30, 4);
    const bool top = h < 0;
    if (top) h = -h;
    if ((bc != 24 && bc != 32) || (comp != 0 && comp != 3) || w < 1 || h < 1 || w > 8192 || h > 8192) return 0;
    const size_t row = ((size_t)w * bc / 8 + 3) & ~3ull;
    if (off > n || row * h > n - off) return 0;
    gimg *m = img_new(w, h, bc == 24 ? F24 : F32);
    if (m)
        for (i32 y = 0; y < h; y++) memcpy(m->px + (i64)y * m->stride, p + off + row * (top ? y : h - 1 - y), row);
    return m;
}
struct outb {
    u8 *b;
    size_t n, cap;
    u32 v, k;
    bool bad;
    void byte(u32 c) {
        if (n == cap) {
            const size_t q = cap ? cap * 2 : 65536;
            u8 *t = (u8 *)malloc(q);
            if (!t) {
                bad = true;
                n = 0;
                return;
            }
            if (b) {
                memcpy(t, b, n);
                free(b);
            }
            b = t;
            cap = q;
        }
        b[n++] = (u8)c;
    }
    void big(u32 c) {
        byte(c >> 24);
        byte(c >> 16);
        byte(c >> 8);
        byte(c);
    }
    void put(u32 c, u32 m) {
        v |= c << k;
        k += m;
        while (k >= 8) {
            byte(v & 255);
            v >>= 8;
            k -= 8;
        }
    }
    void code(u32 c, u32 m) {
        u32 r = 0;
        for (u32 i = 0; i < m; i++) r |= (c >> i & 1) << (m - 1 - i);
        put(r, m);
    }
    void sym(u32 s) {
        if (s < 144)
            code(0x30 + s, 8);
        else if (s < 256)
            code(0x190 + s - 144, 9);
        else if (s < 280)
            code(s - 256, 7);
        else
            code(0xC0 + s - 280, 8);
    }
};
static u32 crc_of(const u8 *p, size_t n) {
    u32 c = ~0u;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
    }
    return ~c;
}
static void png_write(const gimg *m, outb &o) {
    const u32 row = m->w * 4 + 1;
    const size_t n = (size_t)row * m->h;
    u8 *r = (u8 *)malloc(n);
    u32 *last = (u32 *)malloc(4096 * 4);
    if (!r || !last) {
        free(r);
        free(last);
        o.bad = true;
        return;
    }
    memset(last, 255, 4096 * 4);
    for (i32 y = 0; y < m->h; y++) {
        u8 *q = r + (size_t)row * y;
        *q++ = 1;
        u8 was[4] = {};
        for (i32 x = 0; x < m->w; x++) {
            const u8 *p = m->px + (i64)y * m->stride + (i64)x * bytes_of(m->fmt);
            u8 c[4] = {p[2], p[1], p[0], (u8)(m->fmt == FA || m->fmt == FP ? p[3] : 255)};
            if (m->fmt == FP && c[3])
                for (int k = 0; k < 3; k++) {
                    const u32 v = c[k] * 255u / c[3];
                    c[k] = v > 255 ? 255 : (u8)v;
                }
            for (int k = 0; k < 4; k++) *q++ = (u8)(c[k] - was[k]);
            memcpy(was, c, 4);
        }
    }
    auto end_part = [&](size_t at) {
        if (o.bad) return;
        const u32 len = (u32)(o.n - at - 8);
        for (int i = 0; i < 4; i++) o.b[at + i] = (u8)(len >> (24 - 8 * i));
        o.big(crc_of(o.b + at + 4, len + 4));
    };
    o.big(0x89504E47);
    o.big(0x0D0A1A0A);
    size_t at = o.n;
    o.big(0);
    o.big(0x49484452);
    o.big(m->w);
    o.big(m->h);
    o.byte(8);
    o.byte(6);
    o.byte(0);
    o.byte(0);
    o.byte(0);
    end_part(at);
    at = o.n;
    o.big(0);
    o.big(0x49444154);
    o.byte(0x78);
    o.byte(1);
    o.put(1, 1);
    o.put(1, 2);
    for (size_t i = 0; i < n && !o.bad;) {
        u32 len = 0, d = 0;
        if (i + 3 < n) {
            const u32 h = (r[i] * 0x9E5Fu ^ r[i + 1] * 0x1F35u ^ r[i + 2] * 0x3D4Du) & 4095;
            const u32 c = last[h];
            last[h] = (u32)i;
            if (c != ~0u && i - c <= 32768) {
                while (len < 258 && i + len < n && r[c + len] == r[i + len]) len++;
                d = (u32)(i - c);
            }
        }
        if (len < 4) {
            o.sym(r[i++]);
            continue;
        }
        u32 s = 28;
        while (LB[s] > len) s--;
        o.sym(257 + s);
        o.put(len - LB[s], LX[s]);
        u32 q = 29;
        while (DB[q] > d) q--;
        o.code(q, 5);
        if (q > 3) o.put(d - DB[q], q / 2 - 1);
        i += len;
    }
    o.sym(256);
    if (o.k) o.put(0, 8 - o.k);
    u32 a = 1, b = 0;
    for (size_t i = 0; i < n; i++) {
        a = (a + r[i]) % 65521;
        b = (b + a) % 65521;
    }
    o.big(b << 16 | a);
    end_part(at);
    at = o.n;
    o.big(0);
    o.big(0x49454E44);
    end_part(at);
    free(r);
    free(last);
}
// ---- what mods call: gdiplus (0 = Ok, 2 = wrong input, 3 = no memory, 10 = no such file, 13 = unknown kind of
// picture)
#define W(t, n, a) static MS t w_##n a
#define GO(T, v, p, k)                                                                                                 \
    T *v = g_is<T>(p, k);                                                                                              \
    if (!v) return 2
W(i32, GdiplusStartup, (u64 * t, const u32 *in, void **)) {
    if (!t || !in) return 2;
    *t = 1;
    return 0;
}
W(void, GdiplusShutdown, (u64)) {}
W(i32, GdipCreateBitmapFromScan0, (i32 w, i32 h, i32 stride, u32 fmt, u8 *px, void **o)) {
    if (!o) return 2;
    *o = 0;
    if (fmt != F24 && fmt != F32 && fmt != FA && fmt != FP) {
        once(16, "it wants a kind of picture VISL does not draw in");
        return 2;
    }
    if (!px) {
        *o = img_new(w, h, fmt);
        return *o ? 0 : 3;
    }
    if (w < 1 || h < 1 || ab((float)stride) < w * (float)bytes_of(fmt)) return 2;
    gimg *m = g_new<gimg>(G_BMP);
    if (!m) return 3;
    m->w = w;
    m->h = h;
    m->stride = stride;
    m->fmt = fmt;
    m->px = px;
    *o = m;
    return 0;
}
W(i32, GdipLoadImageFromFile, (const wc *n, void **o)) {
    if (!n || !o) return 2;
    *o = 0;
    path8 p(n);
    fhand *h = f_open(p.b, 1, 3);
    if (!h) return 10;
    const u8 *d = (const u8 *)h->f->data;
    gimg *m = png_read(d, h->f->n);
    if (!m) m = bmp_read(d, h->f->n);
    if (!m) m = jpg_read(d, h->f->n);
    f_close(h);
    if (!m) {
        once(17, "it wants a picture that is not a normal PNG, BMP or JPEG: ", p.b);
        return 13;
    }
    *o = m;
    return 0;
}
W(i32, GdipSaveImageToFile, (void *im, const wc *n, const u32 *cls, const void *)) {
    GO(gimg, m, im, G_BMP);
    if (!n || !cls) return 2;
    if (cls[0] != 0x557CF406) {
        once(17, "it wants to save a picture as something else than PNG: not done");
        return 6;
    }
    outb o = {};
    png_write(m, o);
    i32 r = 3;
    if (!o.bad) {
        r = 7;
        path8 p(n);
        if (fhand *h = f_open(p.b, 2, 2)) {
            r = f_write(h, o.b, o.n) == o.n ? 0 : 7;
            f_close(h);
        }
    }
    free(o.b);
    return r;
}
W(i32, GdipDisposeImage, (void *p)) {
    GO(gimg, m, p, G_BMP);
    img_del(m);
    return 0;
}
W(i32, GdipGetImageWidth, (void *p, u32 *o)) {
    GO(gimg, m, p, G_BMP);
    *o = m->w;
    return 0;
}
W(i32, GdipGetImageHeight, (void *p, u32 *o)) {
    GO(gimg, m, p, G_BMP);
    *o = m->h;
    return 0;
}
W(i32, GdipGetImageGraphicsContext, (void *p, void **o)) {
    GO(gimg, m, p, G_BMP);
    ggr *g = g_new<ggr>(G_GR);
    if (!g) return 3;
    g->im = m;
    g->m = {1, 0, 0, 1, 0, 0};
    *o = g;
    return 0;
}
W(i32, GdipDeleteGraphics, (void *p)) {
    GO(ggr, g, p, G_GR);
    free(g->clip);
    return g_del<ggr>(p, G_GR);
}
W(i32, gr_mode, (void *p, i32)) {
    return g_is<ggr>(p, G_GR) ? 0 : 2;
}
W(i32, GdipSetInterpolationMode, (void *p, i32 v)) {
    GO(ggr, g, p, G_GR);
    g->inter = v;
    return 0;
} // edges are always smooth, so the other modes change nothing
W(i32, GdipResetWorldTransform, (void *p)) {
    GO(ggr, g, p, G_GR);
    g->m = {1, 0, 0, 1, 0, 0};
    return 0;
}
W(i32, GdipTranslateWorldTransform, (void *p, float x, float y, i32 after)) {
    GO(ggr, g, p, G_GR);
    const gmat t = {1, 0, 0, 1, x, y};
    g->m = after ? mul(g->m, t) : mul(t, g->m);
    return 0;
}
W(i32, GdipRotateWorldTransform, (void *p, float a, i32 after)) {
    GO(ggr, g, p, G_GR);
    const float r = a * 0.017453292f, c = cosf(r), s = sinf(r);
    const gmat t = {c, s, -s, c, 0, 0};
    g->m = after ? mul(g->m, t) : mul(t, g->m);
    return 0;
}
W(i32, GdipScaleWorldTransform, (void *p, float x, float y, i32 after)) {
    GO(ggr, g, p, G_GR);
    const gmat t = {x, 0, 0, y, 0, 0};
    g->m = after ? mul(g->m, t) : mul(t, g->m);
    return 0;
}
W(i32, GdipResetClip, (void *p)) {
    GO(ggr, g, p, G_GR);
    free(g->clip);
    g->clip = 0;
    return 0;
}
W(i32, GdipSetClipPath, (void *p, void *q, i32 mode)) {
    GO(ggr, g, p, G_GR);
    GO(gpath, a, q, G_PATH);
    if (mode < 0 || mode > 5) return 2;
    const size_t n = (size_t)g->im->w * g->im->h;
    u8 *c = (u8 *)malloc(n);
    if (!c) return 3;
    memset(c, 0, n);
    edges E;
    path_edges(a, g->m, E);
    fill(E, a->mode == 1, g->im->w, g->im->h,
         [&](i32 x, i32 y, float v) { c[(size_t)y * g->im->w + x] = (u8)(v * 255 + 0.5f); });
    if (mode)
        for (size_t i = 0; i < n; i++) {
            const u32 o = g->clip ? g->clip[i] : 255, v = c[i];
            c[i] = (u8)(mode == 1   ? o * v / 255
                        : mode == 2 ? (o > v ? o : v)
                        : mode == 3 ? (o > v ? o - v : v - o)
                        : mode == 4 ? o * (255 - v) / 255
                                    : v * (255 - o) / 255);
        }
    free(g->clip);
    g->clip = c;
    return 0;
}
W(i32, GdipGraphicsClear, (void *p, u32 c)) {
    GO(ggr, g, p, G_GR);
    const u32 a = c >> 24;
    for (i32 y = 0; y < g->im->h; y++)
        for (i32 x = 0; x < g->im->w; x++) {
            if (g->clip && !g->clip[(size_t)y * g->im->w + x]) continue;
            u8 *q = g->im->px + (i64)y * g->im->stride + (i64)x * bytes_of(g->im->fmt);
            const u32 k = g->im->fmt == FP ? a : 255;
            q[0] = (u8)((c & 255) * k / 255);
            q[1] = (u8)((c >> 8 & 255) * k / 255);
            q[2] = (u8)((c >> 16 & 255) * k / 255);
            if (g->im->fmt != F24) q[3] = (u8)a;
        }
    return 0;
}
W(i32, GdipCreatePen1, (u32 c, float w, i32, void **o)) {
    gpen *q = g_new<gpen>(G_PEN);
    if (!q) return 3;
    q->argb = c;
    q->w = w;
    *o = q;
    return 0;
}
W(i32, GdipDeletePen, (void *p)) {
    return g_del<gpen>(p, G_PEN);
}
W(i32, GdipCreateSolidFill, (u32 c, void **o)) {
    gbrush *q = g_new<gbrush>(G_BRUSH);
    if (!q) return 3;
    q->argb = c;
    *o = q;
    return 0;
}
W(i32, GdipDeleteBrush, (void *p)) {
    return g_del<gbrush>(p, G_BRUSH);
}
static bool path_add(gpath *p, float x, float y) {
    if (p->n == p->cap) {
        const u32 k = p->cap ? p->cap * 2 : 32;
        float *q = (float *)malloc(k * 16);
        if (!q) return false;
        if (p->p) {
            memcpy(q, p->p, p->n * 16);
            free(p->p);
        }
        p->p = q;
        p->cap = k;
    }
    if (p->open) {
        const float *l = p->p + (p->n - 1) * 4;
        if (ab(l[0] - x) < 1e-4f && ab(l[1] - y) < 1e-4f) return true;
    }
    float *q = p->p + p->n++ * 4;
    q[0] = x;
    q[1] = y;
    q[2] = p->open ? 0 : 1;
    q[3] = 0;
    p->open = true;
    return true;
}
W(i32, GdipCreatePath, (i32 mode, void **o)) {
    gpath *q = g_new<gpath>(G_PATH);
    if (!q) return 3;
    q->mode = mode;
    *o = q;
    return 0;
}
W(i32, GdipDeletePath, (void *p)) {
    GO(gpath, q, p, G_PATH);
    free(q->p);
    return g_del<gpath>(p, G_PATH);
}
W(i32, GdipClosePathFigure, (void *p)) {
    GO(gpath, q, p, G_PATH);
    if (q->open && q->n) q->p[(q->n - 1) * 4 + 3] = 1;
    q->open = false;
    return 0;
}
W(i32, GdipAddPathLine, (void *p, float a, float b, float c, float d)) {
    GO(gpath, q, p, G_PATH);
    return path_add(q, a, b) && path_add(q, c, d) ? 0 : 3;
}
W(i32, GdipAddPathArc, (void *p, float x, float y, float w, float h, float from, float sweep)) {
    GO(gpath, q, p, G_PATH);
    if (!(w > 0) || !(h > 0)) return 2;
    const float r = mx(w, h) / 2;
    sweep = mx(-360, mn(360, sweep));
    i32 n = (i32)(ab(sweep) * 0.0174533f * __builtin_sqrtf(r) * 1.5f) + 2;
    if (n > 200) n = 200;
    auto true_a = [&](float d) {
        d *= 0.017453292f;
        if (w == h) return d;
        const float c = cosf(d), s = sinf(d);
        return atan2f(s * w, c * h);
    };
    float a = true_a(from), b = true_a(from + sweep);
    const float full = 6.2831853f;
    if (w == h)
        b = a + sweep * 0.017453292f;
    else {
        if (sweep > 0)
            while (b <= a) b += full;
        else
            while (b >= a) b -= full;
        if (ab(sweep) >= 360) b = a + (sweep > 0 ? full : -full);
    }
    for (i32 i = 0; i <= n; i++) {
        const float t = a + (b - a) * i / n;
        if (!path_add(q, x + w / 2 + cosf(t) * w / 2, y + h / 2 + sinf(t) * h / 2)) return 3;
    }
    return 0;
}
W(i32, GdipAddPathBezier, (void *p, float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4)) {
    GO(gpath, q, p, G_PATH);
    for (i32 i = 0; i <= 24; i++) {
        const float t = i / 24.f, u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
        if (!path_add(q, a * x1 + b * x2 + c * x3 + d * x4, a * y1 + b * y2 + c * y3 + d * y4)) return 3;
    }
    return 0;
}
W(i32, GdipFillPath, (void *p, void *b, void *q)) {
    GO(ggr, g, p, G_GR);
    GO(gbrush, r, b, G_BRUSH);
    GO(gpath, a, q, G_PATH);
    edges E;
    path_edges(a, g->m, E);
    if (E.bad) return 3;
    paint(g, E, a->mode == 1, r->argb);
    return 0;
}
static i32 line_path(ggr *g, gpen *n, const gpath *a) {
    edges E;
    stroke(a, g->m, n->w, E);
    if (E.bad) return 3;
    paint(g, E, true, n->argb);
    return 0;
}
W(i32, GdipDrawPath, (void *p, void *b, void *q)) {
    GO(ggr, g, p, G_GR);
    GO(gpen, n, b, G_PEN);
    GO(gpath, a, q, G_PATH);
    return line_path(g, n, a);
}
W(i32, GdipDrawLine, (void *p, void *b, float x1, float y1, float x2, float y2)) {
    GO(ggr, g, p, G_GR);
    GO(gpen, n, b, G_PEN);
    float v[8] = {x1, y1, 1, 0, x2, y2, 0, 0};
    const gpath a = {G_PATH, 1, 2, 2, v, true};
    return line_path(g, n, &a);
}
W(i32, GdipFillRectangle, (void *p, void *b, float x, float y, float w, float h)) {
    GO(ggr, g, p, G_GR);
    GO(gbrush, r, b, G_BRUSH);
    float v[16] = {x, y, 1, 0, x + w, y, 0, 0, x + w, y + h, 0, 0, x, y + h, 0, 1};
    const gpath a = {G_PATH, 1, 4, 4, v, false};
    edges E;
    path_edges(&a, g->m, E);
    paint(g, E, true, r->argb);
    return 0;
}
W(i32, GdipCreateFontFamilyFromName, (const wc *n, void *, void **o)) {
    if (!n || !o) return 2;
    gfam *q = g_new<gfam>(G_FAM);
    if (!q) return 3;
    path8 p(n);
    auto has = [&](const char *w) {
        for (const char *s = p.b; *s; s++) {
            size_t i = 0;
            while (w[i] && low(s[i]) == w[i]) i++;
            if (!w[i]) return true;
        }
        return false;
    };
    q->face = has("condensed") || has("narrow") || has("bahnschrift") ? 2
              : has("black") || has("heavy") || has("impact")         ? 3
              : has("bold")                                           ? 1
                                                                      : 0;
    once(18, "its writing is shown in VISL's own letters, not in ", p.b);
    *o = q;
    return 0;
}
W(i32, GdipDeleteFontFamily, (void *p)) {
    return g_del<gfam>(p, G_FAM);
}
W(i32, GdipCreateFont, (void *f, float size, i32 style, i32 unit, void **o)) {
    GO(gfam, m, f, G_FAM);
    if (!(size > 0) || !o) return 2;
    gfont *q = g_new<gfont>(G_FONT);
    if (!q) return 3;
    q->face = style & 1 && !m->face ? 1 : m->face;
    q->size = unit == 3   ? size * 96 / 72
              : unit == 4 ? size * 96
              : unit == 5 ? size * 96 / 300
              : unit == 6 ? size * 96 / 25.4f
                          : size;
    *o = q;
    return 0;
}
W(i32, GdipDeleteFont, (void *p)) {
    return g_del<gfont>(p, G_FONT);
}
W(i32, GdipCreateStringFormat, (i32 fl, u16, void **o)) {
    gfmt *q = g_new<gfmt>(G_FMT);
    if (!q) return 3;
    q->flags = fl;
    q->trim = 1;
    *o = q;
    return 0;
}
W(i32, GdipDeleteStringFormat, (void *p)) {
    return g_del<gfmt>(p, G_FMT);
}
W(i32, GdipSetStringFormatFlags, (void *p, i32 v)) {
    GO(gfmt, q, p, G_FMT);
    q->flags = v;
    return 0;
}
W(i32, GdipSetStringFormatAlign, (void *p, i32 v)) {
    GO(gfmt, q, p, G_FMT);
    q->al = v;
    return 0;
}
W(i32, GdipSetStringFormatLineAlign, (void *p, i32 v)) {
    GO(gfmt, q, p, G_FMT);
    q->line = v;
    return 0;
}
W(i32, GdipSetStringFormatTrimming, (void *p, i32 v)) {
    GO(gfmt, q, p, G_FMT);
    q->trim = v;
    return 0;
}
W(i32, GdipDrawString, (void *p, const wc *s, i32 n, void *f, const float *r, void *t, void *b)) {
    GO(ggr, g, p, G_GR);
    GO(gfont, q, f, G_FONT);
    GO(gbrush, c, b, G_BRUSH);
    if (!s || !r) return 2;
    const ps_text z(s, wlen(s, n));
    write_text(g, z.s, z.n, q, r, g_is<gfmt>(t, G_FMT), c->argb);
    return 0;
}
W(i32, GdipMeasureString,
  (void *p, const wc *s, i32 n, void *f, const float *r, void *t, float *o, i32 *fit, i32 *lines)) {
    GO(ggr, g, p, G_GR);
    GO(gfont, q, f, G_FONT);
    (void)g;
    if (!s || !r || !o) return 2;
    const gfmt *m = g_is<gfmt>(t, G_FMT);
    row_t w[64];
    const u32 len = wlen(s, n);
    const ps_text z(s, len);
    const u32 k = rows_of(q, z.s, z.n, m, r[2], w, 64);
    float x = 0;
    u32 c = 0;
    for (u32 i = 0; i < k; i++) {
        x = mx(x, w[i].w);
        c = w[i].at + w[i].n;
    }
    const float h = k * q->size * 1.2f;
    o[2] = x;
    o[3] = h;
    o[0] = r[0];
    o[1] = r[1];
    if (m && r[2] > 0) o[0] += m->al == 1 ? (r[2] - x) / 2 : m->al == 2 ? r[2] - x : 0;
    if (m && r[3] > 0) o[1] += m->line == 1 ? (r[3] - h) / 2 : m->line == 2 ? r[3] - h : 0;
    if (fit) *fit = z.s == s ? c : len;
    if (lines) *lines = k;
    return 0;
}
W(i32, GdipCreateImageAttributes, (void **o)) {
    gattr *q = g_new<gattr>(G_ATTR);
    if (!q) return 3;
    *o = q;
    return 0;
}
W(i32, GdipDisposeImageAttributes, (void *p)) {
    return g_del<gattr>(p, G_ATTR);
}
W(i32, GdipSetImageAttributesWrapMode, (void *p, i32 v, u32 c, i32)) {
    GO(gattr, q, p, G_ATTR);
    q->wrap = v;
    q->color = c;
    return 0;
} // every picture ends in its own edge points, what the mirrored mode is used for
W(i32, GdipDrawImageRect, (void *p, void *i, float x, float y, float w, float h)) {
    GO(ggr, g, p, G_GR);
    GO(gimg, m, i, G_BMP);
    draw_img(g, m, x, y, w, h, 0, 0, (float)m->w, (float)m->h);
    return 0;
}
W(i32, GdipDrawImageRectRect,
  (void *p, void *i, float x, float y, float w, float h, float sx, float sy, float sw, float sh, i32 unit, void *,
   void *, void *)) {
    GO(ggr, g, p, G_GR);
    GO(gimg, m, i, G_BMP);
    if (unit != 2 && unit != 0) return 6;
    draw_img(g, m, x, y, w, h, sx, sy, sw, sh);
    return 0;
}
// ---- gdi32: a picture in memory (DIB) and what holds it
W(void *, CreateCompatibleDC, (void *)) {
    return g_new<gdc>(G_DC);
}
W(i32, DeleteDC, (void *p)) {
    gdc *c = g_is<gdc>(p, G_DC);
    if (c && c->font) --c->font->selected;
    return !g_del<gdc>(p, G_DC);
}
W(i32, GdiFlush, ()) {
    return 1;
}
W(void *, CreateDIBSection, (void *, const i32 *bi, u32 use, void **o, void *, u32)) {
    if (o) *o = 0;
    if (!bi || bi[0] < 40) return 0;
    const i32 w = bi[1], h = bi[2] < 0 ? -bi[2] : bi[2];
    const u32 bc = (u32)bi[3] >> 16;
    if (w < 1 || h < 1 || w > 8192 || h > 8192 || (bc != 32 && bc != 24) || use) {
        once(16, "it wants a kind of picture VISL does not draw in");
        last_error = 87;
        return 0;
    }
    gdib *d = g_new<gdib>(G_DIB);
    if (!d) return 0;
    d->w = w;
    d->h = h;
    d->bits = bc;
    d->up = bi[2] > 0;
    d->stride = (w * (i32)bc / 8 + 3) & ~3;
    const size_t n = (size_t)d->stride * h;
    d->px = (u8 *)malloc(n);
    if (!d->px) {
        put(d);
        last_error = 8;
        return 0;
    }
    memset(d->px, 0, n);
    if (o) *o = d->px;
    return d;
}
static gdib DIB0 = {G_DIB, 1, 1, 4, 32, false, 0};
W(void *, SelectObject, (void *p, void *o)) {
    gdc *c = g_is<gdc>(p, G_DC);
    if (!c) return 0;
    if (o == &TITLE0 || (o != &DIB0 && g_is<gfont>(o,G_TITLE))) {
        gfont *old=c->font ? c->font : &TITLE0;
        if (c->font) --c->font->selected;
        c->font=o==&TITLE0 ? nullptr : (gfont*)o;
        if (c->font) ++c->font->selected;
        return old;
    }
    gdib *d = o == &DIB0 ? 0 : g_is<gdib>(o, G_DIB);
    if (!d && o != &DIB0) return 0;
    void *was = c->sel ? (void *)c->sel : (void *)&DIB0;
    c->sel = d;
    return was;
}
W(i32, DeleteObject, (void *o)) {
    if (o == &DIB0 || o == &TITLE0) return 1;
    if (auto *f = g_is<gfont>(o,G_TITLE)) return !f->selected && !g_del<gfont>(o,G_TITLE);
    gdib *d = g_is<gdib>(o, G_DIB);
    if (!d) return 0;
    free(d->px);
    return !g_del<gdib>(o, G_DIB);
}
#undef GO
#undef W
#pragma clang attribute pop
