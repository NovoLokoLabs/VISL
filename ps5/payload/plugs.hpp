// .visl = a plugin built for the PS5: a normal shared library (ELF, x86-64) with VISE's vise_plugin_init. Checked, laid
// out and connected here; plain C++, so the PC test uses the same code.
#pragma once
#include <map>
#include "../win/asi.h"
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
namespace plugs {
struct Plug {
    std::string name, path, file, img, err, own;
    uint64_t at = 0, init = 0, shut = 0, start_at = 0, extra = 0;
    uint32_t starts = 0, size = 0, n_own = 0, saved = 0;
    uint64_t desc = 0;
    uint32_t load = 0;
    bool vh = false, sh = false;
    std::string game;
    int moved = 0;
    uint64_t game_at = 0;
    std::map<uint64_t, uint32_t> lib;
    uint32_t lib_at = 0, art_at = 0;
    std::vector<asi_art> art;
    std::vector<std::pair<uint32_t, uint32_t>> holes;
    std::map<uint32_t, std::string> pages;
}; // init.. are places in the image until link(); vh: it is made for ViceHook.dll, load: its ViceHookOnLoad; sh: for
   // ScriptHook VI, load: its shvi_plugin_load
// "VPL1" behind the file (tools/mkvisl.py): the places of the game this mod uses and their marks, so VISL finds them in
// another version of the game too
struct Places {
    const uint32_t *row = nullptr;
    uint32_t rows = 0;
    const uint8_t *marks = nullptr;
    uint32_t n = 0;
    std::vector<uint32_t> hold;
};
inline bool places(const std::string &f, Places &p) {
    uint32_t t[3];
    if (f.size() < 12) return false;
    memcpy(t, &f[f.size() - 12], 12);
    if (t[2] != 0x314c5056u || (t[0] & 7) || (t[1] & 3) || (uint64_t)t[0] + t[1] + 12 > f.size()) return false;
    p.hold.resize((t[0] + t[1]) / 4 + 1);
    memcpy(p.hold.data(), &f[f.size() - 12 - t[0] - t[1]], t[0] + t[1]);
    p.marks = (const uint8_t *)p.hold.data();
    p.n = t[1];
    p.row = p.hold.data() + t[1] / 4;
    p.rows = t[0] / 8;
    return true;
}
struct Dyn {
    uint64_t sym = 0, str = 0, strsz = 0, rela = 0, relasz = 0, jmp = 0, jmpsz = 0, hash = 0, gnu = 0, ia = 0, iasz = 0,
             init = 0, relr = 0, relrsz = 0, rel = 0;
};
template <class T> inline bool get(const std::string &s, uint64_t o, T &v) {
    if (o > s.size() || s.size() - o < sizeof v) return false;
    memcpy(&v, s.data() + o, sizeof v);
    return true;
}
// Read the same inline command table during planning and linking. The
// high bit denotes a deferred asset, which has no inline TSV contents.
inline bool command_file(const Plug &p, std::string path, size_t &off, size_t &len) {
    auto canonical = [](std::string &s) {
        for (char &c : s) {
            if (c == '\\') c = '/';
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        }
    };
    canonical(path);
    size_t a = 0;
    for (uint32_t i = 0; i < p.n_own; i++) {
        uint32_t k[2];
        if (!get(p.own, a, k)) return false;
        a += 8;
        const size_t bytes = k[1] & 0x7fffffff;
        if (k[0] > p.own.size() - a || bytes > p.own.size() - a - k[0]) return false;
        std::string name = p.own.substr(a, k[0]);
        canonical(name);
        a += k[0];
        if (name == path) {
            if (!bytes || k[1] >> 31) return false;
            off = a;
            len = bytes;
            return true;
        }
        a += bytes;
    }
    return false;
}
inline std::string text(const std::string &s, uint64_t o) {
    std::string r;
    while (o < s.size() && s[o] && r.size() < 200) r += s[o++];
    return r;
}
struct Sym {
    uint32_t name;
    uint8_t info, other;
    uint16_t sec;
    uint64_t v, sz;
};
inline bool no(Plug &p, const std::string &e) {
    p.err = e;
    return false;
}
inline bool dyn(Plug &p, Dyn &d) {
    const std::string &f = p.file;
    uint16_t ty = 0, mc = 0, n = 0, es = 0;
    uint64_t ph = 0;
    if (f.size() < 64 || memcmp(f.data(),
                                "\x7f"
                                "ELF\2\1",
                                6))
        return no(p, f.size() > 1 && f[0] == 'M' && f[1] == 'Z'
                         ? "this is a Windows file with the wrong ending, not a .visl"
                         : "not a .visl file");
    get(f, 16, ty);
    get(f, 18, mc);
    get(f, 32, ph);
    get(f, 54, es);
    get(f, 56, n);
    if (ty != 3 || mc != 62 || es != 56 || !n || n > 32)
        return no(p, "not built as a PS5 plugin (x86-64 shared library)");
    uint64_t da = 0, dn = 0;
    p.img.clear();
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < n; i++) { // first the size, then the content
            uint32_t t = 0;
            uint64_t o = 0, v = 0, fs = 0, ms = 0;
            const uint64_t h = ph + 56ull * i;
            if (!get(f, h, t) || !get(f, h + 8, o) || !get(f, h + 16, v) || !get(f, h + 32, fs) || !get(f, h + 40, ms))
                return no(p, "the file is cut off");
            if (t == 7 && ms) return no(p, "it uses thread-local variables, VISL cannot give it those");
            if (t == 2) {
                da = v;
                dn = fs / 16;
            }
            if (t != 1 || !ms) continue;
            if (fs > ms || o > f.size() || fs > f.size() - o || v > (16u << 20) || ms > (16u << 20))
                return no(p, "the file is broken");
            if (!k) {
                if (v + ms > p.img.size()) p.img.resize(v + ms, 0);
            } else
                memcpy(&p.img[v], f.data() + o, fs);
        }
    if (p.img.empty() || !dn) return no(p, "the file has nothing to load");
    for (uint64_t i = 0; i < dn && i < 256; i++) {
        uint64_t t = 0, v = 0;
        if (!get(p.img, da + 16 * i, t) || !get(p.img, da + 16 * i + 8, v)) return no(p, "the file is broken");
        if (!t) break;
        switch (t) {
        case 5:
            d.str = v;
            break;
        case 6:
            d.sym = v;
            break;
        case 10:
            d.strsz = v;
            break;
        case 7:
            d.rela = v;
            break;
        case 8:
            d.relasz = v;
            break;
        case 23:
            d.jmp = v;
            break;
        case 2:
            d.jmpsz = v;
            break;
        case 4:
            d.hash = v;
            break;
        case 0x6ffffef5:
            d.gnu = v;
            break;
        case 25:
            d.ia = v;
            break;
        case 27:
            d.iasz = v;
            break;
        case 12:
            d.init = v;
            break;
        case 36:
            d.relr = v;
            break;
        case 35:
            d.relrsz = v;
            break;
        case 17:
            d.rel = v;
            break;
        }
    }
    if (!d.sym || !d.str || d.rel || d.relr || d.init)
        return no(p, "built in a way VISL does not know (build it with tools/mkvisl.py)");
    return true;
}
// read the file, find its two functions; the size is known afterwards
inline bool open(Plug &p) {
    Dyn d;
    if (!dyn(p, d)) return false;
    uint32_t cnt = 0;
    if (!d.hash || !get(p.img, d.hash + 4, cnt) || cnt > 65536)
        return no(p, "built without the list of names VISL needs (--hash-style=both)");
    for (uint32_t i = 1; i < cnt; i++) {
        Sym s;
        if (!get(p.img, d.sym + 24ull * i, s)) return no(p, "the file is broken");
        if (!s.sec || s.v >= p.img.size()) continue;
        const std::string n = text(p.img, d.str + s.name);
        if (n == "vise_plugin_init")
            p.init = s.v;
        else if (n == "vise_plugin_shutdown")
            p.shut = s.v;
        else if (n == "visl_win")
            p.extra = s.v;
    }
    if (!p.init) return no(p, "it has no vise_plugin_init");
    if (d.iasz && (d.iasz & 7 || d.ia > p.img.size() || d.iasz > p.img.size() - d.ia))
        return no(p, "the file is broken");
    p.start_at = d.ia;
    p.starts = (uint32_t)(d.iasz / 8);
    p.size = (uint32_t)p.img.size();
    return true;
}
// make the image ready for the address p.at; find(name) gives the address of a function, 0 = there is none
inline bool link(Plug &p, const std::function<uint64_t(const std::string &)> &find) {
    Dyn d;
    if (!dyn(p, d)) return false;
    std::string miss;
    int gone = 0;
    for (int t = 0; t < 2; t++)
        for (uint64_t a = t ? d.jmp : d.rela, e = a + (t ? d.jmpsz : d.relasz); a && a < e; a += 24) {
            uint64_t o = 0, in = 0, add = 0, v = 0;
            if (!get(p.img, a, o) || !get(p.img, a + 8, in) || !get(p.img, a + 16, add) || o > p.img.size() ||
                p.img.size() - o < 8)
                return no(p, "the file is broken");
            const uint32_t ty = (uint32_t)in;
            if (!ty) continue;
            if (ty == 8)
                v = p.at + add;
            else if (ty == 1 || ty == 6 || ty == 7) {
                Sym s;
                if (!get(p.img, d.sym + 24 * (in >> 32), s)) return no(p, "the file is broken");
                if (s.sec)
                    v = p.at + s.v;
                else {
                    const std::string n = text(p.img, d.str + s.name);
                    v = find(n);
                    if (!v && s.info >> 4 != 2) {
                        if (gone++ < 12) miss += " " + n;
                        continue;
                    }
                }
                if (ty == 1) v += add;
            } else
                return no(p, "a kind of address VISL does not know (" + std::to_string(ty) + ")");
            memcpy(&p.img[o], &v, 8);
        }
    if (gone) return no(p, "the PS5 does not have:" + miss + (gone > 12 ? " and more" : ""));
    p.init += p.at;
    if (p.shut) p.shut += p.at;
    if (p.starts) p.start_at += p.at;
    return true;
}
} // namespace plugs
