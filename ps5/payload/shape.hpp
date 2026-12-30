// Mod shapes made for Xbox / PC hang the PS5's graphics chip. Its own files keep two rules, found by comparing
// (tools/window.py) and proven on the console 2026-12-28: every triangle carries the number of its group, and no corner
// lies more than 29 places behind the newest one of its group (else it is stored again). This rebuilds the groups of a
// .zdr that breaks them: same triangles, same corners, same place in the file; also the real centre and size of every
// group. (tools/regroup.py = the same in Python)
#pragma once
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <math.h>
#include <string.h>
#include <stdint.h>
namespace shape {
enum { WIN = 29 };
struct Tri {
    uint32_t v[3];
};
struct Group {
    std::vector<uint32_t> ref;
    std::vector<Tri> tri;
};
struct File { // every read is checked, a strange file only sets bad
    std::string &b;
    uint32_t ss = 0, gs = 0;
    bool bad = false;
    uint32_t u32(uint64_t o) {
        uint32_t v = 0;
        if (o + 4 > b.size())
            bad = true;
        else
            memcpy(&v, &b[o], 4);
        return v;
    }
    uint32_t s32(uint32_t o) {
        return o < ss ? u32(16ull + o) : (bad = true, 0);
    }
    uint32_t s16(uint32_t o) {
        const uint32_t v = s32(o & ~3u);
        return o & 2 ? v >> 16 : v & 0xffff;
    }
    uint32_t s8(uint32_t o) {
        return s32(o & ~3u) >> (o & 3) * 8 & 0xff;
    }
    uint32_t ptr(uint32_t o, uint32_t base, uint32_t size) {
        const uint32_t v = s32(o);
        if (s32(o + 4) || v < base || v - base >= size) {
            bad = true;
            return 0;
        }
        return v - base;
    }
    uint32_t sp(uint32_t o) {
        return ptr(o, 0x50000000u, ss);
    }
    uint32_t gp(uint32_t o) {
        return ptr(o, 0x60000000u, gs);
    }
    void put(uint32_t o, uint32_t v) {
        if (16ull + o + 4 <= b.size()) memcpy(&b[16 + o], &v, 4);
    }
};
struct Geo {
    uint32_t ib_at, ib, words, vb, desc, verts, pos, nrm, id;
};
static inline uint32_t half_up(double x) { // smallest 16 bit float that is not below x
    if (!(x > 0)) return 0;
    if (x > 65504) return 0x7bff;
    int e;
    frexp(x, &e);
    e -= 1;
    if (e < -14) e = -14;
    const double m = ceil(ldexp(x, 10 - e));
    return m >= 2048             ? (uint32_t)(e + 16) << 10
           : (uint32_t)m >= 1024 ? (uint32_t)(e + 15) << 10 | ((uint32_t)m - 1024)
                                 : (uint32_t)m;
}
static inline std::vector<Group> order(const std::vector<Tri> &T, uint32_t verts, int how) {
    std::vector<std::vector<uint32_t>> at(verts);
    std::vector<int> live(verts, 0), pos(verts, -1);
    std::vector<uint8_t> left(T.size(), 1);
    std::vector<uint32_t> seen(T.size(), 0);
    uint32_t mark = 0, seed = 0;
    for (uint32_t i = 0; i < T.size(); i++)
        for (int k = 0; k < 3; k++) {
            const uint32_t v = T[i].v[k];
            if ((k > 0 && v == T[i].v[0]) || (k > 1 && v == T[i].v[1])) continue;
            at[v].push_back(i);
            live[v]++;
        }
    std::vector<Group> G;
    Group cur;
    struct Cost {
        int n;
        uint32_t v[3];
        bool has(uint32_t x) const {
            for (int i = 0; i < n; i++)
                if (v[i] == x) return true;
            return false;
        }
    };
    auto close = [&] {
        if (!cur.tri.empty()) G.push_back(cur);
        for (uint32_t v : cur.ref) pos[v] = -1;
        cur.ref.clear();
        cur.tri.clear();
    };
    auto cost = [&](const Tri &t) {
        Cost c{};
        const int h = (int)cur.ref.size();
        for (uint32_t v : t.v)
            if (!c.has(v) && (pos[v] < 0 || pos[v] < h - WIN)) c.v[c.n++] = v;
        for (;;) {
            const int m = h + c.n - 1;
            Cost d = c;
            for (uint32_t v : t.v)
                if (!d.has(v) && pos[v] < m - WIN) d.v[d.n++] = v;
            if (d.n == c.n) return c;
            c = d;
        }
    };
    for (size_t n = T.size(); n; n--) {
        bool any = false;
        uint32_t bi = 0;
        Cost bc{};
        int bk[3] = {};
        if (!cur.tri.empty()) {
            mark++;
            const size_t h = cur.ref.size();
            for (size_t r = h > WIN + 1 ? h - (WIN + 1) : 0; r < h; r++)
                for (uint32_t i : at[cur.ref[r]]) {
                    if (!left[i] || seen[i] == mark) continue;
                    seen[i] = mark;
                    const Tri &t = T[i];
                    const Cost c = cost(t);
                    int old = (int)h, lo = 1 << 30, all = 0, kept = 0;
                    bool o = false;
                    for (uint32_t v : t.v) {
                        lo = std::min(lo, live[v]);
                        all += live[v];
                        if (!c.has(v)) {
                            kept += live[v];
                            old = o ? std::min(old, pos[v]) : pos[v];
                            o = true;
                        }
                    }
                    const int k[5][3] = {
                        {c.n, lo, old}, {c.n, old, lo}, {c.n, all, old}, {c.n - (lo == 1), old, 0}, {c.n, kept, old}};
                    if (!any || std::lexicographical_compare(k[how], k[how] + 3, bk, bk + 3)) {
                        any = true;
                        bi = i;
                        bc = c;
                        memcpy(bk, k[how], sizeof bk);
                    }
                }
        }
        if (!any) {
            while (!left[seed]) seed++;
            bi = seed;
            bc = cost(T[bi]);
        }
        const Tri &t = T[bi];
        if (cur.ref.size() + bc.n > 128 || cur.tri.size() == 128) {
            close();
            bc = cost(t);
        }
        for (uint32_t v : t.v)
            if (bc.has(v)) {
                pos[v] = (int)cur.ref.size();
                cur.ref.push_back(v);
                for (int i = 0; i < bc.n; i++)
                    if (bc.v[i] == v) {
                        for (int j = i + 1; j < bc.n; j++) bc.v[j - 1] = bc.v[j];
                        bc.n--;
                        break;
                    }
            }
        cur.tri.push_back({{(uint32_t)pos[t.v[0]], (uint32_t)pos[t.v[1]], (uint32_t)pos[t.v[2]]}});
        left[bi] = 0;
        for (int k = 0; k < 3; k++)
            if (!((k > 0 && t.v[k] == t.v[0]) || (k > 1 && t.v[k] == t.v[1]))) live[t.v[k]]--;
    }
    close();
    return G;
}
// -> 0 nothing to do, 1 repaired, -1 not a file this understands, -2 no room for the new groups (both: better not load
// it) mirror: the same model as in a mirror (z), for a left part that has to serve on the right. Groups, their centres
// and the boxes are made new, and the geometries get a number of their own.
static inline uint32_t flip_normal(uint32_t n) {
    double x = (n & 1023) / 1023.0 * 2 - 1, y = (n >> 10 & 1023) / 1023.0 * 2 - 1, z = 1 - fabs(x) - fabs(y);
    if (z < 0) {
        const double a = x;
        x = (1 - fabs(y)) * (a >= 0 ? 1 : -1);
        y = (1 - fabs(a)) * (y >= 0 ? 1 : -1);
    }
    z = -z;
    if (z < 0) {
        const double a = x;
        x = (1 - fabs(y)) * (a >= 0 ? 1 : -1);
        y = (1 - fabs(a)) * (y >= 0 ? 1 : -1);
    }
    auto q = [](double v) {
        const int i = (int)floor((v * .5 + .5) * 1023 + .5);
        return (uint32_t)(i < 0 ? 0 : i > 1023 ? 1023 : i);
    };
    return (n & 0xfff00000u) | q(x) | q(y) << 10;
}
static inline int fix(std::string &b, int *groups = 0, bool mirror = false) {
    File f{b};
    if (b.size() < 32 || f.u32(0) != 0x38435352u) return -1;
    f.ss = f.u32(8) & 0x7ffffff0u;
    f.gs = f.u32(12) & 0x7ffffff0u;
    if (16ull + f.ss + f.gs != b.size()) return -1;
    std::vector<Geo> geo;
    std::vector<uint32_t> ends{f.gs};
    for (uint32_t lod = 0; lod < 4; lod++) {
        if (!f.s32(80 + lod * 8)) continue;
        const uint32_t lp = f.sp(80 + lod * 8), n = f.s16(lp + 8), ml = f.sp(lp);
        for (uint32_t i = 0; i < n && !f.bad; i++) {
            const uint32_t m = f.sp(ml + i * 8), gl = f.sp(m + 8), k = f.s16(m + 16);
            for (uint32_t j = 0; j < k && !f.bad; j++) {
                Geo g;
                const uint32_t a = f.sp(gl + j * 8), vb = f.sp(a + 8), fmt = f.sp(vb + 64);
                g.desc = f.sp(a + 64);
                g.ib_at = f.sp(g.desc);
                g.ib = f.gp(g.ib_at + 24);
                g.words = f.s32(g.ib_at + 8);
                g.vb = f.gp(vb + 24);
                g.verts = f.s32(fmt + 0x138) >> 10;
                g.pos = f.s32(fmt);
                if (f.s8(fmt + 0xD0) != 8) return -1;
                g.nrm = f.s8(fmt + 0xD4) == 4 ? f.s32(fmt + 16) : 0;
                g.id = a + 48;
                if (mirror && !g.nrm) return -1;
                geo.push_back(g);
                ends.push_back(g.ib);
                ends.push_back(g.vb);
            }
        }
    }
    if (f.bad || geo.empty()) return -1;
    if (mirror) {
        const uint64_t B0 = 16ull + f.ss;
        std::vector<uint32_t> vs, is;
        for (const Geo &g : geo)
            if ((uint64_t)g.vb + g.pos + 8ull * g.verts > f.gs || (uint64_t)g.vb + g.nrm + 4ull * g.verts > f.gs ||
                (uint64_t)g.vb + 128 > f.gs || (uint64_t)g.ib + 12 > f.gs)
                return -1;
        for (const Geo &g : geo) {
            if (std::find(vs.begin(), vs.end(), g.vb) == vs.end()) {
                vs.push_back(g.vb);
                float lo, sc;
                memcpy(&lo, &b[B0 + g.vb + 96], 4);
                memcpy(&sc, &b[B0 + g.vb + 112], 4);
                lo = (float)-((double)lo + 16777215.0 * sc);
                memcpy(&b[B0 + g.vb + 96], &lo, 4);
                for (uint32_t v = 0; v < g.verts; v++) {
                    uint64_t q;
                    memcpy(&q, &b[B0 + g.vb + g.pos + 8ull * v], 8);
                    q ^= 0xffffff00ull;
                    memcpy(&b[B0 + g.vb + g.pos + 8ull * v], &q, 8);
                    uint32_t n;
                    memcpy(&n, &b[B0 + g.vb + g.nrm + 4ull * v], 4);
                    n = flip_normal(n);
                    memcpy(&b[B0 + g.vb + g.nrm + 4ull * v], &n, 4);
                }
            }
            if (std::find(is.begin(), is.end(), g.ib) == is.end()) {
                is.push_back(g.ib);
                const uint64_t I = B0 + g.ib;
                const uint32_t nc = f.u32(I) & 0x7fffffff, nt = f.u32(I + 4);
                if (nc >= 2048 || nt > 0xffff || 12 + 16ull * nc + 4ull * nt > g.words * 4ull ||
                    g.ib + g.words * 4ull > f.gs)
                    return -1;
                for (uint32_t t = 0; t < nt; t++) {
                    const uint64_t o = I + 12 + 16ull * nc + 4ull * t;
                    uint32_t x = f.u32(o);
                    x = (x & ~0x1fff80u) | (x >> 14 & 127) << 7 | (x >> 7 & 127) << 14;
                    memcpy(&b[o], &x, 4);
                } // the other way round, else it is seen from the inside
            }
            f.put(g.id, f.s32(g.id) ^ 0x5a17c300u);
        }
        auto turn = [&](uint32_t lo, uint32_t hi) {
            const uint32_t a = f.s32(lo), c = f.s32(hi);
            f.put(lo, c ^ 0x80000000u);
            f.put(hi, a ^ 0x80000000u);
        };
        f.put(40, f.s32(40) ^ 0x80000000u);
        turn(56, 72);
        for (uint32_t lod = 0; lod < 4; lod++) {
            if (!f.s32(80 + lod * 8)) continue;
            const uint32_t lp = f.sp(80 + lod * 8), n = f.s16(lp + 8), ml = f.sp(lp);
            for (uint32_t i = 0; i < n && !f.bad; i++) {
                const uint32_t m = f.sp(ml + i * 8), k = f.s16(m + 16);
                if (!f.s32(m + 24)) continue;
                const uint32_t box = f.sp(m + 24);
                for (uint32_t j = 0; j < k + 1; j++) turn(box + 32 * j + 8, box + 32 * j + 24);
            }
        }
        if (f.bad) return -1;
    }
    std::sort(ends.begin(), ends.end());
    const uint64_t B = 16ull + f.ss;
    struct Made {
        std::string b;
        uint32_t nt, nr, ng;
    };
    std::map<uint32_t, Made> made;
    bool wrong = mirror;
    int total = 0;
    for (const Geo &g : geo) {
        if (made.count(g.ib)) continue;
        const uint64_t I = B + g.ib;
        const uint32_t top = f.u32(I), nc = top & 0x7fffffff, nt = f.u32(I + 4), nr = f.u32(I + 8);
        if (f.bad || !(top >> 31) || !nc || nc >= 2048 || nt > 0xffff || nr > 0x10000 || g.verts > 0x10000 ||
            12 + 16ull * nc + 4ull * nt + 2ull * nr > g.words * 4ull || g.ib + g.words * 4ull > f.gs ||
            (uint64_t)g.vb + g.pos + 8ull * g.verts > f.gs)
            return -1;
        const uint64_t TT = I + 12 + 16 * nc, R = TT + 4 * nt;
        std::vector<Tri> T;
        T.reserve(nt);
        for (uint32_t c = 0; c < nc; c++) {
            const uint32_t w = f.u32(I + 12 + 16 * c), o = f.u32(I + 16 + 16 * c), rn = (w & 127) + 1,
                           tn = (w >> 7 & 127) + 1, fr = o & 0xffff, ft = o >> 16;
            if (fr + rn > nr || ft != T.size() || ft + tn > nt) return -1;
            uint32_t high = 0;
            for (uint32_t t = 0; t < tn; t++) {
                const uint32_t x = f.u32(TT + 4 * (ft + t)), q[3] = {x & 127, x >> 7 & 127, x >> 14 & 127};
                Tri r;
                if (x >> 21 != c) wrong = true;
                for (int k = 0; k < 3; k++) {
                    if (q[k] >= rn) return -1;
                    high = std::max(high, q[k]);
                    uint16_t v;
                    memcpy(&v, &b[R + 2 * (fr + q[k])], 2);
                    if (v >= g.verts) return -1;
                    r.v[k] = v;
                }
                if (high - std::min(q[0], std::min(q[1], q[2])) > WIN) wrong = true;
                T.push_back(r);
            }
        }
        if (T.size() != nt) return -1;
        const uint32_t room = *std::upper_bound(ends.begin(), ends.end(), g.ib) - g.ib;
        if (g.words * 4 > room) return -1;
        float lo[3], sc[3];
        memcpy(lo, &b[B + g.vb + 96], 12);
        memcpy(sc, &b[B + g.vb + 112], 12);
        auto at = [&](uint32_t v, double *p) {
            uint64_t q;
            memcpy(&q, &b[B + g.vb + g.pos + 8ull * v], 8);
            p[2] = (double)lo[0] + (double)(q >> 8 & 0xffffff) * sc[0];
            p[1] = (double)lo[1] + (double)((q & 0xff) | (q >> 32 & 0xffff) << 8) * sc[1];
            p[0] = (double)lo[2] + (double)(q >> 48) * sc[2];
        };
        Made m{};
        bool ok = false;
        for (int how = 0; how < 5 && !ok; how++) {
            const std::vector<Group> G = order(T, g.verts, how);
            size_t refs = 0;
            for (auto &x : G) refs += x.ref.size();
            const size_t len = (12 + 16 * G.size() + 4 * T.size() + 2 * refs + 15) & ~(size_t)15;
            if (len > room || G.size() >= 2048 || refs > 0xffff) continue;
            m.b.assign(len, 0);
            m.nt = nt;
            m.nr = (uint32_t)refs;
            m.ng = (uint32_t)G.size();
            auto w32 = [&](size_t o, uint32_t v) { memcpy(&m.b[o], &v, 4); };
            w32(0, 0x80000000u | m.ng);
            w32(4, nt);
            w32(8, m.nr);
            size_t pt = 12 + 16 * G.size(), pr = pt + 4 * T.size();
            uint32_t fr = 0, ft = 0;
            ok = true;
            for (uint32_t c = 0; c < G.size(); c++) {
                const Group &x = G[c];
                double mn[3] = {1e30, 1e30, 1e30}, mx[3] = {-1e30, -1e30, -1e30}, mid[3], p[3], rad = 0;
                uint32_t cell[3];
                for (uint32_t v : x.ref) {
                    at(v, p);
                    for (int k = 0; k < 3; k++) {
                        mn[k] = std::min(mn[k], p[k]);
                        mx[k] = std::max(mx[k], p[k]);
                    }
                }
                for (int k = 0; k < 3; k++) {
                    const double q = floor((mn[k] + mx[k]) / 2 * 16);
                    if (!(q >= -2048 && q <= 2047)) return -1;
                    cell[k] = (uint32_t)(int)(q + 2048);
                    mid[k] = (q + .5) / 16;
                }
                for (uint32_t v : x.ref) {
                    at(v, p);
                    rad = std::max(rad, sqrt((p[0] - mid[0]) * (p[0] - mid[0]) + (p[1] - mid[1]) * (p[1] - mid[1]) +
                                             (p[2] - mid[2]) * (p[2] - mid[2])));
                }
                w32(12 + 16 * c, (uint32_t)(x.ref.size() - 1) | (uint32_t)(x.tri.size() - 1) << 7 |
                                     half_up(rad + sqrt(3.0) / 2 / 16) << 16);
                w32(16 + 16 * c, fr | ft << 16);
                w32(20 + 16 * c, cell[0] | cell[1] << 12);
                w32(24 + 16 * c, cell[2]);
                for (const Tri &t : x.tri) {
                    w32(pt, t.v[0] | t.v[1] << 7 | t.v[2] << 14 | c << 21);
                    pt += 4;
                }
                for (uint32_t v : x.ref) {
                    const uint16_t s = (uint16_t)v;
                    memcpy(&m.b[pr], &s, 2);
                    pr += 2;
                }
                fr += (uint32_t)x.ref.size();
                ft += (uint32_t)x.tri.size();
            }
        }
        if (ok)
            for (size_t o = g.words * 4ull; o < m.b.size(); o++)
                if (b[I + o]) ok = false; // something else lives behind it
        if (!ok) m.b.clear();
        total += m.ng;
        made[g.ib] = std::move(m);
    }
    if (!wrong) return 0;
    for (auto &m : made)
        if (m.second.b.empty()) return -2;
    for (const Geo &g : geo) {
        const Made &m = made[g.ib];
        const uint64_t I = B + g.ib;
        memcpy(&b[I], m.b.data(), m.b.size());
        if (g.words * 4ull > m.b.size()) memset(&b[I + m.b.size()], 0, g.words * 4ull - m.b.size());
        f.put(g.ib_at + 8, (uint32_t)m.b.size() / 4);
        f.put(g.desc + 8, m.ng | m.nt << 16);
        f.put(g.desc + 12, m.nr << 8 | (f.s32(g.desc + 12) & 0xff));
    }
    if (groups) *groups = total;
    return 1;
}
} // namespace shape
