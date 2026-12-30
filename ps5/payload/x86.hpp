// x86-64: how long an instruction is, and moving the first ones of a function elsewhere. Knows what functions start
// with; says no to the rest.
#pragma once
#include <cstdint>
#include <cstring>
namespace x86 {
struct Ins {
    int len, rel;
}; // rel: where a 4-byte distance to this instruction's end is, 0 = none
inline bool one(Ins &o, const uint8_t *b, int n) { // n bytes to look at
    int i = 0, op16 = 0, rexw = 0;
    o = {0, 0};
    for (; i < n; i++) {
        const uint8_t c = b[i];
        if (c == 0x66)
            op16 = 1;
        else if (c != 0xf2 && c != 0xf3 && c != 0x2e && c != 0x36 && c != 0x3e && c != 0x26 && c != 0x64 && c != 0x65)
            break;
    }
    if (i < n && (b[i] & 0xf0) == 0x40) rexw = b[i++] >> 3 & 1;
    if (i >= n) return false;
    const int iz = op16 && !rexw ? 2 : 4;
    int imm = 0;
    bool rm = true;
    uint8_t c = b[i++];
    auto map2 = [&](uint8_t d) {
        if ((d >= 0x70 && d <= 0x73) || d == 0xc2 || (d >= 0xc4 && d <= 0xc6)) {
            imm = 1;
            return true;
        }
        return (d >= 0x10 && d <= 0x17) || (d >= 0x28 && d <= 0x2f) || (d >= 0x40 && d <= 0x6f) ||
               (d >= 0x74 && d <= 0x76) || (d >= 0x7c && d <= 0x7f) || (d >= 0xd0 && d <= 0xfe);
    };
    if (c == 0xc5 || c == 0xc4) { // AVX
        int m = 1;
        if (c == 0xc4) {
            if (i >= n) return false;
            m = b[i++] & 31;
        }
        if (i + 1 >= n) return false;
        i++;
        const uint8_t d = b[i++];
        if (m == 1) {
            if (d == 0x77)
                rm = false;
            else if (!map2(d) && d != 0xae)
                return false;
        } else if (m == 3)
            imm = 1;
        else if (m != 2)
            return false;
    } else if (c == 0x0f) {
        if (i >= n) return false;
        const uint8_t d = b[i++];
        if (d == 0x38 || d == 0x3a) {
            if (i >= n) return false;
            i++;
            imm = d == 0x3a;
        } else if (d == 0xa4 || d == 0xac || d == 0xba)
            imm = 1;
        else if (d == 0x31 || d == 0xa2 || (d >= 0xc8 && d <= 0xcf))
            rm = false;
        else if (!map2(d) && !(d >= 0x18 && d <= 0x1f) && !(d >= 0x90 && d <= 0x9f) &&
                 !strchr("\xa3\xa5\xab\xad\xae\xaf\xb0\xb1\xb3\xb6\xb7\xb8\xbb\xbc\xbd\xbe\xbf\xc0\xc1\xc3\xc7", d))
            return false;
        if (!d) return false;
    } else if (c < 0x40) {
        const int k = c & 7;
        if (k == 4) {
            rm = false;
            imm = 1;
        } else if (k == 5) {
            rm = false;
            imm = iz;
        } else if (k > 5)
            return false;
    } else if ((c >= 0x50 && c <= 0x5f) || (c >= 0x90 && c <= 0x99) || c == 0xc9 || c == 0xa4 || c == 0xa5 ||
               c == 0xaa || c == 0xab)
        rm = false;
    else if (c == 0x68) {
        rm = false;
        imm = iz;
    } else if (c == 0x6a || c == 0xa8 || (c >= 0xb0 && c <= 0xb7)) {
        rm = false;
        imm = 1;
    } else if (c == 0xa9) {
        rm = false;
        imm = iz;
    } else if (c >= 0xb8 && c <= 0xbf) {
        rm = false;
        imm = rexw ? 8 : iz;
    } else if (c == 0xe8) {
        if (i + 4 > n) return false;
        o = {i + 4, i};
        return true;
    } else if (c == 0x69 || c == 0x81 || c == 0xc7)
        imm = iz;
    else if (c == 0x6b || c == 0x80 || c == 0x83 || c == 0xc0 || c == 0xc1 || c == 0xc6)
        imm = 1;
    else if (c == 0xf6 || c == 0xf7) {
        if (i >= n) return false;
        if (!(b[i] & 0x30)) imm = c == 0xf6 ? 1 : iz;
    } else if (c == 0xff) {
        if (i >= n || (b[i] >> 3 & 7) > 6 || (b[i] >> 3 & 7) == 4 || (b[i] >> 3 & 7) == 5) return false;
    } else if (c != 0x63 && !(c >= 0x84 && c <= 0x8b) && c != 0x8d && !(c >= 0xd0 && c <= 0xd3) && c != 0xfe)
        return false;
    if (rm) {
        if (i >= n) return false;
        const uint8_t m = b[i++];
        const int md = m >> 6, r = m & 7;
        if ((c == 0xc6 || c == 0xc7) && (m & 0x38)) return false;
        if (md != 3) {
            int base = r;
            if (r == 4) {
                if (i >= n) return false;
                base = b[i++] & 7;
            }
            if (md == 0 && r == 5) {
                o.rel = i;
                i += 4;
            } else if (md == 1)
                i++;
            else if (md == 2 || (md == 0 && r == 4 && base == 5))
                i += 4;
        }
    }
    i += imm;
    if (i > n || i > 15) return false;
    o.len = i;
    return true;
}
// at least 5 bytes from a function's start, to be run at "to": code + the jump back; 0 = cannot be moved
inline int move(const uint8_t *b, int n, uint64_t from, uint64_t to, uint8_t *out, int room, int &taken) {
    int i = 0;
    while (i < 5) {
        Ins k;
        if (!one(k, b + i, n - i) || i + k.len + 5 > room) return 0;
        memcpy(out + i, b + i, k.len);
        if (k.rel) {
            int32_t d;
            memcpy(&d, b + i + k.rel, 4);
            const uint64_t at = from + i + k.len + (int64_t)d;
            if (at >= from && at < from + 24) return 0;
            const int64_t e = (int64_t)(at - (to + i + k.len));
            if (e != (int32_t)e) return 0;
            d = (int32_t)e;
            memcpy(out + i + k.rel, &d, 4);
        }
        i += k.len;
    }
    const int64_t e = (int64_t)(from + i - (to + i + 5));
    if (e != (int32_t)e || i > 24) return 0;
    const int32_t d = (int32_t)e;
    out[i] = 0xe9;
    memcpy(out + i + 1, &d, 4);
    taken = i;
    return i + 5;
}
} // namespace x86
