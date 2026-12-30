// the phone apps of mods, the PS5 side of tel.hpp: starts the host, talks to it over UDP, finds the pictures
#pragma once
#include "tel.hpp"
#include "picture.hpp"
extern "C" {
extern const uint8_t phone_elf[], phone_elf_end[], phone_scr[], phone_scr_end[], phone_plain[], phone_plain_end[],
    phone_abc[];
}
#include "../build/phone/names.h"
static tel::Tel g_tel;
static pthread_mutex_t g_tel_lock = PTHREAD_MUTEX_INITIALIZER;
static std::vector<tel::Event> g_tel_ev;
static volatile int g_phone_on, g_phone_want, g_phone_game, g_phone_late;
static std::string phone_file(const std::string &ref) { // "Mod|picture.png" -> the file, never outside the mod
    const size_t b = ref.find('|');
    if (b == std::string::npos || !b || ref.find("..") != std::string::npos || ref.find('/') < b || !ends(ref, ".png"))
        return "";
    const std::string d = g_dir + "/mods/" + ref.substr(0, b) + "/";
    std::string t;
    if (!read_file(d + ref.substr(b + 1), t, 8 << 20) && !read_file(d + "scripts/" + ref.substr(b + 1), t, 8 << 20))
        return "";
    return t;
}
static tel::Icon phone_icon(const tel::App &a) {
    tel::Icon r;
    const std::string &k = a.look.icon;
    if (!a.look.dot && !a.look.lock)
        for (int i = 0; i < PHONE_KEYS; i++)
            if (k == PHONE_KEY[i]) {
                r.glyph = i;
                return r;
            }
    std::vector<uint8_t> px;
    uint32_t w = 0, h = 0;
    bool own = false;
    const std::string f = phone_file(k);
    if (!f.empty()) {
        if (const char *e = pic::png(f, w, h, px))
            logf("phone: the icon %s: %s", k.c_str(), e);
        else
            own = true;
    }
    char c = 0;
    for (char x : a.look.label)
        if (isalnum((unsigned char)x)) {
            c = (char)toupper((unsigned char)x);
            break;
        }
    const uint8_t *abc = c >= 'A' && c <= 'Z'   ? phone_abc + (c - 'A') * 2048
                         : c >= '0' && c <= '9' ? phone_abc + (26 + c - '0') * 2048
                                                : nullptr;
    r.bc7 =
        make_picture(tel::face(own ? &px : nullptr, w, h, abc, tel::joaat(a.slug), a.look.dot, a.look.lock), 256, 256)
            .data;
    return r;
}
static std::string phone_picture_of(const std::string &ref) {
    std::vector<uint8_t> px;
    uint32_t w, h;
    const std::string f = phone_file(ref);
    if (f.empty() || pic::png(f, w, h, px)) return "";
    const uint32_t side = std::max(w, h);
    std::vector<uint8_t> sq((size_t)side * side * 4); // the whole picture, see-through around it
    for (uint32_t y = 0; y < h; y++)
        memcpy(&sq[((size_t)(y + (side - h) / 2) * side + (side - w) / 2) * 4], &px[(size_t)y * w * 4], (size_t)w * 4);
    std::vector<uint8_t> o(256 * 256 * 4);
    for (uint32_t y = 0; y < 256; y++)
        for (uint32_t x = 0; x < 256; x++) {
            const uint32_t x0 = x * side / 256, x1 = std::max(x0 + 1, (x + 1) * side / 256), y0 = y * side / 256,
                           y1 = std::max(y0 + 1, (y + 1) * side / 256);
            uint32_t s[4] = {}, n = 0;
            for (uint32_t j = y0; j < y1; j++)
                for (uint32_t i = x0; i < x1; i++, n++)
                    for (int k = 0; k < 4; k++) s[k] += sq[((size_t)j * side + i) * 4 + k];
            for (int k = 0; k < 4; k++) o[(y * 256 + x) * 4 + k] = (uint8_t)(s[k] / n);
        }
    return make_picture(o, 256, 256).data;
}
static void phone_doc(const std::string &t) {
    pthread_mutex_lock(&g_tel_lock);
    g_tel.set(t);
    if (t.empty()) g_tel_ev.clear();
    pthread_mutex_unlock(&g_tel_lock);
}
static void phone_events() { // to the scripts; every 100 ms, so taken together
    static pid_t seen = 0;
    if (seen != g_pid) {
        static const uint8_t K[2][8] = {{0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x20, 0x4c},
                                        {0x53, 0x48, 0x83, 0xec, 0x18, 0x4c, 0x8b, 0x3d}};
        const uint32_t f[2] = {at(0x6B5D2E0u), at(0x6D604F0u)};
        uint32_t w = 0;
        for (int i = 0; i < 2; i++) {
            uint8_t c[8];
            if (f[i] && rd(f[i] + 8, c, 8) && !memcmp(c, K[i], 8)) w |= 1u << i;
        }
        seen = g_pid;
        wr(SH(tel_past), &w, 4);
        logf("phone: our calls go around the host's hooks (%u)", w);
    }
    static int said = -1;
    const uint32_t on = g_phone_on;
    if (u32_of(SH(tel_state)) != on) wr(SH(tel_state), &on, 4);
    if (said != (int)on) {
        said = on;
        logf("phone: apps of mods are %s", on             ? "on the phone"
                                           : g_phone_late ? "beside the phone until the game is started again"
                                                          : "beside the phone");
    }
    pthread_mutex_lock(&g_tel_lock);
    uint32_t w = u32_of(SH(tel_w));
    const uint32_t r = u32_of(SH(tel_r));
    size_t n = 0;
    for (; n < g_tel_ev.size() && w - r < 32; n++, w++) {
        const uint32_t e[4] = {g_tel_ev[n].id, g_tel_ev[n].what, g_tel_ev[n].row, 0};
        wr(SH(tel_ev) + (w % 32) * 16, e, 16);
    }
    if (n) {
        wr(SH(tel_w), &w, 4);
        g_tel_ev.erase(g_tel_ev.begin(), g_tel_ev.begin() + n);
    }
    pthread_mutex_unlock(&g_tel_lock);
}
static void phone_wish() { // the host has to be there before the game starts: it changes the phone's screens while the
                           // game loads them
    static int64_t at;
    if (now_ms() < at) return;
    at = now_ms() + 3000;
    bool y = false;
    std::string t;
    for (auto &m : scan_mods())
        if (m.on)
            for (auto &f : m.files)
                if (!y && read_file(f.path, t))
                    for (const char *k : {"gameui.phone", "VISE::_PHONE", "VISE::_SMS", "VISE::_SOCIAL"})
                        y |= t.find(k) != std::string::npos;
    g_phone_want = y;
}
static void *phone_thread(void *) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in me{}, to{};
    me.sin_family = to.sin_family = AF_INET;
    me.sin_addr.s_addr = to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    to.sin_port = htons(PH_PORT);
    if (s < 0 || bind(s, (sockaddr *)&me, sizeof me)) return 0;
    g_tel.put = [&](const void *p, size_t n) { sendto(s, p, n, 0, (sockaddr *)&to, sizeof to); };
    g_tel.rest = [] { usleep(1200); };
    g_tel.icon = phone_icon;
    g_tel.picture = phone_picture_of;
    g_tel.say = [](const std::string &t) { logf("%s", t.c_str()); };
    g_tel.page[1] = {phone_scr, (size_t)(phone_scr_end - phone_scr), PHONE_ROOT};
    g_tel.page[0] = {phone_plain, (size_t)(phone_plain_end - phone_plain), PHONE_ROOT_PLAIN};
    g_tel.pic_key = PHONE_PIC;
    g_tel.glyph = PHONE_GLYPH;
    g_tel.seed = (uint32_t)now_ms();
    int tries = 0;
    double t0 = -1, next = 0;
    for (;;) {
        if (!g_phone_want) {
            sleep(1);
            continue;
        }
        const double t = now_ms() / 1000.0;
        if (t0 < 0) t0 = t, next = t + 2.5;
        pthread_mutex_lock(&g_tel_lock);
        uint8_t b[2048];
        ssize_t n;
        while ((n = recv(s, b, sizeof b, MSG_DONTWAIT)) > 0) g_tel.take(b, (size_t)n, t);
        g_tel.tick(t);
        g_tel_ev.insert(g_tel_ev.end(), g_tel.events.begin(), g_tel.events.end());
        g_tel.events.clear();
        const bool up = g_tel.up;
        pthread_mutex_unlock(&g_tel_lock);
        if (!up && t > next && tries < 4) {
            tries++;
            next = t + 20;
            if (g_phone_game) g_phone_late = 1;
            logf("phone: starting the host%s", g_phone_game ? ", but the game is already open" : "");
            if (!start_elf(phone_elf, phone_elf_end - phone_elf)) logf("phone: the payload loader does not answer");
        }
        if (!g_phone_game) g_phone_late = 0;
        g_phone_on = up && !g_phone_late;
        usleep(up ? 15000 : 100000);
    }
}
