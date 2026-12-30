/* LZMA, raw (lc 3 lp 0 pb 2): the unpacker of the payload and of the font picture inside it. Needs u8 u16 u32. */
#pragma once
struct lz {
    const u8 *in;
    u32 range, code;
};
static inline void norm(struct lz *z) {
    if (z->range < 1u << 24) {
        z->range <<= 8;
        z->code = z->code << 8 | *z->in++;
    }
}
static u32 bit(struct lz *z, u16 *p) {
    norm(z);
    u32 b = (z->range >> 11) * *p;
    if (z->code < b) {
        z->range = b;
        *p += (2048 - *p) >> 5;
        return 0;
    }
    z->range -= b;
    z->code -= b;
    *p -= *p >> 5;
    return 1;
}
static u32 tree(struct lz *z, u16 *p, int n) {
    u32 m = 1;
    for (int i = 0; i < n; i++) m = m << 1 | bit(z, p + m);
    return m - (1u << n);
}
static u32 rtree(struct lz *z, u16 *p, int n) {
    u32 m = 1, r = 0;
    for (int i = 0; i < n; i++) {
        u32 b = bit(z, p + m);
        m = m << 1 | b;
        r |= b << i;
    }
    return r;
}
struct len {
    u16 c[2], lo[16][8], mid[16][8], hi[256];
};
struct probs {
    u16 lit[8 * 0x300], match[12][16], rep[12], rep0[12], rep1[12], rep2[12], rep0l[12][16], slot[4][64], spec[128],
        align[16];
    struct len ml, rl;
};
static u32 lenget(struct lz *z, struct len *l, u32 ps) {
    if (!bit(z, &l->c[0])) return tree(z, l->lo[ps], 3);
    if (!bit(z, &l->c[1])) return 8 + tree(z, l->mid[ps], 3);
    return 16 + tree(z, l->hi, 8);
}
static int unlzma(const u8 *in, u8 *out, u32 n, struct probs *P) {
    for (u32 i = 0; i < sizeof *P / 2; i++) ((volatile u16 *)P)[i] = 1024;
    struct lz z = {in + 1, 0xFFFFFFFFu, 0};
    for (int i = 0; i < 4; i++) z.code = z.code << 8 | *z.in++;
    u32 st = 0, r0 = 0, r1 = 0, r2 = 0, r3 = 0, o = 0;
    while (o < n) {
        const u32 ps = o & 3;
        if (!bit(&z, &P->match[st][ps])) {
            u16 *p = P->lit + 0x300 * ((o ? out[o - 1] : 0) >> 5);
            u32 m = 1;
            if (st >= 7) {
                u32 mb = out[o - r0 - 1];
                do {
                    u32 b = mb >> 7 & 1;
                    mb <<= 1;
                    u32 c = bit(&z, p + ((1 + b) << 8) + m);
                    m = m << 1 | c;
                    if (b != c) break;
                } while (m < 0x100);
            }
            while (m < 0x100) m = m << 1 | bit(&z, p + m);
            out[o++] = (u8)m;
            st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6;
            continue;
        }
        u32 l;
        if (bit(&z, &P->rep[st])) {
            if (!bit(&z, &P->rep0[st])) {
                if (!bit(&z, &P->rep0l[st][ps])) {
                    st = st < 7 ? 9 : 11;
                    if (r0 >= o) return 0;
                    out[o] = out[o - r0 - 1];
                    o++;
                    continue;
                }
            } else {
                u32 d;
                if (!bit(&z, &P->rep1[st]))
                    d = r1;
                else {
                    if (!bit(&z, &P->rep2[st]))
                        d = r2;
                    else {
                        d = r3;
                        r3 = r2;
                    }
                    r2 = r1;
                }
                r1 = r0;
                r0 = d;
            }
            l = lenget(&z, &P->rl, ps);
            st = st < 7 ? 8 : 11;
        } else {
            r3 = r2;
            r2 = r1;
            r1 = r0;
            l = lenget(&z, &P->ml, ps);
            st = st < 7 ? 7 : 10;
            u32 s = tree(&z, P->slot[l < 4 ? l : 3], 6);
            if (s < 4)
                r0 = s;
            else {
                int k = (int)(s >> 1) - 1;
                r0 = (2 | (s & 1)) << k;
                if (s < 14)
                    r0 += rtree(&z, P->spec + r0 - s, k);
                else {
                    u32 d = 0;
                    for (int i = 0; i < k - 4; i++) {
                        norm(&z);
                        z.range >>= 1;
                        u32 t = 0u - ((z.code -= z.range) >> 31);
                        z.code += z.range & t;
                        d = (d << 1) + t + 1;
                    }
                    r0 += (d << 4) + rtree(&z, P->align, 4);
                }
            }
            if (r0 == 0xFFFFFFFFu) break;
        }
        l += 2;
        if (r0 >= o || l > n - o) return 0;
        while (l--) {
            out[o] = out[o - r0 - 1];
            o++;
        }
    }
    return o == n;
}
