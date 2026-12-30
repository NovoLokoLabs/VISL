// VISL's places in the game. The version VISL was built with: the numbers as they are. Another one: found once by
// payload/finder.hpp, kept in a file. What is not found for sure is switched off by itself; without the few that
// everything needs, VISL does not go into the game. Plain C++: test/book.cpp runs it too.
#pragma once
#include <functional>
#include <map>
#include <set>
#include <string>
#include "finder.hpp"
namespace book {
typedef std::string str;
typedef std::vector<uint8_t> vec;
#define BOOK_FAR 0x0ffffff1u // instead of a command that is not there: no command has this number
static const uint32_t MUST[] = {0x1000,    0x1050,    0x3A4CA0,  0x6CCC70,  0x8962F0,  0x28D14D0, 0xE6B6F10,
                                0xE6B6FE8, 0xE799500, 0xE799610, 0xE799614, 0xE7911A8, 0xD797178, 0xF8ECA0,
                                0xE7C5210, 0xE7C5280, 0xA96CC40, 0xC342E20, 0xC342EE0};
struct Group {
    const char *what;
    std::vector<uint32_t> p;
};
// things the core does for the payload, not for one script function
static const std::vector<Group> GROUPS = {
    {"own pictures", {0x1BCBCD0, 0xE3BEC40}},
    {"own textures",
     {0x8E0800, 0x695730, 0x17AC2F0, 0x219A830, 0x2917FA0, 0x3817A40, 0x84E06A0, 0xE376BE8, 0xE376BF0, 0xE376C00,
      0xE556EA8, 0xE556F48, 0xE556F4C, 0xE556F70, 0xE55D398}},
    {"own pixels", {0x8E0800, 0x219A830, 0xE376BF0, 0xE376C00}},
    {"own models",
     {0x135C480, 0x8ADCB80, 0x66F0E80, 0x83FF820, 0x219A830, 0xA2901B8, 0xA3DCE90, 0xDF607B0, 0xDF607D0, 0xE555D70,
      0xE758090, 0xE792598, 0xE6B73C0}},
    {"own animations", {0xE6B7988, 0xE6C49D0, 0xE6BDD10}},
    {"replaced files", {0x5D0100, 0x1C9D9E0, 0xA2901B8, 0x83FF820, 0xDF5FF54, 0xDF5FF58, 0xDF5FF60}},
    {"poses", {0x51A870, 0x51C810, 0x84A0180, 0xE67C9B8}},
    {"clothes that follow poses", {0x894FB40, 0x51C810, 0x84A0180}},
    {"own names", {0x1F6B340, 0xA3B7D20, 0x8BCDBE0, 0xE76B330}},
    {"control of who appears",
     {0x6C3A540, 0x6C59CB0, 0x6C18150, 0x6D98BF0, 0x6CD0CD0, 0x6CD1E10, 0x6CD2250, 0x6CD29B0}},
    {"windows in a crash", {0x177B520, 0x1770C50, 0x4050690, 0x174910, 0x11450, 0x1774AD0}},
    {"rows in the Settings menu",
     {0x52BF075, 0x52BF07D, 0x52C0010, 0xA291370, 0x1A1C230, 0xE799360, 0xE79935C, 0xE799380, 0xE799384, 0xE799350,
      0xE556850, 0xE799358, 0xE5606C8, 0xE5606D8, 0xE560718, 0xE75A7F0, 0xE75A800, 0xE7C4668, 0xE79938C}},
    {"how far metal bends", {0x2272120, 0x2272126}},
    {"rows in the pause menu",
     {0x843C220, 0x843C226, 0x393ED22, 0x52771B0, 0x51C47F0, 0xDC90BE0, 0xA2C6370, 0x6D523D0}},
    {"rows in the map's list", {0x2FAEFC1, 0x6D575FB, 0x52502EA, 0x8C2BDDD, 0xF842B0,  0x6D56760, 0x6D56766, 0x528D900,
                                0x528D906, 0x8C2B6B0, 0x8C2B220, 0x6BFB910, 0x6D604F0, 0x6D617C0, 0xF869C0,  0xF9A650,
                                0xC31F960, 0xC31F968, 0xAFAEF78, 0xE769488, 0xE7C5210, 0xE7C5280, 0xE7C5290}},
    {"through the windscreen", {0x5D6766E, 0x5D6AE2C, 0x7CB4AA0, 0x174910, 0x1A393A0}},
    {"pictures of mods in the game", {0x2402F82, 0x2402FB8, 0x3262162, 0x32621AF, 0x3368C90, 0x3368C96, 0x8D8E00}},
    {"radio stations", {0x6D9CD9, 0x6D9CE0, 0xDCEC6C0}},
    {"data in story saves",
     {0x8407CDE, 0x8408661, 0x8408E67, 0x84090ED, 0x8F66B80, 0x84086D0, 0x8408910, 0x84047F0, 0xE061668, 0xE061A10}},
    {"the game's own letters", {0x1000, 0x1050, 0x2844E50, 0x1CC1F90, 0x1C98210, 0xE758090, 0xE0660D0}},
    {"store shelves", {0x6C9F050, 0x6C9E180, 0x6CA17B0, 0x6C9F650, 0x6CC55D0}},
    {"items of mods in shops",
     {0x6BF71A0, 0x6BF71A6, 0x6BB8EB0, 0x6BB8EB6, 0x6BB0B90, 0x6BB0B96, 0x6D56220, 0x6D56226,
      0x6D56420, 0x6D56426, 0x6D56520, 0x6D56526, 0x6BE23E0, 0x6BE23E6, 0x6BDF9D0, 0x6BDF9D6,
      0x56CBAF0, 0x56C7E12, 0x56C7E18, 0x56C7FA1, 0x56C8869, 0x56C886F, 0x56C8CCC, 0x56CBAF6}},
    {"gun shop lists", {0x6BF4AE0, 0x6BF1220, 0xC31DA20}},
    {"rows on the phone's screens", {0x6D604F0, 0x6D604F6, 0xE7C5210, 0xE7C5280}},
    {"the keyboard at the PS5", {0xE063108, 0xE063408, 0xE063435}},
    {"the game's saves held back",
     {0x6BD1950, 0x6BD1956, 0x6CC5EF0, 0x6CC5EF6, 0xC042F20, 0xC042F68, 0xC042F88, 0xC05C158}},
    {"Save in the pause menu held back", {0x51D0CA0, 0x51D0CA6}},
    {"search for cars",
     {0x6D97290, 0x6DAB360, 0x6DB7F30, 0x6DC1680, 0x6DC23A0, 0x6AF16B0, 0x6AF2040, 0x6D36C40, 0x6D993B0, 0x6DA3FA0,
      0x6DA41E0, 0x6DB1C30, 0x6DB8A60, 0x6DC3A20, 0x6DC8820, 0x6DC8980, 0x6AEC770, 0x6AEE3C0, 0x6AEF050, 0x6AF1830}},
};
static inline uint32_t u32(const void *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
typedef std::function<bool(uint32_t, void *, size_t)> Read; // place in the game, where to, how many bytes
struct Extra {
    const uint8_t *d;
    size_t n;
}; // the marks a native mod brings along
struct Book {
    bool known = true;
    std::map<uint32_t, uint32_t> at_;
    vec nat;
    uint32_t nat_miss = 0, code_end = 0x8F692DC, pad_end = 0x8F6C000, start = 0xE7C5580, lost = 0;
    std::set<str> off;
    std::function<void(const str &)> say = [](const str &) {};
    uint32_t at(uint32_t v) const {
        if (known) return v;
        auto f = at_.find(v);
        return f == at_.end() ? 0 : f->second;
    }
    bool has(const char *what) const {
        return !off.count(what);
    }
    // the code we know? 512 spots; other payloads change a few bytes here and there, another version moves everything
    // behind a point. Parts of the game that are not in memory yet say nothing: 1 known, 0 another version, -1 too
    // little to see, ask again
    static int same(const Read &rd, const uint8_t *want, int enough = 400) {
        int seen = 0, bad = 0, row = 0;
        for (uint32_t i = 0; i < 512; i++) {
            uint8_t b[32], any = 0;
            if (!rd(i * 0x47A00u + 0x2000, b, 32)) continue;
            uint32_t h = 0x811C9DC5u;
            for (uint8_t c : b) h = (h ^ c) * 0x01000193u, any |= c;
            const bool ok = (uint16_t)(h ^ h >> 16) == (uint16_t)(want[i * 2] | want[i * 2 + 1] << 8);
            if (!any && !ok) continue;
            seen++;
            if (ok) {
                row = 0;
                continue;
            }
            bad++;
            if (++row >= 8) return 0;
        }
        return seen < enough ? -1 : bad <= 12;
    }
    static uint64_t mark_of(const Read &rd) {
        uint64_t h = 0xcbf29ce484222325ull;
        for (uint32_t i = 0; i < 64; i++) {
            uint8_t b[16] = {};
            rd(i * 0x23D000u + 0x3000, b, 16);
            for (uint8_t c : b) h = (h ^ c) * 0x100000001b3ull;
        }
        return h;
    }
    // -> false: VISL must stay out of this game. keep: what an earlier search left, or empty; filled for the next time
    bool look(const Read &rd, uint32_t vm_rva, const uint8_t *kn, const uint8_t *pr, size_t prn, const uint8_t *na,
              size_t nan, const std::vector<Extra> &extra, str &keep, bool is_known) {
        at_.clear();
        off.clear();
        nat.assign(na, na + nan);
        nat_miss = lost = 0;
        code_end = 0x8F692DC;
        pad_end = 0x8F6C000;
        start = 0xE7C5580;
        if ((known = is_known)) return true;
        (void)kn;
        const uint64_t me = mark_of(rd);
        uint64_t sum = prn;
        for (auto &x : extra)
            for (size_t i = 0; i < x.n; i++) sum = (sum ^ x.d[i]) * 0x100000001b3ull;
        for (size_t i = 0; i < prn; i++) sum = (sum ^ pr[i]) * 0x100000001b3ull;
        std::vector<uint32_t> cmd;
        if (!load(keep, me, sum, cmd)) {
            say("another game version: looking for the places VISL needs");
            std::vector<finder::Finder> F(1 + extra.size());
            if (!F[0].open(pr, prn)) return false;
            F[0].commands(na, nan);
            for (size_t i = 0; i < extra.size(); i++)
                if (!F[i + 1].open(extra[i].d, extra[i].n)) return false;
            const size_t P = 1 << 20, L = 0x8000, A = 0x400;
            vec buf(L + P + A);
            size_t have = 0;
            int gap = 0; // have: bytes in front that are still good
            for (uint32_t o = 0; o < 0xC000000; o += P) {
                size_t n = 0;
                bool some = false;
                for (; n < P + A; n += 0x400)
                    if (rd(o + (uint32_t)n, &buf[have + n], 0x400))
                        some = true;
                    else
                        memset(&buf[have + n], 0, 0x400);
                gap = some ? 0 : gap + 1;
                if (gap > 32) break; // a page that is not there is a gap, not the end
                for (auto &f : F) f.scan(buf.data(), have + n, o - (uint32_t)have, have, have + std::min(n, P));
                memmove(&buf[0], &buf[have + P - L], L);
                have = L;
            }
            F[0].finish();
            for (auto &f : F)
                for (uint32_t i = 0; i < f.places; i++) {
                    uint32_t v = f.find(i);
                    for (size_t k = 0; !v && k < F[0].was.size(); k++)
                        if (F[0].was[k] == f.place[i])
                            v = F[0].command((uint32_t)k);
                        else if (F[0].was[k] + 6 == f.place[i] && F[0].command((uint32_t)k))
                            v = F[0].command((uint32_t)k) + 6;
                    if (v) at_[f.place[i]] = v;
                }
            for (size_t i = 0; i < F[0].was.size(); i++) cmd.push_back(F[0].command((uint32_t)i));
            keep = save(me, sum, cmd);
        }
        std::map<uint32_t, uint32_t> to;
        {
            size_t k = 0;
            for (size_t i = 0; i < nan / 12; i++) {
                const uint32_t r = u32(na + i * 12 + 8);
                if (!(r >> 31)) to[r] = cmd[k++];
            }
        } // the table of commands with the new places; what was not found is left out
        nat.clear();
        for (size_t i = 0; i < nan / 12; i++) {
            const uint32_t r = u32(na + i * 12 + 8), n = to[r & 0x7fffffffu];
            if (!n) {
                nat_miss += !(r >> 31);
                continue;
            }
            const uint32_t w = n | (r & 0x80000000u);
            const size_t z = nat.size();
            nat.resize(z + 12);
            memcpy(&nat[z], na + i * 12, 8);
            memcpy(&nat[z + 8], &w, 4);
        }
        for (uint32_t m : MUST)
            if (!at(m)) {
                char b[80];
                snprintf(b, sizeof b, "not found, but needed: %x", m);
                say(b);
                return false;
            }
        if (!edges(rd, vm_rva)) return false;
        for (auto &g : GROUPS)
            for (uint32_t p : g.p)
                if (!at(p)) {
                    off.insert(g.what);
                    break;
                }
        {
            const uint32_t *q = (const uint32_t *)(pr + 16);
            for (uint32_t i = 0; i < u32(pr + 4); i++) lost += !at(q[i]);
        }
        return true;
    }
    // where the code ends, the room behind it, and 40 free bytes behind the data
    bool edges(const Read &rd, uint32_t vm_rva) {
        uint32_t top = 0;
        for (auto &x : at_)
            if (x.first < 0x8F692DC) top = std::max(top, x.second);
        for (size_t i = 0; i + 12 <= nat.size(); i += 12) top = std::max(top, u32(&nat[i + 8]) & 0x7fffffffu);
        code_end = pad_end = 0;
        for (uint32_t e = (top + 0x4000) & ~0x3fffu; e < top + 0x2000000 && !code_end; e += 0x4000) {
            uint8_t b[0x400];
            if (!rd(e - 0x400, b, 0x400)) break;
            int z = 0;
            while (z < 0x400 && !b[0x3ff - z]) z++;
            if (z == 0x400) {
                uint32_t s = e - 0x400;
                while (s > e - 0x4000 && rd(s - 0x40, b, 0x40)) {
                    int k = 0;
                    while (k < 0x40 && !b[0x3f - k]) k++;
                    s -= k;
                    if (k < 0x40) break;
                }
                code_end = (s + 15) & ~15u;
                pad_end = e;
            }
        }
        if (!code_end) {
            say("no room behind the game's code");
            return false;
        }
        uint32_t p = at(0xE7C5280) & ~0x3fffu;
        uint8_t b[64];
        while (p + 0x4000 < vm_rva && rd(p + 0x4000, b, 1)) p += 0x4000;
        if (p + 0x4000 > vm_rva) {
            say("this game is too big for VISL's place behind it");
            return false;
        }
        start = p + 0x4000 - 64;
        if (!rd(start, b, 64)) return false;
        for (uint8_t c : b)
            if (c) {
                say("no room behind the game's data");
                return false;
            }
        return true;
    }
    uint32_t edge(uint32_t v) const {
        if (known) return v;
        return v == 0x8F69000                     ? code_end & ~0xfffu
               : v == 0x8F692DC || v == 0x8F692E0 ? code_end
               : v == 0x8F6C000                   ? pad_end
               : v == 0xE7C5580                   ? start
               : v == 0xA3F0000                   ? at(0xA96CC40) & ~0xfffu
                                                  : 0;
    }
    // a program with rows { u32 spot, u32 place }: gone/zero = what to use for code/data that is not there
    void patch(uint8_t *img, size_t n, const uint32_t *rows, uint32_t cnt, uint32_t gone, uint32_t zero) const {
        if (known) return;
        for (uint32_t i = 0; i < cnt; i++) {
            const uint32_t s = rows[i * 2], v = rows[i * 2 + 1];
            if (s + 4ull > n) continue;
            uint32_t to = at(v);
            if (!to) to = edge(v);
            if (!to && v == 0x26AA6C0) continue;
            if (!to && command(v)) to = BOOK_FAR;
            if (!to) to = v < 0x8F692DC ? gone : zero;
            const uint32_t w = u32(img + s) + (to - v);
            memcpy(img + s, &w, 4);
        }
    }
    bool command(uint32_t v) const {
        if (off.count("search for cars"))
            for (uint32_t p : GROUPS.back().p)
                if (p == v) return true;
        return v == 0x6B7F5F0 || v == 0x6B84B30 || v == 0x6B5C1A0;
    }
    // the places in VISL's own scripts
    str text(const str &s, int *cnt = nullptr) const {
        if (known) return s;
        str o;
        o.reserve(s.size() + 64);
        size_t a = 0;
        for (size_t i; (i = s.find("0x", a)) != str::npos;) {
            size_t e = i + 2;
            uint64_t v = 0;
            while (e < s.size() && isxdigit((unsigned char)s[e]) && e - i < 19) {
                const char c = s[e++];
                v = v << 4 | (uint64_t)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
            }
            o.append(s, a, i - a);
            const bool part = i && (isalnum((unsigned char)s[i - 1]) || s[i - 1] == '_');
            if (!part && e - i >= 8 && v < 0xEB00000 && places.count((uint32_t)v)) {
                char b[24];
                const uint32_t n = at((uint32_t)v);
                if (n)
                    snprintf(b, sizeof b, "0x%X", n);
                else
                    strcpy(b, "0x7F0000000000");
                o += b;
                if (cnt) ++*cnt;
            } else
                o.append(s, i, e - i);
            a = e;
        }
        o.append(s, a, str::npos);
        return o;
    }
    std::set<uint32_t> places; // set by open()
    void open(const uint8_t *pr) {
        const uint32_t *q = (const uint32_t *)(pr + 16);
        places.clear();
        for (uint32_t i = 0; i < u32(pr + 4); i++) places.insert(q[i]);
    }
    str save(uint64_t me, uint64_t sum, const std::vector<uint32_t> &cmd) const {
        str r;
        auto put = [&](const void *p, size_t n) { r.append((const char *)p, n); };
        const uint32_t h[4] = {0x314B4F42u, (uint32_t)at_.size(), (uint32_t)cmd.size(), 0};
        put(h, 16);
        put(&me, 8);
        put(&sum, 8);
        for (auto &x : at_) {
            put(&x.first, 4);
            put(&x.second, 4);
        }
        put(cmd.data(), cmd.size() * 4);
        uint32_t c = 0x811C9DC5u;
        for (uint8_t b : r) c = (c ^ b) * 0x01000193u;
        put(&c, 4);
        return r;
    }
    bool load(const str &k, uint64_t me, uint64_t sum, std::vector<uint32_t> &cmd) {
        if (k.size() < 36 || u32(k.data()) != 0x314B4F42u) return false;
        const uint32_t a = u32(k.data() + 4), c = u32(k.data() + 8);
        if (a > 100000 || c > 100000 || k.size() != 36 + (size_t)a * 8 + (size_t)c * 4 ||
            memcmp(k.data() + 16, &me, 8) || memcmp(k.data() + 24, &sum, 8))
            return false;
        uint32_t h = 0x811C9DC5u;
        for (size_t i = 0; i + 4 < k.size(); i++) h = (h ^ (uint8_t)k[i]) * 0x01000193u;
        if (h != u32(&k[k.size() - 4])) return false; // a half-written file is searched again
        for (uint32_t i = 0; i < a; i++) at_[u32(&k[32 + i * 8])] = u32(&k[36 + i * 8]);
        cmd.resize(c);
        memcpy(cmd.data(), &k[32 + (size_t)a * 8], (size_t)c * 4);
        return true;
    }
};
// sites.bin (tools/sites.py): { n spots, n rows, n needed, where l_gone is } | spots { spot, place } | rows { place,
// pointer of the script function that needs it } | needed
struct Sites {
    const uint32_t *spot, *row;
    uint32_t spots, rows, gone;
};
static inline Sites sites(const uint8_t *d) {
    const uint32_t *h = (const uint32_t *)d;
    return {h + 4, h + 4 + h[0] * 2, h[0], h[1], h[3]};
}
// script functions whose places are missing say so instead of running. Before the addresses in the image are moved
static inline int close(const Book &b, uint8_t *img, size_t n, const Sites &s) {
    if (b.known) return 0;
    std::set<uint32_t> done;
    for (uint32_t i = 0; i < s.rows; i++) {
        const uint32_t p = s.row[i * 2], r = s.row[i * 2 + 1];
        if (b.at(p) || b.edge(p) || r + 8ull > n || !done.insert(r).second) continue;
        const uint64_t g = s.gone;
        memcpy(img + r, &g, 8);
    }
    return (int)done.size();
}
} // namespace book
