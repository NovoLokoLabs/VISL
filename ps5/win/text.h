// Text, numbers and time for mods made with the shared C library, included by win.cpp. Own code after Microsoft's
// public documentation.
W(i32, wcscmp, (const wc *a, const wc *b)) {
    while (*a && *a == *b) a++, b++;
    return (i32)*a - *b;
}
W(i32, wcsncmp, (const wc *a, const wc *b, size_t n)) {
    for (; n; n--, a++, b++)
        if (*a != *b || !*a) return (i32)*a - *b;
    return 0;
}
static wc wlow(wc c) {
    return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x410 && c <= 0x42F) ? c + 32 : c;
}
static wc wup(wc c) {
    return (c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x430 && c <= 0x44F) ? c - 32 : c;
}
W(i32, towlower, (i32 c)) {
    return wlow((wc)c);
}
W(i32, towupper, (i32 c)) {
    return wup((wc)c);
}
W(i32, iswctype, (wc c, i32 m)) {
    return (i32)(kind(c) & (u32)m);
}
#define ISW(n, m)                                                                                                      \
    W(i32, n, (wc c)) {                                                                                                \
        return c < 256 ? kind(c) & (m) : 0;                                                                            \
    }
ISW(iswalpha, 0x100)
ISW(iswdigit, 4) ISW(iswspace, 8) ISW(iswupper, 1) ISW(iswlower, 2) ISW(iswpunct, 16) ISW(iswxdigit, 128)
    ISW(iswalnum, 0x104) W(i32, _wcsicmp, (const wc *a, const wc *b)) {
    while (*a && wlow(*a) == wlow(*b)) a++, b++;
    return (i32)wlow(*a) - wlow(*b);
}
W(i32, _wcsnicmp, (const wc *a, const wc *b, size_t n)) {
    for (; n; n--, a++, b++)
        if (wlow(*a) != wlow(*b) || !*a) return (i32)wlow(*a) - wlow(*b);
    return 0;
}
W(wc *, wcscpy, (wc * a, const wc *b)) {
    memcpy(a, b, wlen(b) * 2 + 2);
    return a;
}
W(wc *, wcscat, (wc * a, const wc *b)) {
    memcpy(a + wlen(a), b, wlen(b) * 2 + 2);
    return a;
}
W(wc *, wcsncpy, (wc * a, const wc *b, size_t n)) {
    size_t i = 0;
    for (; i < n && b[i]; i++) a[i] = b[i];
    for (; i < n; i++) a[i] = 0;
    return a;
}
W(const wc *, wcschr, (const wc *s, wc c)) {
    for (;; s++) {
        if (*s == c) return s;
        if (!*s) return 0;
    }
}
W(const wc *, wcsrchr, (const wc *s, wc c)) {
    const wc *r = 0;
    for (;; s++) {
        if (*s == c) r = s;
        if (!*s) return r;
    }
}
W(const wc *, wcsstr, (const wc *a, const wc *b)) {
    const size_t n = wlen(b);
    for (;; a++) {
        size_t i = 0;
        while (i < n && a[i] == b[i]) i++;
        if (i == n) return a;
        if (!*a) return 0;
    }
}
W(wc *, _wcsdup, (const wc *s)) {
    const size_t n = wlen(s) * 2 + 2;
    wc *p = (wc *)get(n, false);
    if (p) memcpy(p, s, n);
    return p;
}
W(void *, wmemcpy, (wc * a, const wc *b, size_t n)) {
    return memcpy(a, b, n * 2);
}
W(void *, wmemset, (wc * a, wc c, size_t n)) {
    for (size_t i = 0; i < n; i++) a[i] = c;
    return a;
}
W(i32, lstrcmpA, (const char *a, const char *b)) {
    return w_strcmp(a, b);
}
W(i32, lstrcmpiA, (const char *a, const char *b)) {
    return w__stricmp(a, b);
}
W(i32, lstrcmpW, (const wc *a, const wc *b)) {
    return w_wcscmp(a, b);
}
W(i32, lstrcmpiW, (const wc *a, const wc *b)) {
    return w__wcsicmp(a, b);
}
// "_s": the target's size is checked; too small = empty target and an error
template <class C> static i32 cpy_s(C *o, size_t room, const C *s, size_t max, bool cat) {
    if (!o || !room) return 22;
    size_t at = 0;
    if (cat)
        while (at < room && o[at]) at++;
    if (at == room || !s) {
        o[0] = 0;
        return 22;
    }
    size_t k = 0;
    while (k < max && s[k]) k++;
    const bool cut = max == (size_t)-1;
    if (cut) {
        while (s[k]) k++;
        if (at + k >= room) k = room - at - 1;
        memcpy(o + at, s, k * sizeof(C));
        o[at + k] = 0;
        return s[k] ? 80 : 0;
    }
    if (at + k >= room) {
        o[0] = 0;
        return 34;
    }
    memcpy(o + at, s, k * sizeof(C));
    o[at + k] = 0;
    return 0;
}
static const size_t ALL = (size_t)-2;
W(i32, strcpy_s, (char *o, size_t n, const char *s)) {
    return cpy_s(o, n, s, ALL, false);
}
W(i32, strcat_s, (char *o, size_t n, const char *s)) {
    return cpy_s(o, n, s, ALL, true);
}
W(i32, strncpy_s, (char *o, size_t n, const char *s, size_t m)) {
    return cpy_s(o, n, s, m, false);
}
W(i32, strncat_s, (char *o, size_t n, const char *s, size_t m)) {
    return cpy_s(o, n, s, m, true);
}
W(i32, wcscpy_s, (wc * o, size_t n, const wc *s)) {
    return cpy_s(o, n, s, ALL, false);
}
W(i32, wcscat_s, (wc * o, size_t n, const wc *s)) {
    return cpy_s(o, n, s, ALL, true);
}
W(i32, wcsncpy_s, (wc * o, size_t n, const wc *s, size_t m)) {
    return cpy_s(o, n, s, m, false);
}
W(i32, memcpy_s, (void *a, size_t n, const void *b, size_t m)) {
    if (!m) return 0;
    if (!a || !b || m > n) {
        if (a) memset(a, 0, n);
        return 34;
    }
    memcpy(a, b, m);
    return 0;
}
W(i32, memmove_s, (void *a, size_t n, const void *b, size_t m)) {
    if (!m) return 0;
    if (!a || !b || m > n) return 34;
    memmove(a, b, m);
    return 0;
}
W(char *, strncat, (char *a, const char *b, size_t n)) {
    size_t k = 0;
    while (k < n && b[k]) k++;
    const size_t l = len(a);
    memcpy(a + l, b, k);
    a[l + k] = 0;
    return a;
}
W(size_t, strspn, (const char *s, const char *m)) {
    size_t n = 0;
    while (s[n] && *w_strchr(m, s[n]) == s[n] && w_strchr(m, s[n])) n++;
    return n;
}
W(size_t, strcspn, (const char *s, const char *m)) {
    size_t n = 0;
    while (s[n] && !w_strchr(m, s[n])) n++;
    return n;
}
W(const char *, strpbrk, (const char *s, const char *m)) {
    s += w_strcspn(s, m);
    return *s ? s : 0;
}
W(char *, strtok_s, (char *s, const char *m, char **c)) {
    if (!s) s = *c;
    if (!s) return 0;
    while (*s && w_strchr(m, *s)) s++;
    if (!*s) {
        *c = s;
        return 0;
    }
    char *e = s + w_strcspn(s, m);
    if (*e) *e++ = 0;
    *c = e;
    return s;
}
static char *tok;
W(char *, strtok, (char *s, const char *m)) {
    return w_strtok_s(s, m, &tok);
}
W(char *, _strlwr, (char *s)) {
    for (char *p = s; *p; p++) *p = low(*p);
    return s;
}
W(char *, _strupr, (char *s)) {
    for (char *p = s; *p; p++)
        if (*p >= 'a' && *p <= 'z') *p -= 32;
    return s;
}
W(const void *, bsearch, (const void *k, const u8 *a, size_t n, size_t sz, MS i32 (*f)(const void *, const void *))) {
    while (n) {
        const u8 *m = a + n / 2 * sz;
        const i32 c = f(k, m);
        if (!c) return m;
        if (c > 0)
            a = m + sz, n -= n / 2 + 1;
        else
            n /= 2;
    }
    return 0;
}
W(i32, abs, (i32 v)) {
    return v < 0 ? (i32)(0u - (u32)v) : v;
}
W(i64, llabs, (i64 v)) {
    return v < 0 ? (i64)(0ull - (u64)v) : v;
}
W(i64, atoll, (const char *s)) {
    return w_strtoll(s, 0, 10);
}
// numbers out of wide text: digits are plain letters, the place reached is counted back
struct thin {
    char b[320];
    thin(const wc *s) {
        size_t i = 0;
        for (; s[i] && i < sizeof b - 1; i++) b[i] = s[i] < 128 ? (char)s[i] : s[i] == 0xA0 ? ' ' : 1;
        b[i] = 0;
    }
};
#define WNUM(t, n, m)                                                                                                  \
    W(t, n, (const wc *s, const wc **e, i32 b)) {                                                                      \
        thin q(s);                                                                                                     \
        const char *z;                                                                                                 \
        const t v = w_##m(q.b, &z, b);                                                                                 \
        if (e) *e = s + (z - q.b);                                                                                     \
        return v;                                                                                                      \
    }
