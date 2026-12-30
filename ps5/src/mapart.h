#pragma once
// Pictures for marks on the map: a mod's picture fitted into one of the shapes. Brought over from VISE's
// core/src/map_shapes.cpp (letilav0, MIT); test/mapart.cpp compares both point by point. Needs from the one who
// includes it: u8 u32 ... , h_alloc / h_free.
namespace art {
enum { SIDE = 128, EDGE = 4 };
enum shape_t { SAFEHOUSE, BANK, NONE, CIRCLE, ROUNDED, DIAMOND, HEXAGON, SHIELD, PIN, OWN };
struct img {
    const u8 *px;
    int w, h;
};
struct spec {
    int shape, fit;
    int rim;
    u32 rim_color;
    bool has_ground;
    u32 ground;
    img mask;
}; // fit: 0 inside, 1 contain, 2 cover
struct box {
    int l, t, r, b;
};
static inline float lowest(float a, float b) {
    return b < a ? b : a;
}
static inline float highest(float a, float b) {
    return a < b ? b : a;
}
static inline int mid(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
static inline u8 byte_of(float v) {
    const float r = roundf(v);
    return r <= 0 ? 0 : r >= 255 ? 255 : (u8)r;
}
static const u8 *point(const img &p, int x, int y) {
    return p.px + ((size_t)mid(y, 0, p.h - 1) * p.w + mid(x, 0, p.w - 1)) * 4;
}
// p drawn sw x sh points big into the middle of out (w x h), the rest is ground
static void sample(const img &p, int w, int h, int sw, int sh, const u8 *ground, u8 *out) {
    for (int i = 0; i < w * h; i++) memcpy(out + i * 4, ground, 4);
    const int left = (w - sw) / 2, top = (h - sh) / 2;
    for (int y = 0; y < h; y++) {
        const int sy = y - top;
        if (sy < 0 || sy >= sh) continue;
        const float fy = (sy + 0.5f) / sh * p.h - 0.5f, fy0 = floorf(fy), ty = fy - fy0;
        for (int x = 0; x < w; x++) {
            const int sx = x - left;
            if (sx < 0 || sx >= sw) continue;
            const float fx = (sx + 0.5f) / sw * p.w - 0.5f, fx0 = floorf(fx), tx = fx - fx0;
            const int x0 = (int)fx0, y0 = (int)fy0;
            const u8 *c[4] = {point(p, x0, y0), point(p, x0 + 1, y0), point(p, x0, y0 + 1), point(p, x0 + 1, y0 + 1)};
            const float k[4] = {(1 - tx) * (1 - ty) * c[0][3], tx * (1 - ty) * c[1][3], (1 - tx) * ty * c[2][3],
                                tx * ty * c[3][3]},
                        a = k[0] + k[1] + k[2] + k[3];
            u8 *d = out + ((size_t)y * w + x) * 4;
            for (int i = 0; i < 3; i++)
                d[i] = a > 0 ? byte_of((k[0] * c[0][i] + k[1] * c[1][i] + k[2] * c[2][i] + k[3] * c[3][i]) / a) : 0;
            d[3] = byte_of(a);
        }
    }
}
static void fit_on(const img &p, int w, int h, bool cover, const u8 *ground, u8 *out) {
    const float a = (float)w / p.w, d = (float)h / p.h, s = cover ? highest(a, d) : lowest(a, d);
    int sw = (int)roundf(p.w * s), sh = (int)roundf(p.h * s);
    sample(p, w, h, sw < 1 ? 1 : sw, sh < 1 ? 1 : sh, ground, out);
}
struct mask {
    float c[SIDE * SIDE];
    float at(int x, int y) const {
        return c[y * SIDE + x];
    }
    float get(int x, int y) const {
        return x >= 0 && x < SIDE && y >= 0 && y < SIDE ? at(x, y) : 0;
    }
    template <class F> void of(F in) {
        for (int y = 0; y < SIDE; y++)
            for (int x = 0; x < SIDE; x++) {
                int n = 0;
                for (int j = 0; j < 4; j++)
                    for (int i = 0; i < 4; i++) n += in(x + (i + 0.5f) * 0.25f, y + (j + 0.5f) * 0.25f);
                c[y * SIDE + x] = n * 0.0625f;
            }
    }
    template <class F> void unit(F in) {
        const float R = SIDE / 2 - 2.0f;
        of([&](float x, float y) { return in((x - SIDE / 2) / R, (y - SIDE / 2) / R); });
    }
    bool bounds(box &o) const {
        o = {SIDE, SIDE, 0, 0};
        for (int y = 0; y < SIDE; y++)
            for (int x = 0; x < SIDE; x++)
                if (at(x, y) > 0) {
                    if (x < o.l) o.l = x;
                    if (y < o.t) o.t = y;
                    if (x >= o.r) o.r = x + 1;
                    if (y >= o.b) o.b = y + 1;
                }
        return o.l < o.r && o.t < o.b;
    }
    // every point becomes the least one within r points. full[]: how many whole points lie above and left, so that the
    // inside of a shape needs no search
    void eroded(int r, mask &o, u16 *full) const {
        const int N = SIDE + 1;
        for (int i = 0; i < N; i++) full[i] = full[i * N] = 0;
        for (int y = 0; y < SIDE; y++)
            for (int x = 0; x < SIDE; x++)
                full[(y + 1) * N + x + 1] =
                    (u16)(full[y * N + x + 1] + full[(y + 1) * N + x] - full[y * N + x] + (at(x, y) == 1.0f));
        for (int y = 0; y < SIDE; y++)
            for (int x = 0; x < SIDE; x++) {
                float v = at(x, y);
                const int x0 = x - r, y0 = y - r, x1 = x + r + 1, y1 = y + r + 1;
                if (x0 >= 0 && y0 >= 0 && x1 <= SIDE && y1 <= SIDE &&
                    (u16)(full[y1 * N + x1] - full[y0 * N + x1] - full[y1 * N + x0] + full[y0 * N + x0]) ==
                        (2 * r + 1) * (2 * r + 1)) {
                    o.c[y * SIDE + x] = 1;
                    continue;
                }
                for (int j = -r; j <= r && v != 0; j++)
                    for (int i = -r; i <= r && v != 0; i++)
                        if (i * i + j * j <= r * r) v = lowest(v, get(x + i, y + j));
                o.c[y * SIDE + x] = v;
            }
    }
    // the biggest box of these proportions in whole points, the one nearest to the middle
    bool inside(int pw, int ph, box &best) const {
        box b;
        if (!bounds(b)) return false;
        const int cx = b.l + b.r, cy = b.t + b.b;
        double top = 0;
        i64 near_ = 0x7FFFFFFFFFFFFFFFll;
        bool got = false;
        bool cov[SIDE];
        for (int y = b.t; y < b.b; y++) {
            for (auto &q : cov) q = true;
            for (int end = y + 1; end <= b.b; end++) {
                for (int x = b.l; x < b.r; x++) cov[x] = cov[x] && at(x, end - 1) == 1.0f;
                for (int x = b.l; x < b.r;) {
                    const int s = x;
                    while (x < b.r && cov[x]) x++;
                    if (x == s) {
                        x++;
                        continue;
                    }
                    const double k1 = (double)(x - s) / pw, k2 = (double)(end - y) / ph, k = k2 < k1 ? k2 : k1;
                    int w = (int)round(pw * k), h = (int)round(ph * k);
                    if (w < 1) w = 1;
                    if (h < 1) h = 1;
                    const int l = mid(cx > w ? (cx - w) / 2 : 0, s, x >= w ? x - w : s),
                              t = mid(cy > h ? (cy - h) / 2 : 0, y, end >= h ? end - h : y);
                    const i64 dx = 2 * l + w - cx, dy = 2 * t + h - cy, d = dx * dx + dy * dy;
                    if (k > top || (k == top && d < near_)) {
                        best = {l, t, l + w, t + h};
                        top = k;
                        near_ = d;
                        got = true;
                    }
                }
            }
        }
        return got;
    }
};
struct work {
    mask out, face, rim, room;
    u16 full[(SIDE + 1) * (SIDE + 1)];
    u8 fit[SIDE * SIDE * 4];
};
static bool head(float x, float y) {
    return x * x + y * y <= 48.0f * 48.0f;
}
static bool pin(float x, float y) {
    const float R = SIDE / 2 - 2.0f, tip = R, touch = 48.0f * 48.0f / tip, q = 48.0f / tip,
                half = 48.0f * sqrtf(1 - q * q);
    return head(x, y) || (y >= touch && y <= tip && fabsf(x) <= half * (tip - y) / (tip - touch));
}
static void over(float *u, const u8 *c, float al) {
    const float k = u[3] * (1 - al), a = al + k;
    if (a <= 0) {
        u[0] = u[1] = u[2] = u[3] = 0;
        return;
    }
    for (int i = 0; i < 3; i++) u[i] = (c[i] * al + u[i] * k) / a;
    u[3] = a;
}
// -> 0 = done (out: SIDE x SIDE points, scale: how much bigger the mark has to be drawn), else why not
static const char *bake(const img &p, const spec &s, work &w, u8 *out, float &scale) {
    scale = 1;
    box b;
    const float S3 = 1.7320508075688772935f, S2 = 1.4142135623730950488f;
    if (s.shape == NONE) {
        fit_on(p, SIDE, SIDE, false, p.px, out);
        return 0;
    }
    if (s.shape == SAFEHOUSE || s.shape == BANK) {
        if (s.shape == BANK)
            w.out.of([&](float x, float y) {
                const float u = fabsf(x - 64), v = fabsf(y - 64);
                return u <= 53 && v <= 51 && u + v <= 88.0f - 6.0f * S2;
            });
        else
            w.out.of([](float x, float y) {
                const float ax = fabsf(x - 64), ay = fabsf(y - 64), u = highest(ax - 40, 0), v = highest(ay - 40, 0);
                return ax <= 52 && ay <= 52 && u * u + v * v <= 144;
            });
        w.out.bounds(b);
        fit_on(p, b.r - b.l, b.b - b.t, true, p.px, w.fit);
        memset(out, 0, SIDE * SIDE * 4);
        for (int y = b.t; y < b.b; y++)
            for (int x = b.l; x < b.r; x++) {
                const u8 *q = w.fit + ((size_t)(y - b.t) * (b.r - b.l) + x - b.l) * 4;
                u8 *d = out + (y * SIDE + x) * 4;
                memcpy(d, q, 3);
                d[3] = byte_of(q[3] * w.out.at(x, y));
            }
        return 0;
    }
    switch (s.shape) {
    case CIRCLE:
        w.out.unit([](float u, float v) { return u * u + v * v <= 1; });
        break;
    case ROUNDED:
        w.out.unit([](float u, float v) {
            const float k = 0.3f, au = fabsf(u), av = fabsf(v), du = highest(au - (1 - k), 0),
                        dv = highest(av - (1 - k), 0);
            return au <= 1 && av <= 1 && du * du + dv * dv <= k * k;
        });
        break;
    case DIAMOND:
        w.out.unit([](float u, float v) { return fabsf(u) + fabsf(v) <= 1; });
        break;
    case HEXAGON:
        w.out.unit([&](float u, float v) {
            const float au = fabsf(u);
            return au <= S3 / 2 && fabsf(v) <= 1 - au / S3;
        });
        break;
    case SHIELD:
        w.out.unit([](float u, float v) {
            const float t = (v - 0.1f) / (1 - 0.1f), g = v <= 0.1f ? 1 : 1 - t * t;
            return v >= -0.92f && v <= 1 && fabsf(u) <= 0.86f * g;
        });
        break;
    case PIN:
        w.out.of([](float x, float y) { return pin(x - 64, y - 64); });
        break;
    case OWN: {
        if (!s.mask.px) return "invalid_arg";
        const u8 no[4] = {};
        fit_on(s.mask, SIDE, SIDE, false, no, w.fit);
        for (int i = 0; i < SIDE * SIDE; i++) w.out.c[i] = w.fit[i * 4 + 3] / 255.0f;
        break;
    }
    default:
        return "invalid_arg";
    }
    if (s.shape == PIN)
        w.face.of([](float x, float y) { return head(x - 64, y - 64); });
    else
        w.face = w.out;
    w.out.eroded(EDGE, w.rim, w.full);
    w.face.eroded(EDGE + s.rim, w.room, w.full);
    u8 g[4];
    if (s.has_ground) {
        g[0] = s.ground >> 16;
        g[1] = s.ground >> 8;
        g[2] = s.ground;
        g[3] = 255;
    } else
        memcpy(g, p.px, 4);
    if (!(s.fit == 0 ? w.room.inside(p.w, p.h, b) : w.room.bounds(b))) return "invalid_arg"; // the rim leaves no room
    const int bw = b.r - b.l, bh = b.b - b.t;
    if (s.fit == 0) {
        const u8 no[4] = {};
        sample(p, bw, bh, bw, bh, no, w.fit);
    } else
        fit_on(p, bw, bh, s.fit == 2, s.fit == 2 ? p.px : g, w.fit);
    const u8 edge[3] = {0x14, 0x14, 0x14}, rc[3] = {(u8)(s.rim_color >> 16), (u8)(s.rim_color >> 8), (u8)s.rim_color};
    for (int y = 0; y < SIDE; y++)
        for (int x = 0; x < SIDE; x++) {
            float t[4] = {};
            over(t, edge, w.out.at(x, y));
            over(t, rc, w.rim.at(x, y));
            const float c = w.room.at(x, y);
            if (s.fit == 0) over(t, g, c * g[3] / 255.0f);
            if (x >= b.l && x < b.r && y >= b.t && y < b.b) {
                const u8 *q = w.fit + ((size_t)(y - b.t) * bw + x - b.l) * 4;
                over(t, q, c * q[3] / 255.0f);
            }
            u8 *d = out + (y * SIDE + x) * 4;
            d[0] = byte_of(t[0]);
            d[1] = byte_of(t[1]);
            d[2] = byte_of(t[2]);
            d[3] = byte_of(t[3] * 255);
        }
    if (!w.face.bounds(b)) return "invalid_arg";
    const int fw = b.r - b.l, fh = b.b - b.t;
    scale = 2 * (SIDE / 2 - 2.0f) * 49 / 47 / (fw > fh ? fw : fh);
    return 0;
}
} // namespace art
