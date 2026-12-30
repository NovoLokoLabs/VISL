// .ztyp files made from the same stock file differ only in their one entry (VISE map_types.py), but each carries the
// whole stock list (700 KB). This puts all entries into one file.
#pragma once
#include <string>
#include <string.h>
#include <stdint.h>
namespace types {
struct One {
    uint32_t size, places, own, at, first, room, arr;
    uint64_t blk;
};
static inline bool look(const std::string &f, One &o) {
    if (f.size() < 0x60 + 16 || memcmp(f.data() + 16 + 0x10, "0DRP\x7a\0\0\0", 8)) return false;
    const uint32_t n = (uint32_t)f.size() - 16;
    bool ok = true;
    auto g = [&](uint64_t a, int k) {
        uint64_t v = 0;
        if (a + k > n)
            ok = false;
        else
            memcpy(&v, f.data() + 16 + a, k);
        return v;
    };
    auto sp = [&](uint64_t a) {
        const uint64_t v = g(a, 8);
        if (v < 0x50000000 || v - 0x50000000 >= n) {
            ok = false;
            return (uint64_t)0;
        }
        return v - 0x50000000;
    };
    const uint32_t ns = (uint32_t)g(0x48, 2), nb = (uint32_t)g(0x4C, 2);
    const uint64_t st = sp(0x28), bl = sp(0x38);
    struct B {
        uint32_t type, len;
        uint64_t at;
    };
    auto block = [&](uint64_t p) {
        B b{};
        const uint64_t i = p & 0xFFFFF;
        if (!i || i > nb) {
            ok = false;
            return b;
        }
        b = {(uint32_t)g(bl + 16 * (i - 1), 4), (uint32_t)g(bl + 16 * (i - 1) + 4, 4), sp(bl + 16 * (i - 1) + 8)};
        if (b.at + b.len > n) ok = false;
        return b;
    };
    auto find = [&](uint32_t t) {
        for (uint32_t i = 0; i < ns; i++)
            if (g(st + 32 * i, 4) == t) return st + 32 * i;
        ok = false;
        return (uint64_t)0;
    };
    auto part = [](uint64_t p) { return p >> 20 & 0xFFFFFFFFFull; };
    const uint64_t root = g(0x20, 8);
    const B r = block(root);
    if (!ok || r.type != 0xd98bb561u) return false;
    const uint64_t s = find(r.type), e = sp(s + 0x10);
    uint32_t c = (uint32_t)g(s + 0x1E, 2), fo = ~0u;
    for (uint32_t i = 0; i < c && ok; i++)
        if (g(e + 16 * i, 4) == 0x018a3b1bu) fo = (uint32_t)g(e + 16 * i + 4, 4);
    if (fo == ~0u || !ok) return false;
    o.arr = (uint32_t)(r.at + part(root) + fo);
    const uint64_t items = g(o.arr, 8);
    if (g(o.arr + 8, 2) != 1) return false;
    const B l = block(items);
    if (!ok || l.type != 7 || part(items) + 8 > l.len) return false;
    o.first = (uint32_t)(l.at + part(items));
    o.room = (uint32_t)((l.len - part(items)) / 8);
    const uint64_t p = g(o.first, 8);
    const B a = block(p);
    if (!ok) return false;
    const uint64_t q = find(a.type);
    if (!ok) return false;
    o.size = (uint32_t)g(q + 0x18, 4);
    if (!o.size || a.len % o.size || part(p) % o.size || part(p) + o.size > a.len) return false;
    o.places = a.len / o.size;
    o.own = (uint32_t)(part(p) / o.size);
    o.at = (uint32_t)a.at;
    o.blk = p & 0xFFFFF;
    return ok;
}
// one group of files that belong together; add() says no when a file is of another kind (or the group is full)
struct Pack {
    One o;
    std::string base, all, name;
    uint32_t n = 0, place = 0;
    bool joins = false;
    void begin(const std::string &f, const std::string &nm) {
        base = all = f;
        name = nm;
        n = 1;
        place = 0;
        joins = look(f, o);
    }
    bool add(const std::string &f) {
        One x;
        if (!joins || n >= o.places || n >= o.room || n >= 0xffff || f.size() != base.size() || !look(f, x))
            return false;
        const size_t own = 16 + o.at + (size_t)o.own * o.size;
        if (x.at != o.at || x.own != o.own || x.arr != o.arr || x.first != o.first || x.size != o.size ||
            f.compare(0, own, base, 0, own) ||
            f.compare(own + o.size, std::string::npos, base, own + o.size, std::string::npos))
            return false;
        if (place == o.own) place++;
        memcpy(&all[16 + o.at + (size_t)place * o.size], &f[own], o.size);
        const uint64_t p = o.blk | (uint64_t)(place * o.size) << 20;
        memcpy(&all[16 + o.first + 8 * n], &p, 8);
        place++;
        n++;
        const uint16_t c[2] = {(uint16_t)n, (uint16_t)n};
        memcpy(&all[16 + o.arr + 8], c, 4);
        return true;
    }
};
} // namespace types
