// Animations a mod brings along: .zcd clips, .mrf graphs, .zfd bone masks, the kinds VISE's docs/custom-animations.md
// describes (rules after its zcd_inspect.py and anim_stream_catalog.hpp: letilav0, MIT). The game believes what is in
// such a file, a broken one would take it down: so everything is walked here first.
#pragma once
#include <set>
#include "shape.hpp"
namespace anims {
typedef const char *why; // 0 = good
static inline bool has_ending(const std::string &n, const char *e) {
    const size_t l = strlen(e);
    if (n.size() <= l) return false;
    for (size_t i = 0; i < l; i++)
        if (tolower((unsigned char)n[n.size() - l + i]) != e[i]) return false;
    return true;
}
static inline bool is(const std::string &n) {
    return has_ending(n, ".zcd") || has_ending(n, ".mrf") || has_ending(n, ".zfd");
}
static inline std::string game_name(std::string n) {
    for (auto &c : n) c = (char)tolower((unsigned char)c);
    if (has_ending(n, ".zcd") || has_ending(n, ".zfd")) n[n.size() - 3] = 'p';
    return n;
} // p: the PS5's letter for z
struct Walk : shape::File {
    uint32_t base = 0x50000000u;
    why bad_is = 0;
    Walk(std::string &s) : shape::File{s} {}
    bool no(why w) {
        if (!bad_is) bad_is = w;
        return false;
    }
    bool room(uint32_t o, uint64_t n) {
        return (uint64_t)o + n <= ss;
    }
    bool at(uint32_t o, uint64_t n, uint32_t &to, bool may_be_none = false) { // the pointer at o, n bytes behind it
        if (!room(o, 8)) return false;
        const uint32_t v = s32(o), h = s32(o + 4);
        to = ~0u;
        if (!v && !h) return may_be_none;
        if (h || v < base || v - base >= ss) return false;
        to = v - base;
        return room(to, n);
    }
    bool text(uint32_t o) {
        uint32_t p;
        if (!at(o, 1, p, true)) return false;
        if (p == ~0u) return true;
        for (uint32_t i = 0; i < 256; i++) {
            if (!room(p + i, 1)) return false;
            if (!b[16 + p + i]) return true;
        }
        return false;
    }
    bool anim(uint32_t o) {
        if (!room(o, 0x70) || !text(o + 0x30)) return no("a clip points out of the file");
        const uint32_t frames = s16(o + 0x24), blocks = s16(o + 0x58), tracks = s16(o + 0x68);
        uint32_t p, sum = 0;
        if (!frames) return no("a clip has no pictures");
        if (tracks && !at(o + 0x60, 12ull * tracks, p)) return no("a clip points out of the file");
        if (blocks) {
            if (!at(o + 0x50, 8ull * blocks, p)) return no("a clip points out of the file");
            for (uint32_t i = 0; i < blocks; i++) {
                uint32_t q;
                if (!at(p + 8 * i, 0x20, q)) return no("a clip points out of the file");
                sum += block_frames(q);
            }
            if (sum != frames + blocks - 1) return no("the pieces of a clip do not add up");
        }
        return true;
    }
    uint32_t block_frames(uint32_t q) { // 0 = damaged
        const uint32_t len = s32(q + 4), from = s32(q + 0xC), n = s16(q + 0x16), one = s16(q + 0x18);
        if (s16(q + 0x14) != 2 || s8(q + 0x1E) != 11 || !room(q + 0x20, len)) return 0;
        uint64_t o = (uint64_t)from + (uint64_t)n * one;
        if (o + 22 > len) return 0;
        uint64_t e = o + 22;
        for (int k = 0; k < 11; k++) {
            const uint32_t c = s8(q + 0x20 + (uint32_t)o + 2 * k) | s8(q + 0x21 + (uint32_t)o + 2 * k) << 8;
            e += (c + 3u & ~3u) * 2u;
        }
        return e > len ? 0 : n;
    }
    bool clip(uint32_t o) {
        uint32_t p;
        if (!room(o, 0x90) || !text(o + 0x28)) return no("a clip points out of the file");
        if (s32(o + 0x20) != 2) return no("a clip is of a kind VISL does not know");
        if (!at(o + 0x40, 0x28, p) || !at(o + 0x48, 0x28, p))
            return no("a clip has no list of tags (the game would crash)");
        const uint32_t n = s16(o + 0x70);
        if (n && !at(o + 0x68, 0x18ull * n, p)) return no("a clip points out of the file");
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t part = p + 0x18 * i, l = s16(part + 8);
            uint32_t q, a;
            if (l && !at(part, 0x38ull * l, q)) return no("a clip points out of the file");
            for (uint32_t j = 0; j < l; j++) {
                if (!at(q + 0x38 * j, 0x70, a)) return no("a clip points out of the file");
                if (seen.insert(a).second && !anim(a)) return false;
            }
        }
        return true;
    }
    std::set<uint32_t> seen;
    // the lists by hash: a clip in the wrong one is never found and the character stands with its arms out
    template <typename F> bool lists(uint32_t o, F each) {
        const uint32_t n = s32(o + 0x50);
        if (n > 4096) return no("its list of clips is not one VISL knows");
        if (!n) return true;
        uint32_t p;
        if (!at(o + 0x48, 8ull * n, p)) return no("its list of clips points out of the file");
        std::set<uint32_t> had;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t q;
            if (!at(p + 8 * i, 0x18, q, true)) return no("its list of clips points out of the file");
            while (q != ~0u) {
                if (!had.insert(q).second) return no("its list of clips goes round in a circle");
                if (((uint64_t)s32(q + 4) << 32 | s32(q)) % n != i)
                    return no("a clip is in the wrong list, the game would not find it");
                uint32_t t;
                if (!at(q + 8, 0x70, t)) return no("its list of clips points out of the file");
                if (!each(t)) return false;
                if (!at(q + 16, 0x18, q, true)) return no("its list of clips points out of the file");
            }
        }
        return true;
    }
    bool clips() {
        uint32_t p;
        if (ss < 0xB0) return no("it is too small");
        if (!at(8, 0x18, p)) return no("its list of pages is missing (the game would crash when it lets go of it)");
        if (!text(0x38)) return no("its name points out of the file");
        std::set<uint32_t> had;
        if (!lists(0, [&](uint32_t c) { return !had.insert(c).second || clip(c); })) return false;
        if (had.empty()) return no("there is no clip in it");
        const uint32_t n = s16(0x78);
        if (n && !at(0x70, 0x10ull * n, p)) return no("its list of clips points out of the file");
        for (uint32_t i = 0; i < n; i++) {
            if (s8(p + 0x10 * i + 0xC) != 1) continue;
            uint32_t a;
            if (!at(p + 0x10 * i, 0x70, a)) return no("its list of clips points out of the file");
            if (!lists(a, [&](uint32_t c) { return !seen.insert(c).second || anim(c); })) return false;
        }
        return true;
    }
};
static inline why resource(std::string &b, uint32_t want, Walk &w) {
    if (b.size() < 32 || w.u32(0) != 0x38435352u) return "it is not a game file (RSC8)";
    if ((w.u32(4) & 0xFF) != want) return "it is of another version than the game's";
    const uint32_t s = w.u32(8), g = w.u32(12);
    if (((s & 15) << 4 | (g & 15)) != want) return "it is of another version than the game's";
    if (s >> 31) return "it is packed in a way VISL does not know";
    w.ss = s & 0x7FFFFFF0u;
    w.gs = g & 0xFFFFFFF0u;
    if (!w.ss) return "it is empty";
    if (16ull + w.ss + w.gs > b.size()) return "it is cut off";
    return 0;
}
static inline why graph(const std::string &b) {
    auto u = [&](uint64_t o) {
        uint32_t v = 0;
        if (o + 4 <= b.size()) memcpy(&v, &b[o], 4);
        return v;
    };
    if (b.size() < 0x20 || memcmp(b.data(), "MoVE", 4)) return "it is not a graph (MoVE)";
    if (u(4) != 19 || u(8) || u(16)) return "it is of another version than the game's";
    const int32_t sa = (int32_t)u(0x18), sb = (int32_t)u(0x1C);
    uint64_t o = 0x20, n[2];
    for (auto &k : n) {
        if (o + 4 > b.size()) return "it is cut off";
        k = u(o);
        if (k > 4096) return "its lists are not ones VISL knows";
        o += 4 + 4 * k;
    }
    o += 4;
    if (o + 8 > b.size()) return "it is cut off";
    const uint32_t c = u(o);
    if (c > 4096) return "its lists are not ones VISL knows";
    o += 4 + 5ull * c + 10;
    if (o > b.size()) return "it is cut off";
    if (sa < 0 || sb < 0 || (uint64_t)sa < 12 + 4 * (n[0] + n[1])) return "its sizes do not cover its lists";
    if (o + sa - 12 - 4 * (n[0] + n[1]) + sb != b.size()) return "its length is not what it says";
    return 0;
}
static inline why check(const std::string &name, std::string &b) {
    if (has_ending(name, ".mrf")) return graph(b);
    Walk w(b);
    const bool mask = has_ending(name, ".zfd");
    if (why r = resource(b, mask ? 6 : 0x41, w)) return r;
    if (mask) return 0;
    if (!w.clips()) return w.bad_is ? w.bad_is : "it is damaged";
    return w.bad ? "it is damaged" : 0;
}
} // namespace anims
