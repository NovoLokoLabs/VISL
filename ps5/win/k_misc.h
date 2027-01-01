// Small Win32 locale subset for the English virtual desktop.
static int kout(const char *s, wc *out, int cap) {
    int n = (int)len(s) + 1;
    if (!cap) return n;
    if (!out || cap < n) return kerr(122);
    kwcopy(out, cap, s);
    return n;
}
W(u32, GetUserDefaultLCID, ()) {
    return 0x409;
}
W(int, IsValidLocale, (u32 id, u32)) {
    return id == 0x409 || id == 0x7f || id == 0x400 || id == 0x800;
}
W(int, EnumSystemLocalesW, (MS i32(*fn)(wc *), u32)) {
    wc v[9];
    kwcopy(v, 9, "00000409");
    if (!fn) return kerr(87);
    fn(v);
    return 1;
}
W(int, GetLocaleInfoW, (u32, u32 which, wc *out, int cap)) {
    u32 key = which & 0xffff;
    if (which & 0x20000000u) {
        u32 n = key == 0x1004 ? 1252 : key == 1 ? 1033 : key == 0x12 ? 2 : key == 0x1010 ? 1 : 0;
        if (!n) return kerr(1004);
        if (cap == 0) return 2;
        if (!out || cap < 2) return kerr(122);
        memcpy(out, &n, 4);
        return 2;
    }
    static const struct {
        u32 key;
        const char *value;
    } en[] = {{1, "0409"},
              {2, "English (United States)"},
              {3, "ENU"},
              {4, "English"},
              {5, "1"},
              {6, "United States"},
              {7, "USA"},
              {8, "United States"},
              {9, "1"},
              {10, "0409"},
              {11, "1"},
              {12, "437"},
              {13, ","},
              {14, "1"},
              {15, "."},
              {16, ","},
              {17, "3;0"},
              {18, "2"},
              {19, "1"},
              {20, "0123456789"},
              {21, "$"},
              {22, "USD"},
              {23, "."},
              {24, ","},
              {25, "3;0"},
              {26, "2"},
              {27, "2"},
              {28, "0"},
              {29, "0"},
              {30, "/"},
              {31, ":"},
              {32, "M/d/yyyy"},
              {33, "dddd, MMMM d, yyyy"},
              {35, "0"},
              {40, "AM"},
              {41, "PM"},
              {0x59, "en"},
              {0x5a, "US"},
              {0x5c, "en-US"},
              {0x1001, "English"},
              {0x1002, "United States"},
              {0x1003, "h:mm:ss tt"},
              {0x1004, "1252"},
              {0x51, "-"},
              {0x50, "+"}};
    for (auto &v : en)
        if (v.key == key) return kout(v.value, out, cap);
    return kerr(1004);
}
W(int, CompareStringW, (u32, u32 flags, const wc *a, int m, const wc *b, int n)) {
    if (!a || !b) return kerr(87);
    if (m < 0) m = (int)wlen(a);
    if (n < 0) n = (int)wlen(b);
    for (int i = 0; i < m && i < n; i++) {
        wc x = a[i], y = b[i];
        if (flags & 1) {
            if (x < 128) x = low((char)x);
            if (y < 128) y = low((char)y);
        }
        if (x != y) return x < y ? 1 : 3;
    }
    return m == n ? 2 : m < n ? 1 : 3;
}
W(int, CompareFileTime, (const u64 *a, const u64 *b)) {
    u64 x = 0, y = 0;
    memcpy(&x, a, 8);
    memcpy(&y, b, 8);
    return x == y ? 0 : x < y ? -1 : 1;
}
static int kformat(bool date, u32 flags, const u16 *p, const wc *fmt, wc *out, int cap) {
    u16 today[8];
    if (!p) {
        w_GetLocalTime(today);
        p = today;
    }
    wc def[24];
    if (!fmt) {
        kwcopy(def, 24, date ? "M/d/yyyy" : (flags & 1) ? "HH" : (flags & 2) ? "HH:mm" : "HH:mm:ss");
        fmt = def;
    }
    wc buf[256];
    int j = 0;
    bool quote = false;
    while (*fmt) {
        wc c = *fmt++;
        if (c == '\'') {
            quote = !quote;
            continue;
        }
        if (j > 245) return kerr(122);
        if (quote) {
            buf[j++] = c;
            continue;
        }
        int count = 1;
        while (*fmt == c) {
            if (++count > 8) return kerr(87);
            fmt++;
        }
        int v = c == 'y'   ? p[0]
                : c == 'M' ? p[1]
                : c == 'd' ? p[3]
                : c == 'H' ? p[4]
                : c == 'h' ? (p[4] + 11) % 12 + 1
                : c == 'm' ? p[5]
                : c == 's' ? p[6]
                           : -1;
        if (c == 't') {
            buf[j++] = p[4] >= 12 ? 'P' : 'A';
            if (count > 1) buf[j++] = 'M';
            continue;
        }
        if (v < 0) {
            while (count--) buf[j++] = c;
            continue;
        }
        if ((c == 'M' || c == 'd') && count > 2) return kerr(50);
        if (c == 'y' && count <= 2) v %= 100;
        char rev[8];
        int n = 0;
        do {
            rev[n++] = '0' + v % 10;
            v /= 10;
        } while (v);
        while (n < count) rev[n++] = '0';
        while (n) buf[j++] = rev[--n];
    }
    if (!cap) return j + 1;
    if (cap <= j || !out) return kerr(122);
    buf[j] = 0;
    memcpy(out, buf, (j + 1) * 2);
    return j + 1;
}
W(int, GetDateFormatW, (u32, u32 f, const u16 *p, const wc *fmt, wc *out, int cap)) {
    return kformat(true, f, p, fmt, out, cap);
}
W(int, GetTimeFormatW, (u32, u32 f, const u16 *p, const wc *fmt, wc *out, int cap)) {
    return kformat(false, f, p, fmt, out, cap);
}
W(int, GetProcessTimes, (H h, u64 *c, u64 *e, u64 *k, u64 *u)) {
    auto s = kstate();
    if (!s || h != (H)-1 || !c || !e || !k || !u) return kerr(6);
    *c = s->start;
    *e = *k = *u = 0;
    return 1;
}
W(int, HeapQueryInformation, (H, u32 kind, void *p, size_t cap, size_t *ret)) {
    if (kind) return kerr(50);
    if (ret) *ret = 4;
    if (!p || cap < 4) return kerr(122);
    memset(p, 0, 4);
    return 1;
}
W(u32, GetLogicalDriveStringsW, (u32 n, wc *out)) {
    static const wc drive[] = {'C', ':', '\\', 0, 0};
    if (!out || n < 5) return 5;
    memcpy(out, drive, sizeof drive);
    return 4;
}
W(u32, GetFinalPathNameByHandleW, (H h, wc *out, u32 n, u32 flags)) {
    auto f = fh(h);
    if (!f || !f->f) return kerr(6);
    if (flags & 7) return kerr(50);
    wc tmp[520];
    u32 i = 0;
    kwcopy(tmp, 520, "\\\\?\\");
    i = 4 + w_GetModuleFileNameW(nullptr, tmp + 4, 300);
    while (i > 4 && tmp[i - 1] != '\\') i--;
    for (auto c = f->f->name; *c && i < 519; c++) tmp[i++] = *c == '/' ? '\\' : (u8)*c;
    tmp[i] = 0;
    if (!out || n <= i) return i + 1;
    memcpy(out, tmp, (i + 1) * 2);
    return i;
}
W(int, GetOverlappedResult, (H, H, u32 *n, int)) {
    if (n) *n = 0;
    return kerr(996);
}
W(int, CancelIoEx, (H, H)) {
    return kerr(1168);
}
// VISL has no host devices, network session or remote process access. Return
// API-specific failure.
W(u64, kOffline, ()) {
    return kerr(12029);
}
W(u64, kUnsupported, ()) {
    return kerr(50);
}
W(u64, kDenied, ()) {
    return kerr(5);
}
W(u64, kNoMore, ()) {
    return kerr(18);
}
W(u64, kNoDevice, ()) {
    kerr(1168);
    return ~u64(0);
}
W(u32, kNoInput, ()) {
    kerr(6);
    return ~0u;
}
W(u32, kHidCaps, ()) {
    return 0xc0110001u;
}
W(void, HidD_GetHidGuid, (u8 * p)) {
    const u8 guid[16] = {0xb2, 0x55, 0x1e, 0x4d, 0x6f, 0xf1, 0xcf, 0x11, 0x88, 0xcb, 0, 0x11, 0x11, 0, 0, 0x30};
    if (p) memcpy(p, guid, 16);
}
W(u64, kNoResource, ()) {
    return kerr(1813);
}
