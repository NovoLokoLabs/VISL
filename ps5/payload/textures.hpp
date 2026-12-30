// Mod textures (.dgtex, made for VISE) -> one PS5 texture pool on the disk. Same record and key as in the mod; the
// pixels only lie in another order on the PS5: inside every 256 byte block of the big (64 KiB) tiles. Checked against
// real PS5 textures 2026-12-28 (tools/mkpool.py = the same in Python).
#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <unistd.h>
#endif
namespace textures {
static inline bool to_disk(FILE *f) { // the PS5 keeps new files in memory for minutes; after a hard restart they are
                                      // there, full of zeros (2026-12-28)
#ifdef _WIN32
    return !fflush(f);
#else
    return !fflush(f) && !fsync(fileno(f));
#endif
}
struct Item {
    std::string path;
    uint64_t key;
    uint8_t rec[16];
    uint32_t align, size, page;
    int e;
}; // e: bytes of one pixel block when the order changes, 0 = stays
static inline bool head(const std::string &path, Item &i) {
    uint8_t h[512];
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    const bool ok = fread(h, 1, 512, f) == 512;
    fseek(f, 0, SEEK_END);
    const long all = ftell(f);
    fclose(f);
    if (!ok || all < 512) return false;
    auto u = [&](int o) {
        uint32_t v;
        memcpy(&v, h + o, 4);
        return v;
    };
    const uint32_t pc = u(0x2C);
    uint64_t sum = 0;
    if (memcmp(h, "DGTX", 4) || u(4) != 2 || (u(8) != 1 && u(8) != 2) || (u(12) != 4096 && u(12) != 65536) || !pc ||
        pc > 32)
        return false;
    for (uint32_t k = 0; k < pc; k++) {
        const uint32_t n = u(0x30 + 4 * k);
        if (!n || n % 4096) return false;
        sum += n;
    }
    if (sum != u(0x28) || sum + 512 != (uint64_t)all || sum > (256u << 20)) return false;
    i.path = path;
    memcpy(&i.key, h + 0x10, 8);
    memcpy(i.rec, h + 0x18, 16);
    i.align = u(12);
    i.size = (uint32_t)sum;
    i.page = 0;
    i.e = 0;
    const uint32_t w = u(0x1C), fmt = w >> 3 & 127, mode = w >> 23;
    if (mode >> 1 & 15) return i.align == 4096; // 4 KiB tiles: the same on both
    if (fmt == 71 || fmt == 72 || fmt == 80 || fmt == 81)
        i.e = 8;
    else if (fmt == 77 || fmt == 78 || fmt == 83 || fmt == 84 || fmt == 95 || fmt == 96 || fmt == 98 || fmt == 99)
        i.e = 16;
    else
        return false;
    return true;
}
static inline void turn(uint8_t *d, size_t n, int e) { // Xbox / PC order -> PS5 order
    static const int8_t X8[5] = {1, -1, 2, 3, -2}, P8[5] = {1, -1, -2, 2, 3}, X16[4] = {1, -1, 2, -2},
                        P16[4] = {-1, -2, 1, 2};
    const int c = 256 / e, bits = e == 8 ? 5 : 4;
    const int8_t *X = e == 8 ? X8 : X16, *P = e == 8 ? P8 : P16;
    int o[32];
    uint8_t t[256];
    for (int i = 0; i < c; i++) {
        int p = 0;
        for (int a = 0; a < bits; a++)
            for (int b = 0; b < bits; b++)
                if (P[a] == X[b]) p |= (i >> b & 1) << a;
        o[p] = i;
    }
    for (size_t k = 0; k + 256 <= n; k += 256) {
        memcpy(t, d + k, 256);
        for (int p = 0; p < c; p++) memcpy(d + k + p * e, t + o[p] * e, e);
    }
}
// sorts and drops doubles; returns the head of the pool: "ETPF", list, keys
static inline std::string plan(std::vector<Item> &v, uint64_t &size) {
    std::stable_sort(v.begin(), v.end(), [](const Item &a, const Item &b) { return a.key < b.key; });
    v.erase(std::unique(v.begin(), v.end(), [](const Item &a, const Item &b) { return a.key == b.key; }), v.end());
    const uint32_t n = (uint32_t)v.size(), at = 16 + 24 * n, base = (at + 65535) & ~65535u, skip = base - at,
                   flags = 0x270;
    uint64_t o = base;
    std::string h("ETPF", 4);
    auto put = [&](const void *p, size_t k) { h.append((const char *)p, k); };
    put(&flags, 4);
    put(&n, 4);
    put(&skip, 4);
    for (Item &i : v) {
        o = (o + i.align - 1) & ~(uint64_t)(i.align - 1);
        i.page = (uint32_t)(o / 4096);
        uint32_t w;
        memcpy(&w, i.rec + 8, 4);
        w = (w & ~0x1fffffu) | i.page;
        memcpy(i.rec + 8, &w, 4);
        put(i.rec, 16);
        o += i.size;
    }
    for (Item &i : v) put(&i.key, 8);
    size = o;
    return o / 4096 < (1u << 21) ? h : std::string();
}
static inline bool write(const std::string &path, const std::vector<Item> &v, const std::string &head,
                         uint64_t size) { // a new file first: the game may still read the old one
    const std::string w = path + ".new";
    FILE *f = fopen(w.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(head.data(), 1, head.size(), f) == head.size();
    uint64_t o = head.size();
    std::vector<uint8_t> b, z(65536, 0);
    for (const Item &i : v) {
        const uint64_t to = (uint64_t)i.page * 4096;
        while (ok && o < to) {
            const size_t k = (size_t)std::min<uint64_t>(to - o, z.size());
            ok = fwrite(z.data(), 1, k, f) == k;
            o += k;
        }
        FILE *g = fopen(i.path.c_str(), "rb");
        if (!g)
            ok = false;
        else {
            fseek(g, 512, SEEK_SET);
            b.resize(1 << 20);
            for (uint32_t n = 0; ok && n < i.size;) {
                const size_t k = std::min<size_t>(b.size(), i.size - n);
                ok = fread(b.data(), 1, k, g) == k;
                if (ok && i.e) turn(b.data(), k, i.e);
                ok = ok && fwrite(b.data(), 1, k, f) == k;
                n += (uint32_t)k;
                o += k;
            }
            fclose(g);
        }
    }
    ok = to_disk(f) && ok;
    ok = !fclose(f) && ok && o == size;
    if (ok) {
        chmod(w.c_str(), 0666);
        remove(path.c_str());
        ok = !rename(w.c_str(), path.c_str());
    }
    if (!ok) remove(w.c_str());
    return ok;
}
static inline uint64_t sign(const std::vector<Item> &v,
                            const std::string &head) { // the same files again? then the pool on the disk is still good
    uint64_t h = 0xcbf29ce484222325ull;
    auto add = [&](const void *p, size_t n) {
        for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 0x100000001b3ull;
    };
    add(head.data(), head.size());
    for (const Item &i : v) {
        struct stat s;
        if (stat(i.path.c_str(), &s)) memset(&s, 0, sizeof s);
        const int64_t t = (int64_t)s.st_mtime;
        add(i.path.data(), i.path.size());
        add(&t, 8);
    }
    return h;
}
} // namespace textures
