// VISL: unpacks a mod's zip. Nothing in the zip is trusted: only plain files with plain names, inside the folder given.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace unzip {
constexpr uint64_t MOST = 1ull << 30, ONE = 200ull << 20;
constexpr unsigned FILES = 3000;
using Put = std::function<bool(const uint8_t *, size_t)>;

struct Crc {
    uint32_t t[256], c = ~0u;
    Crc() {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? v >> 1 ^ 0xEDB88320u : v >> 1;
            t[i] = v;
        }
    }
    void add(const uint8_t *p, size_t n) {
        while (n--) c = t[(c ^ *p++) & 255] ^ c >> 8;
    }
    uint32_t end() const {
        return ~c;
    }
};

class Inflate { // RFC 1951, with a window of 32 KB; reads at most `left` bytes of the file
    FILE *f;
    uint64_t left, most, made = 0;
    const Put &put;
    uint8_t in[32768], win[32768];
    size_t ip = 0, in_n = 0, wp = 0;
    uint32_t bits = 0;
    int have = 0;
    bool bad = false;
    struct Codes {
        uint16_t count[16], sym[288];
        int make(const uint8_t *len, int n) { // 0 = complete, < 0 = too many, > 0 = not complete
            memset(count, 0, sizeof count);
            for (int i = 0; i < n; i++) count[len[i]]++;
            if (count[0] == n) return 0;
            int space = 1;
            for (int i = 1; i < 16; i++) {
                space = (space << 1) - count[i];
                if (space < 0) return space;
            }
            uint16_t at[16];
            at[1] = 0;
            for (int i = 1; i < 15; i++) at[i + 1] = at[i] + count[i];
            for (int i = 0; i < n; i++)
                if (len[i]) sym[at[len[i]]++] = (uint16_t)i;
            return space;
        }
    } lit, dist;

