// The mod speed meter, the payload's side: reads what the core counted (src/meter.h) and says it for the page and the
// log. Needs mods.hpp
#pragma once
#include "mods.hpp"
#include "../src/shared.h"
#include <algorithm>
#include <cstddef>
namespace meter {
static const uint32_t HEAVY = 5000, SLOW = 10000; // us of a frame; a frame at 30 fps has 33300, one at 60 fps 16700
static const uint32_t LAST = 60, FIRST = 10; // the label goes by the middle one of the last 60 seconds (an open menu or
                                             // a mod that loads does not count), from 10 on
inline struct past {
    uint32_t key, n, us[LAST];
} was[MT_N + 2];
inline vm_time rows[MT_N + 2];
inline uint32_t seen; // the last whole second, under g_mu; seen 0: no game, or nothing counted yet
inline void clear() {
    std::lock_guard<std::mutex> l(g_mu);
    seen = 0;
    memset(was, 0, sizeof was);
}
template <class R>
inline bool take(R read) { // read(place in vm_shared, to, bytes): the core must not have written in between
    for (int i = 0; i < 5; i++) {
        uint32_t a = 0, b = 0;
        vm_time t[MT_N + 2];
        if (!read(offsetof(vm_shared, time_seq), &a, 4) || !a) return false;
        if (a & 1) continue;
        if (!read(offsetof(vm_shared, time), t, sizeof t) || !read(offsetof(vm_shared, time_seq), &b, 4)) return false;
        if (a != b) continue;
        std::lock_guard<std::mutex> l(g_mu);
        memcpy(rows, t, sizeof t);
        if (seen == a) return true;
        seen = a;
        for (int k = 0; k < MT_N + 2; k++) {
            past &p = was[k];
            if (p.key != t[k].key) p = {t[k].key, 0, {}};
            p.us[p.n++ % LAST] = t[k].mean;
        }
        return true;
    }
    return false;
}
inline const vm_time *of(const std::string &id) {
    if (seen) {
        const uint32_t k = meter_key(id.c_str(), 0);
        for (uint32_t i = 1; i <= MT_N; i++)
            if (rows[i].key == k) return &rows[i];
    }
    return 0;
}                                           // under g_mu
inline const char *word(const vm_time &t) { // t: one of rows
    const past &p = was[&t - rows];
    const uint32_t n = std::min(p.n, LAST);
    if (n < FIRST) return "";
    uint32_t v[LAST];
    memcpy(v, p.us, n * 4);
    std::nth_element(v, v + n / 2, v + n);
    return v[n / 2] >= SLOW ? "slow" : v[n / 2] >= HEAVY ? "heavy" : "";
}
inline std::string
json(const std::vector<Mod> &mods) { // {"MyMod":["0.4 ms",""]}, only mods that are on and have run. Under g_mu
    std::string r = "{";
    for (auto &m : mods)
        if (const vm_time *t = m.on ? of(m.id) : 0) {
            char b[24];
            snprintf(b, sizeof b, "%.1f ms", t->mean / 1000.);
            r += (r.size() > 1 ? "," : "") + js(m.id) + ":[" + js(b) + "," + js(word(*t)) + "]";
        }
    return r + "}";
}
inline std::vector<std::string> lines(const std::vector<Mod> &mods) { // for the log
    std::vector<std::string> v;
    std::lock_guard<std::mutex> l(g_mu);
    if (!seen) return v;
    auto add = [&](const std::string &n, const vm_time &t) {
        char b[96];
        snprintf(b, sizeof b, ": %.2f ms a frame, most %.2f ms%s%s", t.mean / 1000., t.most / 1000.,
                 *word(t) ? ", " : "", word(t));
        v.push_back("time: " + n + b);
    };
    for (auto &m : mods)
        if (const vm_time *t = m.on ? of(m.id) : 0) add(m.id, *t);
    if (rows[MT_N + 1].most) add("the other mods together", rows[MT_N + 1]);
    add("VISL itself", rows[0]);
    return v;
}
} // namespace meter
