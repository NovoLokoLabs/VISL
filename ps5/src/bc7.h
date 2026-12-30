#pragma once
// BC7 mode 6: one line through the 16 colours (with see-through), 16 steps on it
inline void block(const uint8_t *in, uint64_t out[2]) {
    static const int W[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    if (uint32_t f, g = 0; memcpy(&f, in, 4), [&] {
            for (int i = 1; i < 16; i++) {
                memcpy(&g, in + i * 4, 4);
                if (g != f) return false;
            }
            return true;
        }()) { // one colour: both ends are it, the same answer as below without the search
        if (!in[3]) {
            out[0] = 1u << 6;
            out[1] = 0;
            return;
        }
        int best = 1 << 30, p = 0, e[4] = {};
        for (int q = 0; q < 2; q++) {
            int er = 0, t[4];
            for (int k = 0; k < 4; k++) {
                int x = (in[k] - q + 1) >> 1;
                x = x < 0 ? 0 : x > 127 ? 127 : x;
                t[k] = x;
                const int d = in[k] - (x * 2 + q);
                er += d * d;
            }
            if (er < best) {
                best = er;
                p = q;
                memcpy(e, t, 16);
            }
        }
        uint64_t l = 1u << 6 | (uint64_t)p << 63;
        for (int k = 0; k < 4; k++) l |= (uint64_t)(e[k] | e[k] << 7) << (7 + 14 * k);
        out[0] = l;
        out[1] = (uint64_t)p;
        return;
    }
    float c[16][4];
    float m[4] = {}, n = 0;
    for (int i = 0; i < 16; i++) {
        for (int k = 0; k < 4; k++) c[i][k] = in[i * 4 + k];
        if (in[i * 4 + 3]) {
            n++;
            for (int k = 0; k < 3; k++) m[k] += c[i][k];
        }
    }
    if (n == 0) {
        out[0] = 1u << 6;
        out[1] = 0;
        return;
    }
    for (int i = 0; i < 16; i++)
        if (!in[i * 4 + 3])
            for (int k = 0; k < 3; k++) c[i][k] = m[k] / n; // the colour of a see-through point does not matter
    int a = 0, b = 0;
    for (int pass = 0; pass < 2; pass++) {
        const int from = pass ? a : 0;
        float best = -1;
        int at = 0;
        for (int i = 0; i < 16; i++) {
            float e = 0;
            for (int k = 0; k < 4; k++) e += (c[i][k] - c[from][k]) * (c[i][k] - c[from][k]);
            if (e > best) {
                best = e;
                at = i;
            }
        }
        if (pass)
            b = at;
        else
            a = at;
    }
    float lo[4], hi[4];
    memcpy(lo, c[a], 16);
    memcpy(hi, c[b], 16);
    float berr = 1e30f;
    int be0[4] = {}, be1[4] = {}, bp0 = 0, bp1 = 0;
    uint8_t bi[16] = {};
    for (int round = 0; round < 3; round++) {
        int e0[4], e1[4], p0 = 0, p1 = 0;
        auto snap = [](const float *v, int *e, int &p) {
            float best = 1e30f;
            for (int q = 0; q < 2; q++) {
                float er = 0;
                int t[4];
                for (int k = 0; k < 4; k++) {
                    int x = (int)((v[k] - q) / 2 + 0.5f);
                    x = x < 0 ? 0 : x > 127 ? 127 : x;
                    t[k] = x;
                    const float d = v[k] - (x * 2 + q);
                    er += d * d;
                }
                if (er < best) {
                    best = er;
                    p = q;
                    memcpy(e, t, 16);
                }
            }
        };
        snap(lo, e0, p0);
        snap(hi, e1, p1);
        int v0[4], v1[4];
        float d[4], len = 0;
        for (int k = 0; k < 4; k++) {
            v0[k] = e0[k] * 2 + p0;
            v1[k] = e1[k] * 2 + p1;
            d[k] = (float)(v1[k] - v0[k]);
            len += d[k] * d[k];
        }
        uint8_t ix[16];
        float err = 0;
        for (int i = 0; i < 16; i++) {
            float t = 0;
            if (len > 0) {
                for (int k = 0; k < 4; k++) t += (c[i][k] - v0[k]) * d[k];
                t = t / len * 15;
            }
            int g = (int)(t + 0.5f);
            g = g < 0 ? 0 : g > 15 ? 15 : g;
            ix[i] = (uint8_t)g;
            for (int k = 0; k < 4; k++) {
                const float r = (float)((v0[k] * (64 - W[g]) + v1[k] * W[g] + 32) >> 6) - c[i][k];
                err += r * r;
            }
        }
        if (err < berr) {
            berr = err;
            memcpy(be0, e0, 16);
            memcpy(be1, e1, 16);
            bp0 = p0;
            bp1 = p1;
            memcpy(bi, ix, 16);
        }
        float aa = 0, ab = 0, bb = 0, ax[4] = {}, bx[4] = {};
        for (int i = 0; i < 16; i++) {
            const float t = W[ix[i]] / 64.f, s = 1 - t;
            aa += s * s;
            ab += s * t;
            bb += t * t;
            for (int k = 0; k < 4; k++) {
                ax[k] += s * c[i][k];
                bx[k] += t * c[i][k];
            }
        } // the best ends for these steps
        const float det = aa * bb - ab * ab;
        if (det < 1e-4f) break;
        for (int k = 0; k < 4; k++) {
            lo[k] = (ax[k] * bb - bx[k] * ab) / det;
            hi[k] = (bx[k] * aa - ax[k] * ab) / det;
        }
    }
    if (bi[0] & 8) {
        for (int k = 0; k < 4; k++) {
            const int t = be0[k];
            be0[k] = be1[k];
            be1[k] = t;
        }
        const int t = bp0;
        bp0 = bp1;
        bp1 = t;
        for (auto &x : bi) x = 15 - x;
    }
    uint64_t l = 1u << 6;
    int bit = 7;
    for (int k = 0; k < 4; k++) {
        l |= (uint64_t)be0[k] << bit;
        bit += 7;
        l |= (uint64_t)be1[k] << bit;
        bit += 7;
    }
    l |= (uint64_t)bp0 << 63;
    uint64_t h = (uint64_t)bp1 | (uint64_t)bi[0] << 1;
    for (int i = 1; i < 16; i++) h |= (uint64_t)bi[i] << (4 * i);
    out[0] = l;
    out[1] = h;
}
// where block x, y of a picture that is bw blocks wide lies in memory (order proven with the game's own code,
// test/tex.c)
inline uint32_t place(uint32_t x, uint32_t y, uint32_t bw) {
    return ((y >> 4) * (bw >> 4) + (x >> 4)) << 8 | (y & 1) | (y >> 1 & 1) << 1 | (x & 1) << 2 | (x >> 1 & 1) << 3 |
           (y >> 2 & 1) << 4 | (x >> 2 & 1) << 5 | (y >> 3 & 1) << 6 | (x >> 3 & 1) << 7;
}