    int byte() {
        if (ip == in_n) {
            in_n = left ? fread(in, 1, left < sizeof in ? (size_t)left : sizeof in, f) : 0;
            left -= in_n;
            ip = 0;
            if (!in_n) return bad = true, 0;
        }
        return in[ip++];
    }
    uint32_t take(int n) {
        while (have < n && !bad) bits |= (uint32_t)byte() << have, have += 8;
        const uint32_t v = bits & ((1u << n) - 1);
        bits >>= n;
        have -= n;
        return v;
    }
    int code(const Codes &h) {
        int c = 0, first = 0, at = 0;
        for (int i = 1; i < 16 && !bad; i++) {
            c |= (int)take(1);
            const int n = h.count[i];
            if (c - n < first) return h.sym[at + c - first];
            at += n;
            first = (first + n) << 1;
            c <<= 1;
        }
        return bad = true, 0;
    }
    void out(uint8_t b) {
        if (++made > most) {
            bad = true;
            return;
        }
        win[wp++] = b;
        if (wp == sizeof win) {
            if (!put(win, wp)) bad = true;
            wp = 0;
        }
    }
    void block() {
        static const uint16_t LB[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                      31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const uint8_t LE[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                     2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const uint16_t DB[] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                      33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                      1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        while (!bad) {
            const int s = code(lit);
            if (bad || s == 256) return;
            if (s < 256) {
                out((uint8_t)s);
                continue;
            }
            if (s > 285) return void(bad = true);
            int n = LB[s - 257] + (int)take(LE[s - 257]);
            const int d = code(dist);
            if (bad || d > 29) return void(bad = true);
            const uint32_t back = DB[d] + take(d < 4 ? 0 : (d >> 1) - 1);
            if (back > made) return void(bad = true);
            while (n-- && !bad) out(win[(wp - back) & 32767]);
        }
    }

  public:
    Inflate(FILE *file, uint64_t packed, uint64_t size, const Put &p) : f(file), left(packed), most(size), put(p) {}
    bool run() {
        uint8_t len[320];
        for (bool last = false; !last && !bad;) {
            last = take(1);
            const uint32_t kind = take(2);
            if (kind == 0) {
                bits = 0;
                have = 0;
                uint32_t n = byte();
                n |= (uint32_t)byte() << 8;
                uint32_t m = byte();
                m |= (uint32_t)byte() << 8;
                if (n != (m ^ 0xFFFF)) bad = true;
                while (n-- && !bad) {
                    const int b = byte();
                    if (!bad) out((uint8_t)b);
                }
            } else if (kind == 1) {
                for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
                lit.make(len, 288);
                memset(len, 5, 30);
                dist.make(len, 30);
                block();
            } else if (kind == 2) {
                static const uint8_t ORDER[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                const int nl = (int)take(5) + 257, nd = (int)take(5) + 1, nc = (int)take(4) + 4;
                if (nl > 286 || nd > 30) return false;
                memset(len, 0, sizeof len);
                for (int i = 0; i < nc; i++) len[ORDER[i]] = (uint8_t)take(3);
                if (lit.make(len, 19)) return false;
                memset(len, 0, sizeof len);
                for (int i = 0; i < nl + nd && !bad;) {
                    const int s = code(lit);
                    if (s < 16) {
                        len[i++] = (uint8_t)s;
                        continue;
                    }
                    if (s == 16 && !i) return false;
                    const uint8_t v = s == 16 ? len[i - 1] : 0;
                    int n = s == 16 ? 3 + (int)take(2) : s == 17 ? 3 + (int)take(3) : 11 + (int)take(7);
                    if (i + n > nl + nd) return false;
                    while (n--) len[i++] = v;
                }
                if (bad || !len[256]) return false;
                uint8_t dl[30];
                memcpy(dl, len + nl, nd);
                int r = lit.make(len, nl);
                if (r && (r < 0 || nl != lit.count[0] + lit.count[1])) return false;
                r = dist.make(dl, nd);
                if (r && (r < 0 || nd != dist.count[0] + dist.count[1])) return false;
                block();
            } else
                return false;
        }
        if (!bad && wp && !put(win, wp)) bad = true;
        return !bad && made == most;
    }
};

struct Entry {
    std::string name;
    uint64_t at, packed, size;
    uint32_t crc;
    bool plain;
};

inline bool good_name(const std::string &n) {
    if (n.empty() || n.size() > 200 || n[0] == '/' || n.back() == '/') return false;
    for (size_t a = 0; a <= n.size();) {
        size_t e = n.find('/', a);
        if (e == std::string::npos) e = n.size();
        const std::string p = n.substr(a, e - a);
        if (p.empty() || p == "." || p == ".." || p.size() > 100 || p[0] == ' ' || p.back() == ' ') return false;
        a = e + 1;
    }
    for (unsigned char c : n)
        if (c < 32 || c > 126 || strchr("\\:*?\"<>|", c)) return false;
    return true;
}

// The files of the zip under `strip`, without that part of the name. "" = fine, else what is wrong.
inline std::string read(FILE *f, const std::string &strip, std::vector<Entry> &out) {
    static const char *const BROKEN = "The zip is broken.";
    out.clear();
    if (fseek(f, 0, SEEK_END)) return BROKEN;
    const long end = ftell(f);
    if (end < 22) return BROKEN;
    const long tail = end < 65557 ? end : 65557;
    std::string b(tail, 0);
    if (fseek(f, end - tail, SEEK_SET) || fread(&b[0], 1, tail, f) != (size_t)tail) return BROKEN;
    auto u16 = [](const std::string &s, size_t i) {
        return (uint32_t)(uint8_t)s[i] | (uint32_t)(uint8_t)s[i + 1] << 8;
    };
    auto u32 = [&](const std::string &s, size_t i) { return u16(s, i) | u16(s, i + 2) << 16; };
    long e = tail - 22;
    while (e >= 0 && (u32(b, e) != 0x06054B50 || e + 22 + (long)u16(b, e + 20) != tail)) e--;
    if (e < 0) return BROKEN;
    const uint32_t n = u16(b, e + 10), dir = u32(b, e + 12), from = u32(b, e + 16);
    if (n == 0xFFFF || from == ~0u || (uint64_t)from + dir > (uint64_t)(end - tail + e) || dir > (8u << 20))
        return BROKEN;
    std::string d(dir, 0);
    if (fseek(f, (long)from, SEEK_SET) || fread(&d[0], 1, dir, f) != dir) return BROKEN;
    uint64_t all = 0;
    std::set<std::string> seen;
    size_t i = 0;
    for (uint32_t k = 0; k < n; k++) {
        if (i + 46 > d.size() || u32(d, i) != 0x02014B50) return BROKEN;
        const uint32_t flags = u16(d, i + 8), how = u16(d, i + 10), nl = u16(d, i + 28),
                       more = u16(d, i + 30) + u16(d, i + 32), mode = u32(d, i + 38) >> 28;
        if (i + 46 + nl + more > d.size()) return BROKEN;
        Entry x{d.substr(i + 46, nl), u32(d, i + 42), u32(d, i + 20), u32(d, i + 24), u32(d, i + 16), how == 0};
        i += 46 + nl + more;
        if (!x.name.empty() && x.name.back() == '/') continue;
        if (!good_name(x.name) || (mode && mode != 8)) return "The zip holds a file that is not allowed.";
        if (flags & 1 || (how != 0 && how != 8)) return "The zip is packed in a way VISL does not know.";
        if (x.name.compare(0, strip.size(), strip) || x.name.size() == strip.size()) continue;
        x.name.erase(0, strip.size());
        std::string low = x.name;
        for (char &c : low) c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
        if (!seen.insert(low).second) return BROKEN;
        all += x.size;
        if (x.size > ONE || all > MOST || out.size() >= FILES || (x.plain && x.packed != x.size))
            return "The mod is too big.";
        std::string h(30, 0); // the entry again, in front of its data
        if (fseek(f, (long)x.at, SEEK_SET) || fread(&h[0], 1, 30, f) != 30 || u32(h, 0) != 0x04034B50) return BROKEN;
        x.at += 30 + u16(h, 26) + u16(h, 28);
        if (x.at + x.packed > from) return BROKEN;
        out.push_back(x);
    }
    return out.empty() ? "There is nothing in the zip." : "";
}
inline bool one(FILE *f, const Entry &e, const Put &put) {
    if (fseek(f, (long)e.at, SEEK_SET)) return false;
    Crc c;
    const Put both = [&](const uint8_t *p, size_t n) { return c.add(p, n), put(p, n); };
    if (e.plain) {
        std::vector<uint8_t> b(65536);
        for (uint64_t left = e.size; left;) {
            const size_t k = left < b.size() ? (size_t)left : b.size();
            if (fread(b.data(), 1, k, f) != k || !both(b.data(), k)) return false;
            left -= k;
        }
    } else if (!std::make_unique<Inflate>(f, e.packed, e.size, both)->run())
        return false;
    return c.end() == e.crc;
}
} // namespace unzip
