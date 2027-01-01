#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <immintrin.h>
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;
using wc = u16;
using H = void *;
#define WEAK
#define MS __attribute__((ms_abi))
#define W(t, n, a) static MS t w_##n a
struct asi_desc {
    const char *name;
    u32 screen;
};
static asi_desc ka = {"Kerosene/Kerosene.asi"}, ba = {"BikeLife/TDBBikeLife.asi"}, *now = &ka;
static u32 last_error;
static int active, stops;
static int low(int c) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}
static bool same(const char *a, const char *b) {
    while (*a && low(*a) == low(*b)) {
        ++a;
        ++b;
    }
    return low(*a) == low(*b);
}
static void *get(size_t n, bool zero) {
    auto p = (u64 *)malloc(16 + n);
    assert(p);
    ++active;
    *p = n;
    if (zero) memset(p + 2, 0, n);
    return p + 2;
}
static void put(void *p) {
    if (p) {
        --active;
        free((u64 *)p - 2);
    }
}
static size_t size(const void *p) {
    return p ? ((u64 *)p)[-2] : 0;
}
static bool can_leave() {
    return false;
}
static void block(bool (*)(void *), void *, int) {
    assert(false);
}
static void breath() {}
static void once(int, const char *, const char * = nullptr) {}
[[noreturn]] static void end(const char *) {
    throw ++stops;
}
struct gameinfo {
    u64 base;
};
static gameinfo *game;
static gameinfo *pcgame() {
    return game;
}
#define VICEHOOK
static H KERNEL = (H)0x1111;
static const void *sound;
static u32 pad;
static bool connected = true;
static int visl_pad(u8 *out) {
    if (!connected) return 0;
    memset(out, 0, 256);
    memcpy(out, &pad, 4);
    memset(out + 4, 128, 4);
    return 1;
}
static u32 opener_do(u32, u8 *) {
    assert(false);
    return 0;
}
static int w_PlaySoundW(const wc *s, H, u32) {
    sound = s;
    return 1;
}
#include "real_test.inc"
extern "C" int visl_letter(int, u32, float, visl_glyph *o) {
    static u8 a[256];
    memset(a, 255, sizeof a);
    *o = {8, 8, 0, 10, a, 8, 8};
    return 1;
}
#include "trio_stream.h"
#include "trio_title.h"
int main(int argc, char **argv) {
    vpad buttons = {};
    u8 caps[21] = {};
    caps[20] = 123;
    assert(!w_XInputGetCapabilities(0, 1, caps));
    assert(caps[0] == 1 && caps[1] == 1 && caps[4] == 255 && caps[5] == 0xf3 && caps[15] == 255);
    assert(!caps[16] && !caps[19] && caps[20] == 123);
    assert(w_XInputGetCapabilities(1, 0, caps) == 1167);
    assert(w_XInputGetCapabilities(0, 2, caps) == 87 && w_XInputGetCapabilities(0, 0, nullptr) == 87);
    connected = false;
    assert(!w_getPadState(&buttons) && w_XInputGetCapabilities(0, 0, caps) == 1167);
    connected = true;
    assert(module("XInput1_3.dll") == XPAD && module("xinput9_1_0.dll") == KERNEL);
    const H xinput = module("XInput1_4.dll");
    assert(xinput == XPAD && library_handle("XINPUT1_4") == xinput);
    const char *ordinal = (const char *)100;
    auto poll = (decltype(&w_XInputGetState))w_GetProcAddress(xinput, ordinal);
    assert(poll && poll == w_XInputGetState);
    assert(w_GetProcAddress(xinput, "XInputGetStateEx") == (void *)poll);
    assert(w_GetProcAddress(xinput, "XInputGetState") == (void *)poll);
    assert(!w_GetProcAddress(KERNEL, ordinal) && !w_GetProcAddress(module("xinput9_1_0"), ordinal));
    assert(!w_GetProcAddress(xinput, (const char *)101) && last_error == 127);
    u32 packet[4] = {};
    assert(poll(1, packet) == 1167 && poll(0, nullptr) == 87);
    connected = false;
    assert(poll(0, packet) == 1167);
    connected = true;
    pad = 0x10 | 0x2000;
    assert(!poll(0, packet) && packet[1] == 0x2001);
    pad = 0x100000 | 0x4000;
    assert(!poll(0, packet) && packet[1] == 0x1020);
    assert(w_getPadState(&buttons) && buttons.b == 0x1020);
    pad = 0x800 | 0x8000;
    assert(w_getPadState(&buttons) && buttons.b == 0x4200);
    pad = 0x8000 | 0x2000;
    assert(w_getPadState(&buttons) && buttons.b == 0x6000);
    pad = 0;
    assert(w_getPadState(&buttons) && buttons.b == 0);
    assert(!module(nullptr) && !stops);
    assert(module("vicehook.dll") == KERNEL);
    gameinfo g{12345};
    game = &g;
    assert(module(nullptr) == (H)12345);
    game = nullptr;
    now = &ba;
    try {
        module(nullptr);
        assert(false);
    } catch (int code) {
        assert(code == 1);
    }
    assert(!w_SHCreateMemStream(nullptr, 1));
    assert(!w_SHCreateMemStream((u8 *)"x", 16 * 1024 * 1024 + 1));
    u32 count = 7;
    assert(!w_GetRawInputDeviceList(nullptr, &count, 16) && !count);
    assert(w_GetRawInputDeviceList(nullptr, &count, 12) == ~0u && last_error == 87);
    assert(w_GetRawInputDeviceInfoW(nullptr, 0, nullptr, nullptr) == ~0u);
    assert(!w_GetThreadTimes(nullptr, nullptr, nullptr, nullptr, nullptr) && last_error == 120);
    assert(!w_TerminateThread(nullptr, 0) && last_error == 5);
    assert((i32)w_CoInitializeEx(nullptr, 0) < 0);
    assert(argc > 2);
    int rejected = 0;
    for (int i = 1; i < argc; ++i) {
        FILE *f = fopen(argv[i], "rb");
        assert(f);
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        rewind(f);
        auto data = (u8 *)malloc(n);
        assert(fread(data, 1, n, f) == n);
        fclose(f);
        auto s = (TrioStream *)w_SHCreateMemStream(data, n);
        assert(s);
        free(data);
        u64 stat[10] = {};
        assert(!tr_stat(s, stat, 0) && stat[2] == n);
        u8 b[8];
        assert(!tr_read(s, b, 8, &count) && count == 8);
        assert(!tr_seek(s, -1, 2, nullptr) && tr_read(s, b, 8, &count) == 1 && count == 1);
        assert(tr_seek(s, INT64_MIN, 1, nullptr) && !tr_seek(s, 0, 0, nullptr));
        void *out = nullptr;
        now = &ka;
        assert(w_GdipLoadImageFromStream(s, &out) == 2 && !out);
        now = &ba;
        if (w_GdipLoadImageFromStream(s, &out) || !out) {
            printf("Rejected %d\n", i);
            ++rejected;
            tr_release(s);
            continue;
        }
        auto m = (gimg *)out;
        assert(m->w > 0 && m->h > 0);
        if (i == 3) { // progressive_blocks in tools/check_bridge.py
            assert(m->w == 16 && m->h == 8 && m->stride == 48);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 48; ++x)
                    assert(m->px[48 * y + x] == (x < 24 ? 136 : 144));
        }
        img_del(m);
        assert(tr_add(s) == 2 && tr_release(s) == 1 && !tr_release(s));
    }
    auto pending = (TrioStream *)w_SHCreateMemStream((u8 *)"xyz", 3);
    assert(pending && tr_owned(pending));
    now = &ka;
    assert(!tr_owned(pending) && !tr_release(pending));
    drop_streams(&ka);
    now = &ba;
    assert(tr_owned(pending));
    drop_streams(&ba);
    assert(!tr_owned(pending));
    auto bad = (TrioStream *)w_SHCreateMemStream((u8 *)"abcdefghijklmnop", 16);
    void *out = (void *)1;
    assert(w_GdipLoadImageFromStream(bad, &out) == 13 && !out);
    tr_release(bad);
    for (int h = -48; h <= 48; h += 96) {
        auto dc = w_CreateCompatibleDC(nullptr);
        i32 bi[] = {40, 300, h, 32 << 16 | 1};
        void *bits;
        auto dib = w_CreateDIBSection(dc, bi, 0, &bits, nullptr, 0);
        assert(dib && bits);
        auto orig = w_SelectObject(dc, dib);
        auto font = w_CreateFontA(-38, 0, 0, 0, 700, 1, 0, 0, 1, 0, 0, 4, 0, "Impact");
        auto old = w_SelectObject(dc, font);
        assert(orig && old);
        assert(!w_DeleteObject(font));
        assert(w_SetBkMode(dc, 1) == 2 && !w_SetTextColor(dc, 0xffffff));
        i32 rc[] = {0, 0, 300, 48};
        assert(w_DrawTextA(dc, "TDB Bike Life", -1, rc, 2085) > 0);
        assert(memchr(bits, 255, 300 * 48 * 4));
        assert(w_SelectObject(dc, old) == font && w_SelectObject(dc, orig) == dib);
        assert(w_DeleteObject(font) && w_DeleteObject(dib) && w_DeleteDC(dc));
    }
    const char wav[] = "RIFF";
    assert(w_PlaySoundA(wav, nullptr, 7) && sound == wav);
    assert(!active && !rejected);
    printf("Decoded %d/%d images. PASS: pad masks, stream lifetime, title DIBs, sound routing, module isolation, "
           "failure paths\n",
           argc - 1 - rejected, argc - 1);
}
