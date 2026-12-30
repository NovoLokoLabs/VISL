/* one script sprite with a picture of our own, written like the game's own command does it (RVA 0x6B7F5F0); test/tex.c
 * compares both */
#pragma once
static int sprite_put(uint64_t B, void *tex, const uint64_t *a, float su,
                      float sv) { /* a: key, name, x, y, w, h, turn, r, g, b, a, u0, v0, u1, v1 */
    int32_t i = *(volatile int32_t *)(B + 0xE6B6FE8u);
    if (i < 0 || i > 3) return 0;
    uint8_t *l = (uint8_t *)(B + 0xC342EE0u + (uint64_t)i * 0x7D08u);
    uint32_t n = *(uint32_t *)(l + 0x7D00);
    if (n > 0x18F) return 0;
    float f[15];
    for (int k = 0; k < 15; k++) __builtin_memcpy(&f[k], &a[k], 4);
    uint8_t *r = l + n * 80;
    *(uint32_t *)(l + 0x7D00) = n + 1;
    const uint32_t order = *(uint32_t *)(B + 0xC342E20u);
    uint32_t c = 0;
    float p[4] = {f[2] - f[4] * 0.5f, f[3] - f[5] * 0.5f};
    p[2] = p[0] + f[4];
    p[3] = p[1] + f[5];
    for (int k = 0; k < 4; k++) {
        int32_t v = (int32_t)a[7 + k];
        c |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << (8 * k);
    }
    const float uv[4] = {f[11] * su, f[12] * sv, f[13] * su, f[14] * sv};
    __builtin_memcpy(r + 0xC, p, 16);
    __builtin_memcpy(r + 0x1C, &f[6], 4);
    *(uint32_t *)(r + 0x20) = order;
    *(uint32_t *)(r + 0x24) = 0;
    *(uint32_t *)(r + 0x2C) = c;
    *(uint32_t *)(r + 0x30) = ~0u;
    *(uint32_t *)(r + 0x34) = *(uint32_t *)(B + 0xA96CC40u) | 0x20;
    uint16_t w;
    __builtin_memcpy(&w, r + 0x38, 2);
    w = (uint16_t)((w & 0xFE00) | (order ? 0 : 0x100) | 4);
    __builtin_memcpy(r + 0x38, &w, 2);
    __builtin_memcpy(r + 0x40, uv, 16);
    *(void **)r = tex;
    return 1;
}
