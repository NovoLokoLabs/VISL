// Whole pictures inside a DLL's read-only data: they can stay on the disk until the mod wants to see one. Plain C++,
// the PC test uses the same code.
#pragma once
#include "../win/asi.h"
#include <string>
#include <vector>
#include <cstring>
namespace art {
// the length of the picture that starts at a, or 0
inline size_t length(const uint8_t *d, size_t a, size_t end) {
    auto be = [&](size_t q, int n) {
        uint32_t v = 0;
        while (n--) v = v << 8 | d[q++];
        return v;
    };
    if (end - a > 40 && !memcmp(d + a, "\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16)) {
        for (size_t q = a + 8; q + 12 <= end;) {
            const uint32_t l = be(q, 4);
            const bool last = !memcmp(d + q + 4, "IEND", 4);
            if (l > end - q - 12) return 0;
            q += 12 + (size_t)l;
            if (last) return q - a;
        }
        return 0;
    }
    if (end - a < 40 || d[a] != 0xff || d[a + 1] != 0xd8 || d[a + 2] != 0xff) return 0;
    for (size_t p = a + 2; p + 4 < end && d[p] == 0xff;) {
        const uint8_t c = d[p + 1];
        if (c == 0xd9) return p + 2 - a;
        if (c == 0xff) {
            p++;
            continue;
        }
        if (c < 0xc0) return 0;
        p += 2 + be(p + 2, 2);
        if (c == 0xda)
            while (p + 1 < end &&
                   !(d[p] == 0xff && d[p + 1] && d[p + 1] != 0xff && (d[p + 1] < 0xd0 || d[p + 1] > 0xd7)))
                p++;
    }
    return 0;
}
// at: where [ro, ro + n) of the file lies in the image
inline void find(const std::string &f, uint32_t ro, uint32_t n, uint32_t at, std::vector<asi_art> &o) {
    const uint8_t *d = (const uint8_t *)f.data();
    if (ro > f.size() || n > f.size() - ro) return;
    const size_t end = (size_t)ro + n;
    for (size_t a = ro; a + 40 < end; a++) {
        if (d[a] != 0x89 && d[a] != 0xff) continue;
        if (const size_t l = length(d, a, end)) {
            o.push_back({at + (uint32_t)(a - ro), (uint32_t)l, (uint32_t)a});
            a += l - 1;
        }
    }
}
// the whole 16 KB pages that hold nothing but one picture; its first 64 and last 16 bytes stay, a mod may look at them
// to see what it is
inline std::vector<std::pair<uint32_t, uint32_t>> holes(const std::vector<asi_art> &v) {
    std::vector<std::pair<uint32_t, uint32_t>> h;
    for (auto &x : v) {
        const uint32_t a = (x.at + 64 + 0x3fff) & ~0x3fffu, b = (x.at + x.n - 16) & ~0x3fffu;
        if (x.n > 0x8000 && b > a) h.push_back({a, b});
    }
    return h;
}
} // namespace art
