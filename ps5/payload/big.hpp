// Which pages a big mod needs: the pieces of the PC game first, its own image 64 KB behind them, both in one range of
// addresses. Plain C++, the PC test uses the same code.
#pragma once
#include "game.hpp"
#include "plugs.hpp"
#include "bigmap.h"
#include <set>
namespace big {
struct Plan {
    uint64_t span = 0, image = 0, key = 0, bytes = 0;
    std::vector<big_run> run;
}; // image: its place in the range; key: the same mod laid out the same way
inline bool plan(const plugs::Plug &p, Plan &o, std::string &err) {
    game::Image g;
    if (!game::read(p.game, g)) {
        err = "its .game file: " + g.err;
        return false;
    }
    std::string list = "0000000000000001\tx\t0\t0\n";
    for (const std::string n = g.natives; !n.empty();) {
        size_t a = 0;
        bool ok = false;
        for (uint32_t i = 0; i < p.n_own; i++) {
            uint32_t k[2];
            if (!plugs::get(p.own, a, k)) break;
            if (p.own.compare(a + 8, k[0], n) == 0) {
                list = p.own.substr(a + 8 + k[0], k[1] & 0x7fffffff);
                ok = true;
                break;
            }
            a += 8 + k[0] + (size_t)(k[1] & 0x7fffffff);
        }
        if (!ok) {
            err = "the file with its game commands is missing";
            return false;
        }
        break;
    }
    if (!game::lay(g, 0x10000000, 1, list)) {
        err = g.err;
        return false;
    }
    std::set<uint64_t> pg;
    for (auto &x : g.page) pg.insert(x.first & ~0x3fffull);
    if (g.art) pg.insert(GAME_ART & ~0x3fffull);
    o.image = (game::span(g) + 0xffffull) & ~0xffffull;
    const uint64_t n = (p.size + 0x3fffull) & ~0x3fffull;
    o.span = (o.image + n + 0x1fffff) & ~0x1fffffull;
    size_t h = 0;
    for (uint64_t a = 0; a < n; a += 0x4000) {
        while (h < p.holes.size() && p.holes[h].second <= a) h++;
        if (h == p.holes.size() || a < p.holes[h].first) pg.insert(o.image + a);
    }
    o.run.clear();
    o.bytes = pg.size() * 0x4000ull;
    o.key = 0xcbf29ce484222325ull;
    for (uint64_t a : pg) {
        o.key = (o.key ^ a) * 0x100000001b3ull;
        if (!o.run.empty() && o.run.back().at + o.run.back().n == a)
            o.run.back().n += 0x4000;
        else
            o.run.push_back({a, 0x4000});
    }
    if (o.run.size() > BIG_PARTS - 24) {
        err = "its memory is in too many pieces";
        return false;
    }
    return true;
}
} // namespace big
