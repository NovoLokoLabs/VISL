// Unpacks an .lzma file (LZMA1 with a known size). Written from the public LZMA description (Igor Pavlov, public domain).
#pragma once
#include <stdint.h>
#include <stdlib.h>
struct lzd { const uint8_t *in, *end; uint32_t range, code; int bad; };
static inline void lz_norm(struct lzd *d) { if (d->range < 1u << 24) { d->range <<= 8; if (d->in < d->end) d->code = d->code << 8 | *d->in++; else { d->code <<= 8; d->bad++; } } }
static inline int lz_bit(struct lzd *d, uint16_t *p) {
    uint32_t v = *p, b = (d->range >> 11) * v; int r;
    if (d->code < b) { *p = (uint16_t)(v + ((2048 - v) >> 5)); d->range = b; r = 0; } else { *p = (uint16_t)(v - (v >> 5)); d->code -= b; d->range -= b; r = 1; }
    lz_norm(d); return r;
}
static uint32_t lz_direct(struct lzd *d, int n) { uint32_t r = 0; while (n--) { d->range >>= 1; int b = d->code >= d->range; if (b) d->code -= d->range; r = r << 1 | (uint32_t)b; lz_norm(d); } return r; }
static uint32_t lz_tree(struct lzd *d, uint16_t *p, int n) { uint32_t m = 1; for (int i = 0; i < n; i++) m = m << 1 | (uint32_t)lz_bit(d, p + m); return m - (1u << n); }
static uint32_t lz_back(struct lzd *d, uint16_t *p, int n) { uint32_t m = 1, r = 0; for (int i = 0; i < n; i++) { int b = lz_bit(d, p + m); m = m << 1 | (uint32_t)b; r |= (uint32_t)b << i; } return r; }
struct lzl { uint16_t c, c2, low[16][8], mid[16][8], high[256]; };
static uint32_t lz_len(struct lzd *d, struct lzl *l, uint32_t ps) { if (!lz_bit(d, &l->c)) return lz_tree(d, l->low[ps], 3); if (!lz_bit(d, &l->c2)) return 8 + lz_tree(d, l->mid[ps], 3); return 16 + lz_tree(d, l->high, 8); }
static uint8_t *unlzma(const uint8_t *in, size_t n, size_t *out_n) {   // -> malloc'd, NULL if it is broken
    if (n < 18 || in[0] >= 225) return NULL;
    int p0 = in[0], lc = p0 % 9, lp = p0 / 9 % 5, pb = p0 / 45; uint64_t size = 0; for (int i = 0; i < 8; i++) size |= (uint64_t)in[5 + i] << (8 * i);
    if (!size || size > 64u << 20) return NULL;
    struct st { struct lzl len, rep; uint16_t match[12][16], isrep[12], g0[12], g1[12], g2[12], long0[12][16], slot[4][64], spec[128], align[16], lit[]; } *s;
    size_t nlit = (size_t)0x300 << (lc + lp), np = (sizeof *s) / 2 + nlit; uint8_t *o = malloc(size); s = malloc(np * 2); if (!o || !s) { free(o); free(s); return NULL; }
    for (size_t i = 0; i < np; i++) ((uint16_t *)s)[i] = 1024;
    struct lzd d = { in + 18, in + n, 0xffffffffu, 0, 0 }; for (int i = 14; i < 18; i++) d.code = d.code << 8 | in[i];
    uint64_t at = 0; uint32_t r0 = 0, r1 = 0, r2 = 0, r3 = 0; int st = 0, ok = 1;
    while (at < size && ok) {
        uint32_t ps = (uint32_t)at & ((1u << pb) - 1), len;
        if (!lz_bit(&d, &s->match[st][ps])) {
            uint32_t prev = at ? o[at - 1] : 0; uint16_t *q = s->lit + 0x300 * ((((uint32_t)at & ((1u << lp) - 1)) << lc) + (prev >> (8 - lc))); uint32_t m = 1;
            if (st >= 7) { uint32_t mb = o[at - r0 - 1]; do { uint32_t b = mb >> 7 & 1; mb <<= 1; uint32_t x = (uint32_t)lz_bit(&d, q + ((1 + b) << 8) + m); m = m << 1 | x; if (b != x) break; } while (m < 0x100); }
            while (m < 0x100) m = m << 1 | (uint32_t)lz_bit(&d, q + m);
            o[at++] = (uint8_t)m; st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6; continue;
        }
        if (lz_bit(&d, &s->isrep[st])) {
            if (!lz_bit(&d, &s->g0[st])) { if (!lz_bit(&d, &s->long0[st][ps])) { st = st < 7 ? 9 : 11; if (r0 >= at) { ok = 0; break; } o[at] = o[at - r0 - 1]; at++; continue; } }
            else { uint32_t t; if (!lz_bit(&d, &s->g1[st])) t = r1; else { if (!lz_bit(&d, &s->g2[st])) t = r2; else { t = r3; r3 = r2; } r2 = r1; } r1 = r0; r0 = t; }
            len = lz_len(&d, &s->rep, ps); st = st < 7 ? 8 : 11;
        } else {
            r3 = r2; r2 = r1; r1 = r0; len = lz_len(&d, &s->len, ps); st = st < 7 ? 7 : 10;
            uint32_t slot = lz_tree(&d, s->slot[len < 3 ? len : 3], 6);
            if (slot < 4) r0 = slot; else { int k = (int)(slot >> 1) - 1; r0 = (2 | (slot & 1)) << k; if (slot < 14) r0 += lz_back(&d, s->spec + r0 - slot, k); else { r0 += lz_direct(&d, k - 4) << 4; r0 += lz_back(&d, s->align, 4); } }
            if (r0 == 0xffffffffu) break;
        }
        len += 2; if (r0 >= at || len > size - at || d.bad > 8) { ok = 0; break; }
        while (len--) { o[at] = o[at - r0 - 1]; at++; }
    }
    free(s); if (!ok || at != size) { free(o); return NULL; } *out_n = (size_t)size; return o;
}
