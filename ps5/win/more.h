// The rest: sound out of the mod's own samples, the controller, lists of modules, reading memory, folders, errors in
// words, and who wants to hear of an error first.
#define W(t, n, a) static MS t w_##n a
extern "C" {
int WEAK visl_pcm(const i16 *frames, u32 n);
int WEAK visl_pad(u8 *o);
int WEAK visl_read(u64 at, void *o, size_t n);
}
// ---- waveOut: every open one is a queue of pieces; once a frame 0.1 s ahead of all of them is mixed (48 kHz, two
// sides) and given to VISL's sound thread
struct whdr {
    const u8 *data;
    u32 len, rec;
    u64 user;
    u32 flags, loops;
    whdr *next;
    u64 res;
};
struct wave {
    u32 kind;
    asi_desc *d;
    wave *next;
    u32 rate, ch, bits, cb;
    bool fl, loop, auto_;
    void *fn;
    u64 inst;
    whdr *first;
    double at;
    whdr own;
    u8 *mem;
};
static wave *waves;
static bool wave_tick_on(asi_desc *d);
static float wave_one(const wave *w, const u8 *p, u32 n, u32 i, u32 c) {
    if (i >= n) return 0;
    const u8 *q = p + (size_t)(i * w->ch + (c < w->ch ? c : 0)) * (w->bits / 8);
    if (w->fl) {
        float f;
        memcpy(&f, q, 4);
        return f * 32767;
    }
    if (w->bits == 8) return (*q - 128) * 256.f;
    if (w->bits == 16) {
        i16 v;
        memcpy(&v, q, 2);
        return v;
    }
    if (w->bits == 24) return (float)(i32)((u32)q[0] << 8 | (u32)q[1] << 16 | (u32)q[2] << 24) / 65536;
    i32 v;
    memcpy(&v, q, 4);
    return v / 65536.f;
}
static void wave_say(wave *w, u32 m, whdr *h) {
    if (w->cb == 3)
        ((MS void (*)(void *, u32, u64, u64, u64))w->fn)(w, m, w->inst, (u64)h, 0);
    else if (w->cb == 5) {
        if (ev *e = evn(w->fn)) e->count = 1;
    } else if (w->cb == 1)
        post(w->fn, m, (u64)w, (i64)h, hw(w->fn) ? hw(w->fn)->tid : 0);
    else if (w->cb == 2)
        post(0, m, (u64)w, (i64)h, (u32)(u64)w->fn);
}
static void wave_mix(i32 *o, u32 n) {
    for (wave *w = waves; w; w = w->next) {
        if (w->d->dead) continue;
        const double by = w->rate / 48000.0;
        for (u32 k = 0; k < n && w->first;) {
            whdr *h = w->first;
            const u32 fr = h->len / (w->ch * w->bits / 8);
            if (w->at >= fr) {
                w->at -= fr;
                if (w->loop && fr) continue;
                w->first = h->next;
                h->flags = (h->flags & ~16u) | 1;
                continue;
            }
            const u32 i = (u32)w->at;
            const float f = (float)(w->at - i);
            for (u32 c = 0; c < 2; c++)
                o[k * 2 + c] += (i32)(wave_one(w, h->data, fr, i, c) * (1 - f) +
                                      wave_one(w, h->data, fr, i + 1 < fr ? i + 1 : i, c) * f);
            w->at += by;
            k++;
        }
    }
}
static void t_wave(void *u, double) {
    asi_desc *d = (asi_desc *)u;
    bool mine_ = false;
    for (wave *w = waves; w; w = w->next) mine_ |= w->d == d;
    if (!mine_ || !visl_pcm) return;
    static whdr *was[64];
    static wave *of[64];
    u32 n = 0;
    for (wave *w = waves; w; w = w->next)
        if (w->d == d && !w->auto_)
            for (whdr *h = w->first; h && n < 64; h = h->next) {
                was[n] = h;
                of[n++] = w;
            }
    bool first = true;
    for (wave *w = waves; w; w = w->next)
        if (w->d != d && !w->d->dead && w->first) {
            first = w->d > d;
            if (!first) break;
        } // one mod's turn does the mixing for all
    if (first) {
        i32 b[512];
        i16 o[512];
        for (i32 left = 4800 - visl_pcm(0, 0); left >= 256; left -= 256) {
            bool any = false;
            for (wave *w = waves; w; w = w->next) any |= w->first != 0;
            if (!any) break;
            memset(b, 0, sizeof b);
            wave_mix(b, 256);
            for (int i = 0; i < 512; i++) o[i] = (i16)(b[i] > 32767 ? 32767 : b[i] < -32768 ? -32768 : b[i]);
            if (visl_pcm(o, 256) != 256) break;
        }
    }
    if (n)
        run(d, [&] {
            for (u32 i = 0; i < n; i++)
                if (was[i]->flags & 1) wave_say(of[i], 0x3BD, was[i]);
        });
}
static bool wave_tick_on(asi_desc *d) {
    if (d->waving) return true;
    vise_handle_t h;
    if (!visl_pcm || host(d)->register_tick(host(d)->ctx, t_wave, d, &h) != VISE_OK) return false;
    d->waving = 1;
    return true;
}
static wave *wv(void *p) {
    return g_is<wave>(p, 0x45564157);
}
static u32 wave_form(wave *w, const u8 *f) {
    u16 tag, ch, bits;
    memcpy(&tag, f, 2);
    memcpy(&ch, f + 2, 2);
    memcpy(&w->rate, f + 4, 4);
    memcpy(&bits, f + 14, 2);
    if (tag == 0xFFFE) memcpy(&tag, f + 24, 2);
    w->ch = ch;
    w->bits = bits;
    w->fl = tag == 3;
    return (tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (tag == 3 && bits == 32)
               ? ch >= 1 && ch <= 8 && w->rate >= 1000 && w->rate <= 384000 ? 0 : 32
               : 32;
}
W(u32, waveOutOpen, (void **o, u32, const u8 *f, void *cb, u64 inst, u32 fl)) {
    wave t = {};
    if (!f) return 11;
    if (const u32 e = wave_form(&t, f)) return e;
    if (fl & 1) return 0;
    if (!o) return 11;
    if (!wave_tick_on(now)) return 2;
    wave *w = g_new<wave>(0x45564157);
    if (!w) return 7;
    const u32 k = w->kind;
    *w = t;
    w->kind = k;
    w->d = now;
    w->cb = fl >> 16 & 7;
    w->fn = cb;
    w->inst = inst;
    w->next = waves;
    waves = w;
    *o = w;
    wave_say(w, 0x3BB, 0);
    return 0;
}
W(u32, waveOutPrepareHeader, (void *p, whdr *h, u32)) {
    if (!wv(p)) return 5;
    h->flags |= 2;
    return 0;
}
W(u32, waveOutUnprepareHeader, (void *p, whdr *h, u32)) {
    if (!wv(p)) return 5;
    if (h->flags & 16) return 33;
    h->flags &= ~2u;
    return 0;
}
W(u32, waveOutWrite, (void *p, whdr *h, u32)) {
    wave *w = wv(p);
    if (!w) return 5;
    if (!(h->flags & 2)) return 34;
    if (h->flags & 16) return 33;
    h->flags = (h->flags & ~1u) | 16;
    h->next = 0;
    whdr **q = &w->first;
    while (*q) q = &(*q)->next;
    if (q == &w->first) w->at = 0;
    *q = h;
    return 0;
}
W(u32, waveOutReset, (void *p)) {
    wave *w = wv(p);
    if (!w) return 5;
    while (whdr *h = w->first) {
        w->first = h->next;
        h->flags = (h->flags & ~16u) | 1;
        wave_say(w, 0x3BD, h);
    }
    w->at = 0;
    return 0;
}
static void wave_del(wave *w) {
    for (wave **q = &waves; *q; q = &(*q)->next)
        if (*q == w) {
            *q = w->next;
            break;
        }
    put(w->mem);
    g_del<wave>(w, 0x45564157);
}
W(u32, waveOutClose, (void *p)) {
    wave *w = wv(p);
    if (!w) return 5;
    if (w->first) return 33;
    wave_say(w, 0x3BC, 0);
    wave_del(w);
    return 0;
}
static bool wave_over(void *p) {
    return !((wave *)p)->first;
}
W(i32, PlaySoundW, (const wc *n, void *, u32 fl)) {
    wave *old = 0;
    for (wave *w = waves; w; w = w->next)
        if (w->d == now && w->auto_) old = w;
    if (old && fl & 0x10 && old->first && n) return 0;
    if (old) {
        old->first = 0;
        wave_del(old);
    }
    if (!n || fl & 0x40) return 1;
    if ((fl & 0x40004) == 0x40004 || fl & 0x10000) {
        once(21, "it wants a sound of Windows or one from inside its .asi: VISL plays only sound files and sounds from "
                 "its memory");
        return 0;
    }
    const u8 *d;
    size_t len_;
    fhand *h = 0;
    if (fl & 4) {
        d = (const u8 *)n;
        u32 k;
        memcpy(&k, d + 4, 4);
        len_ = (size_t)k + 8;
    } else {
        path8 p(n);
        h = f_open(p.b, 1, 3);
        if (!h) return 0;
        d = (const u8 *)h->f->data;
        len_ = h->f->n;
    }
    wave *w = g_new<wave>(0x45564157);
    const u8 *f = 0, *s = 0;
    u32 sn = 0;
    if (w && len_ >= 44 && !memcmp(d, "RIFF", 4) && !memcmp(d + 8, "WAVE", 4))
        for (size_t at = 12; at + 8 <= len_;) {
            u32 k;
            memcpy(&k, d + at + 4, 4);
            if (k > len_ - at - 8) k = (u32)(len_ - at - 8);
            if (!memcmp(d + at, "fmt ", 4) && k >= 16) f = d + at + 8;
            if (!memcmp(d + at, "data", 4)) {
                s = d + at + 8;
                sn = k;
            }
            at += 8 + (size_t)k + (k & 1);
        }
    if (!w || !f || !s || wave_form(w, f) || !wave_tick_on(now) || !(w->mem = (u8 *)get(sn + 1, false))) {
        if (h) f_close(h);
        if (w) put(w);
        return 0;
    }
    memcpy(w->mem, s, sn);
    if (h) f_close(h);
    w->d = now;
    w->auto_ = true;
    w->loop = fl & 8;
    w->own.data = w->mem;
    w->own.len = sn;
    w->first = &w->own;
    w->next = waves;
    waves = w;
    if (!(fl & 1)) block(wave_over, w, -1);
    return 1;
}
static void waves_gone(asi_desc *d) {
    for (wave *w = waves, *n; w; w = n) {
        n = w->next;
        if (w->d == d) wave_del(w);
    }
}
// ---- the controller, as an Xbox one
// "buttons ps" in a .game file: the mod opens its wheel on held View, but the touchpad is the game's map. Here one
// press of L3 + D-pad Left stands for it. View stays held while the wheel is there; the last way the left stick pointed
// stays (on its way back or across the middle it would pick by itself), cross takes it. The wheel does not know circle,
// and letting go always opens a page: so circle = let go, and circle once more on the page
static struct {
    asi_desc *d;
    i64 from, out;
    bool on, both, quiet;
    u8 x, y;
} opener;
static void opener_gone(asi_desc *d) {
    if (opener.d == d) opener = {};
}
static u32 opener_do(u32 b, u8 *d) {
    auto &o = opener;
    const i64 t = us();
    if (o.d != now) {
        o = {};
        o.d = now;
    }
    const bool both = (b & 0x82) == 0x82;
    b &= ~0x100000u;
    const u32 keys = b & 0x6000;
    if (both && !o.both && !o.out) {
        if (o.on)
            o.out = t, o.on = false;
        else {
            o.on = true;
            o.from = t;
            o.x = o.y = 128;
        }
    }
    o.both = both;
    if (both) b &= ~0x82u;
    if (o.quiet) {
        if (keys)
            b &= ~0x6000u;
        else
            o.quiet = false;
    } // the button that picked is not one for the page
    if (o.on) {
        const i32 x = d[4] - 128, y = d[5] - 128;
        if (x * x + y * y > 90 * 90) o.x = d[4], o.y = d[5];
        d[4] = o.x;
        d[5] = o.y;
        b &= ~0x6000u;
        const bool any = o.x != 128 || o.y != 128;
        if (t - o.from < 700000) return b | 0x100000;
        if (keys & 0x2000 || t - o.from > 60000000)
            o.out = t, o.on = false;
        else if (keys && any && !o.quiet)
            o.on = false, o.quiet = true;
        else
            return b | 0x100000;
    }
    if (o.out) {
        const i64 e = t - o.out;
        if (e < 700000) {
            d[4] = d[5] = 128;
            return e > 250000 && e < 450000 ? 0x2000 : 0;
        }
        o.out = 0;
        o.quiet = true;
        b &= ~0x6000u;
    }
    return b;
}
// Report only the buttons, sticks and triggers exposed by VISL. No host rumble.
W(u32, XInputGetCapabilities, (u32 who, u32 flags, u8 *out)) {
    if (!out || who >= 4 || flags > 1) return 87;
    u8 data[256];
    if (who || !visl_pad || !visl_pad(data)) return 1167;
    // XINPUT_CAPABILITIES, little endian. Type, subtype, flags, gamepad and vibration.
    static const u8 caps[20] = {1, 1, 0, 0, 0xff, 0xf3, 0xff, 0xff,
                                0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0};
    memcpy(out, caps, sizeof caps);
    return 0;
}
W(u32, XInputGetState, (u32 who, u32 *o)) {
    if (!o || who >= 4) return 87;
    u8 d[256];
    if (who || !visl_pad || !visl_pad(d)) return 1167;
    u32 b;
    memcpy(&b, d, 4);
    if (now->screen >> 31) b = opener_do(b, d);
    static const u32 M[14][2] = {{0x10, 1},        {0x40, 2},        {0x80, 4},        {0x20, 8},       {8, 0x10},
                                 {0x100000, 0x20}, {2, 0x40},        {4, 0x80},        {0x400, 0x100},  {0x800, 0x200},
                                 {0x4000, 0x1000}, {0x2000, 0x2000}, {0x8000, 0x4000}, {0x1000, 0x8000}};
    u16 k = 0;
    for (auto &m : M)
        if (b & m[0]) k |= (u16)m[1];
    auto st = [](u8 v, bool up) {
        i32 x = ((i32)v - 128) * 257;
        if (up) x = -x;
        return (i16)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
    };
    u8 g[12];
    memcpy(g, &k, 2);
    g[2] = d[8];
    g[3] = d[9];
    const i16 s[4] = {st(d[4], false), st(d[5], true), st(d[6], false), st(d[7], true)};
    memcpy(g + 4, s, 8);
    static u8 was[12];
    static u32 no;
    if (memcmp(was, g, 12)) {
        memcpy(was, g, 12);
        no++;
    }
    o[0] = no;
    memcpy(o + 1, g, 12);
    return 0;
}
// ---- modules: the mod itself and the part that stands for Windows. The game's own program is no Windows module on a
// PS5
struct snap {
    u32 kind, at;
};
W(H, CreateToolhelp32Snapshot, (u32 fl, u32)) {
    if (!(fl & 0x18)) {
        once(22, "it wants a list of programs or threads: there is none");
        last_error = 87;
        return (H)-1;
    }
    snap *s = g_new<snap>(0x50414E53);
    return s ? (H)s : (H)-1;
}
static i32 mod_entry(H h, u8 *o, bool first) {
    snap *s = g_is<snap>(h, 0x50414E53);
    u32 n;
    memcpy(&n, o, 4);
    if (!s || n < 1080) {
        last_error = 24;
        return 0;
    }
    if (first) s->at = 0;
    if (s->at > 1) {
        last_error = 18;
        return 0;
    }
    const bool own = s->at++ == 0;
    memset(o + 4, 0, 1076);
    u32 v = 1;
    memcpy(o + 4, &v, 4);
    memcpy(o + 12, &v, 4);
    memcpy(o + 16, &v, 4);
    v = 4242;
    memcpy(o + 8, &v, 4);
    const u64 b = own ? now->image : (u64)KERNEL;
    const u32 z = own ? (u32)now->size : 0;
    memcpy(o + 24, &b, 8);
    memcpy(o + 32, &z, 4);
    memcpy(o + 40, &b, 8);
    if (own) {
        wc p[260];
        const u32 k = w_GetModuleFileNameW((H)now->image, p, 260);
        u32 c = k;
        while (c && p[c - 1] != '\\') c--;
        memcpy(o + 560, p, k * 2);
        memcpy(o + 48, p + c, (k - c < 255 ? k - c : 255) * 2);
    } else {
        give_w("KERNEL32.DLL", (wc *)(o + 48), 256);
        give_w("C:\\Windows\\System32\\KERNEL32.DLL", (wc *)(o + 560), 260);
    }
    return 1;
}
W(i32, Module32FirstW, (H h, u8 *o)) {
    return mod_entry(h, o, true);
}
W(i32, Module32NextW, (H h, u8 *o)) {
    return mod_entry(h, o, false);
}
static bool snap_close(H h) {
    return !g_del<snap>(h, 0x50414E53);
}
// ---- memory: asked of the system first, so a wrong address is a no and not a crash. The game's code can only run,
// nobody can read it on a PS5
W(i32, ReadProcessMemory, (H h, const void *at, void *o, size_t n, size_t *got)) {
    if (got) *got = 0;
    if (h != (H)-1 || !o) {
        last_error = 6;
        return 0;
    }
    if (n && (in_game(at) ? !game_read(at, o, n) : !visl_read || !visl_read((u64)at, o, n))) {
        last_error = 299;
        return 0;
    }
    if (got) *got = n;
    return 1;
}
// ---- folders: all of them are the mod's own
W(void *, CoTaskMemAlloc, (size_t n)) {
    return get(n, false);
}
W(void, CoTaskMemFree, (void *p)) {
    put(p);
}
W(i32, SHGetKnownFolderPath, (const u32 *id, u32, H, wc **o)) {
    static const u32 K[] = {0x3EB685DB, 0xF1B32785, 0xFDD39AD0, 0x62AB5D82, 0xB4BFCC3A, 0x5E6C858F,
                            0xA520A1A4, 0x374DE290, 0x4C5C32FF, 0x33E28130, 0x18989B1D};
    if (!o) return (i32)0x80070057;
    *o = 0;
    bool ok = false;
    for (u32 k : K) ok |= id[0] == k;
    if (!ok) return (i32)0x80070002;
    wc *p = (wc *)get(600, true);
    if (!p) return (i32)0x8007000E;
    text t;
    full("", t);
    give_w(t.b, p, 300);
    u32 n = 0;
    while (p[n]) n++;
    while (n && p[n - 1] == '\\') p[--n] = 0;
    *o = p;
    return 0;
}
W(u32, DragQueryFileW, (const u8 *h, u32 i, wc *o, u32 n)) {
    if (!h || size(h) < 20) return 0;
    u32 at, wide_;
    memcpy(&at, h, 4);
    memcpy(&wide_, h + 16, 4);
    if (!wide_ || at >= size(h)) return 0;
    const wc *p = (const wc *)(h + at), *e = (const wc *)(h + size(h));
    u32 k = 0;
    while (p < e && *p) {
        const wc *q = p;
        while (q < e && *q) q++;
        if (k++ == i) {
            const u32 l = (u32)(q - p);
            if (!o) return l;
            if (!n) return 0;
            const u32 c = l < n - 1 ? l : n - 1;
            memcpy(o, p, c * 2);
            o[c] = 0;
            return c;
        }
        p = q + 1;
    }
    return i == ~0u ? k : 0;
}
// ---- an error number in words
static const struct {
    u32 n;
    const char *t;
} WORDS[] = {{0, "The operation completed successfully."},
             {2, "The system cannot find the file specified."},
             {3, "The system cannot find the path specified."},
             {5, "Access is denied."},
             {6, "The handle is invalid."},
             {8, "Not enough memory resources are available to process this command."},
             {18, "There are no more files."},
             {38, "Reached the end of the file."},
             {80, "The file exists."},
             {87, "The parameter is incorrect."},
             {112, "There is not enough space on the disk."},
             {122, "The data area passed to a system call is too small."},
             {126, "The specified module could not be found."},
             {127, "The specified procedure could not be found."},
             {183, "Cannot create a file when that file already exists."},
             {299, "Only part of a ReadProcessMemory or WriteProcessMemory request was completed."},
             {1167, "The device is not connected."},
             {1400, "Invalid window handle."},
             {1460, "This operation returned because the timeout period expired."}};
W(u32, FormatMessageW, (u32 fl, const wc *src, u32 n, u32, wc *o, u32 room, void *)) {
    text t;
    const wc *s = 0;
    if (fl & 0x400) {
        if (!(fl & 0x200)) {
            once(23, "it wants a message with parts filled in (FormatMessage): not done");
            last_error = 87;
            return 0;
        }
        s = src;
    } else {
        if (!(fl & 0x1000)) {
            last_error = 317;
            return 0;
        }
        if ((n & 0xFFFF0000) == 0x80070000) n &= 0xFFFF;
        const char *w = 0;
        for (auto &k : WORDS)
            if (k.n == n) w = k.t;
        if (!w) {
            last_error = 317;
            return 0;
        }
        t << w << "\r\n";
    }
    u32 k = 0;
    if (s)
        while (s[k]) k++;
    else
        k = (u32)len(t.b);
    wc *to = o;
    if (fl & 0x100) {
        to = (wc *)get(k * 2 + 2 > room * 2 ? k * 2 + 2 : room * 2, true);
        if (!to) return 0;
        *(wc **)o = to;
    } else if (room <= k) {
        last_error = 122;
        return 0;
    }
    for (u32 i = 0; i < k; i++) to[i] = s ? s[i] : (u8)t.b[i];
    to[k] = 0;
    return k;
}
#undef W
