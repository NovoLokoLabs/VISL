#pragma once
// Draws a list of shapes, texts and pictures into one RGBA picture. Brought over from VISE's core/src/soft_raster.cpp
// (letilav0, MIT); test/raster.cpp compares both point by point.
namespace ras {
struct pic {
    u16 id;
    int w, h;
    const u8 *px;
};
struct glyph {
    int w, h;
    float xoff, adv;
    const u8 *a;
    int sw, sh;
}; // a: how solid each point is, sw x sh
struct letter_t {
    glyph g;
    bool draw;
};
struct req {
    int w, h;
    const u8 *cmd;
    size_t len;
    const pic *pics;
    int n;
    bool (*look)(int weight, u32 code, float size, glyph &g);
    i64 (*now)();
    i64 us;
    letter_t *run;
}; // run: room for 256
struct rd {
    const u8 *p, *e;
    bool ok;
    template <class T> T get() {
        T v{};
        if ((size_t)(e - p) < sizeof v) {
            ok = false;
            p = e;
            return v;
        }
        memcpy(&v, p, sizeof v);
        p += sizeof v;
        return v;
    }
    float f() {
        const float v = get<float>();
        if (!isfinite(v)) ok = false;
        return v;
    }
    void c(u8 *o) {
        const u32 v = get<u32>();
        memcpy(o, &v, 4);
    }
};
static inline float lo(float a, float b) {
    return b < a ? b : a;
}
static inline float hi(float a, float b) {
    return a < b ? b : a;
}
static inline int ilo(int a, int b) {
    return a < b ? a : b;
}
static inline int ihi(int a, int b) {
    return a > b ? a : b;
}
static inline float unit(float v) {
    return v < 0 ? 0 : v > 1 ? 1 : v;
}
static void mixin(u64 &h, const void *d, size_t n) {
    const u8 *p = (const u8 *)d;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ull;
    }
}
static const pic *find(const req &r, u16 id) {
    for (int i = 0; i < r.n; i++)
        if (r.pics[i].id == id) return &r.pics[i];
    return 0;
}
// is the whole list drawable, and its fingerprint
static bool check(const req &r, u64 &h) {
    h = 14695981039346656037ull;
    if (r.len > 1u << 20 || r.n > 64) return false;
    for (int i = 0; i < r.n; i++) {
        const pic &p = r.pics[i];
        if (!p.px || p.w < 1 || p.h < 1 || p.w > 4096 || p.h > 4096 || (u64)p.w * p.h > 512u * 1024) return false;
    }
    static const u8 FL[9] = {0, 5, 6, 5, 4, 4, 4, 0, 4};
    rd in = {r.cmd, r.cmd + r.len, true};
    int n = 0;
    while (in.p < in.e) {
        const u8 *from = in.p;
        if (n++ >= 8192) return false;
        const u8 op = in.get<u8>();
        if (op < 1 || op > 8) return false;
        u16 id = 0;
        if (op == 8) id = in.get<u16>();
        for (int i = 0; i < FL[op]; i++) in.f();
        u8 c[4];
        if (op <= 5 || op == 8) in.c(c);
        if (op == 4) {
            in.c(c);
            if (in.get<u8>() > 1) return false;
        }
        if (op == 8 && !find(r, id)) return false;
        if (op == 5) {
            const u8 al = in.get<u8>(), we = in.get<u8>();
            const u16 k = in.get<u16>();
            if (!in.ok || al > 2 || we > 3 || k > in.e - in.p) return false;
            in.p += k;
        }
        if (!in.ok) return false;
        mixin(h, from, in.p - from);
    }
    for (int i = 0; i < r.n; i++) {
        const pic &p = r.pics[i];
        const u32 v[3] = {p.id, (u32)p.w, (u32)p.h};
        mixin(h, v, 12);
        mixin(h, p.px, (size_t)p.w * p.h * 4);
    }
    mixin(h, &r.w, 4);
    mixin(h, &r.h, 4);
    return true;
}
struct clip {
    float x, y, w, h;
    bool has(float a, float b) const {
        return a >= x && b >= y && a < x + w && b < y + h;
    }
};
static void blend(u8 *p, int r, int g, int b, int a) {
    if (a <= 0) return;
    if (a >= 255) {
        p[0] = r;
        p[1] = g;
        p[2] = b;
        p[3] = 255;
        return;
    }
    const int i = 255 - a;
    p[0] = (r * a + p[0] * i + 127) / 255;
    p[1] = (g * a + p[1] * i + 127) / 255;
    p[2] = (b * a + p[2] * i + 127) / 255;
    p[3] = a + (p[3] * i + 127) / 255;
}
static void cover(u8 *p, const u8 *c, float v) {
    if (v > 0) {
        const int a = (int)lroundf(c[3] * lo(v, 1));
        blend(p, c[0], c[1], c[2], a < 0 ? 0 : a > 255 ? 255 : a);
    }
}
static float away(float px, float py, float x, float y, float w, float h,
                  float r) { // distance to the edge of a rounded box, less than 0 = inside
    const float hw = hi(0, w * 0.5f), hh = hi(0, h * 0.5f), q = lo(r, lo(hw, hh)),
                a = fabsf(px - (x + w * 0.5f)) - hw + q, b = fabsf(py - (y + h * 0.5f)) - hh + q, c = hi(a, 0),
                d = hi(b, 0);
    return lo(hi(a, b), 0) + sqrtf(c * c + d * d) - q;
}
static float boxed(float px, float py, float x, float y, float w, float h) {
    const float a = px - 0.5f, b = py - 0.5f;
    return hi(0, lo(a + 1, x + w) - hi(a, x)) * hi(0, lo(b + 1, y + h) - hi(b, y));
}
template <class F>
static void span(const req &r, u8 *px, const clip &c, float x, float y, float w, float h, const u8 *col, F f) {
    if (w <= 0 || h <= 0 || !col[3]) return;
    const int x0 = ihi(0, (int)floorf(hi(x, c.x)) - 1), y0 = ihi(0, (int)floorf(hi(y, c.y)) - 1),
              x1 = ilo(r.w, (int)ceilf(lo(x + w, c.x + c.w)) + 1), y1 = ilo(r.h, (int)ceilf(lo(y + h, c.y + c.h)) + 1);
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++)
            if (c.has(i + 0.5f, j + 0.5f)) cover(px + ((size_t)j * r.w + i) * 4, col, f(i + 0.5f, j + 0.5f));
}
static void letter(const req &r, u8 *px, const clip &c, float x, float y, const glyph &g, const u8 *t) {
    if (g.w <= 0 || g.h <= 0 || !t[3] || !g.a || g.sw < 1 || g.sh < 1) return;
    const float dx = x + g.xoff;
    const int x0 = ihi(0, (int)floorf(dx)), y0 = ihi(0, (int)floorf(y)), x1 = ilo(r.w, (int)ceilf(dx + g.w)),
              y1 = ilo(r.h, (int)ceilf(y + g.h));
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float cx = i + 0.5f, cy = j + 0.5f;
            if (!c.has(cx, cy)) continue;
            const float u = (cx - dx) * g.sw / g.w, v = (cy - y) * g.sh / g.h;
            if (u < 0 || v < 0 || u >= g.sw || v >= g.sh) continue;
            const int a = (int)u, b = (int)v, a1 = ilo(a + 1, g.sw - 1), b1 = ilo(b + 1, g.sh - 1);
            const float p = u - a, q = v - b;
            const int s = (int)lroundf(g.a[b * g.sw + a] * (1 - p) * (1 - q) + g.a[b * g.sw + a1] * p * (1 - q) +
                                       g.a[b1 * g.sw + a] * (1 - p) * q + g.a[b1 * g.sw + a1] * p * q),
                      k = s < 0     ? 0
                          : s > 255 ? 255
                                    : s;
            if (!k) continue;
            blend(px + ((size_t)j * r.w + i) * 4, (t[0] * k + 127) / 255, (t[1] * k + 127) / 255,
                  (t[2] * k + 127) / 255, (t[3] * k + 127) / 255);
        }
}
static bool next(const u8 *&p, const u8 *e, u32 &c) { // one letter of a text; a broken byte counts as itself
    if (p >= e) return false;
    const u8 b = *p;
    int n = 0;
    u32 v = b, least = 0;
    if (b >= 0xC0 && b < 0xE0) {
        n = 1;
        v = b - 0xC0;
        least = 0x80;
    } else if (b >= 0xE0 && b < 0xF0) {
        n = 2;
        v = b - 0xE0;
        least = 0x800;
    } else if (b >= 0xF0 && b < 0xF8) {
        n = 3;
        v = b - 0xF0;
        least = 0x10000;
    }
    bool ok = n && e - p > n;
    for (int i = 1; ok && i <= n; i++) {
        if ((p[i] & 0xC0) != 0x80) ok = false;
        v = v << 6 | (p[i] & 63);
    }
    if (ok && v >= least && v <= 0x10FFFF && !(v >= 0xD800 && v <= 0xDFFF)) {
        c = v;
        p += 1 + n;
    } else {
        c = b;
        p++;
    }
    return true;
}
static void words(const req &r, u8 *px, const clip &c, float x, float y, float size, float most, const u8 *t, int al,
                  int we, const u8 *s, const u8 *e) {
    if (!r.look || !(size > 0)) return;
    letter_t *const run = r.run;
    int n = 0;
    u32 code;
    while (n < 256 && next(s, e, code)) {
        glyph g{};
        if (!r.look(we, code, size, g)) continue;
        run[n].g = g;
        run[n++].draw = code != 32 && code != 0xA0 && g.w > 0 && g.h > 0;
    }
    auto wide = [&](int k) {
        float w = 0;
        for (int i = 0; i < k; i++) w += run[i].g.adv;
        return w;
    };
    int used = n;
    bool cut = false;
    glyph dots{};
    if (most > 0 && wide(n) > most) {
        const bool has = r.look(we, 0x2026, size, dots) || r.look(we, '.', size, dots);
        while (used > 0 && wide(used) > most) used--;
        cut = has && used < n;
    }
    const float w = wide(used) + (cut ? dots.adv : 0);
    float pen = al == 1 ? x - w * 0.5f : al == 2 ? x - w : x;
    for (int i = 0; i < used; i++) {
        if (run[i].draw) letter(r, px, c, pen, y, run[i].g, t);
        pen += run[i].g.adv;
    }
    if (cut) letter(r, px, c, pen, y, dots, t);
}
static void image(const req &r, u8 *px, const clip &c, const pic &m, float x, float y, float w, float h, const u8 *t) {
    if (w <= 0 || h <= 0) return;
    const int x0 = ihi(0, (int)floorf(hi(x, c.x))), y0 = ihi(0, (int)floorf(hi(y, c.y))),
              x1 = ilo(r.w, (int)ceilf(lo(x + w, c.x + c.w))), y1 = ilo(r.h, (int)ceilf(lo(y + h, c.y + c.h)));
    const bool same = (m.w == 1 && m.h == 1) || (m.w == lroundf(w) && m.h == lroundf(h));
    auto at = [&](int a, int b) {
        return m.px + ((size_t)ihi(0, ilo(b, m.h - 1)) * m.w + ihi(0, ilo(a, m.w - 1))) * 4;
    };
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float cx = i + 0.5f, cy = j + 0.5f;
            if (cx < x || cy < y || cx >= x + w || cy >= y + h || !c.has(cx, cy)) continue;
            int s[4];
            if (same) {
                const u8 *q = at((int)floorf((cx - x) * m.w / w), (int)floorf((cy - y) * m.h / h));
                for (int k = 0; k < 4; k++) s[k] = q[k];
            } else {
                const float u = (cx - x) * m.w / w - 0.5f, v = (cy - y) * m.h / h - 0.5f;
                const int a = (int)floorf(u), b = (int)floorf(v);
                const float p = u - a, q = v - b;
                const u8 *g[4] = {at(a, b), at(a + 1, b), at(a, b + 1), at(a + 1, b + 1)};
                for (int k = 0; k < 4; k++) {
                    const int z = (int)lroundf(g[0][k] * (1 - p) * (1 - q) + g[1][k] * p * (1 - q) +
                                               g[2][k] * (1 - p) * q + g[3][k] * p * q);
                    s[k] = z < 0 ? 0 : z > 255 ? 255 : z;
                }
            }
            blend(px + ((size_t)j * r.w + i) * 4, (s[0] * t[0] + 127) / 255, (s[1] * t[1] + 127) / 255,
                  (s[2] * t[2] + 127) / 255, (s[3] * t[3] + 127) / 255);
        }
}
// draws a checked list; false: it took too long
static bool draw(const req &r, u8 *px) {
    for (size_t i = 0; i < (size_t)r.w * r.h; i++) {
        px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 0;
        px[i * 4 + 3] = 255;
    }
    clip st[16];
    int top = 0;
    st[0] = {0, 0, (float)r.w, (float)r.h};
    rd in = {r.cmd, r.cmd + r.len, true};
    const i64 t0 = r.now ? r.now() : 0;
    while (in.p < in.e) {
        if (r.now && r.now() - t0 > r.us) return false;
        const u8 op = in.get<u8>();
        float f[6];
        u8 c[4], d[4];
        const clip &k = st[top];
        const u16 id = op == 8 ? in.get<u16>() : 0;
        const int nf = op == 2 ? 6 : op == 1 || op == 3 ? 5 : op == 7 ? 0 : 4;
        for (int i = 0; i < nf; i++) f[i] = in.f();
        if (op <= 5 || op == 8) in.c(c);
        const float x = f[0], y = f[1], w = f[2], h = f[3];
        if (op == 1) {
            if (w < 0 || h < 0) return false;
            const float q = hi(f[4], 1);
            span(r, px, k, x - q, y - q, w + q * 2, h + q * 2, c, [&](float a, float b) {
                return f[4] < 0.5f ? boxed(a, b, x, y, w, h) : unit(0.5f - away(a, b, x, y, w, h, f[4]));
            });
        } else if (op == 2) {
            const float q = hi(f[4], 1) + f[5], t = hi(f[5], 0);
            span(r, px, k, x - q, y - q, w + q * 2, h + q * 2, c, [&](float a, float b) {
                const float z = away(a, b, x, y, w, h, hi(f[4], 0));
                return z > 0 ? unit(0.5f - z) : z < -t ? unit(0.5f - (-t - z)) : 1.0f;
            });
        } else if (op == 3) {
            const float t = f[4], vx = w - x, vy = h - y, l = vx * vx + vy * vy, ax = lo(x, w) - t, ay = lo(y, h) - t;
            span(r, px, k, ax, ay, hi(x, w) + t - ax, hi(y, h) + t - ay, c, [&](float a, float b) {
                const float s = l > 0 ? unit(((a - x) * vx + (b - y) * vy) / l) : 0, dx = a - (x + vx * s),
                            dy = b - (y + vy * s);
                return unit(0.5f - (sqrtf(dx * dx + dy * dy) - t * 0.5f));
            });
        } else if (op == 4) {
            in.c(d);
            const int dir = in.get<u8>(), x0 = ihi(0, (int)floorf(x)), y0 = ihi(0, (int)floorf(y)),
                      x1 = ilo(r.w, (int)ceilf(x + w)), y1 = ilo(r.h, (int)ceilf(y + h));
            for (int j = y0; j < y1; j++)
                for (int i = x0; i < x1; i++) {
                    const float cx = i + 0.5f, cy = j + 0.5f;
                    if (!k.has(cx, cy)) continue;
                    const float v = boxed(cx, cy, x, y, w, h);
                    if (!(v > 0)) continue;
                    const float t = dir ? (h > 0 ? unit((cy - y) / h) : 0) : w > 0 ? unit((cx - x) / w) : 0;
                    u8 m[4];
                    for (int q = 0; q < 4; q++) m[q] = (u8)lroundf(c[q] * (1 - t) + d[q] * t);
                    cover(px + ((size_t)j * r.w + i) * 4, m, v);
                }
        } else if (op == 5) {
            const int al = in.get<u8>(), we = in.get<u8>();
            const u16 n = in.get<u16>();
            words(r, px, k, x, y, w, h, c, al, we, in.p, in.p + n);
            in.p += n;
        } else if (op == 6) {
            if (top + 1 < 16) {
                const float a = hi(k.x, x), b = hi(k.y, y), e = lo(k.x + k.w, x + w), g = lo(k.y + k.h, y + h);
                st[++top] = {a, b, hi(0, e - a), hi(0, g - b)};
            }
        } else if (op == 7) {
            if (top) top--;
        } else
            image(r, px, k, *find(r, id), x, y, w, h, c);
    }
    return true;
}
} // namespace ras
