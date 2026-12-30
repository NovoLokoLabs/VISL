// VISL: the apps of mods on the game's phone. FruitBasket's host (phone/, hadobedo, GPL-3.0) puts them there; this side
// does for many apps at once what its client.c does for one. No system calls in here: Tel::put sends, test/tel.cpp
// plays the host.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "../phone/runtime/proto.h"
namespace tel {
typedef std::string str;
struct Row {
    int icon = 0;
    str t, sub;
    bool operator==(const Row &o) const {
        return icon == o.icon && t == o.t && sub == o.sub;
    }
};
struct Look {
    str label, icon;
    bool dot = false, lock = false;
    bool operator==(const Look &o) const {
        return label == o.label && icon == o.icon && dot == o.dot && lock == o.lock;
    }
};
struct Event {
    uint32_t id, what, row;
}; // what: 1 a row was pressed, 2 the app is on the phone, 3 it went away
struct Icon {
    int glyph = -1;
    str bc7;
}; // one of the game's own small pictures, or 256 x 256 of our own
struct Page {
    const uint8_t *d = nullptr;
    size_t n = 0, root = 0;
}; // a screen file and where its root name stands
struct App {
    uint32_t id = 0;
    str slug, words, pic;
    Look look;
    std::vector<Row> rows;
    uint32_t token = 0, build = 0;
    bool reg = false, have = false, shown = false, dirty = true;
    uint32_t pics = 0, caps = 0;
    double t_reg = -9, t_ack = 0, t_ping = -9, t_scr = -9, t_pic = -9, t_all = -9, t_img = -9, hold = -9;
    Icon icon;
    str img;
    uint8_t gen = 0;
    int again = 0;
    uint32_t sent_rows = 0;
};
inline uint32_t joaat(const str &s) {
    uint32_t h = 0;
    for (uint8_t c : s) {
        if (c >= 'A' && c <= 'Z') c += 32;
        h += c;
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}
inline str cut(const str &s, size_t max) {
    if (s.size() <= max) return s;
    size_t n = max;
    while (n && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
    return s.substr(0, n);
} // never in the middle of a letter
struct Tel {
    std::function<void(const void *, size_t)> put;
    std::function<void()> rest = [] {};
    std::function<Icon(const App &)> icon;
    std::function<str(const str &)> picture;
    std::function<void(const str &)> say = [](const str &) {};
    Page page[2];
    uint64_t pic_key = 0;
    int glyph = 0; // page[1] is the one with a picture
    std::vector<App> apps;
    std::vector<Event> events;
    uint32_t seed = 1;
    bool up = false;
    int game = 0;
    double t_now = 0, t_up = -9, t_ask = -9;

    static std::vector<str> split(const str &s, char c) {
        std::vector<str> r;
        size_t a = 0;
        for (;;) {
            const size_t b = s.find(c, a);
            r.push_back(s.substr(a, b == str::npos ? b : b - a));
            if (b == str::npos) return r;
            a = b + 1;
        }
    }
    static uint32_t num(const str &s) {
        uint32_t v = 0;
        for (char c : s)
            if (c >= '0' && c <= '9') v = v * 10 + (c - '0');
        return v;
    }
    uint32_t token() {
        seed = seed * 1103515245u + 12345u;
        return seed | 1;
    }
    App *find(uint32_t id) {
        for (auto &a : apps)
            if (a.id == id) return &a;
        return nullptr;
    }
    void hdr(ph_hdr *h, const App &a, int type, size_t n) {
        memset(h, 0, sizeof *h);
        h->type = (uint8_t)type;
        h->ver = PH_VER;
        h->len = (uint16_t)n;
        h->token = a.token;
        strncpy(h->slug, a.slug.c_str(), sizeof h->slug - 1);
    }
    void again(App &a) {
        a.hold = t_now + 3; // a new registration starts as "not on the phone": for the mod that is not a goodbye
        a.token = token();
        a.reg = a.have = false;
        a.pics = 0;
        a.gen = 0;
        a.again = 0;
        a.dirty = true;
        a.sent_rows = 0;
        a.t_reg = a.t_scr = a.t_pic = a.t_all = a.t_img = -9;
    }
    void load(App &a) {
        a.img = a.pic.empty() ? str() : picture(a.pic);
        if (a.img.size() != 65536) {
            a.img.clear();
            if (!a.pic.empty()) say("phone: the picture " + a.pic + " cannot be used");
        }
    }
    // what the scripts want on the phone: "A id slug dot lock icon label words picture" and its "R icon title
    // second-line", fields between tabs
    void set(const str &doc) {
        std::vector<App> want;
        for (const str &l : split(doc, '\n')) {
            auto f = split(l, '\t');
            if (f.size() >= 9 && f[0] == "A" && !f[2].empty() && f[2].size() < 24) {
                App a;
                a.id = num(f[1]);
                a.slug = f[2];
                a.look = {cut(f[6], 47), f[5], f[3] == "1", f[4] == "1"};
                a.words = cut(f[7], PH_TEXTLEN - 1);
                a.pic = f[8];
                want.push_back(a);
            } else if (f.size() >= 4 && f[0] == "R" && !want.empty() && want.back().rows.size() < 24)
                want.back().rows.push_back({(int)num(f[1]), cut(f[2], PH_ROWTEXT - 1), cut(f[3], PH_ROWTEXT - 1)});
        }
        for (size_t i = 0; i < apps.size();) {
            bool keep = false;
            for (auto &w : want) keep |= w.slug == apps[i].slug;
            if (keep) {
                i++;
                continue;
            }
            ph_hdr h;
            hdr(&h, apps[i], PH_BYE, sizeof h);
            put(&h, sizeof h);
            apps.erase(apps.begin() + i);
        }
        for (auto &w : want) {
            App *a = nullptr;
            for (auto &x : apps)
                if (x.slug == w.slug) a = &x;
            if (!a) {
                apps.push_back(w);
                a = &apps.back();
                a->icon = icon(*a);
                load(*a);
                again(*a);
                continue;
            }
            bool face = !(a->look == w.look);
            if (face) a->icon = icon(w);
            a->id = w.id;
            a->look = w.look;
            if (a->words != w.words || !(a->rows == w.rows)) {
                a->words = w.words;
                a->rows = w.rows;
                a->dirty = true;
            }
            if (a->pic != w.pic) {
                const bool had = !a->img.empty();
                a->pic = w.pic;
                load(*a);
                if (had != !a->img.empty())
                    face = true;
                else if (had) {
                    a->gen = a->gen == 255 ? 1 : a->gen + 1;
                    a->again = 3;
                    a->t_img = -9;
                }
            }
            if (face) again(*a); // the host shows the old face until the new one is there
        }
    }
    void send_reg(App &a) {
        const Page &g = page[!a.img.empty()];
        ph_reg m;
        memset(&m, 0, sizeof m);
        hdr(&m.h, a, PH_REG, sizeof m);
        strncpy(m.name, a.look.label.c_str(), sizeof m.name - 1);
        strcpy(m.version, "1.0");
        m.screen_size = (uint32_t)g.n;
        m.npages = 1;
        m.page_size[0] = m.screen_size;
        m.flags = PH_REG_SINGLE | PH_REG_TAGGED;
        if (!a.img.empty()) {
            m.npics = 1;
            m.pic_key[0] = pic_key;
        }
        uint32_t h = 2166136261u ^ joaat(a.slug);
        for (size_t i = 0; i < g.n; i++) h = (h ^ g.d[i]) * 16777619u;
        m.build = h ? h : 1;
        m.glyph = (uint8_t)(a.icon.glyph >= 0 ? a.icon.glyph : glyph);
        if (a.icon.bc7.size() == 65536) {
            m.flags |= PH_REG_ICON;
            m.pad[0] = m.glyph;
            m.npics++;
        }
        for (int i = 0; i < m.npics; i++) {
            m.pic_size[i] = 65536;
            m.pic_w[i] = m.pic_h[i] = 256;
            m.pic_fmt[i] = 0x62;
        }
        put(&m, sizeof m);
    }
    void send_screen(App &a) {
        const Page &g = page[!a.img.empty()];
        str s((const char *)g.d, g.n);
        char r[9];
        snprintf(r, sizeof r, "V%07x", joaat(a.slug) & 0xFFFFFFFu);
        memcpy(&s[g.root], r, 8); // its own root name, or the game shows it the first app's page
        static ph_scr m;
        for (uint32_t o = 0; o < s.size(); o += PH_CHUNK) {
            const uint32_t n = std::min<uint32_t>(PH_CHUNK, (uint32_t)s.size() - o);
            hdr(&m.h, a, PH_SCR, offsetof(ph_scr, data) + n);
            m.off = o;
            m.n = n;
            memcpy(m.data, &s[o], n);
            put(&m, offsetof(ph_scr, data) + n);
            rest();
        }
    }
    void send_pic(App &a, int i, uint8_t gen, const uint8_t *d) {
        static ph_pic m;
        for (uint32_t o = 0; o < 65536; o += PH_CHUNK) {
            hdr(&m.h, a, PH_PIC, sizeof m);
            m.idx = (uint8_t)i;
            m.gen = gen;
            m.flags = m.pad = 0;
            m.off = o;
            m.n = PH_CHUNK;
            memcpy(m.data, d + o, PH_CHUNK);
            put(&m, sizeof m);
            rest();
        }
    }
    void send_values(App &a) {
        const str *t[2] = {&a.look.label, &a.words};
        for (int i = 0; i < 2; i++) {
            ph_text m;
            memset(&m, 0, sizeof m);
            hdr(&m.h, a, PH_TEXT, sizeof m);
            m.i = (uint8_t)i;
            memcpy(m.s, t[i]->data(), t[i]->size());
            put(&m, sizeof m);
        }
        if (!(a.caps & PH_CAP_ROWS)) return;
        for (size_t i = 0; i < a.rows.size(); i++) {
            ph_row m;
            memset(&m, 0, sizeof m);
            hdr(&m.h, a, PH_ROW, sizeof m);
            m.row = (uint8_t)i;
            m.icon = std::min(a.rows[i].icon, 4);
            memcpy(m.text[0], a.rows[i].t.data(), a.rows[i].t.size());
            memcpy(m.text[1], a.rows[i].sub.data(), a.rows[i].sub.size());
            put(&m, sizeof m);
        }
        ph_rows m;
        memset(&m, 0, sizeof m);
        hdr(&m.h, a, PH_ROWS, sizeof m);
        m.count = (uint32_t)a.rows.size();
        m.focus = -1;
        put(&m, sizeof m);
    }
    void tick(double t) {
        t_now = t;
        if (up && t - t_up > 5) {
            up = false;
            say("phone: the host does not answer");
        }
        if ((!up || t - t_up > 1.5) && t - t_ask > 1) {
            t_ask = t;
            App a;
            a.slug = "visl";
            a.token = 7;
            ph_hdr h;
            hdr(&h, a, PH_PING, sizeof h);
            put(&h, sizeof h);
        } // is a host there? it answers with RESET. Also while no app is on the phone, nothing else would ask then
        for (auto &a : apps) {
            if (a.reg && t - a.t_ack > PH_TIMEOUT) again(a);
            if (!a.reg) {
                if (up && t - a.t_reg > 1) {
                    a.t_reg = t;
                    send_reg(a);
                }
                continue;
            }
            if (t - a.t_ping > 1) {
                a.t_ping = t;
                ph_hdr h;
                hdr(&h, a, PH_PING, sizeof h);
                put(&h, sizeof h);
            }
            const int own = !a.img.empty(), face = !a.icon.bc7.empty();
            const uint32_t all = (1u << (own + face)) - 1;
            if (!a.have) {
                if (t - a.t_scr > 2) {
                    a.t_scr = t;
                    send_screen(a);
                }
                continue;
            }
            if ((a.pics & all) != all) {
                if (t - a.t_pic > 2) {
                    a.t_pic = t;
                    if (own && !(a.pics & 1)) send_pic(a, 0, a.gen, (const uint8_t *)a.img.data());
                    if (face && !(a.pics >> own & 1)) send_pic(a, own, 0, (const uint8_t *)a.icon.bc7.data());
                }
            }
            if (a.again && t - a.t_img > 0.4) {
                a.t_img = t;
                a.again--;
                send_pic(a, 0, a.gen, (const uint8_t *)a.img.data());
            } // three times: a lost piece would leave the old one
            if (a.dirty || t - a.t_all > 5) {
                a.dirty = false;
                a.t_all = t;
                send_values(a);
            }
        }
    }
    void take(const void *p, size_t n, double t) {
        ph_hdr h;
        if (n < sizeof h) return;
        memcpy(&h, p, sizeof h);
        if (h.ver != PH_VER) return;
        h.slug[23] = 0;
        if (h.type == PH_RESET || h.type == PH_ACK) {
            if (!up) say("phone: the host is there");
            up = true;
            t_up = t;
        }
        App *a = nullptr;
        for (auto &x : apps)
            if (x.slug == h.slug && x.token == h.token) a = &x;
        if (!a) return;
        if (h.type == PH_RESET) {
            again(*a);
            return;
        }
        if (h.type == PH_ACK && n >= PH_ACK_V5) {
            ph_ack m;
            memset(&m, 0, sizeof m);
            memcpy(&m, p, std::min(n, sizeof m));
            if (!a->reg) {
                a->dirty = true;
                say("phone: " + a->look.label + " is registered");
            }
            if (!(a->caps & PH_CAP_ROWS) && (m.caps & PH_CAP_ROWS)) a->dirty = true;
            a->reg = true;
            a->t_ack = t;
            if (m.have_screen && !a->have) a->dirty = true;
            a->have = m.have_screen;
            a->pics = m.pics;
            a->caps = m.caps;
            game = m.game;
            if (a->shown != (m.shown != 0) && (m.shown || t > a->hold)) {
                a->shown = m.shown != 0;
                events.push_back({a->id, a->shown ? 2u : 3u, 0});
            }
        } else if (h.type == PH_EVENT && n >= sizeof(ph_event)) {
            ph_event m;
            memcpy(&m, p, sizeof m);
            if (m.ev == PH_EV_ROW && m.pad[0] < a->rows.size()) {
                if (!a->look.lock) events.push_back({a->id, 1, m.pad[0]});
            } else if ((m.ev == PH_EV_SHOWN || m.ev == PH_EV_HIDDEN) && a->shown != (m.ev == PH_EV_SHOWN)) {
                a->shown = !a->shown;
                events.push_back({a->id, a->shown ? 2u : 3u, 0});
            }
        }
    }
};
// a face for an app without a picture of its own: sunset colours picked by its name, its first letter (64 x 64 points
// of 4 bits); dot: the red dot, dim: locked
inline std::vector<uint8_t> face(const std::vector<uint8_t> *own, uint32_t ow, uint32_t oh, const uint8_t *letter,
                                 uint32_t pick, bool dot, bool dim) {
    static const uint8_t SKY[6][6] = {{255, 94, 98, 140, 60, 200},  {255, 153, 68, 226, 60, 130},
                                      {40, 200, 200, 60, 90, 220},  {255, 110, 180, 90, 70, 220},
                                      {60, 210, 140, 20, 120, 170}, {250, 190, 70, 235, 80, 90}};
    std::vector<uint8_t> px(256 * 256 * 4);
    const uint8_t *c = SKY[pick % 6];
    const uint32_t side = std::min(ow, oh);
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            float v[4] = {0, 0, 0, 255};
            if (own) { // the middle of the mod's picture
                const float sx = (ow - side) / 2.f + (x + .5f) * side / 256 - .5f,
                            sy = (oh - side) / 2.f + (y + .5f) * side / 256 - .5f;
                const int X = std::max(0, (int)sx), Y = std::max(0, (int)sy);
                const float fx = std::max(0.f, sx - X), fy = std::max(0.f, sy - Y);
                const int box = std::max(1u, side / 256);
                for (int k = 0; k < 4; k++) {
                    float s = 0;
                    if (box > 1) {
                        for (int j = 0; j < box; j++)
                            for (int i = 0; i < box; i++)
                                s += (*own)[((size_t)std::min<int>(oh - 1, Y + j) * ow + std::min<int>(ow - 1, X + i)) *
                                                4 +
                                            k];
                        s /= box * box;
                    } else {
                        auto g = [&](int a, int b) {
                            return (
                                float)(*own)[((size_t)std::min<int>(oh - 1, b) * ow + std::min<int>(ow - 1, a)) * 4 +
                                             k];
                        };
                        s = (g(X, Y) * (1 - fx) + g(X + 1, Y) * fx) * (1 - fy) +
                            (g(X, Y + 1) * (1 - fx) + g(X + 1, Y + 1) * fx) * fy;
                    }
                    v[k] = s;
                }
            } else {
                const float f = y / 255.f;
                for (int k = 0; k < 3; k++) v[k] = c[k] * (1 - f) + c[k + 3] * f;
                if (letter && x >= 48 && x < 208 && y >= 48 && y < 208) {
                    const float sx = (x - 48) * 63 / 159.f, sy = (y - 48) * 63 / 159.f;
                    const int X = (int)sx, Y = (int)sy;
                    const float fx = sx - X, fy = sy - Y;
                    auto g = [&](int a, int b) {
                        a = std::min(a, 63);
                        b = std::min(b, 63);
                        const uint8_t q = letter[(b * 64 + a) / 2];
                        return (float)(a & 1 ? q >> 4 : q & 15) / 15;
                    };
                    const float w = (g(X, Y) * (1 - fx) + g(X + 1, Y) * fx) * (1 - fy) +
                                    (g(X, Y + 1) * (1 - fx) + g(X + 1, Y + 1) * fx) * fy;
                    for (int k = 0; k < 3; k++) v[k] += (255 - v[k]) * w;
                }
            }
            const float R = 56, dx = std::max({R - x - .5f, x + .5f - (256 - R), 0.f}),
                        dy = std::max({R - y - .5f, y + .5f - (256 - R), 0.f}), d = __builtin_sqrtf(dx * dx + dy * dy);
            v[3] *= std::min(1.f, std::max(0.f, R - d + .5f));
            if (dim)
                for (int k = 0; k < 3; k++) v[k] *= .35f;
            if (dot) {
                const float ex = x - 212.f, ey = y - 44.f, e = __builtin_sqrtf(ex * ex + ey * ey),
                            w = std::min(1.f, std::max(0.f, 34 - e)), z = std::min(1.f, std::max(0.f, 40 - e));
                static const float RED[3] = {255, 59, 48};
                for (int k = 0; k < 3; k++) v[k] = v[k] * (1 - z) + 255 * z, v[k] = v[k] * (1 - w) + RED[k] * w;
                v[3] = std::max(v[3], 255 * z);
            }
            for (int k = 0; k < 4; k++) px[(y * 256 + x) * 4 + k] = (uint8_t)std::min(255.f, std::max(0.f, v[k] + .5f));
        }
    return px;
}
} // namespace tel
