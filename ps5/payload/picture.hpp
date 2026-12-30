// VISL: a mod's PNG -> BC7 blocks in the order the PS5 keeps them in memory. All of it happens in the payload, not in
// the game.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
struct Picture {
    uint32_t w = 0, h = 0;
    float su = 1, sv = 1;
    std::string data;
    std::string err;
}; // w, h: whole tiles of 64; su, sv: the part the picture fills
namespace pic {
typedef std::vector<uint8_t> bytes;
struct Bits {
    const uint8_t *p;
    size_t n, i = 0;
    uint64_t b = 0;
    int c = 0;
    bool bad = false;
    void fill() {
        while (c <= 56) {
            if (i < n)
                b |= (uint64_t)p[i] << c;
            else if (i > n + 16) {
                bad = true;
                return;
            }
            i++;
            c += 8;
        }
    }
    uint32_t get(int k) {
        if (c < k) fill();
        uint32_t v = (uint32_t)(b & ((1ull << k) - 1));
        b >>= k;
        c -= k;
        return v;
    }
};
struct Huff {
    uint16_t cnt[16], sym[320];
    bool make(const uint8_t *l, int n) {
        memset(cnt, 0, sizeof cnt);
        for (int i = 0; i < n; i++) cnt[l[i]]++;
        cnt[0] = 0;
        int left = 1;
        for (int i = 1; i < 16; i++) {
            left = left * 2 - cnt[i];
            if (left < 0) return false;
        }
        uint16_t o[16];
        o[1] = 0;
        for (int i = 1; i < 15; i++) o[i + 1] = o[i] + cnt[i];
        for (int i = 0; i < n; i++)
            if (l[i]) sym[o[l[i]]++] = (uint16_t)i;
        return true;
    }
    int read(Bits &s) const {
        if (s.c < 15) s.fill();
        int code = 0, first = 0, at = 0;
        uint64_t b = s.b;
        for (int k = 1; k < 16; k++) {
            code |= b & 1;
            b >>= 1;
            if (code - cnt[k] < first) {
                s.b >>= k;
                s.c -= k;
                return sym[at + code - first];
            }
            at += cnt[k];
            first = (first + cnt[k]) << 1;
            code <<= 1;
        }
        s.bad = true;
        return -1;
    }
};
inline bool inflate(const bytes &z, bytes &o, size_t want) {
    static const uint16_t LB[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                  31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258},
                          DB[] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                  33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                  1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t LX[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0},
                         DX[] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13},
                         ORD[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    if (z.size() < 6) return false;
    Bits s{z.data() + 2, z.size() - 2};
    o.clear();
    o.reserve(want);
    for (bool last = false; !last;) {
        last = s.get(1);
        const int t = s.get(2);
        if (s.bad || t == 3) return false;
        if (!t) {
            s.get(s.c & 7);
            uint32_t n = s.get(16), m = s.get(16);
            if ((n ^ m) != 0xFFFF || o.size() + n > want) return false;
            while (n--) {
                o.push_back((uint8_t)s.get(8));
                if (s.bad) return false;
            }
            continue;
        }
        uint8_t l[320];
        int nl = 288, nd = 30;
        Huff L, D;
        if (t == 1) {
            for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            memset(l + 288, 5, 30);
        } else {
            nl = s.get(5) + 257;
            nd = s.get(5) + 1;
            const int nc = s.get(4) + 4;
            if (nl > 286 || nd > 30) return false;
            uint8_t cl[19] = {};
            for (int i = 0; i < nc; i++) cl[ORD[i]] = (uint8_t)s.get(3);
            Huff C;
            if (!C.make(cl, 19)) return false;
            for (int i = 0; i < nl + nd;) {
                const int c = C.read(s);
                if (s.bad) return false;
                if (c < 16) {
                    l[i++] = (uint8_t)c;
                    continue;
                }
                if (c == 16 && !i) return false;
                const uint8_t v = c == 16 ? l[i - 1] : 0;
                int r = c == 16 ? 3 + s.get(2) : c == 17 ? 3 + s.get(3) : 11 + s.get(7);
                if (i + r > nl + nd) return false;
                while (r--) l[i++] = v;
            }
        }
        if (!L.make(l, nl) || !D.make(l + nl, nd)) return false;
        for (;;) {
            int c = L.read(s);
            if (s.bad) return false;
            if (c < 256) {
                if (o.size() >= want) return false;
                o.push_back((uint8_t)c);
                continue;
            }
            if (c == 256) break;
            if ((c -= 257) > 28) return false;
            int n = LB[c] + s.get(LX[c]);
            const int d = D.read(s);
            if (s.bad || d > 29) return false;
            const size_t back = DB[d] + s.get(DX[d]);
            if (back > o.size() || o.size() + n > want) return false;
            size_t a = o.size() - back;
            while (n--) o.push_back(o[a++]);
        }
    }
    return o.size() == want;
}
inline uint32_t be(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
inline const char *png(const std::string &f, uint32_t &w, uint32_t &h, bytes &px) { // -> nullptr = fine, px = RGBA
    const uint8_t *p = (const uint8_t *)f.data();
    if (f.size() < 45 || memcmp(p, "\x89PNG\r\n\x1a\n", 8) || memcmp(p + 12, "IHDR", 4)) return "not a PNG picture";
    w = be(p + 16);
    h = be(p + 20);
    const int depth = p[24], type = p[25];
    if (!w || !h || w > 2048 || h > 2048) return "bigger than 2048 x 2048";
    if (depth != 8 || p[28] || (type != 0 && type != 2 && type != 3 && type != 4 && type != 6))
        return "this kind of PNG is not supported (8 bit, not interlaced)";
    bytes z, pal(1024, 255), raw;
    for (size_t i = 8; i + 12 <= f.size();) {
        const size_t n = be(p + i);
        const uint8_t *t = p + i + 4, *d = t + 4;
        if (n > f.size() - i - 12) break;
        if (!memcmp(t, "IDAT", 4))
            z.insert(z.end(), d, d + n);
        else if (!memcmp(t, "PLTE", 4))
            for (size_t k = 0; k < n / 3 && k < 256; k++) memcpy(&pal[k * 4], d + k * 3, 3);
        else if (!memcmp(t, "tRNS", 4) && type == 3)
            for (size_t k = 0; k < n && k < 256; k++) pal[k * 4 + 3] = d[k];
        else if (!memcmp(t, "IEND", 4))
            break;
        i += n + 12;
    }
    const int ch = type == 2 ? 3 : type == 6 ? 4 : type == 4 ? 2 : 1;
    const size_t row = (size_t)w * ch;
    if (!inflate(z, raw, (row + 1) * h)) return "the PNG is damaged";
    px.resize((size_t)w * h * 4);
    bytes zero(row, 0);
    const uint8_t *up = zero.data();
    for (uint32_t y = 0; y < h; y++) {
        uint8_t *r = &raw[y * (row + 1)];
        const int k = *r++;
        if (k > 4) return "the PNG is damaged";
        for (size_t i = 0; i < row; i++) {
            const int a = i >= (size_t)ch ? r[i - ch] : 0, b = up[i], c = i >= (size_t)ch ? up[i - ch] : 0;
            int v = 0;
            if (k == 1)
                v = a;
            else if (k == 2)
                v = b;
            else if (k == 3)
                v = (a + b) / 2;
            else if (k == 4) {
                const int q = a + b - c, pa = abs(q - a), pb = abs(q - b), pc = abs(q - c);
                v = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            }
            r[i] = (uint8_t)(r[i] + v);
        }
        up = r;
        uint8_t *o = &px[(size_t)y * w * 4];
        for (uint32_t x = 0; x < w; x++, o += 4) {
            const uint8_t *s = r + x * ch;
            if (type == 6)
                memcpy(o, s, 4);
            else if (type == 2) {
                memcpy(o, s, 3);
                o[3] = 255;
            } else if (type == 3)
                memcpy(o, &pal[s[0] * 4], 4);
            else {
                o[0] = o[1] = o[2] = s[0];
                o[3] = type == 4 ? s[1] : 255;
            }
        }
    }
    return nullptr;
}
#include "../src/bc7.h"
} // namespace pic
inline Picture make_picture(const pic::bytes &px, uint32_t w, uint32_t h) {
    Picture r;
    r.w = (w + 63) & ~63u;
    r.h = (h + 63) & ~63u;
    r.su = (float)w / r.w;
    r.sv = (float)h / r.h;
    const uint32_t bw = r.w / 4, bh = r.h / 4;
    r.data.resize((size_t)bw * bh * 16);
    for (uint32_t y = 0; y < bh; y++)
        for (uint32_t x = 0; x < bw; x++) {
            uint8_t b[64];
            for (uint32_t j = 0; j < 16; j++) {
                const uint32_t X = std::min(x * 4 + (j & 3), w - 1), Y = std::min(y * 4 + (j >> 2), h - 1);
                memcpy(b + j * 4, &px[((size_t)Y * w + X) * 4], 4);
            }
            uint64_t o[2];
            pic::block(b, o);
            memcpy(&r.data[(size_t)pic::place(x, y, bw) * 16], o, 16);
        }
    return r;
}
inline Picture make_picture(const std::string &file) {
    pic::bytes px;
    uint32_t w, h;
    if (const char *e = pic::png(file, w, h, px)) {
        Picture r;
        r.err = e;
        return r;
    }
    return make_picture(px, w, h);
}
namespace pic {
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
#include "lz.h"
} // namespace pic
inline Picture
make_packed(const uint8_t *d) { // the font picture inside VISL (build_payload.py): width, height, packed points
    uint32_t w, h;
    memcpy(&w, d, 4);
    memcpy(&h, d + 4, 4);
    pic::bytes px((size_t)w * h * 4);
    std::vector<pic::probs> P(1);
    if (!pic::unlzma(d + 8, px.data(), (uint32_t)px.size(), P.data())) {
        Picture r;
        r.err = "damaged";
        return r;
    }
    return make_picture(px, w, h);
}
