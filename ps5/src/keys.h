// A keyboard and a mouse at the PS5 (USB or Bluetooth), for plugins. Keys: the game itself keeps a table of Windows key
// numbers, filled again each frame; it is only read here. Mouse: Sony's own functions, started when a plugin asks for
// the mouse the first time; the game does not use one. There is no pointer on a PS5: this one starts in the middle and
// moves with the mouse.
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
extern "C" int visl_keys(u8 *o) { // 256 bytes, 1 = held; 0: the game has not opened the keyboard
    memset(o, 0, 256);
    const u64 t = S.base + 0xE063108u, w = S.base + 0xE063408u, no = S.base + 0xE063435u;
    if (!readable(t, 512) || !readable(w, 64) || *(volatile u8 *)no) return 0;
    const u32 k = *(volatile u32 *)w;
    if (k > 1) return 0;
    for (int i = 1; i < 255; i++) o[i] = ((volatile u8 *)t)[k * 256 + i] >> 7;
    for (int i = 0; i < 3; i++) o[16 + i] = o[0xA0 + i * 2] | o[0xA1 + i * 2];
    return 1; // Shift, Ctrl and Alt without a side
}
#ifndef VM_PC
extern "C" {
int sceMouseInit();
int sceMouseOpen(int user, int type, int index, const void *how);
int sceMouseRead(int h, void *d, int n);
int sceUserServiceGetInitialUser(int *u);
}
#endif
struct visl_mouse_t {
    float x, y;
    u32 buttons;
    i32 wheel;
};
extern "C" int
visl_mouse(visl_mouse_t *o) { // 1: there is a mouse; buttons 1 left, 2 right, 4 middle; wheel: 120 a step, added up
    struct raw {
        u64 t;
        u8 here, pad[3];
        u32 b;
        i32 x, y, wheel, tilt;
        u64 more;
    };
    static_assert(sizeof(raw) == 0x28);
    static visl_mouse_t m = {.5f, .5f, 0, 0};
    static int h = -1, here;
    static u32 seen;
    static i64 again;
    memset(o, 0, sizeof *o);
#ifdef VM_PC
    (void)h;
    (void)seen;
    (void)again;
    (void)here;
    return 0;
#else
    if (!(S.allow & MAY_MOUSE) || !S.imp[I_sceMouseInit] || !S.imp[I_sceMouseOpen] || !S.imp[I_sceMouseRead] ||
        !S.imp[I_sceUserServiceGetInitialUser])
        return 0;
    if (seen != S.ticks + 1) {
        seen = S.ticks + 1;
        if (h < 0) {
            const i64 t = now_us();
            if (t < again) return 0;
            again = t + 10000000;
            int u = -1;
            const u64 how = 0;
            const int a = sceMouseInit(), b = sceUserServiceGetInitialUser(&u);
            h = b ? -1 : sceMouseOpen(u, 0, 0, &how);
            static bool told;
            if (!told || h >= 0) {
                char s[96];
                snprintf(s, sizeof s, "mouse: start %x, user %x, open %x", a, b, h);
                logz(s);
                told = true;
            }
            if (h < 0) return 0;
        }
        raw d[16];
        memset(d, 0, sizeof d);
        const int n = sceMouseRead(h, d, 16);
        if (n < 0) here = 0;
        for (int i = 0; i < n && i < 16; i++) {
            here = d[i].here;
            if (!here) {
                m.buttons = 0;
                continue;
            }
            m.x += d[i].x / 1920.f;
            m.y += d[i].y / 1080.f;
            m.x = m.x < 0 ? 0 : m.x > 1 ? 1 : m.x;
            m.y = m.y < 0 ? 0 : m.y > 1 ? 1 : m.y;
            m.buttons = d[i].b & 7;
            m.wheel += d[i].wheel * 120;
        }
    }
    if (h < 0 || !here) return 0;
    *o = m;
    return 1;
#endif
}
#pragma clang attribute pop
