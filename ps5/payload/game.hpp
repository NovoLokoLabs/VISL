// A mod that looks for the PC game: it gets the few small pieces it looks at, at the places where it looks
// (fixes/<Mod>.game), nothing else is there. Plain C++, the PC test uses the same code.
//   image SIZE STAMP          size and time stamp of the PC game the mod was made for, in hex
//   natives_fnv1a HEX         optional 32-bit FNV-1a checksum of the original command file
//   natives FILE              the mod's own list of game commands (id, id, place, given, back): every place becomes a
//   door to the same command of this game put PLACE HEX             bytes, ? = 0, >PLACE = the four bytes of a call or
//   jump (or of data) to that place take PLACE HERE N         the same, only once at the start (a table that never
//   changes), up to 65536 bytes art PLACE HEX             the mod's own function (out, bytes, length) that reads every
//   picture packed into it, and its first 14 or more bytes (whole instructions, none that depend on the place) hook
//   PLACE HERE HEX = HEX  a function the mod may hook, and the same one here (@ID = a game command): its first bytes
//   (16 or more, whole instructions, none that depend on the place) = bytes that undo them only PLACE ARG VALUE the mod
//   hears only of calls whose argument ARG (1-4) points to VALUE flat PLACE N              the mod's function takes N
//   numbers and gives one, here it is part of the game command hook PLACE pin HEX = HEX   not hooked but called: the PC
//   game's function that holds a task of a script; unpin: the one that lets it go script PLACE STEP HEX     the mod
//   makes things in the script that runs: PLACE gets what it reads to find that script; STEP is its own function (base)
//   that makes the next thing, and its first 8 or more bytes words PLACE               the mod gives the game texts as
//   small objects of its own, made as on the PC ("what is the text" is function 3 of their table); here the game asks
//   function 8: their table is found in the mod and one for this game lies at PLACE (256 bytes) same PLACE HERE N N
//   bytes that always hold what this game has at HERE (hex, both without the base)
#pragma once
#include "../win/asi.h"
#include <map>
#include <string>
#include <vector>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <functional>
#include <array>
#ifndef GAME_BASE
#define GAME_BASE 0x400000ull /* where this game runs */
#endif
namespace game {
inline std::function<uint64_t(uint64_t, bool)> &find() {
    static std::function<uint64_t(uint64_t, bool)> f;
    return f;
} // where a function of this game is: a place (as in 1.002) or a game command (true); 0 = not here
struct Hook {
    uint32_t place;
    uint64_t to;
    bool native;
    std::string code, undo;
    uint32_t flat = 0, arg = 0, want = 0;
};
struct Image {
    uint32_t size = 0, stamp = 0;
    uint32_t art = 0, screen = 0;
    std::vector<std::pair<uint32_t, std::array<std::string, 2>>> set;
    std::string natives, err, art_code;
    uint32_t table_check = 0;
    std::map<uint32_t, std::string> put, page;
    std::vector<asi_same> same;
    std::vector<Hook> hook;
    uint32_t script = 0, step = 0, words = 0;
    std::string step_code;
    int moved = 0;
}; // page: 4 KB pieces by place
inline bool read(const std::string &t, Image &g) {
    size_t a = 0;
    int no = 0;
    auto bad = [&](const char *w) {
        g.err = "line " + std::to_string(no) + ": " + w;
        return false;
    };
    while (a < t.size()) {
        size_t e = t.find('\n', a);
        if (e == std::string::npos) e = t.size();
        std::string l = t.substr(a, e - a);
        a = e + 1;
        no++;
        if (const size_t c = l.find('#'); c != std::string::npos) l.resize(c);
        std::vector<std::string> w;
        for (size_t i = 0; i < l.size();) {
            while (i < l.size() && isspace((unsigned char)l[i])) i++;
            const size_t s = i;
            while (i < l.size() && !isspace((unsigned char)l[i])) i++;
            if (i > s) w.push_back(l.substr(s, i - s));
        }
        if (w.empty()) continue;
        auto hex = [](const std::string &s) { return (uint32_t)strtoul(s.c_str(), 0, 16); };
        if (w[0] == "image" && w.size() == 3) {
            g.size = hex(w[1]);
            g.stamp = hex(w[2]);
        } else if (w[0] == "natives" && w.size() == 2)
            g.natives = w[1];
        else if (w[0] == "natives_fnv1a" && w.size() == 2) {
            if (w[1].size() != 8 || w[1].find_first_not_of("0123456789abcdefABCDEF") != std::string::npos ||
                !(g.table_check = hex(w[1]))) return bad("expected a nonzero 8-digit table checksum");
        } else if (w[0] == "put" && w.size() > 2) {
            std::string b;
            for (size_t i = 2; i < w.size(); i++) {
                if (w[i][0] == '>') {
                    const uint32_t to = hex(w[i].substr(1)) - (hex(w[1]) + (uint32_t)b.size() + 4);
                    b.append((const char *)&to, 4);
                    continue;
                }
                if (w[i][0] != '?' && w[i].size() != 2) return bad("two hex digits a byte");
                b += w[i][0] == '?' ? '\0' : (char)hex(w[i]);
            }
            g.put[hex(w[1])] = b;
        } else if (w[0] == "words" && w.size() == 2) {
            g.words = hex(w[1]);
            if (g.words < GAME_FREE || g.words & 15 || g.words + 256 > g.size) return bad("a free place in the game");
            g.put[g.words] = std::string(256, 0);
        } else if (w[0] == "screen" && w.size() == 3) {
            const int x = atoi(w[1].c_str()), y = atoi(w[2].c_str());
            if (x < 640 || x > 1920 || y < 360 || y > 1080 || x * 9 != y * 16)
                return bad("a 16:9 size from 640 360 to 1920 1080");
            g.screen = (g.screen & 1u << 31) | (uint32_t)x | (uint32_t)y << 16;
        } else if (w[0] == "buttons" && w.size() == 2 && w[1] == "ps")
            g.screen |= 1u << 31; // its Xbox button names are shown as those of the PS5
        else if (w[0] == "set" && w.size() > 4) {
            std::array<std::string, 2> b;
            int k = 0;
            for (size_t i = 2; i < w.size(); i++) {
                if (w[i] == "=" && !k) {
                    k = 1;
                    continue;
                }
                if (w[i].size() != 2) return bad("two hex digits a byte");
                b[k] += (char)hex(w[i]);
            }
            if (b[0].size() != b[1].size() || b[0].size() < 4) return bad("old bytes = as many new bytes, 4 or more");
            g.set.push_back({hex(w[1]), b});
        } else if (w[0] == "hook" && w.size() > 6) {
            Hook h;
            h.place = hex(w[1]);
            h.native = w[2][0] == '@';
            h.to = strtoull(w[2].c_str() + h.native, 0, 16);
            if (w[2] == "pin") h.to = 0x3DF5C10, h.flat = HOOK_PIN;
            if (w[2] == "unpin") h.to = 0xA4E110, h.flat = HOOK_UNPIN;
            int k = 0;
            for (size_t i = 3; i < w.size(); i++) {
                if (w[i] == "=" && !k) {
                    k = 1;
                    continue;
                }
                if (w[i].size() != 2) return bad("two hex digits a byte");
                (k ? h.undo : h.code) += (char)hex(w[i]);
            }
            if (h.code.size() < 16 || h.undo.empty() || g.hook.size() >= GAME_HOOKS || h.place < GAME_FREE ||
                h.place + h.code.size() + h.undo.size() + 14 > g.size)
                return bad("a hook: place, function, 16 or more first bytes = the bytes that undo them");
            g.hook.push_back(h);
        } else if (w[0] == "script" && w.size() > 10) {
            g.script = hex(w[1]);
            g.step = hex(w[2]);
            for (size_t i = 3; i < w.size(); i++) {
                if (w[i].size() != 2) return bad("two hex digits a byte");
                g.step_code += (char)hex(w[i]);
            }
            if (g.script < GAME_FREE || g.script & 0xfff || g.script + 0x1000 > g.size)
                return bad("a page in the game, and a function of the mod");
        } else if ((w[0] == "only" && w.size() == 4) || (w[0] == "flat" && w.size() == 3)) {
            Hook *h = 0;
            for (auto &q : g.hook)
                if (q.place == hex(w[1])) h = &q;
            const uint32_t n = hex(w[2]);
            if (!h || !n || n > 4) return bad("a hook line first, then a number from 1 to 4");
            if (w[0] == "flat") {
                if (!h->native) return bad("only for a game command");
                h->flat = n;
            } else {
                h->arg = n;
                h->want = hex(w[3]);
            }
        } else if (w[0] == "art" && w.size() >= 16 && w.size() <= 34) {
            g.art = hex(w[1]);
            for (size_t i = 2; i < w.size(); i++) {
                if (w[i].size() != 2) return bad("two hex digits a byte");
                g.art_code += (char)hex(w[i]);
            }
        } else if ((w[0] == "same" || w[0] == "take") && w.size() == 4) {
            const bool once = w[0] == "take";
            const uint32_t n = (uint32_t)strtoul(w[3].c_str(), 0, 10), p = hex(w[1]);
            if (!n || n > (once ? 65536u : 256u) || (!once && (p & 0xfff) + n > 0x1000))
                return bad("1 to 256 bytes of one page, or take: 1 to 65536");
            g.same.push_back({hex(w[2]), p, n | (once ? 1u << 31 : 0)});
            if (!g.put.count(p)) g.put[p] = std::string(n, 0);
        } else
            return bad("not known");
    }
    if (g.size < 0x10000 || g.size > 0x20000000 || g.size & 0xfff) {
        g.err = "no image line, or a wrong one";
        return false;
    }
    for (auto &p : g.put)
        if (p.first < GAME_FREE || p.second.size() > 0x10000 || p.first + p.second.size() > g.size) {
            g.err = "a place outside of the image";
            return false;
        }
    return true;
}
inline void write(Image &g, uint32_t at, const void *d, size_t n) {
    const char *s = (const char *)d;
    while (n) {
        std::string &p = g.page[at & ~0xfffu];
        if (p.empty()) p.assign(0x1000, (char)0xcc);
        const uint32_t o = at & 0xfff;
        const size_t k = std::min<size_t>(n, 0x1000 - o);
        memcpy(&p[o], s, k);
        s += k;
        at += (uint32_t)k;
        n -= k;
    }
}
// everything laid out for a base address; door: the Windows part's function for game commands. list = the mod's own
// natives file, changed in place
inline bool lay(Image &g, uint64_t base, uint64_t door, std::string &list) {
    g.page.clear();
    std::string h(0x1000, 0);
    auto w32 = [&](size_t o, uint32_t v) { memcpy(&h[o], &v, 4); };
    auto w16 = [&](size_t o, uint16_t v) { memcpy(&h[o], &v, 2); };
    h[0] = 'M';
    h[1] = 'Z';
    w32(0x3c, 0x80);
    memcpy(&h[0x80], "PE\0\0", 4);
    w16(0x84, 0x8664);
    w16(0x86, 1);
    w32(0x88, g.stamp);
    w16(0x94, 240);
    w16(0x96, 0x22);
    w16(0x98, 0x20b);
    w32(0x98 + 16, 0x1000);
    memcpy(&h[0x98 + 24], &base, 8);
    w32(0x98 + 32, 0x1000);
    w32(0x98 + 36, 0x200);
    w32(0x98 + 56, g.size);
    w32(0x98 + 60, 0x1000);
    w32(0x98 + 108, 16);
    memcpy(&h[0x188], ".text", 5);
    w32(0x188 + 8, g.size - 0x1000);
    w32(0x188 + 12, 0x1000);
    w32(0x188 + 16, g.size - 0x1000);
    w32(0x188 + 20, 0x1000);
    w32(0x188 + 36, 0x60000020);
    write(g, 0, h.data(), h.size());
    // Detect stale command IDs and argument layouts, including saved overrides.
    if (g.table_check) {
        uint32_t sum = 2166136261u;
        for (unsigned char c : list) sum = (sum ^ c) * 16777619u;
        if (g.natives.empty() || sum != g.table_check) {
            g.err = "game commands file does not match this profile";
            return false;
        }
    }
    if (!g.natives.empty()) {
        std::string o;
        uint32_t at = GAME_DOORS;
        size_t a = 0;
        int n = 0;
        while (a < list.size()) {
            size_t e = list.find('\n', a);
            if (e == std::string::npos) e = list.size();
            std::string l = list.substr(a, e - a);
            a = e + 1;
            const size_t t1 = l.find('\t'), t2 = t1 == std::string::npos ? t1 : l.find('\t', t1 + 1),
                         t3 = t2 == std::string::npos ? t2 : l.find('\t', t2 + 1);
            if (l.empty() || l[0] == '#' || t3 == std::string::npos) {
                o += l + "\n";
                continue;
            }
            if (at + 32 > GAME_FREE) {
                g.err = "too many game commands in " + g.natives;
                return false;
            }
            const uint64_t id = strtoull(l.c_str(), 0, 16);
            uint8_t c[32];
            memset(c, 0xcc, 32);
            c[0] = 0x48;
            c[1] = 0xba;
            memcpy(c + 2, &id, 8);
            c[10] = 0xff;
            c[11] = 0x25;
            memset(c + 12, 0, 4);
            memcpy(c + 16, &door, 8);
            write(g, at, c, 32);
            char b[16];
            snprintf(b, sizeof b, "%08X", at);
            o += l.substr(0, t2 + 1) + b + l.substr(t3) + "\n";
            at += 32;
            n++;
        }
        if (!n) {
            g.err = g.natives + " has no game commands";
            return false;
        }
        list.swap(o);
    }
    for (auto &p : g.put) write(g, p.first, p.second.data(), p.second.size());
    if (g.script) {
        std::string s(0x1000, 0);
        auto w64 = [&](size_t o, uint64_t v) { memcpy(&s[o], &v, 8); };
        const uint64_t at = base + g.script;
        w64(0x20, at + 0x40);
        s[0x40] = (char)0xff;
        s[0x41] = 0x25;
        w64(0x80, at);
        w64(0x200, at + 0x400 - 0x1610);
        w64(0x208, at + 0x80);
        write(g, g.script, s.data(), s.size());
    }
    for (uint32_t i = 0; i < GAME_POOL; i++)
        write(g, GAME_ROOM(g.size) + 0x10000 * (i + 1), "\xcc", 1); // for the mod's own small code pieces near the game
    asi_game t = {};
    for (auto &q : g.hook) {
        const uint64_t to = find() ? find()(q.to, q.native) : 0;
        if (!to) continue;
        asi_hook &k = t.hook[t.n_hook++];
        k.to = to;
        k.place = q.place;
        k.flat = q.flat;
        k.arg = q.arg;
        k.want = q.want;
        memcpy(k.first, q.code.data(), 16);
        std::string b = q.code + q.undo;
        b += std::string("\xff\x25\0\0\0\0", 6);
        k.slot = q.place + (uint32_t)b.size();
        b += std::string(8, 0);
        write(g, q.place, b.data(), b.size());
    }
    t.script = g.script;
    t.step = g.step;
    t.base = base;
    t.size = g.size;
    t.n = 0;
    if (g.same.size() > GAME_SAME) {
        g.err = "too many same lines";
        return false;
    }
    for (auto &q : g.same) {
        t.same[t.n_same] = q;
        t.same[t.n_same++].from += GAME_BASE;
    }
    for (auto &p : g.page)
        if (p.first < g.size) {
            if (t.n >= GAME_PAGES) {
                g.err = "too many pieces";
                return false;
            }
            t.page[t.n++] = p.first;
        }
    write(g, GAME_LIST, &t, sizeof t);
    return true;
}
// numbers of the mod itself that do not fit here (like how much memory its pictures may take): only when the old bytes
// are there another version of the mod: its code has moved. The old bytes are looked for in the whole mod; they count
// only when they are there exactly as often as the .game file names them, then in the same order. -1 = not sure
inline int64_t moved(const std::string &img, const std::string &code, int nth, int of) {
    std::vector<size_t> at;
    for (size_t a = img.find(code); a != std::string::npos && (int)at.size() <= of; a = img.find(code, a + 1))
        at.push_back(a);
    return (int)at.size() == of ? (int64_t)at[nth] : -1;
}
inline bool there(const std::string &img, uint32_t at, const std::string &code) {
    return at <= img.size() && img.size() - at >= code.size() && !img.compare(at, code.size(), code);
}
inline bool set(Image &g, std::string &img) {
    if (g.step && (g.step_code.size() < 8 || !there(img, g.step, g.step_code))) {
        const int64_t a = g.step_code.size() < 12 ? -1 : moved(img, g.step_code, 0, 1);
        if (a < 0) {
            g.err = "the script line does not fit this version of the mod";
            return false;
        }
        g.step = (uint32_t)a;
        g.moved++;
    }
    bool fits = true;
    for (auto &q : g.set) fits &= there(img, q.first, q.second[0]);
    if (!fits) {
        std::vector<uint32_t> to;
        for (size_t i = 0; i < g.set.size(); i++) {
            int nth = 0, of = 0;
            for (size_t k = 0; k < g.set.size(); k++)
                if (g.set[k].second[0] == g.set[i].second[0]) {
                    nth += g.set[k].first < g.set[i].first;
                    of++;
                }
            const int64_t a = moved(img, g.set[i].second[0], nth, of);
            if (a < 0) {
                g.err = "a set line does not fit this version of the mod";
                return false;
            }
            to.push_back((uint32_t)a);
        }
        for (size_t i = 0; i < to.size(); i++) g.set[i].first = to[i], g.moved++;
    }
    if (g.art && !there(img, g.art, g.art_code)) {
        const int64_t a = moved(img, g.art_code, 0, 1);
        if (a < 0) {
            g.err = "the picture function is not at its place";
            return false;
        }
        g.art = (uint32_t)a;
        g.moved++;
    }
    for (auto &q : g.set) memcpy(&img[q.first], q.second[1].data(), q.second[1].size());
    return true;
}
// the mod's picture reader goes through the Windows part first: at `fn` (its first bytes are taken over), it lies at
// `addr` in the game
inline bool art(Image &g, uint64_t base, std::string &img, uint64_t at, uint64_t to) {
    const size_t n = g.art_code.size();
    if (g.art > img.size() || img.size() - g.art < n || memcmp(&img[g.art], g.art_code.data(), n)) {
        g.err = "the picture function is not at its place";
        return false;
    }
    uint8_t c[128];
    memset(c, 0xcc, sizeof c);
    auto jmp = [](uint8_t *o, uint64_t a) {
        o[0] = 0xff;
        o[1] = 0x25;
        memset(o + 2, 0, 4);
        memcpy(o + 6, &a, 8);
    };
    memcpy(c, g.art_code.data(), n);
    jmp(c + n, at + g.art + n); // the original
    const uint64_t old = base + GAME_ART;
    c[64] = 0x49;
    c[65] = 0xb9;
    memcpy(c + 66, &old, 8);
    jmp(c + 74, to);
    write(g, GAME_ART, c, sizeof c); // mov r9, the original; to the Windows part
    memset(&img[g.art], 0xcc, n);
    jmp((uint8_t *)&img[g.art], old + 64);
    return true;
}
// the table of the mod's text objects: 24 zero bytes, then its function "mov rax, [rcx+8]; ret". Every "lea reg,
// [table]" of the code goes to ours. Before lay(); code = {start, length} of the mod's code; at = where the mod lies.
// Returns how many, 0 = not sure
inline int words(Image &g, uint64_t base, std::string &img, uint64_t at,
                 const std::vector<std::pair<uint32_t, uint32_t>> &code) {
    static const char zero[24] = {};
    std::map<uint32_t, std::vector<uint32_t>> by;
    auto table = [&](uint64_t o) {
        uint64_t f;
        if (o & 7 || o + 32 > img.size() || memcmp(&img[o], zero, 24)) return false;
        memcpy(&f, &img[o + 24], 8);
        f -= at;
        return f < img.size() && img.size() - f >= 5 && !memcmp(&img[f], "\x48\x8b\x41\x08\xc3", 5);
    };
    for (auto &c : code)
        for (uint64_t i = c.first; i + 7 <= (uint64_t)c.first + c.second && i + 7 <= img.size(); i++) {
            if (((uint8_t)img[i] & 0xfb) != 0x48 || (uint8_t)img[i + 1] != 0x8d || ((uint8_t)img[i + 2] & 0xc7) != 5)
                continue;
            int32_t r;
            memcpy(&r, &img[i + 3], 4);
            const int64_t to = (int64_t)i + 7 + r;
            if (to > 0 && table((uint64_t)to)) by[(uint32_t)to].push_back((uint32_t)i);
        }
    if (by.size() != 1) {
        g.err = "the table of its texts is not there";
        return 0;
    }
    std::string t(256, 0);
    const uint64_t fn = base + g.words + 0x80;
    for (int i = 0; i < 16; i++) memcpy(&t[i * 8], &fn, 8);
    memcpy(&t[0x80], "\x48\x8b\x47\x08\xc3", 5);
    g.put[g.words] = t; // mov rax, [rdi+8]; ret
    for (uint32_t i : by.begin()->second) {
        const int64_t r = (int64_t)(base + g.words) - (int64_t)(at + i + 7);
        if (r != (int32_t)r) {
            g.err = "the table of its texts is too far away";
            return 0;
        }
        const int32_t v = (int32_t)r;
        memcpy(&img[i + 3], &v, 4);
    }
    return (int)by.begin()->second.size();
}
inline uint32_t span(const Image &g) {
    return GAME_ROOM(g.size) + 0x10000 * (GAME_POOL + 2);
}
} // namespace game
