/* VI-Mods: the small part of libc the in-game core carries itself. The rest is imp.S (addresses filled in by the
 * payload). */
#include <stddef.h>
#include <stdint.h>
#include <emmintrin.h>
typedef unsigned char u8;
/* copies: small ones with a few loads before the first store, so the two places may lie over each other; a mod makes
 * millions of small ones a second, "rep movsb" takes long to start */
#define LD(p) _mm_loadu_si128((const __m128i *)(p))
#define ST(p, v) _mm_storeu_si128((__m128i *)(p), v)
#define EIGHT(T, n)                                                                                                    \
    if (n) {                                                                                                           \
        T x, y;                                                                                                        \
        __builtin_memcpy_inline(&x, s, sizeof x);                                                                      \
        __builtin_memcpy_inline(&y, s + n - sizeof y, sizeof y);                                                       \
        __builtin_memcpy_inline(d, &x, sizeof x);                                                                      \
        __builtin_memcpy_inline(d + n - sizeof y, &y, sizeof y);                                                       \
        return r;                                                                                                      \
    }
static inline __attribute__((always_inline)) void *copy(u8 *d, const u8 *s, size_t n) {
    void *r = d;
    if (n < 16) {
        if (n >= 8) EIGHT(uint64_t, n) if (n >= 4) EIGHT(uint32_t, n) if (n >= 2) EIGHT(uint16_t, n) if (n) *d = *s;
        return r;
    }
    if (n <= 32) {
        const __m128i a = LD(s), b = LD(s + n - 16);
        ST(d, a);
        ST(d + n - 16, b);
        return r;
    }
    if (n <= 64) {
        const __m128i a = LD(s), b = LD(s + 16), c = LD(s + n - 32), e = LD(s + n - 16);
        ST(d, a);
        ST(d + 16, b);
        ST(d + n - 32, c);
        ST(d + n - 16, e);
        return r;
    }
    if ((size_t)(d - s) >= n) { /* the start of d is not in s: forwards */
        const __m128i a = LD(s + n - 64), b = LD(s + n - 48), c = LD(s + n - 32), e = LD(s + n - 16);
        u8 *const z = d + n;
        if (n >= 8192 && (size_t)(s - d) >= n) {
            size_t k = n;
            __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(k)::"memory");
            return r;
        }
        for (; d < z - 64; d += 64, s += 64) {
            const __m128i f = LD(s), g = LD(s + 16), h = LD(s + 32), i = LD(s + 48);
            ST(d, f);
            ST(d + 16, g);
            ST(d + 32, h);
            ST(d + 48, i);
        }
        ST(z - 64, a);
        ST(z - 48, b);
        ST(z - 32, c);
        ST(z - 16, e);
        return r;
    }
    const __m128i a = LD(s), b = LD(s + 16), c = LD(s + 32), e = LD(s + 48);
    for (; n > 64; n -= 64) {
        const __m128i f = LD(s + n - 64), g = LD(s + n - 48), h = LD(s + n - 32), i = LD(s + n - 16);
        ST(d + n - 64, f);
        ST(d + n - 48, g);
        ST(d + n - 32, h);
        ST(d + n - 16, i);
    }
    ST(d, a);
    ST(d + 16, b);
    ST(d + 32, c);
    ST(d + 48, e);
    return r;
}
void *memcpy(void *d, const void *s, size_t n) {
    return copy(d, s, n);
}
void *memmove(void *d, const void *s, size_t n) {
    return copy(d, s, n);
}
void *memset(void *p, int c, size_t n) {
    u8 *d = p;
    if (n < 16) {
        const uint64_t v = (u8)c * 0x0101010101010101ull;
        if (n >= 8) {
            __builtin_memcpy_inline(d, &v, 8);
            __builtin_memcpy_inline(d + n - 8, &v, 8);
        } else if (n >= 4) {
            __builtin_memcpy_inline(d, &v, 4);
            __builtin_memcpy_inline(d + n - 4, &v, 4);
        } else if (n) {
            d[0] = d[n >> 1] = d[n - 1] = (u8)c;
        }
        return p;
    }
    if (n >= 2048) {
        __asm__ volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory");
        return p;
    }
    const __m128i v = _mm_set1_epi8((char)c);
    u8 *const z = d + n;
    for (; d < z - 16; d += 16) ST(d, v);
    ST(z - 16, v);
    return p;
}
int memcmp(const void *a, const void *b, size_t n) {
    const u8 *x = a, *y = b;
    size_t i = 0;
    for (; i + 16 <= n; i += 16) {
        const unsigned m = (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(LD(x + i), LD(y + i))) ^ 0xFFFF;
        if (m) {
            i += (unsigned)__builtin_ctz(m);
            return x[i] - y[i];
        }
    }
    if (i + 8 <= n) {
        uint64_t p, q;
        __builtin_memcpy_inline(&p, x + i, 8);
        __builtin_memcpy_inline(&q, y + i, 8);
        if (p != q) {
            i += (unsigned)__builtin_ctzll(p ^ q) >> 3;
            return x[i] - y[i];
        }
        i += 8;
    }
    for (; i < n; i++)
        if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}
