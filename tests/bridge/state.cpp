#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
using wc = char16_t;
using u64 = uint64_t;
using i64 = int64_t;
using u32 = uint32_t;
using i32 = int32_t;
using u16 = uint16_t;
using u8 = uint8_t;
using H = void *;
struct asi_desc {
    u64 image, size;
};
asi_desc *now;
static u32 last_error;
#define MS
#define W(t, n, a) static t w_##n a
static size_t len(const char *s) {
    return strlen(s);
}
static size_t wlen(const wc *s) {
    size_t i = 0;
    while (s[i]) ++i;
    return i;
}
static int low(int x) {
    return x >= 'A' && x <= 'Z' ? x + 32 : x;
}
static int n_same(const wc *a, const wc *b) {
    while (*a && low(*a) == low(*b)) {
        a++;
        b++;
    }
    return low(*a) == low(*b);
}
static int same(const char *a, const char *b) {
    while (*a && low(*a) == low(*b)) {
        ++a;
        ++b;
    }
    return low(*a) == low(*b);
}
static void *get(size_t n, bool) {
    return calloc(1, n);
}
static void put(void *p) {
    free(p);
}
static void w_GetSystemTimeAsFileTime(u64 *t) {
    *t = 1;
}
static void w_GetLocalTime(u16 *) {
    assert(false);
}
struct fhand {
    struct {
        char name[160];
    } *f;
};
static fhand *fh(H) {
    return nullptr;
}
static int w_GetModuleFileNameW(H, wc *, int) {
    return 0;
}
struct klass {
    int atom;
    wc name[64];
    void *f;
};
struct hwin {
    hwin *parent, *next;
    bool gone;
    klass *c;
    wc title[64];
};
static struct {
    hwin *wins;
    void *cap;
} desktop;
#define GAME_WIN ((H)0x10010)
auto ws() {
    return &desktop;
}
hwin *hw(H h) {
    return (hwin *)h;
}
int w_GetWindowLongPtrW(H, int) {
    return 0;
}
using proc_t = i64 (*)(H, u32, u64, i64);
i64 w_DefWindowProcW(H, u32, u64, i64) {
    return 0;
}
u32 scr_w(asi_desc *) {
    return 1920;
}
u32 scr_h(asi_desc *) {
    return 1080;
}
H w_GetForegroundWindow() {
    return GAME_WIN;
}
int w_GetWindowThreadProcessId(H, H) {
    return 4243;
}
int w_DeleteObject(H) {
    return 0;
}
u32 w_GetTickCount() {
    return 13;
}
#include "k_environment.h"
#include "k_window.h"
#include "k_misc.h"
#include "k_rc.h"
#include "../../ps5/src/pose_lease.h"

int main() {
    const auto token = pose_token(0, 2);
    assert(pose_available(0, 2, true, true, true, token));
    assert(pose_available(0, 4, false, false, false, 0));
    assert(!pose_available(0, 2, true, true, true, 0));
    assert(!pose_available(0, 2, true, false, true, token));
    assert(!pose_available(0, 2, true, true, false, token));
    assert(!pose_available(0, 4, true, true, true, token));
    assert(!pose_available(1, 2, true, true, true, token));
    assert(pose_token(15, 0xffffffffu) == 68719476736.);

    asi_desc a = {}, b = {};
    now = &a;
    assert(w_SetEnvironmentVariableA("TEST", "on"));
    wc o[128] = {};
    assert(w_GetEnvironmentVariableW(u"test", o, 2) == 3 && w_GetEnvironmentVariableW(u"Test", o, 3) == 2 &&
           n_same(o, u"on"));
    auto env = w_GetEnvironmentStringsW();
    assert(n_same(env, u"TEST=on") && env[8] == 0);
    w_FreeEnvironmentStringsW((wc *)env);
    now = &b;
    assert(!w_GetEnvironmentVariableW(u"Test", o, 4) && last_error == 203);
    now = &a;
    assert(w_SetEnvironmentVariableW(u"TEST", nullptr));
    assert(!w_GetEnvironmentVariableW(u"test", o, 4));
    H k;
    u32 sz = 4, d = 22, out = 0;
    H root = (H)0x80000001;
    assert(!w_RegCreateKeyExA(root, "A", 0, nullptr, 0, 0, nullptr, &k, nullptr));
    assert(!w_RegSetValueExA(k, "test", 0, 4, (u8 *)&d, 4));
    assert(!w_RegCloseKey(k));
    assert(!w_RegOpenKeyExA(root, "a", 0, 0, &k));
    assert(!w_RegQueryValueExA(k, "TEST", nullptr, nullptr, (u8 *)&out, &sz) && out == 22 && sz == 4);
    assert(w_SetPropW(GAME_WIN, u"Property", k) && w_GetPropW(GAME_WIN, u"property") == k);
    u32 monitor[26] = {104};
    assert(w_GetMonitorInfoW((H)1, monitor) && monitor[3] == 1920 && monitor[4] == 1080);
    auto x = w_CreateRectRgn(0, 0, 10, 10), y = w_CreateRectRgn(2, 2, 6, 6);
    assert(w_CombineRgn(x, x, y, 1) == 2 && w_EqualRgn(x, y) && w_SetWindowRgn(GAME_WIN, x, 0) &&
           w_GetWindowRgn(GAME_WIN, y) == 2);
    assert(w_DeleteObjectK(y) && !w_DeleteObjectK(x));
    u16 t[] = {2026, 12, 0, 1, 14, 1, 2, 0};
    assert(w_GetDateFormatW(0, 0, t, u"yyyy-MM-dd", o, 128) == 11 && n_same(o, u"2026-12-01"));
    assert(w_GetTimeFormatW(0, 0, t, u"HH:mm:ss", o, 128) == 9 && n_same(o, u"14:01:02"));
    assert(w_CompareStringW(0, 1, u"xyz", -1, u"XyZ", -1) == 2);
    assert(!w_kOffline() && last_error == 12029 && !w_kDenied() && last_error == 5);
    // Tiny in-memory resource tree with one numeric type, item and language.
    u8 bytes[512] = {};
    a.image = (u64)bytes;
    a.size = sizeof bytes;
    auto set = [&](u32 n, u32 v) { memcpy(bytes + n, &v, 4); };
    set(0, 0x5a4d);
    set(60, 64);
    set(64, 0x4550);
    set(88, 0x20b);
    set(216, 256);
    set(220, 256);
    for (u32 i = 0; i < 3; i++) {
        u32 at = 256 + 24 * i;
        bytes[at + 14] = 1;
        set(at + 16, i == 0 ? 10 : i == 1 ? 15 : 1033);
        set(at + 20, (i < 2 ? 0x80000000u : 0u) + 24 * (i + 1));
    }
    set(328, 400);
    set(332, 4);
    H e = w_FindResourceW(nullptr, (wc *)15, (wc *)10);
    assert(e && w_SizeofResource(nullptr, e) == 4);
    assert(w_LockResource(w_LoadResource(nullptr, e)) == bytes + 400);
    assert(!w_FindResourceW(nullptr, u"NONE", (wc *)10));
    a.size = 200;
    assert(!w_LoadResource(nullptr, e));
    kdrop(&a);
    kdrop(&b);
    puts("PASS plugin isolation, registry roundtrip, environment, synthetic windows, monitor, region, clock, failure "
         "responses, resource lookup/bounds");
}
