#pragma once
// BC7 mode 6 in one go (SSE4.1): the ends are the corners of the box around the 16 colours. Some 20 times faster than
// bc7.h, a little less exact; r = the 4 rows of 4 points (RGBA). Needs <immintrin.h>, outside of the namespace
inline __m128i box_end(__m128i v) {
    v = _mm_max_epu8(v, _mm_shuffle_epi32(v, 0x4E));
    return _mm_max_epu8(v, _mm_shuffle_epi32(v, 0xB1));
} // the greatest of each colour, in all 4 points
inline void quick(const __m128i r0[4], uint64_t out[2]) {
    const __m128i ff = _mm_set1_epi32(-1);
    __m128i r[4] = {r0[0], r0[1], r0[2], r0[3]};
    const __m128i one = _mm_shuffle_epi32(r[0], 0),
                  d1 = _mm_or_si128(_mm_or_si128(_mm_xor_si128(r[0], one), _mm_xor_si128(r[1], one)),
                                    _mm_or_si128(_mm_xor_si128(r[2], one), _mm_xor_si128(r[3], one)));
    const bool flat = _mm_testz_si128(d1, d1);
    __m128i hi = box_end(_mm_max_epu8(_mm_max_epu8(r[0], r[1]), _mm_max_epu8(r[2], r[3])));
    if (!((uint32_t)_mm_cvtsi128_si32(hi) >> 24)) {
        out[0] = 1u << 6;
        out[1] = 0;
        return;
    }
    if (!flat) { // the colour of a see-through point does not matter: the brightest there is
        const __m128i am = _mm_set1_epi32((int)0xFF000000), rgb = _mm_andnot_si128(am, hi);
        for (auto &x : r) {
            const __m128i clear = _mm_cmpeq_epi32(_mm_and_si128(x, am), _mm_setzero_si128());
            x = _mm_blendv_epi8(x, rgb, clear);
        }
    }
    __m128i lo = _mm_xor_si128(box_end(_mm_max_epu8(_mm_max_epu8(_mm_xor_si128(r[0], ff), _mm_xor_si128(r[1], ff)),
                                                    _mm_max_epu8(_mm_xor_si128(r[2], ff), _mm_xor_si128(r[3], ff)))),
                               ff);
    uint8_t a[4], b[4];
    const uint32_t l32 = (uint32_t)_mm_cvtsi128_si32(lo), h32 = (uint32_t)_mm_cvtsi128_si32(hi);
    memcpy(a, &l32, 4);
    memcpy(b, &h32, 4);
    const __m128i z = _mm_setzero_si128(), mid = _mm_unpacklo_epi8(_mm_avg_epu8(lo, hi), z);
    if (!flat) { // a colour that goes down while the widest one goes up: its ends change places
        int w = 0;
        for (int k = 1; k < 4; k++)
            if (b[k] - a[k] > b[w] - a[w]) w = k;
        __m128i s0 = z, s1 = z;
        for (auto &x : r) {
            const __m128i p = _mm_sub_epi16(_mm_unpacklo_epi8(x, z), mid),
                          q = _mm_sub_epi16(_mm_unpackhi_epi8(x, z), mid);
            const __m128i pq[2] = {p, q};
            for (const __m128i &e : pq) {
                const __m128i m = _mm_shuffle_epi8(
                    e, _mm_set_epi8(9 + 2 * w, 8 + 2 * w, 9 + 2 * w, 8 + 2 * w, 9 + 2 * w, 8 + 2 * w, 9 + 2 * w,
                                    8 + 2 * w, 1 + 2 * w, 2 * w, 1 + 2 * w, 2 * w, 1 + 2 * w, 2 * w, 1 + 2 * w, 2 * w));
                const __m128i l = _mm_mullo_epi16(e, m), h = _mm_mulhi_epi16(e, m);
                s0 = _mm_add_epi32(s0, _mm_unpacklo_epi16(l, h));
                s1 = _mm_add_epi32(s1, _mm_unpackhi_epi16(l, h));
            }
        }
        const int neg = _mm_movemask_ps(_mm_castsi128_ps(_mm_add_epi32(s0, s1)));
        for (int k = 0; k < 4; k++)
            if (neg >> k & 1) {
                const uint8_t t = a[k];
                a[k] = b[k];
                b[k] = t;
            }
    }
    uint32_t p0 = a[3] & 1, p1 = b[3] & 1;
    int A[4], B[4];
    for (int k = 0; k < 4; k++) {
        const int x = a[k] + 1 - (int)p0 >> 1, y = b[k] + 1 - (int)p1 >> 1;
        A[k] = x > 127 ? 127 : x;
        B[k] = y > 127 ? 127 : y;
    }
    uint64_t ix = 0;
    if (!flat) {
        const __m128i v0 = _mm_set1_epi64x(
                          (uint64_t)(uint16_t)(A[0] * 2 + p0) | (uint64_t)(uint16_t)(A[1] * 2 + p0) << 16 |
                          (uint64_t)(uint16_t)(A[2] * 2 + p0) << 32 | (uint64_t)(uint16_t)(A[3] * 2 + p0) << 48),
                      v1 = _mm_set1_epi64x(
                          (uint64_t)(uint16_t)(B[0] * 2 + p1) | (uint64_t)(uint16_t)(B[1] * 2 + p1) << 16 |
                          (uint64_t)(uint16_t)(B[2] * 2 + p1) << 32 | (uint64_t)(uint16_t)(B[3] * 2 + p1) << 48);
        const __m128i d = _mm_sub_epi16(v1, v0), dd = _mm_madd_epi16(d, d);
        const int len = _mm_cvtsi128_si32(dd) + _mm_extract_epi32(dd, 1);
        if (len > 0) {
            const __m128 k = _mm_set1_ps(15.f / (float)len);
            __m128i t[4];
            for (int i = 0; i < 4; i++) {
                const __m128i e = _mm_hadd_epi32(_mm_madd_epi16(_mm_sub_epi16(_mm_unpacklo_epi8(r[i], z), v0), d),
                                                 _mm_madd_epi16(_mm_sub_epi16(_mm_unpackhi_epi8(r[i], z), v0), d));
                t[i] = _mm_cvtps_epi32(_mm_mul_ps(_mm_cvtepi32_ps(e), k));
            }
            const __m128i q = _mm_min_epu8(_mm_packus_epi16(_mm_packs_epi32(t[0], t[1]), _mm_packs_epi32(t[2], t[3])),
                                           _mm_set1_epi8(15));
            ix = (uint64_t)_mm_cvtsi128_si64(_mm_packus_epi16(_mm_maddubs_epi16(q, _mm_set1_epi16(0x1001)), z));
        }
    }
    if (ix & 8) {
        ix = ~ix;
        for (int k = 0; k < 4; k++) {
            const int t = A[k];
            A[k] = B[k];
            B[k] = t;
        }
        const uint32_t t = p0;
        p0 = p1;
        p1 = t;
    }
    uint64_t l = 1u << 6 | (uint64_t)p0 << 63;
    for (int k = 0; k < 4; k++) l |= (uint64_t)(A[k] | B[k] << 7) << (7 + 14 * k);
    out[0] = l;
    out[1] = (ix & ~15ull) | (ix & 7) << 1 | p1;
}