void *memchr(const void *a, int c, size_t n) {
    const u8 *x = a;
    for (size_t i = 0; i < n; i++)
        if (x[i] == (u8)c) return (void *)(x + i);
    return 0;
}
size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n]) {
        n++;
        __asm__ volatile("");
    }
    return n;
}
int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return (u8)*a - (u8)*b;
}
char *strchr(const char *s, int c) {
    for (;; s++) {
        if (*s == (char)c) return (char *)s;
        if (!*s) return 0;
    }
}
char *strncpy(char *d, const char *s, size_t n) {
    size_t i = 0;
    for (; i < n && s[i]; i++) d[i] = s[i];
    for (; i < n; i++) d[i] = 0;
    return d;
}
char *strcat(char *d, const char *s) {
    char *r = d;
    d += strlen(d);
    while ((*d++ = *s++)) {
    }
    return r;
}
char *strncat(char *d, const char *s, size_t n) {
    char *r = d;
    d += strlen(d);
    while (n-- && *s) *d++ = *s++;
    *d = 0;
    return r;
}
size_t strcspn(const char *s, const char *r) {
    size_t n = 0;
    while (s[n] && !strchr(r, s[n])) n++;
    return n;
}
char *strpbrk(const char *s, const char *r) {
    s += strcspn(s, r);
    return *s ? (char *)s : 0;
}
int isupper(int c) {
    return c >= 'A' && c <= 'Z';
}
int islower(int c) {
    return c >= 'a' && c <= 'z';
}
int isalpha(int c) {
    return isupper(c) || islower(c);
}
int isdigit(int c) {
    return c >= '0' && c <= '9';
}
int isalnum(int c) {
    return isalpha(c) || isdigit(c);
}
int isgraph(int c) {
    return c > 32 && c < 127;
}
int ispunct(int c) {
    return isgraph(c) && !isalnum(c);
}
int iscntrl(int c) {
    return (c >= 0 && c < 32) || c == 127;
}
int isspace(int c) {
    return c == 32 || (c >= 9 && c <= 13);
}
int isxdigit(int c) {
    return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
int tolower(int c) {
    return isupper(c) ? c + 32 : c;
}
int toupper(int c) {
    return islower(c) ? c - 32 : c;
}
/* print() and the default allocator of Luau: never used by us, but linked */
void *__stdoutp;
int fprintf(void *f, const char *s, ...) {
    (void)f;
    (void)s;
    return 0;
}
int fputc(int c, void *f) {
    (void)f;
    return c;
}
size_t fwrite(const void *p, size_t a, size_t b, void *f) {
    (void)p;
    (void)a;
    (void)f;
    return b;
}
void *realloc(void *p, size_t n) {
    (void)p;
    (void)n;
    return 0;
}
void free(void *p) {
    (void)p;
}
extern void vm_abort(void);
void abort(void) {
    vm_abort();
    __builtin_unreachable();
}
long lroundf(float v) {
    float t = __builtin_truncf(v), d = v - t;
    if (d >= 0.5f)
        t += 1;
    else if (d <= -0.5f)
        t -= 1;
    return (long)t;
} /* half goes away from zero; exact, v - t loses nothing */
