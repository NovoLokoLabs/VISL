// .asi = the original Windows plugin (PE, x86-64) made for VISE. Laid out here as Windows would do it and connected to
// VISL's Windows part (win/win.cpp). Plain C++, the PC test uses the same code.
#pragma once
#include "plugs.hpp"
#include "../win/asi.h"
#include "game.hpp"
#include "art.hpp"
#include <cstddef>
#include <map>
namespace asi {
struct Sec {
    uint32_t vs, va, rs, ro;
    uint32_t flags;
};
struct Pe {
    uint64_t base = 0;
    uint32_t entry = 0, size = 0;
    uint32_t dir[16][2] = {};
    std::vector<Sec> s;
};
static const uint32_t TEB = ASI_TEB, PEB = 0x2000, PARAM = 0x2400, TLSV = 0x2800,
                      REST =
                          0x2C00; // behind the image: description, then what Windows keeps for a thread and a process
inline bool pe(plugs::Plug &p, Pe &h) {
    const std::string &f = p.file;
    using plugs::get;
    using plugs::no;
    uint32_t o = 0;
    uint16_t m = 0, n = 0, os = 0, mg = 0;
    if (f.size() < 256 || f[0] != 'M' || f[1] != 'Z' || !get(f, 0x3c, o) || o > f.size() - 0x108 ||
        memcmp(f.data() + o, "PE\0\0", 4))
        return no(p, "not a Windows .asi file");
    get(f, o + 4, m);
    get(f, o + 6, n);
    get(f, o + 20, os);
    const uint64_t q = o + 24ull;
    get(f, q, mg);
    if (m == 0x14c) return no(p, "made for 32-bit games, this game is 64-bit");
    if (m == 0xaa64) return no(p, "made for ARM computers");
    if (m != 0x8664 || mg != 0x20b || os < 240 || !n || n > 64) return no(p, "not a 64-bit Windows .asi");
    uint32_t dn = 0;
    get(f, q + 16, h.entry);
    get(f, q + 24, h.base);
    get(f, q + 56, h.size);
    get(f, q + 108, dn);
    for (uint32_t i = 0; i < dn && i < 16; i++) {
        get(f, q + 112 + 8 * i, h.dir[i][0]);
        get(f, q + 116 + 8 * i, h.dir[i][1]);
    }
    if (!h.size || h.size > (64u << 20) || h.entry >= h.size) return no(p, "the file is broken");
    for (int i = 0; i < n; i++) {
        Sec s;
        const uint64_t a = q + os + 40ull * i;
        if (!get(f, a + 8, s.vs) || !get(f, a + 12, s.va) || !get(f, a + 16, s.rs) || !get(f, a + 20, s.ro) ||
            !get(f, a + 36, s.flags))
            return no(p, "the file is cut off");
        if (!s.vs) s.vs = s.rs;
        if (s.rs > s.vs) s.rs = s.vs;
        if (s.va > h.size || s.vs > h.size - s.va || (s.rs && (s.ro > f.size() || s.rs > f.size() - s.ro)))
            return no(p, "the file is broken");
        h.s.push_back(s);
    }
    p.img.assign(h.size, 0);
    for (auto &s : h.s)
        if (s.rs) memcpy(&p.img[s.va], f.data() + s.ro, s.rs);
    return true;
}
template <class F> inline bool exports(const plugs::Plug &p, const Pe &h, F f) { // f(name, place)
    using plugs::get;
    uint32_t n = 0, fa = 0, na = 0, oa = 0, fn = 0;
    const uint32_t e = h.dir[0][0];
    if (!e || !get(p.img, e + 20ull, fn) || !get(p.img, e + 24ull, n) || !get(p.img, e + 28ull, fa) ||
        !get(p.img, e + 32ull, na) || !get(p.img, e + 36ull, oa) || n > 65536)
        return false;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t s = 0, a = 0;
        uint16_t k = 0;
        if (!get(p.img, na + 4ull * i, s) || !get(p.img, oa + 2ull * i, k) || k >= fn || !get(p.img, fa + 4ull * k, a))
            return false;
        if (a < h.size) f(plugs::text(p.img, s), a);
    }
    return true;
}
template <class F>
inline bool imports(const plugs::Plug &p, const Pe &h, F f) { // f(library, function, place of its address)
    using plugs::get;
    uint32_t d = h.dir[1][0];
    if (!d) return true;
    int t = 0;
    for (;; d += 20) {
        uint32_t a = 0, n = 0, ft = 0;
        if (!get(p.img, d, a) || !get(p.img, d + 12ull, n) || !get(p.img, d + 16ull, ft)) return false;
        if (!n || !ft) return true;
        const std::string lib = plugs::text(p.img, n);
        if (!a) a = ft;
        for (uint32_t i = 0;; i++) {
            uint64_t v = 0;
            if (++t > 20000 || !get(p.img, a + 8ull * i, v) || ft + 8ull * i + 8 > h.size) return false;
            if (!v) break;
            f(lib, v >> 63 ? "#" + std::to_string(v & 0xffff) : plugs::text(p.img, (v & 0x7fffffff) + 2), ft + 8 * i);
        }
    }
}
struct Tls {
    uint64_t a = 0, b = 0, idx = 0, calls = 0;
    uint32_t zero = 0;
};
inline bool tls(const plugs::Plug &p, const Pe &h, Tls &t) {
    using plugs::get;
    const uint32_t d = h.dir[9][0];
    if (!d) return true;
    if (!get(p.img, d, t.a) || !get(p.img, d + 8ull, t.b) || !get(p.img, d + 16ull, t.idx) ||
        !get(p.img, d + 24ull, t.calls) || !get(p.img, d + 32ull, t.zero))
        return false;
    return t.b >= t.a && t.b - t.a <= h.size && t.zero <= (1u << 20);
}
inline uint32_t lay(const Pe &h, const Tls &t, uint32_t names, uint32_t &tl, uint32_t &stub) {
    const uint32_t e = (h.size + 0xfffu) & ~0xfffu;
    tl = (e + REST + 63) & ~63u;
    stub = (uint32_t)((tl + (t.b - t.a) + t.zero + 63) & ~63ull);
    return stub + 128 + names;
}
inline uint32_t name_room(const plugs::Plug &p, const Pe &h) {
    uint32_t n = 0;
    imports(p, h, [&](const std::string &l, const std::string &f, uint32_t) {
        n += 48 + (uint32_t)(l.size() + f.size()) + 8;
    });
    return n;
}
// the mod's own small files go behind its image (p.own): u32 name length, u32 size, name, bytes. Names are inside the
// mod's folder, with /
inline bool own_name(const std::string &n) {
    if (n.empty() || n.size() > 158 || n[0] == '/' || n.back() == '/') return false;
    for (unsigned char c : n)
        if (c < 32 || c == ':' || c == '\\') return false;
    return ("/" + n + "/").find("/../") == std::string::npos && ("/" + n + "/").find("/./") == std::string::npos &&
           n.find("//") == std::string::npos;
}
inline bool own_add(plugs::Plug &p, const std::string &n, const std::string &d) {
    if (!own_name(n) || d.size() > ASI_FILE_MAX || p.n_own >= ASI_FILES / 2 ||
        p.own.size() + 8 + n.size() + d.size() > (1u << 20))
        return false;
    const uint32_t k[2] = {(uint32_t)n.size(), (uint32_t)d.size()};
    p.own.append((const char *)k, 8);
    p.own += n;
    p.own += d;
    p.n_own++;
    return true;
}
inline bool own_head(plugs::Plug &p, const std::string &n, const std::string &d, uint32_t size) {
    if (!own_name(n) || !size || p.n_own >= ASI_FILES - 16 || d.size() > 64 ||
        p.own.size() + 12 + n.size() + d.size() > (1u << 20))
        return false;
    const uint32_t k[3] = {(uint32_t)n.size(), ((uint32_t)d.size() + 4) | 0x80000000u, size};
    p.own.append((const char *)k, 8);
    p.own += n;
    p.own.append((const char *)&k[2], 4);
    p.own += d;
    p.n_own++;
    return true;
} // prefix only, with the logical size stored separately
// what the mod changed since: get(address, target, size) reads the game's memory. false = it was changing just now, or
// nothing new
struct Kept {
    std::string name, data;
    bool gone, dir;
};
template <class G> inline bool changed(plugs::Plug &p, G get, std::vector<Kept> &out) {
    asi_desc d, e;
    if (!p.desc || !get(p.desc, &d, sizeof d) || d.fseq & 1 || d.fseq == p.saved) return false;
    uint64_t a = d.files;
    std::vector<Kept> v;
    for (uint32_t i = 0; a; i++) {
        asi_file f;
        // file_new counts writable entries separately from the original read-only headers.
        if (i >= ASI_FILES + p.n_own || !get(a, &f, sizeof f)) return false;
        f.name[159] = 0;
        a = (uint64_t)f.next;
        if (!f.rev || !own_name(f.name) || f.n > ASI_FILE_MAX) continue;
        Kept k = {f.name, std::string(f.gone ? 0 : f.n, 0), f.gone != 0, f.dir != 0};
        if (k.data.size() && !get(f.data, &k.data[0], k.data.size())) return false;
        v.push_back(std::move(k));
    }
    if (!get(p.desc, &e, sizeof e) || e.fseq != d.fseq) return false;
    p.saved = d.fseq;
    out.swap(v);
    return true;
}
inline std::string lower(std::string s) {
    for (auto &c : s) c = (char)tolower((unsigned char)c);
    return s;
}
inline bool
says_vh(const std::string &f) { // the file speaks of ViceHook.dll: it uses it, or looks for it while it runs
    static const char K[] = "vicehook.dll";
    for (size_t i = 0; i + 24 <= f.size(); i++)
        if ((f[i] | 32) == 'v') {
            int a = 0, b = 0;
            while (a < 12 && (f[i + a] | 32) == (K[a] | 32)) a++;
            while (b < 12 && (f[i + 2 * b] | 32) == (K[b] | 32) && !f[i + 2 * b + 1]) b++;
            if (a == 12 || b == 12) return true;
        }
    return false;
}
inline bool says_sh(const std::string &f) {
    return f.find("shvi_plugin_load") != std::string::npos;
}
inline bool open(plugs::Plug &p) {
    p.art.clear();
    p.holes.clear();
    if (!p.game.empty()) {
        game::Image g;
        Pe q;
        if (game::read(p.game, g) && g.art && pe(p, q)) {
            for (auto &s : q.s)
                if (!(s.flags & 0xA0000000)) art::find(p.file, s.ro, s.rs, s.va, p.art);
            p.holes = art::holes(p.art);
            p.art_at = (uint32_t)p.own.size();
            p.own.append((const char *)p.art.data(), p.art.size() * sizeof(asi_art));
        }
    }
    p.lib_at = 0;
    if (!p.lib.empty()) {
        p.lib_at = (uint32_t)p.own.size();
        for (auto &x : p.lib) {
            p.own.append((const char *)&x.first, 8);
            p.own.append((const char *)&x.second, 4);
        }
    } // names of the files that stay on the disk
    Pe h;
    Tls t;
    if (!pe(p, h)) return false;
    p.init = p.shut = p.start_at = p.load = 0;
    p.vh = says_vh(p.file);
    p.sh = false;
    uint32_t sh = 0, sh_end = 0;
    bool uses = false;
    p.starts = 0;
    bool any = false;
    const bool ok = exports(p, h, [&](const std::string &n, uint32_t a) {
        any = true;
        if (n == "vise_plugin_init")
            p.init = a;
        else if (n == "vise_plugin_shutdown")
            p.shut = a;
        else if (n == "ViceHookOnLoad")
            p.load = a;
        else if (n == "shvi_plugin_load")
            sh = a;
        else if (n == "shvi_plugin_unload")
            sh_end = a;
    });
    if (sh && !p.init) {
        p.vh = p.sh = true;
        p.load = sh;
        p.shut = sh_end;
    }
    imports(p, h, [&](const std::string &l, const std::string &, uint32_t) { uses |= lower(l) == "vicehook.dll"; });
    (void)ok;
    (void)any;
    if (!p.init && !uses && !p.sh && !(p.vh && (p.load || h.entry)))
        return plugs::no(p, "not a VISE mod (no vise_plugin_init) and not one for ViceHook or ScriptHook VI: it "
                            "changes the Xbox game directly and needs a .visl version");
    if (!h.dir[5][0]) return plugs::no(p, "built without the list VISL needs to move it (relocations)");
    if (!imports(p, h, [](const std::string &, const std::string &, uint32_t) {}) || !tls(p, h, t))
        return plugs::no(p, "the file is broken");
    uint32_t a, b;
    p.size = ((lay(h, t, name_room(p, h), a, b) + 63) & ~63u) + (uint32_t)p.own.size();
    return true;
}
// what the linked Windows part offers: name -> address
struct Win {
    asi_win w = {};
    std::map<std::string, uint64_t> f;
};
inline bool win(const plugs::Plug &v, uint64_t where, Win &o) {
    using plugs::get;
    if (!get(v.img, where, o.w) || o.w.magic != ASI_MAGIC || o.w.n > 5000) return false;
    for (uint32_t i = 0; i < o.w.n; i++) {
        uint64_t n = 0, a = 0;
        if (!get(v.img, o.w.list - v.at + 16ull * i, n) || !get(v.img, o.w.list - v.at + 16ull * i + 8, a))
            return false;
        o.f[plugs::text(v.img, n - v.at)] = a;
    }
    return true;
}
// Windows keeps a thread's data behind gs, the PS5 does not: "mov reg, gs:[n]" becomes "mov reg, [our copy + n]", which
// is one or two bytes shorter
inline int threads(std::string &img, const Sec &s, uint32_t teb) {
    int n = 0;
    auto *b = (uint8_t *)&img[0];
    const uint32_t e = s.va + s.rs;
    for (uint32_t i = s.va; i + 9 <= e; i++) {
        if (b[i] != 0x65) continue;
        const bool wide = (b[i + 1] & 0xfb) == 0x48;
        const uint32_t k = i + (wide ? 2 : 1);
        if (b[k] != 0x8b || (b[k + 1] & 0xc7) != 4 || b[k + 2] != 0x25) continue;
        uint32_t d;
        memcpy(&d, b + k + 3, 4);
        if (d >= 0x1800) continue;
        const uint8_t reg = b[k + 1] & 0x38;
        const uint32_t end = k + 7;
        uint32_t j = i;
        if (wide) b[j++] = b[i + 1];
        b[j++] = 0x8b;
        b[j++] = reg | 5;
        const int32_t rel = (int32_t)(teb + d - (j + 4));
        memcpy(b + j, &rel, 4);
        j += 4;
        while (j < end) b[j++] = 0x90;
        n++;
        i = end - 1;
    }
    return n;
}
inline bool link(plugs::Plug &p, const Win &w, std::string &note) {
    using plugs::get;
    using plugs::no;
    Pe h;
    Tls t;
    if (!pe(p, h)) return false;
    if (!tls(p, h, t)) return no(p, "the file is broken");
    uint32_t tl = 0, stub = 0;
    const uint32_t total = lay(h, t, name_room(p, h), tl, stub), e = (h.size + 0xfffu) & ~0xfffu;
    const uint32_t own = (total + 63) & ~63u;
    if (own + p.own.size() != p.size) return no(p, "the file is broken");
    std::vector<std::pair<uint32_t, uint64_t>> put;
    std::string gone;
    int miss = 0;
    uint32_t at = stub + 128;
    p.img.resize(own, 0);
    p.img += p.own;
    auto w64 = [&](uint64_t o, uint64_t v) { memcpy(&p.img[o], &v, 8); };
    auto mov = [&](uint32_t &o, uint8_t a, uint8_t b, uint64_t v) {
        p.img[o++] = (char)a;
        p.img[o++] = (char)b;
        memcpy(&p.img[o], &v, 8);
        o += 8;
    };
    if (!imports(p, h, [&](const std::string &l, const std::string &f, uint32_t o) {
            auto i = w.f.find(f);
            if (i != w.f.end()) {
                put.push_back({o, i->second});
                return;
            }
            if (miss++ < 12) gone += " " + f;
            const std::string n = f + " (" + l + ")";
            const uint32_t s = at;
            memcpy(&p.img[at], n.c_str(), n.size() + 1);
            at += (uint32_t)n.size() + 1;
            at = (at + 7) & ~7u;
            const uint32_t c = at;
            mov(at, 0x48, 0xbf, p.at + e);
            mov(at, 0x48, 0xbe, p.at + s);
            mov(at, 0x48, 0xb8, w.w.missing);
            p.img[at++] = (char)0xff;
            p.img[at++] = (char)0xe0;
            put.push_back({o, p.at + c});
        }))
        return no(p, "the file is broken");
    if (miss)
        note = "Windows functions VISL does not have yet:" + gone +
               (miss > 12 ? " and " + std::to_string(miss - 12) + " more" : "") + ". It is ended if it calls one";
    const uint64_t move = p.at - h.base;
    for (uint64_t r = h.dir[5][0], z = r + h.dir[5][1]; r + 8 <= z;) {
        uint32_t pg = 0, sz = 0;
        if (!get(p.img, r, pg) || !get(p.img, r + 4, sz) || sz < 8 || sz > z - r) break;
        for (uint32_t i = 8; i + 2 <= sz; i += 2) {
            uint16_t v = 0;
            if (!get(p.img, r + i, v)) return no(p, "the file is broken");
            const uint64_t o = pg + (uint64_t)(v & 0xfff);
            if (v >> 12 == 0) continue;
            uint64_t q = 0;
            if (v >> 12 != 10 || o + 8 > h.size || !get(p.img, o, q))
                return no(p, "a kind of address VISL does not know");
            w64(o, q + move);
        }
        r += sz;
    }
    for (auto &x : put) w64(x.first, x.second);
    int gs = 0;
    for (auto &s : h.s)
        if (s.flags & 0x20000000) gs += threads(p.img, s, e + TEB);
    if (w.w.fast) {
        w64(stub + 120, w.w.fast);
        for (auto &s : h.s)
            if (s.flags & 0x20000000)
                for (uint32_t i = s.va; i + 7 <= s.va + s.rs; i++)
                    if ((uint8_t)p.img[i] == 0xb9 && !p.img[i + 2] && !p.img[i + 3] && !p.img[i + 4] &&
                        (uint8_t)p.img[i + 5] == 0xcd && p.img[i + 6] == 0x29) {
                        const int32_t rel = (int32_t)(stub + 120 - (i + 6));
                        p.img[i] = (char)0xff;
                        p.img[i + 1] = 0x15;
                        memcpy(&p.img[i + 2], &rel, 4);
                        p.img[i + 6] = (char)0x90;
                    }
    } // "mov ecx, n; int 29h" = Windows ends the program: here only the mod ends
    const uint64_t T = e + TEB;
    w64(T + 0x08, ~0ull >> 1);
    w64(T + 0x10, 0);
    w64(T + 0x30, p.at + T);
    w64(T + 0x40, 4242);
    w64(T + 0x48, 4243);
    w64(T + 0x58, p.at + e + TLSV);
    w64(T + 0x60, p.at + e + PEB);
    w64(e + PEB + 0x10, p.at);
    w64(e + PEB + 0x20, p.at + e + PARAM);
    w64(e + TLSV, p.at + tl);
    asi_desc d = {};
    d.image = p.at;
    d.size = h.size;
    d.entry = h.entry ? p.at + h.entry : 0;
    d.init = p.init ? p.at + p.init : 0;
    d.load = p.load;
    d.vh = p.sh ? 3 : p.vh;
    d.shut = p.shut ? p.at + p.shut : 0;
    if (h.dir[9][0]) {
        const uint64_t a = t.a - h.base, ix = t.idx - h.base;
        if (a > h.size || t.b - t.a > h.size - a || ix > h.size - 4) return no(p, "the file is broken");
        p.img.replace(tl, t.b - t.a, std::string(p.img, a, t.b - t.a));
        const uint32_t z = 0;
        memcpy(&p.img[ix], &z, 4);
        d.tls_from = t.a + move;
        d.tls_n = (uint32_t)(t.b - t.a);
        d.tls_zero = t.zero;
        if (t.calls) d.tls_calls = t.calls + move;
    }
    if (h.dir[3][0] && h.dir[3][0] <= h.size && h.dir[3][1] <= h.size - h.dir[3][0]) {
        d.pdata = h.dir[3][0];
        d.n_pdata = h.dir[3][1];
    }
    if (!p.game.empty()) { // the few pieces of the PC game it looks at
        game::Image g;
        if (!game::read(p.game, g)) return no(p, ("its .game file: " + g.err).c_str());
        if (!w.w.door || !p.game_at || p.game_at & 0xffff) return no(p, "no place for the pieces of the PC game");
        std::string list;
        size_t la = 0, ln = 0;
        for (size_t i = 0, a = own; i < p.n_own; i++) {
            uint32_t k[2];
            memcpy(k, &p.img[a], 8);
            const uint32_t n = k[1] & ~0x80000000u;
            if (!g.natives.empty() && !(k[1] >> 31) && p.img.substr(a + 8, k[0]) == g.natives) {
                la = a + 8 + k[0];
                ln = n;
                list = p.img.substr(la, ln);
            }
            a += 8 + k[0] + n;
        }
        if (!g.natives.empty() && !ln) return no(p, "the file with its game commands is missing");
        if (!game::set(g, p.img)) return no(p, g.err.c_str());
        if (g.words) {
            std::vector<std::pair<uint32_t, uint32_t>> code;
            for (auto &q : h.s)
                if (q.flags & 0x20000000) code.push_back({q.va, q.rs});
            if (!game::words(g, p.game_at, p.img, p.at, code)) return no(p, g.err.c_str());
        }
        if (!game::lay(g, p.game_at, w.w.door, list)) return no(p, g.err.c_str());
        p.moved = g.moved;
        d.screen = g.screen;
        if (g.art && (!w.w.art || !game::art(g, p.game_at, p.img, p.at, w.w.art))) return no(p, g.err.c_str());
        if (ln) {
            list.resize(ln, '\n');
            p.img.replace(la, ln, list);
        }
        p.pages.swap(g.page);
        d.game = p.game_at + GAME_LIST;
    }
    d.fonts = p.img.find("GdipCreateFont\0", 0, 15) != std::string::npos; // letters are needed: made ready at the start
    if (p.lib_at || !p.lib.empty()) {
        d.lib = p.at + own + p.lib_at;
        d.n_lib = (uint32_t)p.lib.size();
    }
    if (!p.art.empty()) {
        d.art = p.at + own + p.art_at;
        d.n_art = (uint32_t)p.art.size();
    }
    d.own = p.at + own;
    d.n_own = p.n_own;
    p.desc = p.at + e;
    p.saved = 0;
    snprintf(d.name, sizeof d.name, "%s", p.name.c_str());
    static_assert(sizeof d <= TEB, "");
    memcpy(&p.img[e], &d, sizeof d);
    uint32_t o = stub;
    const uint32_t a = o;
    mov(o, 0x48, 0xba, p.at + e);
    mov(o, 0x48, 0xb8, w.w.start);
    p.img[o++] = (char)0xff;
    p.img[o++] = (char)0xe0;
    o = (o + 15) & ~15u;
    const uint32_t b = o;
    mov(o, 0x48, 0xba, p.at + e);
    mov(o, 0x48, 0xb8, w.w.stop);
    p.img[o++] = (char)0xff;
    p.img[o++] = (char)0xe0;
    p.init = p.at + a;
    p.shut = p.at + b;
    return true;
}
} // namespace asi
