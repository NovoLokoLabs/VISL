// VISL on a game version it does not know: finds its places by what the code around them looks like, and the game's
// commands by the id each one carries. No system calls in here (test/finder.cpp runs it on the PC). The rule: a place
// counts only with two marks that agree and none that disagrees; anything else is "not found", never a guess.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>
namespace finder {
// prints.bin (tools/prints.py): u32 magic, places, marks, bytes | places { u32 rva } | marks | code bytes and masks (1
// bit a byte)
struct Mark {
    uint32_t place, at;
    uint16_t len, anchor;
    int16_t field, after;
    int32_t add;
}; // at: into the bytes; anchor: 4 sure bytes; field: a 4-byte distance in the code, counted from "after"; -1 = the
   // mark is at the place itself
static_assert(sizeof(Mark) == 20, "as tools/prints.py writes it");
struct Hit {
    uint32_t n = 0, to = 0;
};
struct Finder {
    const uint32_t *place = nullptr;
    const Mark *mark = nullptr;
    const uint8_t *bytes = nullptr;
    const uint32_t *bad = nullptr;
    uint32_t places = 0, marks = 0,
             bads = 0; // bad: commands whose id does not lead to them, not even in the version we know
    std::vector<Hit> hit;
    std::vector<uint64_t> bloom;
    std::unordered_multimap<uint32_t, uint32_t> by;
    std::unordered_map<uint64_t, uint32_t> id;
    std::vector<uint32_t> was, cmd,
        cmd_n; // the game's commands: id -> number, where it starts, how many starts were seen
    static uint32_t u32(const uint8_t *p) {
        uint32_t v;
        memcpy(&v, p, 4);
        return v;
    }
    static uint32_t mix(uint32_t v) {
        return v * 2654435761u >> 11;
    }
    bool open(const uint8_t *d, size_t n) {
        if (n < 16 || u32(d) != 0x31505256u) return false;
        places = u32(d + 4);
        marks = u32(d + 8);
        if (16 + (size_t)places * 4 + (size_t)marks * sizeof(Mark) + u32(d + 12) > n) return false;
        place = (const uint32_t *)(d + 16);
        mark = (const Mark *)(place + places);
        bytes = (const uint8_t *)(mark + marks);
        {
            const size_t z = 16 + (size_t)places * 4 + (size_t)marks * sizeof(Mark) + u32(d + 12);
            bads = (uint32_t)((n - z) / 4);
            bad = (const uint32_t *)(d + z);
        }
        hit.assign(marks, {});
        bloom.assign((1u << 21) / 64, 0);
        for (uint32_t i = 0; i < marks; i++) {
            const uint32_t a = u32(bytes + mark[i].at + mark[i].anchor);
            by.emplace(a, i);
            bloom[mix(a) >> 6] |= 1ull << (mix(a) & 63);
        }
        return true;
    }
    // natives.bin: { u64 key, u32 rva | top bit = the key is a name }; the others are the ids that stand in the
    // commands' own code
    void commands(const uint8_t *nat, size_t n) {
        cmd_n.clear();
        was.clear();
        id.clear();
        for (size_t i = 0; i < n / 12; i++) {
            uint64_t h;
            memcpy(&h, nat + i * 12, 8);
            const uint32_t r = u32(nat + i * 12 + 8);
            if (!(r >> 31)) {
                id[h] = (uint32_t)was.size();
                was.push_back(r);
            }
        }
        cmd.assign(was.size(), 0);
        cmd_n.assign(was.size(), 0);
    }
    static bool same(const uint8_t *d, const uint8_t *want, int n) {
        const uint8_t *m = want + n;
        for (int i = 0; i < n; i++)
            if ((m[i >> 3] >> (i & 7) & 1) && d[i] != want[i]) return false;
        return true;
    }
    // where a command starts that names its id at p: the last "am I only asked who I am" in front of it, then the start
    // of that function
    static size_t start(const uint8_t *d, size_t p) {
        const size_t low = p > 0x4000 ? p - 0x4000 : 0;
        size_t c = p;
        for (;; c--) {
            if (c < low + 16) return 0;
            if (u32(d + c) == 0x00107f83u) break;
        }
        for (size_t q = (c | 15) + 1; q <= p; q += 16)
            if (u32(d + q) == 0xe5894855u) return 0; // another function begins in between: this check is not ours
        const bool ended = d[c - 1] == 0xcc || d[c - 1] == 0xc3 || d[c - 1] == 0x90 || d[c - 5] == 0xe9 ||
                           d[c - 5] == 0xe8 || d[c - 2] == 0xeb || (d[c - 2] == 0x0f && d[c - 1] == 0x0b);
        auto push = [&](size_t q) { return u32(d + q) == 0xe5894855u; };
        if (!(c & 15)) {
            bool any = false;
            if (!ended)
                for (size_t q = c >= 0x60 ? c - 0x60 : 0; q + 4 <= c && !any; q++) any = push(q);
            if (!any) return c;
        }
        for (size_t q = c & ~(size_t)15; c - q < 0x60 && q >= 16; q -= 16)
            if (push(q)) return q;
        return 0;
    }
    // d[0] is at rva; only what begins in [from, to) counts, the rest is there to look around
    void scan(const uint8_t *d, size_t n, uint32_t rva, size_t from, size_t to) {
        const size_t end = std::min(to, n >= 4 ? n - 3 : 0);
        for (size_t i = from; i < end; i++) {
            const uint32_t v = u32(d + i), h = mix(v);
            if (bloom[h >> 6] >> (h & 63) & 1)
                for (auto r = by.equal_range(v); r.first != r.second; ++r.first) {
                    const Mark &m = mark[r.first->second];
                    if (i < m.anchor || i - m.anchor + m.len > n || !same(d + i - m.anchor, bytes + m.at, m.len))
                        continue;
                    const size_t b = i - m.anchor;
                    const uint32_t at = rva + (uint32_t)b;
                    Hit &x = hit[r.first->second];
                    x.n++;
                    x.to = (m.field < 0 ? at : at + m.after + u32(d + b + m.field)) + m.add;
                }
            if (!cmd.empty() && (d[i] & 0xfe) == 0x48 && (d[i + 1] & 0xf8) == 0xb8 && i + 10 <= n) {
                uint64_t q;
                memcpy(&q, d + i + 2, 8);
                auto f = id.find(q);
                if (f != id.end()) {
                    const size_t s = start(d, i);
                    if (s) {
                        const uint32_t a = rva + (uint32_t)s;
                        if (cmd[f->second] != a) {
                            cmd[f->second] = a;
                            cmd_n[f->second]++;
                        }
                    }
                }
            }
        }
    }
    void finish() { // after the last piece: neighbours move together. A command that went another way than the two
                    // before and the two behind it is not believed
        std::vector<uint32_t> o;
        for (uint32_t i = 0; i < was.size(); i++)
            if (command(i)) o.push_back(i);
        std::sort(o.begin(), o.end(), [&](uint32_t a, uint32_t b) { return was[a] < was[b]; });
        std::vector<uint32_t> no;
        for (size_t i = 0; i < o.size(); i++) {
            int64_t lo = 1ll << 40, hi = -lo;
            for (size_t j = i < 2 ? 0 : i - 2; j < std::min(o.size(), i + 3); j++)
                if (j != i) {
                    const int64_t s = (int64_t)cmd[o[j]] - was[o[j]];
                    lo = std::min(lo, s);
                    hi = std::max(hi, s);
                }
            const int64_t s = (int64_t)cmd[o[i]] - was[o[i]];
            if (s < lo || s > hi) no.push_back(o[i]);
        }
        for (uint32_t i : no) cmd_n[i] = 0;
    }
    uint32_t find(uint32_t p, int *yes = nullptr,
                  int *no = nullptr) const { // place number -> where it is now, 0 = not sure
        uint32_t to = 0;
        int y = 0, x = 0;
        for (uint32_t i = 0; i < marks; i++)
            if (mark[i].place == p) {
                if (hit[i].n > 1)
                    x++;
                else if (hit[i].n) {
                    if (!to)
                        to = hit[i].to, y = 1;
                    else if (hit[i].to == to)
                        y++;
                    else
                        x += 2;
                }
            }
        if (yes) *yes = y;
        if (no) *no = x;
        for (size_t i = 0; i < was.size(); i++)
            if (was[i] == place[p]) {
                const uint32_t c = command((uint32_t)i);
                if (c) return !to || to == c || y < 2 ? c : 0;
                break;
            } // it is a command of the game: its id says it
        return y >= 2 && x < 2 ? to : 0;
    }
    uint32_t command(uint32_t i) const {
        return cmd_n[i] == 1 && !std::binary_search(bad, bad + bads, was[i]) ? cmd[i] : 0;
    }
};
} // namespace finder
