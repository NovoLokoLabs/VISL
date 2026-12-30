// Data of mods in the player's story saves (gameui.save_get / save_set / save_reset). The game's save files are never
// touched: saves.S tells which save the game has just written or read (its head as a number, it holds the moment of
// saving), and what the mods had at that moment is kept beside it, in /data/visl/saves/story/<number>-<slot>.bin. So it
// follows the save itself: loading, overwriting, an older or a copied save. Needs rd / wr / at / logf / g_dir / g_book
// / read_file / ls from the file that includes it (the payload or test/saves.cpp)
#pragma once
#include "../src/shared.h"
#include <sys/stat.h>
#include <unistd.h>
#include <map>
#include <string>
#include <vector>
namespace saves {
static const uint32_t CALLS[4] = {0x8407CDE, 0x8408661, 0x8408E67,
                                  0x84090ED}; // file written, save memory written, file read, save memory read
#define SAVES_TO {at(0x8F66B80u), at(0x84086D0u), at(0x8408910u), at(0x84047F0u)}
static const uint32_t RING = 16 + 16 * 32;
static uint32_t ring_at() {
    return VM_RVA + VM_SIZE - 0x500;
} // in VISL's own memory, behind the core: everything behind the game's data (0xE7C54E8..0xE7C8000) is another
  // payload's. A newer VISL leaves it as it is
// the same number as in saves.S
static const uint32_t HEAD = 0x170;
static uint64_t mark(const uint8_t *b) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < HEAD; i += 8) {
        uint64_t q;
        memcpy(&q, b + i, 8);
        h = (h ^ q) * 0x100000001b3ull;
        h ^= h >> 32;
    }
    return h;
}
// A game that goes straight into its last save (another payload leaves the start pictures out) has read it before our
// code can be there. What it read stands in its memory for a while: { name, ->, size } at 0xE061A10. look() is called
// again and again until in() is done and remembers the last one; only looking.
static struct {
    char name[8];
    uint64_t mark;
    bool there;
} first;
static void look(uint64_t base) {
    uint64_t p[2];
    char n[8];
    uint8_t h[HEAD];
    uint32_t v;
    if (!rd(at(0xE061A10u), p, 16) || p[0] < 0x10000 || p[1] < 0x10000 || !rd(p[0] - base, n, 8) ||
        memcmp(n, "SARC", 4) || !rd(p[1] - base, h, HEAD))
        return;
    memcpy(&v, h + 8, 4);
    if (memcmp(h, "ASAV", 4) || !v || v > 11) return;
    memcpy(first.name, n, 8);
    first.mark = mark(h);
    first.there = true;
}
// after in(), when it says late: the save that was seen goes into the ring as if our code had told it
static bool tell(uint32_t ring) {
    uint8_t e[32] = {};
    const uint32_t two = 2, one = 1;
    uint32_t n = 1;
    if (!first.there || !rd(ring, &n, 4) || n) return false;
    memcpy(e, first.name, 8);
    memcpy(e + 8, &first.mark, 8);
    memcpy(e + 16, &two, 4);
    memcpy(e + 20, &one, 4);
    return wr(ring + 16, e, 32) && wr(ring, &one, 4);
}
static uint32_t target(uint32_t a) {
    uint8_t b[5];
    int32_t r;
    if (!a || !rd(a, b, 5) || b[0] != 0xe8) return 0;
    memcpy(&r, b + 1, 4);
    return a + 5 + r;
}
static bool aim(uint32_t a, uint32_t to) {
    const int32_t r = (int32_t)(to - (a + 5));
    int32_t c = 0;
    return wr(a + 1, &r, 4) && rd(a + 1, &c, 4) && c == r;
}
static bool in_pad(uint32_t t) {
    return t >= g_book.edge(0x8F692E0u) && t < g_book.edge(0x8F6C000u);
}
static bool put_num(std::vector<uint8_t> &s, uint32_t n, uint64_t v) {
    const uint64_t ph = 0x1122334455667700ull + n;
    int k = 0;
    for (size_t i = 0; i + 8 <= s.size(); i++)
        if (!memcmp(&s[i], &ph, 8)) {
            memcpy(&s[i], &v, 8);
            k++;
        }
    return k > 0;
}
// where the code of an earlier VISL stands, 0 = the calls are the game's own, 1 = somebody else changed them
static uint32_t old_one() {
    const uint32_t own[4] = SAVES_TO;
    int mine = 0;
    uint32_t base = 0;
    for (int i = 0; i < 4; i++) {
        const uint32_t t = target(at(CALLS[i]));
        if (!t || !own[i]) return 1;
        if (t == own[i]) continue;
        if (!in_pad(t)) return 1;
        uint8_t h[40];
        uint32_t e;
        bool ok = false;
        for (uint32_t a = t & ~15u; a > t - 0x200 && !ok; a -= 16)
            if (rd(a, h, 40) && !memcmp(h, "VISLSAV1", 8)) {
                memcpy(&e, h + 24 + i * 4, 4);
                ok = a + e == t;
                if (ok) {
                    if (base && base != a) return 1;
                    base = a;
                }
                break;
            }
        if (!ok) return 1;
        mine++;
    }
    return mine ? base : 0;
}
static bool
out(uint32_t base,
    size_t len) { // the game's own calls back; the code goes a moment later, a file thread may still be in it
    const uint32_t own[4] = SAVES_TO;
    bool ok = true;
    for (int i = 0; i < 4; i++)
        if (target(at(CALLS[i])) != own[i]) ok = aim(at(CALLS[i]), own[i]) && ok;
    if (!ok) return false;
    usleep(500000);
    std::vector<uint8_t> z(len, 0);
    wr(base, z.data(), len);
    return true;
}
// -> place of the ring, 0 = not possible. late: the game has read a save before we were there. spot(n): n free bytes
// behind the game's code
template <class F> static uint32_t in(const uint8_t *code, size_t len, uint64_t base, F spot, bool &late) {
    late = false;
    if (!g_book.has("data in story saves")) return 0;
    const uint32_t ring = ring_at(), old = old_one();
    if (old == 1) {
        logf("story saves: the game code is not as expected");
        return 0;
    }
    const uint32_t own[4] = SAVES_TO;
    std::vector<uint8_t> s(code, code + len), c(len);
    for (int i = 0; i < 4; i++) memcpy(&s[8 + i * 4], &own[i], 4);
    bool ok =
        put_num(s, 0, base + ring) && put_num(s, 5, base + at(0xE061668u)) && put_num(s, 6, base + at(0xE061A10u));
    for (int i = 0; i < 4; i++) ok = ok && put_num(s, 1 + i, base + own[i]);
    if (!ok) return 0;
    if (old && (!rd(old, c.data(), len) || c != s)) {
        if (!out(old, len)) return 0;
    } // another VISL's: ours instead
    else if (old) {
        uint32_t n = 0;
        uint64_t nm = 0;
        rd(ring, &n, 4);
        rd(at(0xE061A10u), &nm, 8);
        late = !n && nm;
        return ring;
    }
    uint8_t z[RING], none[RING] = {};
    if (!rd(ring, z, RING)) {
        logf("story saves: VISL's own memory is not there");
        return 0;
    }
    const uint32_t a = spot(len);
    if (!a || (a & 15)) {
        logf("story saves: no free room");
        return 0;
    }
    if (!old && !wr(ring, none, RING)) return 0;
    if (!wr(a, s.data(), len) || !rd(a, c.data(), len) || c != s) {
        logf("story saves: could not be written");
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        uint32_t e;
        memcpy(&e, &s[24 + i * 4], 4);
        if (e < 40 || e >= len || !aim(at(CALLS[i]), a + e)) {
            out(a, len);
            return 0;
        }
    }
    uint32_t n = 0;
    uint64_t nm = 0;
    rd(ring, &n, 4);
    rd(at(0xE061A10u), &nm, 8);
    late = !n && nm;
    return ring;
}
static void clean(size_t len) {
    const uint32_t o = old_one();
    if (o > 1 && out(o, len)) logf("story saves: no mod needs them, out again");
} // no mod wants it any more
// ---- what was kept: one file for a save, a second one ("+") when it is more than one letter
static bool is_key(const std::string &k) {
    if (k.size() < 17 || k.size() > 40 || k[16] != '-') return false;
    for (size_t i = 0; i < k.size(); i++)
        if (!(i < 16 ? isxdigit((unsigned char)k[i]) && !isupper((unsigned char)k[i])
                     : isalnum((unsigned char)k[i]) || (i == 16 && k[i] == '-') || (k[i] == '+' && i + 1 == k.size())))
            return false;
    return true;
}
static std::string dir() {
    return g_dir + "/saves/story";
}
static void prune() { // autosaves are many: the last 200 of them, 2000 of the others; the newest of a slot always stays
    std::map<std::string, std::vector<std::pair<int64_t, std::string>>> by;
    for (auto &f : ls(dir()))
        if (f.size() > 21 && ends(f, ".bin") && f[f.size() - 5] != '+' && is_key(f.substr(0, f.size() - 4))) {
            struct stat st;
            if (!stat((dir() + "/" + f).c_str(), &st))
                by[f.substr(17, f.size() - 21) == "SARC0015" ? "auto" : "own"].push_back({(int64_t)st.st_mtime, f});
        }
    std::map<std::string, std::pair<int64_t, std::string>> last;
    for (auto &k : by)
        for (auto &f : k.second) last[f.second.substr(17)] = std::max(last[f.second.substr(17)], f);
    for (auto &k : by) {
        auto &v = k.second;
        std::sort(v.begin(), v.end());
        const size_t most = k.first == "auto" ? 200 : 2000;
        for (size_t i = 0; i + most < v.size(); i++)
            if (last[v[i].second.substr(17)].second != v[i].second) {
                const std::string p = dir() + "/" + v[i].second;
                unlink(p.c_str());
                unlink((p.substr(0, p.size() - 4) + "+.bin").c_str());
            }
    }
}
static bool keep(const std::string &key, const std::string &t) {
    if (!is_key(key)) return false;
    mkdir((g_dir + "/saves").c_str(), 0777);
    mkdir(dir().c_str(), 0777);
    const std::string p = dir() + "/" + key + ".bin", w = p + ".new";
    FILE *f = fopen(w.c_str(), "wb");
    bool ok = f && fwrite(t.data(), 1, t.size(), f) == t.size();
    if (f) {
        ok = !fflush(f) && !fsync(fileno(f)) && ok;
        ok = !fclose(f) && ok;
    }
    if (ok && rename(w.c_str(), p.c_str())) {
        unlink(p.c_str());
        ok = !rename(w.c_str(), p.c_str());
    }
    if (!ok) {
        unlink(w.c_str());
        logf("story saves: %s could not be kept", key.c_str());
    } else if (key.back() != '+')
        prune();
    return ok;
}
// "<number>-<slot> <n>" -> the answer for the script side: the same line, yes / no / bad, then what was kept. A save
// that was copied to another slot is still the same save
static std::string find(const std::string &ask) {
    const std::string head = ask + " ", key = ask.substr(0, ask.find(' '));
    if (!is_key(key)) return head + "bad\n";
    std::vector<std::string> all = ls(dir());
    std::string hit;
    for (auto &f : all)
        if (f.size() > 21 && !f.compare(0, 16, key, 0, 16) && ends(f, ".bin") && f[f.size() - 5] != '+' &&
            is_key(f.substr(0, f.size() - 4)) && (hit.empty() || f == key + ".bin"))
            hit = f;
    if (hit.empty()) return head + "no\n";
    std::string a, b;
    if (!read_file(dir() + "/" + hit, a, 1 << 17)) return head + "bad\n";
    const std::string two = hit.substr(0, hit.size() - 4) + "+.bin";
    if (std::find(all.begin(), all.end(), two) != all.end() && !read_file(dir() + "/" + two, b, 1 << 17))
        return head + "bad\n";
    return head + "yes\n" + a + b;
}
static bool wanted(const std::string &t) {
    return t.find("save_get") != std::string::npos || t.find("save_set") != std::string::npos ||
           t.find("save_reset") != std::string::npos;
}
} // namespace saves