WNUM(i32, wcstol, strtol)
WNUM(u32, wcstoul, strtoul) WNUM(i64, wcstoll, strtoll) WNUM(u64, wcstoull, strtoull)
    W(double, wcstod, (const wc *s, const wc **e)) {
    thin q(s);
    char *z = q.b;
    const double v = w_strtod(q.b, &z);
    if (e) *e = s + (z - q.b);
    return v;
}
W(float, wcstof, (const wc *s, const wc **e)) {
    return (float)w_wcstod(s, e);
}
W(i32, _wtoi, (const wc *s)) {
    return w_wcstol(s, 0, 10);
}
W(double, _wtof, (const wc *s)) {
    return w_wcstod(s, 0);
}
template <class C> static i32 itoa_s(u64 v, bool neg, C *o, size_t n, i32 base) {
    char r[70];
    int m = 0;
    if (base < 2 || base > 36) return 22;
    do r[m++] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % base];
    while (v /= base);
    if (neg) r[m++] = '-';
    if ((size_t)m >= n) {
        if (n) o[0] = 0;
        return 34;
    }
    for (int i = 0; i < m; i++) o[i] = r[m - 1 - i];
    o[m] = 0;
    return 0;
}
W(i32, _itoa_s, (i32 v, char *o, size_t n, i32 b)) {
    const bool g = b == 10 && v < 0;
    return itoa_s(g ? 0 - (u64)(i64)v : (u32)v, g, o, n, b);
}
W(char *, _itoa, (i32 v, char *o, i32 b)) {
    w__itoa_s(v, o, 40, b);
    return o;
}
W(i32, _i64toa_s, (i64 v, char *o, size_t n, i32 b)) {
    const bool g = b == 10 && v < 0;
    return itoa_s(g ? 0 - (u64)v : (u64)v, g, o, n, b);
}
W(i32, _ui64toa_s, (u64 v, char *o, size_t n, i32 b)) {
    return itoa_s(v, false, o, n, b);
}
// wide printf: done in UTF-8, then widened
static size_t wformat(wc *o, size_t room, u64 opt, const wc *f, const u64 *a, bool *fits) {
    const size_t fl = wlen(f) * 3 + 1;
    char *g = (char *)get(fl, true);
    if (!g) return 0;
    w_WideCharToMultiByte(65001, 0, f, -1, g, (i32)fl, 0, 0);
    const int m = opt & 4 ? 2 : 1;
    const size_t n = format(0, 0, g, a, m);
    char *t = (char *)get(n + 1, true);
    size_t k = 0;
    if (t) {
        format(t, n + 1, g, a, m);
        t[n] = 0;
        k = w_MultiByteToWideChar(65001, 0, t, (i32)n, 0, 0);
        if (room) {
            if (k < room) {
                w_MultiByteToWideChar(65001, 0, t, (i32)n, o, (i32)room);
                o[k] = 0;
            } else {
                wc *q = (wc *)get(k * 2 + 2, false);
                if (q) {
                    w_MultiByteToWideChar(65001, 0, t, (i32)n, q, (i32)k);
                    memcpy(o, q, (room - 1) * 2);
                    put(q);
                }
                o[room - 1] = 0;
            }
        }
    }
    put(t);
    put(g);
    *fits = k < room;
    return k;
}
W(i32, __stdio_common_vswprintf, (u64 opt, wc *o, size_t room, const wc *f, void *, const u64 *a)) {
    bool y;
    const size_t n = wformat(o, room, opt, f, a, &y);
    return y || opt & 2 || !o ? (i32)n : -1;
}
W(i32, __stdio_common_vswprintf_s, (u64 opt, wc *o, size_t room, const wc *f, void *, const u64 *a)) {
    bool y;
    const size_t n = wformat(o, room, opt, f, a, &y);
    if (!y) {
        if (room) o[0] = 0;
        err_no = 34;
        return -1;
    }
    return (i32)n;
}
W(i32, __stdio_common_vsnwprintf_s, (u64 opt, wc *o, size_t room, size_t max, const wc *f, void *, const u64 *a)) {
    bool y;
    if (!room) return -1;
    const size_t m = max < room ? max + 1 : room, n = wformat(o, m, opt, f, a, &y);
    return y ? (i32)n : -1;
}
W(i32, __stdio_common_vfwprintf, (u64 opt, H p, const wc *f, void *, const u64 *a)) {
    bool y;
    wc b[600];
    const size_t n = wformat(b, 600, opt, f, a, &y);
    wc *q = b;
    if (!y) {
        q = (wc *)get(n * 2 + 2, false);
        if (!q) return -1;
        wformat(q, n + 1, opt, f, a, &y);
    }
    char *t = (char *)get(n * 3 + 1, true);
    i32 r = -1;
    if (t) {
        const i32 k = n ? w_WideCharToMultiByte(65001, 0, q, (i32)n, t, (i32)n * 3 + 1, 0, 0) : 0;
        if (fhand *h = fh(p))
            r = (i32)f_write(h, t, k) == k ? (i32)n : -1;
        else
            line(t, k), r = (i32)n;
        put(t);
    }
    if (q != b) put(q);
    return r;
}
// scanf family for text in memory
W(i32, __stdio_common_vsscanf, (u64 opt, const char *s, size_t max, const char *f, void *, void *const *a)) {
    const size_t sl = w_strnlen(s, max);
    char *own = (char *)get(sl + 1, true);
    if (!own) return -1;
    memcpy(own, s, sl);
    const char *p = own;
    i32 got = 0;
    const bool safe = opt & 1;
    bool out = false;
    for (; *f; f++) {
        if (kind((u8)*f) & 8) {
            while (*p && kind((u8)*p) & 8) p++;
            continue;
        }
        if (*f != '%' || f[1] == '%') {
            if (*f == '%') {
                f++;
                while (kind((u8)*p) & 8 && *p) p++;
            }
            if (!*p) {
                out = true;
                break;
            }
            if (*p != *f) break;
            p++;
            continue;
        }
        f++;
        bool skip = false;
        if (*f == '*') skip = true, f++;
        size_t w = 0;
        while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
        int sz = 4;
        bool lng = false;
        for (;; f++) {
            if (*f == 'l') {
                if (lng) sz = 8;
                lng = true;
            } else if (*f == 'h')
                sz = sz == 2 ? 1 : 2;
            else if (*f == 'z' || *f == 'j' || *f == 't')
                sz = 8;
            else if (*f == 'I' && f[1] == '6')
                sz = 8, f += 2;
            else if (*f == 'L')
                lng = true;
            else
                break;
        }
        const char c = *f;
        if (!c) break;
        if (c == 'n') {
            if (!skip) *(i32 *)*a++ = (i32)(p - own);
            continue;
        }
        if (c != 'c' && c != '[')
            while (*p && kind((u8)*p) & 8) p++;
        if (!*p) {
            out = true;
            break;
        }
        if (c == 'd' || c == 'i' || c == 'u' || c == 'x' || c == 'X' || c == 'o' || c == 'p') {
            char t[80];
            size_t n = 0;
            const size_t m = w && w < 79 ? w : 79;
            while (n < m && p[n]) {
                t[n] = p[n];
                n++;
            }
            t[n] = 0;
            const char *e;
            bool ng, ov;
            const u64 v0 = num(t, &e, c == 'i' ? 0 : c == 'o' ? 8 : c == 'd' || c == 'u' ? 10 : 16, &ng, &ov);
            if (e == t) break;
            p += e - t;
            const u64 v = ng ? 0 - v0 : v0;
            if (c == 'p') sz = 8;
            if (!skip) {
                memcpy(*a++, &v, sz);
                got++;
            }
        } else if ((c | 32) == 'f' || (c | 32) == 'g' || (c | 32) == 'e' || (c | 32) == 'a') {
            char t[80];
            size_t n = 0;
            const size_t m = w && w < 79 ? w : 79;
            while (n < m && p[n]) {
                t[n] = p[n];
                n++;
            }
            t[n] = 0;
            char *e = t;
            const double v = w_strtod(t, &e);
            if (e == t) break;
            p += e - t;
            if (!skip) {
                if (lng)
                    *(double *)*a++ = v;
                else
                    *(float *)*a++ = (float)v;
                got++;
            }
        } else if (c == 's' || c == 'c' || c == '[') {
            bool set[256] = {};
            if (c == '[') {
                f++;
                bool no = false;
                if (*f == '^') no = true, f++;
                const char *b = f;
                while (*f && (*f != ']' || f == b)) {
                    if (f[1] == '-' && f[2] && f[2] != ']') {
                        for (int k = (u8)*f; k <= (u8)f[2]; k++) set[k] = true;
                        f += 3;
                    } else
                        set[(u8)*f++] = true;
                }
                if (no)
                    for (bool &x : set) x = !x;
            } else
                for (int k = 1; k < 256; k++) set[k] = c == 'c' || !(kind(k) & 8);
            char *o = 0;
            size_t room = ~0ull;
            if (!skip) {
                o = (char *)*a++;
                if (safe) room = (u32)(u64)*a++;
            }
            const size_t m = w ? w : c == 'c' ? 1 : ~0ull;
            size_t n = 0;
            while (n < m && p[n] && set[(u8)p[n]]) n++;
            if (!n || (c == 'c' && n < m)) {
                if (!n) break;
                out = true;
                break;
            }
            if (o) {
                if (n + (c != 'c') > room) {
                    if (room) o[0] = 0;
                    break;
                }
                memcpy(o, p, n);
                if (c != 'c') o[n] = 0;
                got++;
            }
            p += n;
            if (!*f) break;
        } else
            break;
    }
    put(own);
    return out && !got ? -1 : got;
}
// time: the PS5 gives world time; its local time is asked from the system's own localtime_r when it is there
struct stm {
    i32 sec, min, hour, day, mon, year, wday, yday, dst;
};
struct bsd_tm {
    i32 f[9];
    long off;
    const char *zone;
};
extern "C" bsd_tm *WEAK localtime_r(const i64 *, bsd_tm *);
static i64 days(i64 y, u32 m, u32 d) {
    y -= m <= 2;
    const i64 e = (y >= 0 ? y : y - 399) / 400;
    const u32 q = (u32)(y - e * 400), r = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return e * 146097 + (i64)(q * 365 + q / 4 - q / 100 + r) - 719468;
}
static void split(i64 t, stm *o) {
    i64 d = t / 86400, s = t % 86400;
    if (s < 0) s += 86400, d--;
    o->hour = (i32)(s / 3600);
    o->min = (i32)(s / 60 % 60);
    o->sec = (i32)(s % 60);
    o->wday = (i32)(((d + 4) % 7 + 7) % 7);
    const i64 z = d + 719468, e = (z >= 0 ? z : z - 146096) / 146097;
    const u32 q = (u32)(z - e * 146097), y = (q - q / 1460 + q / 36524 - q / 146096) / 365,
              r = q - (365 * y + y / 4 - y / 100), m = (5 * r + 2) / 153;
    o->day = (i32)(r - (153 * m + 2) / 5 + 1);
    o->mon = (i32)(m < 10 ? m + 2 : m - 10);
    const i64 Y = (i64)y + e * 400 + (o->mon <= 1);
    o->year = (i32)(Y - 1900);
    o->yday = (i32)(d - days(Y, 1, 1));
    o->dst = 0;
}
static i64 join(const stm *t) {
    i64 y = t->year + 1900ll, m = t->mon;
    y += m / 12;
    m %= 12;
    if (m < 0) m += 12, y--;
    return (days(y, (u32)m + 1, 1) + t->day - 1) * 86400 + t->hour * 3600ll + t->min * 60ll + t->sec;
}
static i64 zone(i64 t) {
    bsd_tm b = {};
    if (!localtime_r || !localtime_r(&t, &b)) return 0;
    stm l;
    memcpy(&l, b.f, sizeof l);
    const i64 o = join(&l) - t;
    return o >= -64800 && o <= 64800 ? o : 0;
}
static stm keep_tm;
W(i32, _gmtime64_s, (stm * o, const i64 *t)) {
    if (!o || !t || *t < 0) return 22;
    split(*t, o);
    return 0;
}
W(i32, _localtime64_s, (stm * o, const i64 *t)) {
    if (!o || !t || *t < 0) return 22;
    split(*t + zone(*t), o);
    return 0;
}
W(stm *, _gmtime64, (const i64 *t)) {
    return w__gmtime64_s(&keep_tm, t) ? 0 : &keep_tm;
}
W(stm *, _localtime64, (const i64 *t)) {
    return w__localtime64_s(&keep_tm, t) ? 0 : &keep_tm;
}
W(i64, _mktime64, (stm * t)) {
    const i64 l = join(t);
    i64 v = l - zone(l);
    v = l - zone(v);
    split(v + zone(v), t);
    return v;
}
W(i64, _mkgmtime64, (stm * t)) {
    const i64 v = join(t);
    split(v, t);
    return v;
}
W(double, _difftime64, (i64 a, i64 b)) {
    return (double)(a - b);
}
W(i32, clock, ()) {
    static i64 first = ns(4);
    return (i32)((ns(4) - first) / 1000000);
}
W(size_t, strftime, (char *o, size_t room, const char *f, const stm *t)) {
    static const char *const D_[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
                             *const M_[] = {"January", "February", "March",     "April",   "May",      "June",
                                            "July",    "August",   "September", "October", "November", "December"};
    size_t n = 0;
    auto s = [&](const char *q, size_t m) {
        while (*q && m--) {
            if (n < room) o[n] = *q;
            n++;
            q++;
        }
    };
    auto d = [&](i64 v, int w) {
        char b[12];
        int k = 11;
        b[k] = 0;
        do b[--k] = (char)('0' + v % 10), w--;
        while (v /= 10);
        while (w-- > 0) b[--k] = '0';
        s(b + k, 12);
    };
    const i32 h = t->hour % 12 ? t->hour % 12 : 12;
    const u32 wd = (u32)t->wday % 7, mo = (u32)t->mon % 12;
    for (; *f; f++) {
        if (*f != '%') {
            s(f, 1);
            continue;
        }
        f++;
        if (*f == '#') f++;
        switch (*f) {
        case 'Y':
            d(t->year + 1900, 4);
            break;
        case 'y':
            d(t->year % 100, 2);
            break;
        case 'm':
            d(t->mon + 1, 2);
            break;
        case 'd':
            d(t->day, 2);
            break;
        case 'H':
            d(t->hour, 2);
            break;
        case 'I':
            d(h, 2);
            break;
        case 'M':
            d(t->min, 2);
            break;
        case 'S':
            d(t->sec, 2);
            break;
        case 'j':
            d(t->yday + 1, 3);
            break;
        case 'w':
            d(wd, 1);
            break;
        case 'p':
            s(t->hour < 12 ? "AM" : "PM", 2);
            break;
        case 'a':
            s(D_[wd], 3);
            break;
        case 'A':
            s(D_[wd], 12);
            break;
        case 'b':
        case 'h':
            s(M_[mo], 3);
            break;
        case 'B':
            s(M_[mo], 12);
            break;
        case 'F':
            d(t->year + 1900, 4);
            s("-", 1);
            d(t->mon + 1, 2);
            s("-", 1);
            d(t->day, 2);
            break;
        case 'x':
        case 'D':
            d(t->mon + 1, 2);
            s("/", 1);
            d(t->day, 2);
            s("/", 1);
            d(t->year % 100, 2);
            break;
        case 'T':
        case 'X':
            d(t->hour, 2);
            s(":", 1);
            d(t->min, 2);
            s(":", 1);
            d(t->sec, 2);
            break;
        case 'R':
            d(t->hour, 2);
            s(":", 1);
            d(t->min, 2);
            break;
        case 'c':
            d(t->mon + 1, 2);
            s("/", 1);
            d(t->day, 2);
            s("/", 1);
            d(t->year % 100, 2);
            s(" ", 1);
            d(t->hour, 2);
            s(":", 1);
            d(t->min, 2);
            s(":", 1);
            d(t->sec, 2);
            break;
        case 'n':
            s("\n", 1);
            break;
        case 't':
            s("\t", 1);
            break;
        case '%':
            s("%", 1);
            break;
        case 0:
            f--;
            break;
        default: {
            char q[3] = {'%', *f, 0};
            s(q, 2);
        }
        }
    }
    if (n >= room) {
        if (room) o[0] = 0;
        return 0;
    }
    o[n] = 0;
    return n;
}
static const u64 EPOCH = 116444736000000000ull;
static void sys_time(u64 ft, u16 *o) {
    stm t;
    split((i64)(ft / 10000000) - (i64)(EPOCH / 10000000), &t);
    o[0] = (u16)(t.year + 1900);
    o[1] = (u16)(t.mon + 1);
    o[2] = (u16)t.wday;
    o[3] = (u16)t.day;
    o[4] = (u16)t.hour;
    o[5] = (u16)t.min;
    o[6] = (u16)t.sec;
    o[7] = (u16)(ft / 10000 % 1000);
}
static u64 now_ft() {
    return ns(0) / 100 + EPOCH;
}
static u64 to_local(u64 ft) {
    return ft + zone((i64)((ft - EPOCH) / 10000000)) * 10000000;
}
W(void, GetSystemTime, (u16 * o)) {
    sys_time(now_ft(), o);
}
W(void, GetLocalTime, (u16 * o)) {
    sys_time(to_local(now_ft()), o);
}
W(i32, FileTimeToSystemTime, (const u64 *f, u16 *o)) {
    if (*f >> 63) {
        last_error = 87;
        return 0;
    }
    sys_time(*f, o);
    return 1;
}
W(i32, FileTimeToLocalFileTime, (const u64 *f, u64 *o)) {
    *o = to_local(*f);
    return 1;
}
W(i32, SystemTimeToFileTime, (const u16 *s, u64 *o)) {
    if (s[1] < 1 || s[1] > 12 || s[3] < 1 || s[3] > 31 || s[4] > 23 || s[5] > 59 || s[6] > 59 || s[7] > 999 ||
        s[0] < 1601) {
        last_error = 87;
        return 0;
    }
    stm t = {s[6], s[5], s[4], s[3], s[1] - 1, s[0] - 1900, 0, 0, 0};
    *o = (u64)(join(&t) + 11644473600ll) * 10000000 + s[7] * 10000ull;
    return 1;
}
W(i32, GetTimeZoneInformation, (u8 * o)) {
    memset(o, 0, 172);
    *(i32 *)o = (i32)(-zone(ns(0) / 1000000000) / 60);
    return 0;
}
W(u32, timeGetTime, ()) {
    return (u32)(ns(4) / 1000000);
}
// small ones
W(void *, GlobalLock, (void *p)) {
    return p;
}
W(i32, GlobalUnlock, (void *)) {
    last_error = 0;
    return 0;
}
extern "C" void WEAK arc4random_buf(void *, size_t);
W(i32, ProcessPrng, (u8 * o, size_t n)) {
    if (arc4random_buf) {
        arc4random_buf(o, n);
        return 1;
    }
    while (n) {
        u64 r;
        u8 ok = 0;
        for (int i = 0; i < 100 && !ok; i++) __asm__ volatile("rdrand %0; setc %1" : "=r"(r), "=qm"(ok)::"cc");
        static u64 mix;
        mix += 0x9E3779B97F4A7C15ull;
        r = (ok ? r : 0) ^ mix ^ __builtin_ia32_rdtsc() << 20 ^ (u64)ns(4);
        r = (r ^ r >> 30) * 0xBF58476D1CE4E5B9ull;
        r = (r ^ r >> 27) * 0x94D049BB133111EBull;
        r ^= r >> 31;
        for (int k = 0; k < 8 && n; k++, n--) *o++ = (u8)(r >> k * 8);
    }
    return 1;
} /* else the processor's own dice, stirred with the clock: some of these processors give the same number again after a
     rest */
W(i32, BCryptGenRandom, (H, u8 *o, u32 n, u32)) {
    w_ProcessPrng(o, n);
    return 0;
}
W(i32, rand_s, (u32 * o)) {
    w_ProcessPrng((u8 *)o, 4);
    return 0;
}
W(void, DebugBreak, ()) {
    end("it stopped itself (DebugBreak)");
}
W(i32, SetThreadStackGuarantee, (u32 * n)) {
    if (n) *n = 0;
    return 1;
}
// more maths; the ones the game's library lacks end the mod with a clear line
M1O(exp2, pow(2, x))
M1(expm1) M1(log1p) M1(asinh) M1(acosh) M1(atanh) M1(erf) M1(tgamma) M1(lgamma) M2(fdim) M2(remainder) M2(nextafter)
    W(double, copysign, (double a, double b)) {
    return __builtin_copysign(a, b);
}
W(float, copysignf, (float a, float b)) {
    return __builtin_copysignf(a, b);
}
W(double, fabs, (double a)) {
    return __builtin_fabs(a);
}
W(float, fabsf, (float a)) {
    return __builtin_fabsf(a);
}
W(double, fmin, (double a, double b)) {
    return a != a ? b : b < a ? b : a;
}
W(double, fmax, (double a, double b)) {
    return a != a ? b : b > a ? b : a;
}
W(float, fminf, (float a, float b)) {
    return a != a ? b : b < a ? b : a;
}
W(float, fmaxf, (float a, float b)) {
    return a != a ? b : b > a ? b : a;
}
W(i32, lround, (double x)) {
    return (i32)w_round(x);
}
W(i32, lroundf, (float x)) {
    return (i32)w_roundf(x);
}
W(i64, llround, (double x)) {
    return (i64)w_round(x);
}
W(i64, llroundf, (float x)) {
    return (i64)w_roundf(x);
}
W(i32, lrint, (double x)) {
    return (i32)w_rint(x);
}
W(i32, lrintf, (float x)) {
    return (i32)w_rintf(x);
}
W(double, modf, (double x, double *i)) {
    *i = w_trunc(x);
    return __builtin_isinf(x) ? __builtin_copysign(0.0, x) : __builtin_copysign(x - *i, x);
}
W(float, modff, (float x, float *i)) {
    *i = w_truncf(x);
    return __builtin_isinf(x) ? __builtin_copysignf(0.f, x) : __builtin_copysignf(x - *i, x);
}
W(double, frexp, (double x, i32 *e)) {
    u64 b;
    memcpy(&b, &x, 8);
    i32 k = b >> 52 & 2047;
    *e = 0;
    if (!x || k == 2047) return x;
    if (!k) {
        x *= 0x1p64;
        memcpy(&b, &x, 8);
        k = (i32)(b >> 52 & 2047) - 64;
    }
    *e = k - 1022;
    b = (b & ~(2047ull << 52)) | 1022ull << 52;
    memcpy(&x, &b, 8);
    return x;
}
W(double, ldexp, (double x, i32 e)) {
    while (e > 1000) x *= 0x1p1000, e -= 1000;
    while (e < -1000) x *= 0x1p-1000, e += 1000;
    u64 b = (u64)(e + 1023) << 52;
    double m;
    memcpy(&m, &b, 8);
    return x * m;
}
static i32 cls(double x) {
    return x != x ? 2 : __builtin_isinf(x) ? 1 : x == 0 ? 0 : __builtin_fabs(x) < 0x1p-1022 ? -2 : -1;
}
W(i16, _dclass, (double x)) {
    return (i16)cls(x);
}
W(i16, _fdclass, (float x)) {
    return (i16)(x == x && x != 0 && __builtin_fabsf(x) < 0x1p-126f ? -2 : cls(x));
}
W(i32, _dsign, (double x)) {
    return __builtin_signbit(x) ? 0x8000 : 0;
}
W(i32, _fdsign, (float x)) {
    return __builtin_signbit(x) ? 0x8000 : 0;
}
W(i32, _finite, (double x)) {
    return __builtin_isfinite(x);
}
W(i32, _isnan, (double x)) {
    return x != x;
}
// one language setting exists: "C" (plain letters, a point in numbers)
static u16 ctypes[257];
W(const u16 *, __pctype_func, ()) {
    if (!ctypes['A' + 1])
        for (u32 i = 0; i < 256; i++) ctypes[i + 1] = i < 128 ? (u16)kind(i) : 0;
    return ctypes + 1;
}
static char C_[] = "C";
W(char *, setlocale, (i32, const char *n)) {
    return !n || !*n || same(n, "C") || same(n, "POSIX") ? C_ : 0;
}
W(H, _create_locale, (i32, const char *n)) {
    return !n || !*n || same(n, "C") || same(n, "POSIX") ? (H)C_ : 0;
}
W(size_t, strxfrm, (char *o, const char *s, size_t n)) {
    const size_t k = len(s);
    if (n) {
        const size_t m = k < n ? k : n - 1;
        memcpy(o, s, m);
        o[m] = 0;
    }
    return k;
}
W(size_t, wcsxfrm, (wc * o, const wc *s, size_t n)) {
    const size_t k = wlen(s);
    if (n) {
        const size_t m = k < n ? k : n - 1;
        memcpy(o, s, m * 2);
        o[m] = 0;
    }
    return k;
}
W(i32, iswprint, (wc c)) {
    return c >= 32 && c != 127 && !(c >= 128 && c < 160);
}
W(i32, iswcntrl, (wc c)) {
    return c < 32 || (c >= 127 && c < 160);
}
W(i32, mbtowc, (wc * o, const char *s, size_t n)) {
    if (!s) return 0;
    if (!n) return -1;
    if (o) *o = (u8)*s;
    return *s != 0;
}
W(size_t, mbrlen, (const char *s, size_t n, void *)) {
    return !s ? 0 : !n ? (size_t)-2 : *s != 0;
}
W(size_t, mbsrtowcs, (wc * o, const char **s, size_t n, void *)) {
    size_t k = 0;
    const char *p = *s;
    if (!o) return len(p);
    while (k < n) {
        o[k] = (u8)*p;
        if (!*p) {
            *s = 0;
            return k;
        }
        p++;
        k++;
    }
    *s = p;
    return k;
}
W(i32, wcrtomb_s, (size_t *r, char *o, size_t n, wc c, void *)) {
    if (r) *r = 1;
    if (!o) return 0;
    if (!n) return 34;
    if (c > 255) {
        if (r) *r = (size_t)-1;
        o[0] = 0;
        err_no = 42;
        return 42;
    }
    o[0] = (char)c;
    return 0;
}
