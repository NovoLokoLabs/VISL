// A mod's pixels for one of the game's own textures (ViceHook's textureReplace, textureSwapAdd). Here a picture becomes
// exactly what the game expects to read: the same format, size, smaller steps and order in memory as that texture has
// in its store (.ttpf). The store itself is only read. How a texture lies in memory: VISE's
// scripts/stream-texture/ttpf.py (MIT, tables from Mesa's addrlib, MIT) and, inside 256 bytes of the big tiles,
// textures::turn; checked against stores of the PS5 (test/repaint.cpp).
#pragma once
#include "textures.hpp"
#include "picture.hpp"
namespace repaint {
enum {
    NO_STORE = -1,
    BAD_STORE = -2,
    NO_KEY = -3,
    FORMAT = -4,
    NO_PICTURE = -5,
    SIZE = -6,
    DISK = -7,
    NO_PLACE = -8,
    NO_BYTES = -9,
    NO_MEMORY = -10
};
struct Tex {
    uint32_t w, h, mips, fmt, mode, depth, kind;
    uint64_t at;
};
inline Tex tex(const uint8_t *rec) {
    uint32_t v[3];
    memcpy(v, rec, 12);
    return {(v[0] & 0x3FFF) + 1,
            (v[0] >> 14 & 0x3FFF) + 1,
            (v[0] >> 28) + (v[1] & 7),
            v[1] >> 3 & 127,
            v[1] >> 23,
            (v[1] >> 10 & 0x7FF) + 1,
            v[1] >> 21 & 3,
            (uint64_t)(v[2] & 0x1FFFFF) * 4096};
}
inline int bytes_of(uint32_t f) {
    return f == 71 || f == 72 || f == 80 || f == 81                                               ? 8
           : f == 77 || f == 78 || f == 83 || f == 84 || f == 95 || f == 96 || f == 98 || f == 99 ? 16
                                                                                                  : 0;
} // of one block of 4 x 4 points
struct Level {
    uint32_t w, h, across, tx, ty;
    uint64_t at, size;
    bool tail;
}; // w, h, across: in blocks
struct Layout {
    std::vector<Level> v;
    uint32_t tile, ta, td;
    int e, log;
    uint64_t size = 0;
    bool ok = false;
    Layout(const Tex &t) {
        e = bytes_of(t.fmt);
        tile = t.mode >> 1 & 15 ? 4096 : 65536;
        ta = td = 0;
        log = e == 16 ? 4 : 3;
        if (!e || !t.mips || t.mips > 15 || t.depth != 1) return;
        const int half = tile == 4096 ? 6 : 8;
        const uint32_t most = tile == 4096 ? 8 : 12, a = (t.w + 3) / 4, d = (t.h + 3) / 4;
        ta = 1u << (half - log / 2);
        td = 1u << (half - (log + 1) / 2);
        uint32_t tail = t.mips;
        auto of = [&](uint32_t i, uint32_t &w, uint32_t &h) {
            w = std::max(1u, (a + (1u << i) - 1) >> i);
            h = std::max(1u, (d + (1u << i) - 1) >> i);
        };
        for (uint32_t i = 0; i < t.mips; i++) {
            uint32_t w, h;
            of(i, w, h);
            if (t.mips > 1 && w <= ta / 2 && h <= td && t.mips - i <= most) {
                tail = i;
                break;
            }
            const uint32_t sa = (w + ta - 1) / ta * ta, sd = (h + td - 1) / td * td;
            v.push_back({w, h, sa, 0, 0, 0, (uint64_t)sa * sd * e, false});
        }
        uint64_t o = tail < t.mips ? tile : 0;
        for (size_t i = v.size(); i--;) {
            v[i].at = o;
            o += v[i].size;
        } // the smallest steps share the first tile, then they get bigger
        for (uint32_t i = tail; i < t.mips; i++) {
            const uint32_t n = most - 1 - (i - tail), p = n > 6 ? 16u << n : n << 8;
            uint32_t x = 0, y = 0, w, h;
            for (int b = 0; b < 6; b++) {
                x |= (p >> (9 + 2 * b) & 1) << b;
                y |= (p >> (8 + 2 * b) & 1) << b;
            }
            of(i, w, h);
            v.push_back({w, h, ta, x * (log == 4 ? 4u : 8u), y * 4u, 0, tile, true});
        }
        size = o;
        ok = true;
    }
    uint32_t place(uint32_t x, uint32_t y) const { // of a block inside its tile
        static const int8_t K4[2][12] = {{0, 0, 0, 1, -1, -2, 2, 3, -3, 4, -4, 5},
                                         {0, 0, 0, 0, -1, -2, 1, 2, -3, 3, -4, 4}},
                            K64[2][16] = {{0, 0, 0, 1, -1, 2, 3, -2, -3, 4, -4, 5, -5, 6, -6, 7},
                                          {0, 0, 0, 0, 1, -1, 2, -2, -3, 3, -4, 4, -5, 5, -6, 6}};
        const int8_t *p = tile == 4096 ? K4[log - 3] : K64[log - 3];
        uint32_t r = 0;
        for (int b = 0; b < (tile == 4096 ? 12 : 16); b++)
            if (p[b]) r |= ((p[b] > 0 ? x >> (p[b] - 1) : y >> (-p[b] - 1)) & 1) << b;
        return r;
    }
    uint64_t block(size_t i, uint32_t x, uint32_t y) const {
        const Level &l = v[i];
        return l.tail ? place(x + l.tx, y + l.ty)
                      : l.at + (uint64_t)(y / td * (l.across / ta) + x / ta) * tile + place(x % ta, y % td);
    }
};
// one block of 4 x 4 points (RGBA) -> how the format keeps it
inline void one(const uint8_t *in, int ch, uint8_t *o) { // one channel: two ends and six steps between them
    int a = 0, b = 255;
    for (int i = 0; i < 16; i++) {
        const int v = in[i * 4 + ch];
        a = std::max(a, v);
        b = std::min(b, v);
    }
    o[0] = (uint8_t)a;
    o[1] = (uint8_t)b;
    uint64_t m = 0;
    if (a > b)
        for (int i = 0; i < 16; i++) {
            const int k = ((a - in[i * 4 + ch]) * 7 * 2 + (a - b)) / (2 * (a - b));
            m |= (uint64_t)(k == 0 ? 0 : k == 7 ? 1 : k + 1) << (3 * i);
        }
    memcpy(o + 2, &m, 6);
}
inline void
colour(const uint8_t *in, uint8_t *o,
       bool holes) { // two colours and two between them; holes: BC1 with see-through points, one colour between
    float m[3] = {}, c[6] = {};
    int n = 0;
    bool hole = false;
    for (int i = 0; i < 16; i++) {
        if (holes && in[i * 4 + 3] < 128) {
            hole = true;
            continue;
        }
        n++;
        for (int k = 0; k < 3; k++) m[k] += in[i * 4 + k];
    }
    if (!n) {
        memset(o, 0, 4);
        memset(o + 4, 255, 4);
        return;
    }
    for (float &x : m) x /= n;
    for (int i = 0; i < 16; i++) {
        if (holes && in[i * 4 + 3] < 128) continue;
        const float r = in[i * 4] - m[0], g = in[i * 4 + 1] - m[1], b = in[i * 4 + 2] - m[2];
        c[0] += r * r;
        c[1] += r * g;
        c[2] += r * b;
        c[3] += g * g;
        c[4] += g * b;
        c[5] += b * b;
    }
    float d[3] = {0.299f, 0.587f, 0.114f};
    for (int q = 0; q < 6; q++) {
        const float x = d[0] * c[0] + d[1] * c[1] + d[2] * c[2], y = d[0] * c[1] + d[1] * c[3] + d[2] * c[4],
                    z = d[0] * c[2] + d[1] * c[4] + d[2] * c[5],
                    l = std::max({x < 0 ? -x : x, y < 0 ? -y : y, z < 0 ? -z : z});
        if (l < 1e-6f) break;
        d[0] = x / l;
        d[1] = y / l;
        d[2] = z / l;
    }
    float lo = 1e9f, hi = -1e9f, ll = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    for (int i = 0; i < 16; i++) {
        if (holes && in[i * 4 + 3] < 128) continue;
        const float t =
            ((in[i * 4] - m[0]) * d[0] + (in[i * 4 + 1] - m[1]) * d[1] + (in[i * 4 + 2] - m[2]) * d[2]) / ll;
        lo = std::min(lo, t);
        hi = std::max(hi, t);
    }
    float E[2][3];
    for (int k = 0; k < 3; k++) {
        E[0][k] = m[k] + d[k] * hi;
        E[1][k] = m[k] + d[k] * lo;
    }
    auto pack = [](const float *f) {
        auto q = [](float x, int s) {
            const int v = (int)(x * s / 255 + 0.5f);
            return v < 0 ? 0 : v > s ? s : v;
        };
        return (uint16_t)(q(f[0], 31) << 11 | q(f[1], 63) << 5 | q(f[2], 31));
    };
    uint32_t best = ~0u;
    for (int round = 0; round < 3; round++) {
        uint16_t a = pack(E[0]), b = pack(E[1]);
        if (hole ? a > b : a < b) std::swap(a, b);
        int P[4][3];
        const uint16_t q[2] = {a, b};
        for (int i = 0; i < 2; i++) {
            const int r = q[i] >> 11, g = q[i] >> 5 & 63, l = q[i] & 31;
            P[i][0] = r << 3 | r >> 2;
            P[i][1] = g << 2 | g >> 4;
            P[i][2] = l << 3 | l >> 2;
        }
        const bool four = !hole && a > b;
        for (int k = 0; k < 3; k++) {
            P[2][k] = four ? (2 * P[0][k] + P[1][k]) / 3 : (P[0][k] + P[1][k]) / 2;
            P[3][k] = (P[0][k] + 2 * P[1][k]) / 3;
        }
        uint32_t bits = 0, err = 0;
        float aa = 0, ab = 0, bb = 0, X[3] = {}, Y[3] = {};
        static const float W4[4] = {1, 0, 2 / 3.f, 1 / 3.f}, W3[3] = {1, 0, 0.5f};
        for (int i = 0; i < 16; i++) {
            if (holes && in[i * 4 + 3] < 128) {
                bits |= 3u << 2 * i;
                continue;
            }
            uint32_t be = ~0u;
            int at = 0;
            for (int j = 0; j < (four ? 4 : 3); j++) {
                uint32_t s = 0;
                for (int k = 0; k < 3; k++) {
                    const int x = in[i * 4 + k] - P[j][k];
                    s += (uint32_t)(x * x);
                }
                if (s < be) {
                    be = s;
                    at = j;
                }
            }
            bits |= (uint32_t)at << 2 * i;
            err += be;
            const float s = four ? W4[at] : W3[at], t = 1 - s;
            aa += s * s;
            ab += s * t;
            bb += t * t;
            for (int k = 0; k < 3; k++) {
                X[k] += s * in[i * 4 + k];
                Y[k] += t * in[i * 4 + k];
            }
        }
        if (err < best) {
            best = err;
            memcpy(o, &a, 2);
            memcpy(o + 2, &b, 2);
            memcpy(o + 4, &bits, 4);
        }
        const float det = aa * bb - ab * ab;
        if (det < 1e-3f) break;
        for (int k = 0; k < 3; k++) {
            E[0][k] = (X[k] * bb - Y[k] * ab) / det;
            E[1][k] = (Y[k] * aa - X[k] * ab) / det;
        }
    }
}
inline void put(const uint8_t *in, uint32_t f, uint8_t *o) {
    if (f == 71 || f == 72)
        colour(in, o, true);
    else if (f == 77 || f == 78) {
        one(in, 3, o);
        colour(in, o + 8, false);
    } else if (f == 80)
        one(in, 0, o);
    else if (f == 83) {
        one(in, 0, o);
        one(in, 1, o + 8);
    } else {
        uint64_t q[2];
        pic::block(in, q);
        memcpy(o, q, 16);
    }
}
inline bool can(uint32_t f) {
    return f == 71 || f == 72 || f == 77 || f == 78 || f == 80 || f == 83 || f == 98 || f == 99;
} // not: light (BC6H), and numbers with a sign (81, 84), which a picture does not have
inline pic::bytes half(const pic::bytes &p, uint32_t &w,
                       uint32_t &h) { // the next smaller step; a see-through point does not colour its neighbours
    const uint32_t W = std::max(1u, w / 2), H = std::max(1u, h / 2);
    pic::bytes o((size_t)W * H * 4);
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            uint32_t s[4] = {}, plain[3] = {};
            for (int j = 0; j < 4; j++) {
                const uint8_t *q =
                    &p[((size_t)std::min(y * 2 + (j >> 1), h - 1) * w + std::min(x * 2 + (j & 1), w - 1)) * 4];
                for (int k = 0; k < 3; k++) {
                    s[k] += q[k] * q[3];
                    plain[k] += q[k];
                }
                s[3] += q[3];
            }
            uint8_t *q = &o[((size_t)y * W + x) * 4];
            for (int k = 0; k < 3; k++) q[k] = (uint8_t)(s[3] ? (s[k] + s[3] / 2) / s[3] : (plain[k] + 2) / 4);
            q[3] = (uint8_t)((s[3] + 2) / 4);
        }
    w = W;
    h = H;
    return o;
}
inline int make(const std::string &png, const Tex &t, std::string &out, std::string &why) {
    const Layout l(t);
    if (!l.ok || !can(t.fmt) || (t.kind != 1 && t.kind != 0) || l.size > 64u << 20) {
        why = "its format (" + std::to_string(t.fmt) + ") cannot be written";
        return FORMAT;
    }
    pic::bytes px;
    uint32_t w = 0, h = 0;
    if (const char *e = pic::png(png, w, h, px)) {
        why = e;
        return NO_PICTURE;
    }
    if (w != t.w || h != t.h) {
        why = "the picture has " + std::to_string(w) + " x " + std::to_string(h) + " points, the texture " +
              std::to_string(t.w) + " x " + std::to_string(t.h);
        return SIZE;
    }
    out.assign(l.size, 0);
    for (size_t i = 0; i < l.v.size(); i++) {
        if (i) px = half(px, w, h);
        for (uint32_t y = 0; y < l.v[i].h; y++)
            for (uint32_t x = 0; x < l.v[i].w; x++) {
                uint8_t b[64];
                for (uint32_t j = 0; j < 16; j++)
                    memcpy(b + j * 4,
                           &px[((size_t)std::min(y * 4 + (j >> 2), h - 1) * w + std::min(x * 4 + (j & 3), w - 1)) * 4],
                           4);
                put(b, t.fmt, (uint8_t *)&out[l.block(i, x, y)]);
            }
    }
    if (l.tile == 65536) textures::turn((uint8_t *)&out[0], out.size(), l.e);
    return 1;
}
// ---- the store
struct Store {
    std::string path;
    uint32_t n = 0;
    uint64_t end = 0;
    std::vector<uint8_t> rec;
    std::vector<uint64_t> key;
};
inline bool load(const std::string &path, Store &s) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t h[16];
    bool ok = fread(h, 1, 16, f) == 16 && !memcmp(h, "ETPF", 4);
    if (ok) memcpy(&s.n, h + 8, 4);
    ok = ok && s.n && s.n <= 1000000;
    if (ok) {
        s.rec.resize((size_t)s.n * 16);
        s.key.resize(s.n);
        ok = fread(s.rec.data(), 16, s.n, f) == s.n && fread(s.key.data(), 8, s.n, f) == s.n;
    }
    fclose(f);
    struct stat st;
    if (ok && !stat(path.c_str(), &st)) s.end = (uint64_t)st.st_size;
    for (size_t i = 1; ok && i < s.key.size(); i++) ok = s.key[i - 1] < s.key[i];
    s.path = path;
    return ok;
}
inline std::string short_name(std::string n) {
    for (char &c : n) c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
    const size_t a = n.rfind('/');
    if (a != std::string::npos) n.erase(0, a + 1);
    if (n.size() > 5 && !n.compare(n.size() - 5, 5, ".ttpf")) n.resize(n.size() - 5);
    return n;
} // "x64/data/TTDB_Weapons.ttpf" -> "ttdb_weapons"
template <class LS>
std::string find(const std::vector<std::string> &roots, const std::string &name,
                 LS ls) { // roots: where the game's "ttdb" folder can be; the stores lie one folder further in
    const std::string want = short_name(name);
    if (want.empty()) return "";
    for (auto &r : roots)
        for (auto &d : ls(r))
            for (auto &f : ls(r + "/" + d))
                if (f.size() > 5 && !f.compare(f.size() - 5, 5, ".ttpf") && short_name(f) == want)
                    return r + "/" + d + "/" + f;
    return "";
}
inline int by_key(const Store &s, uint64_t key) {
    const auto i = std::lower_bound(s.key.begin(), s.key.end(), key);
    return i == s.key.end() || *i != key ? -1 : (int)(i - s.key.begin());
}
inline int by_place(const Store &s, uint64_t at, uint64_t size) {
    for (uint32_t i = 0; i < s.n; i++) {
        const Tex t = tex(&s.rec[i * 16]);
        if (!t.at || t.at != at) continue;
        const Layout l(t);
        if (l.ok && l.size == size) return (int)i;
    }
    return -1;
} // exactly one whole texture
} // namespace repaint
