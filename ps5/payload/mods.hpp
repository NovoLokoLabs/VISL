// VISL: the mods folder, the on/off list, the compiler and the web answers. Plain C++ so the PC test runs it too.
#pragma once
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include "Luau/Compiler.h"
struct Script {
    std::string name, path;
    bool lib;
};                         // name in the game: "MyMod/main", "MyMod/lib/pose", "lib/shared"
inline std::string g_game; // what the page says about a game version VISL does not know
struct Mod {
    std::string id;
    std::vector<Script> files;
    bool on;
    int scripts;
    std::vector<Script> plugs;
};                        // plugs: native plugins (.visl)
extern std::string g_dir; // /data/visl
inline std::mutex g_mu;
inline std::set<std::string> g_enabled;
inline std::deque<std::string> g_lines;
inline std::string g_state = "Waiting for GTA VI", g_crash; // g_crash: the warning on the page
void logf(const char *fmt, ...);

inline bool is_dir(const std::string &p) {
    struct stat s;
    return !stat(p.c_str(), &s) && S_ISDIR(s.st_mode);
}
inline std::vector<std::string> ls(const std::string &p) {
    std::vector<std::string> r;
    if (DIR *d = opendir(p.c_str())) {
        while (dirent *e = readdir(d))
            if (e->d_name[0] != '.') r.push_back(e->d_name);
        closedir(d);
    }
    std::sort(r.begin(), r.end());
    return r;
}
inline bool ends(const std::string &s, const char *e) {
    size_t n = strlen(e);
    return s.size() > n && !s.compare(s.size() - n, n, e);
}
inline bool read_file(const std::string &p, std::string &o, size_t max = 4 << 20) {
    FILE *f = fopen(p.c_str(), "rb");
    if (!f) return false;
    o.clear();
    struct stat s;
    if (!fstat(fileno(f), &s) && s.st_size > 0 && (uint64_t)s.st_size <= max) o.reserve((size_t)s.st_size + 1);
    char b[16384];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) && o.size() <= max) o.append(b, n);
    fclose(f);
    return o.size() <= max;
}
inline void add_scripts(std::vector<Script> &v, const std::string &dir, const std::string &name, bool lib,
                        int depth = 0) {
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f;
        if (ends(f, ".luau") || ends(f, ".lua")) {
            std::string n = name + f.substr(0, f.rfind('.'));
            if (n.size() < 95)
                v.push_back({n, p, lib});
            else
                logf("name too long, skipped: %s", p.c_str());
        } else if (depth < 3 && is_dir(p)) {
            if (!lib && f == "lib")
                add_scripts(v, p, name + "lib/", true, depth + 1);
            else if (lib)
                add_scripts(v, p, name + f + "/", true, depth + 1);
            else if (f == "scripts" && !depth)
                add_scripts(v, p, name, false, depth + 1);
        }
    }
}
// a .dll counts as a mod when it uses ViceHook.dll or is made for ScriptHook VI (helpers of other mods do not); the
// answer is kept until the file changes
constexpr int DLL_MAX = 64 << 20; // there are mods of more than 40 MB
// a mod with a .game file (fixes/<its folder>.game) looks for ViceHook.dll while it runs: there the name anywhere in
// the file is enough
inline bool has_game(const std::string &p) {
    const std::string r = g_dir + "/mods/";
    if (p.compare(0, r.size(), r)) return false;
    std::string n = p.substr(r.size());
    const size_t c = n.find('/');
    n = c == std::string::npos ? n.substr(0, n.size() - 4) : n.substr(0, c);
    return !access((g_dir + "/fixes/" + n + ".game").c_str(), F_OK);
}
inline bool vh_dll(const std::string &p) {
    if (!ends(p, ".dll")) return false;
    struct stat s;
    if (stat(p.c_str(), &s) || s.st_size < 1024 || s.st_size > DLL_MAX) return false;
    static std::mutex mu;
    static std::map<std::string, std::pair<uint64_t, bool>> had;
    std::lock_guard<std::mutex> l(mu);
    const bool game = has_game(p);
    const uint64_t key = ((uint64_t)s.st_mtime * 16777619u ^ (uint64_t)s.st_size) * 2 + game;
    auto i = had.find(p);
    if (i != had.end() && i->second.first == key) return i->second.second;
    // Don't read a large library on each scan just to reject it at the normal plugin limit.
    if (!game && s.st_size > (32 << 20) && ends(p, "/homestead.dll")) {
        logf("%s: skipped DLL (%llu bytes). Ordinary plugins have a 32 MiB limit and no .game profile was found",
             p.c_str(), (unsigned long long)s.st_size);
        had[p] = {key, false};
        return false;
    }
    bool yes = false;
    std::string f;
    if (read_file(p, f, DLL_MAX)) {
        auto u = [&](uint64_t o) {
            uint32_t v = 0;
            if (o + 4 <= f.size()) memcpy(&v, &f[o], 4);
            return v;
        };
        const uint64_t o = u(0x3c), n = u(o + 4) >> 16, sec = o + 24 + (u(o + 20) & 0xffff);
        auto at = [&](uint32_t a) {
            for (uint64_t k = 0; k < n && k < 64; k++) {
                const uint32_t va = u(sec + 40 * k + 12);
                if (a >= va && a - va < u(sec + 40 * k + 16)) return (uint64_t)u(sec + 40 * k + 20) + (a - va);
            }
            return (uint64_t)f.size();
        };
        if (u(o) == 0x4550) {
            const uint32_t dir = u(o + 24 + 120);
            for (int k = 0; dir && k < 256; k++) {
                const uint32_t w = u(at(dir + 20 * k) + 12);
                if (!w) break;
                const uint64_t q = at(w);
                yes |= q + 13 <= f.size() && !strncasecmp(&f[q], "ViceHook.dll", 13);
            }
        }
    }
    yes |= f.find("shvi_plugin_load") != std::string::npos || (game && f.find("ViceHook.dll") != std::string::npos);
    had[p] = {key, yes};
    return yes;
}
// native plugins: in the mod's folder, or in its plugins/ folder
inline void add_plugs(std::vector<Script> &v, const std::string &dir, const std::string &name, int depth = 0) {
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f;
        if (ends(f, ".visl") || ends(f, ".asi") || vh_dll(p)) {
            if (name.size() + f.size() < 48)
                v.push_back({name + f, p, false});
            else
                logf("name too long, skipped: %s", p.c_str());
        } else if (!depth && f == "plugins" && is_dir(p))
            add_plugs(v, p, name, 1);
    }
}
// a mod = a folder in mods/ (scripts in it or in its scripts/ folder, modules in lib/) or one single .luau file
inline std::vector<Mod> scan_mods() {
    std::vector<Mod> r;
    const std::string root = g_dir + "/mods";
    for (auto &f : ls(root)) {
        const std::string p = root + "/" + f;
        Mod m;
        m.scripts = 0;
        if (is_dir(p)) {
            m.id = f;
            add_scripts(m.files, p, f + "/", false);
            add_plugs(m.plugs, p, f + "/");
        } else if (ends(f, ".visl") || ends(f, ".asi") || vh_dll(p)) {
            m.id = f.substr(0, f.rfind('.'));
            if (f.size() < 48) m.plugs.push_back({f, p, false});
        } else if (ends(f, ".luau")) {
            m.id = f.substr(0, f.size() - 5);
            if (m.id.size() < 95) m.files.push_back({m.id, p, false});
        } else
            continue;
        for (auto &s : m.files) m.scripts += !s.lib;
        {
            std::lock_guard<std::mutex> l(g_mu);
            m.on = g_enabled.count(m.id) != 0;
        }
        r.push_back(std::move(m));
    }
    return r;
}
inline void load_enabled() {
    std::string t;
    read_file(g_dir + "/enabled.txt", t);
    std::lock_guard<std::mutex> l(g_mu);
    g_enabled.clear();
    size_t a = 0;
    while (a < t.size()) {
        size_t b = t.find('\n', a);
        if (b == std::string::npos) b = t.size();
        std::string s = t.substr(a, b - a);
        while (!s.empty() && (s.back() == '\r' || s.back() == ' ')) s.pop_back();
        if (!s.empty()) g_enabled.insert(s);
        a = b + 1;
    }
}
inline bool save_enabled() { // new file first, then take its place: never half a list
    std::string t;
    {
        std::lock_guard<std::mutex> l(g_mu);
        for (auto &s : g_enabled) t += s + "\n";
    }
    const std::string p = g_dir + "/enabled.txt", n = p + ".new";
    FILE *f = fopen(n.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(t.data(), 1, t.size(), f) == t.size();
#ifndef _WIN32
    ok = !fflush(f) && !fsync(fileno(f)) && ok; // else a hard restart leaves it full of zeros
#endif
    ok = !fclose(f) && ok;
#ifdef _WIN32
    remove(p.c_str());
#endif
    return ok && !rename(n.c_str(), p.c_str());
}
inline bool compile_text(std::string src, std::string &bc, std::string &err) {
    if (src.size() >= 3 && !src.compare(0, 3, "\xEF\xBB\xBF")) src.erase(0, 3);
    Luau::CompileOptions o;
    o.optimizationLevel = 1;
    o.debugLevel = 1;
    bc = Luau::compile(src, o);
    if (bc.empty() || !bc[0]) {
        err = bc.size() > 1 ? "line " + bc.substr(bc[1] == ':' ? 2 : 1) : "cannot compile";
        return false;
    }
    return true;
}
inline bool compile_file(const std::string &path, std::string &bc, std::string &err) {
    std::string src;
    if (!read_file(path, src)) {
        err = "cannot read the file";
        return false;
    }
    return compile_text(std::move(src), bc, err);
}
inline void load_crash() {
    std::string t;
    read_file(g_dir + "/crash.txt", t, 4096);
    std::lock_guard<std::mutex> l(g_mu);
    g_crash = t;
}
inline void set_crash(const std::string &t) {
    {
        std::lock_guard<std::mutex> l(g_mu);
        g_crash = t;
    }
    if (FILE *f = fopen((g_dir + "/crash.txt").c_str(), "wb")) {
        fwrite(t.data(), 1, t.size(), f);
        fclose(f);
    }
}
inline std::string js(const std::string &s) {
    std::string r = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            r += '\\';
            r += (char)c;
        } else if (c < 32) {
            char b[8];
            snprintf(b, sizeof b, "\\u%04x", c);
            r += b;
        } else
            r += (char)c;
    }
    return r + "\"";
}
inline std::string sets_json(const std::string &mod);
namespace clash {
inline std::vector<std::string> find(const std::vector<Mod> &mods);
} // namespace clash
namespace meter {
inline std::string json(const std::vector<Mod> &mods);
}                              // namespace meter
inline std::string version() { // "0.1.0", for the page: from the first line of this start's log file (the log on the
                               // page keeps only the last 200 lines)
    static std::mutex mu;
    static std::string v;
    std::lock_guard<std::mutex> l(mu);
    if (!v.empty()) return v;
    char b[96] = "";
    if (FILE *f = fopen((g_dir + "/payload.log").c_str(), "rb")) {
        b[fread(b, 1, sizeof b - 1, f)] = 0;
        fclose(f);
    }
    if (const char *p = strstr(b, "VISL "))
        for (p += 5; isdigit((unsigned char)*p) || *p == '.'; p++) v += *p;
    return v;
}
// a mod's cover: a picture in its folder (or in its assets/ or images/ folder); for a mod that is one file, a picture
// with the same name next to it
struct Cover {
    std::string path, tag;
}; // tag: another one when the file changes
inline Cover cover_of(const std::string &id) {
    static const char *const NAMES[] = {"cover", "icon", "thumbnail", "thumb", "preview", "logo", "banner"},
                             *const KINDS[] = {".png", ".jpg", ".jpeg", ".webp"};
    auto low = [](std::string s) {
        for (auto &c : s) c = (char)tolower((unsigned char)c);
        return s;
    };
    auto good = [](const std::string &p, Cover &o) {
        struct stat s;
        if (stat(p.c_str(), &s) || !S_ISREG(s.st_mode) || s.st_size < 32 || s.st_size > (4 << 20)) return false;
        char b[40];
        snprintf(b, sizeof b, "%llx-%llx", (unsigned long long)s.st_mtime, (unsigned long long)s.st_size);
        o = {p, b};
        return true;
    };
    Cover c;
    const std::string root = g_dir + "/mods", dir = root + "/" + id;
    if (!is_dir(dir)) {
        for (auto k : KINDS)
            if (good(dir + k, c)) return c;
        return c;
    }
    const std::vector<std::string> top = ls(dir);
    std::vector<std::string> in = {dir};
    for (auto &f : top) {
        const std::string l = low(f);
        if (l == "assets" || l == "images") in.push_back(dir + "/" + f);
    }
    for (auto &d : in) {
        std::map<std::string, std::string> fs;
        for (auto &f : d == dir ? top : ls(d))
            if (f.size() < 16) fs.emplace(low(f), f);
        for (auto n : NAMES)
            for (auto k : KINDS) {
                auto f = fs.find(std::string(n) + k);
                if (f != fs.end() && good(d + "/" + f->second, c)) return c;
            }
    }
    return c;
}
inline const char *
picture_type(const std::string &b) { // by what is in it, not by its name; nullptr = not a picture or too big to show
    auto u = [&](size_t i) { return i < b.size() ? (unsigned)(unsigned char)b[i] : 0u; };
    unsigned w = 0, h = 0;
    const char *t = nullptr;
    if (b.size() > 24 && !b.compare(0, 8, "\x89PNG\r\n\x1a\n", 8)) {
        t = "image/png";
        w = u(16) << 24 | u(17) << 16 | u(18) << 8 | u(19);
        h = u(20) << 24 | u(21) << 16 | u(22) << 8 | u(23);
    } else if (b.size() > 24 && u(0) == 0xFF && u(1) == 0xD8) {
        t = "image/jpeg";
        for (size_t i = 2; i + 9 < b.size() && u(i) == 0xFF;) {
            const unsigned m = u(i + 1);
            if (m == 0xFF) {
                i++;
                continue;
            }
            if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
                h = u(i + 5) << 8 | u(i + 6);
                w = u(i + 7) << 8 | u(i + 8);
                break;
            }
            i += 2 + (u(i + 2) << 8 | u(i + 3));
        }
    } else if (b.size() > 30 && !b.compare(0, 4, "RIFF") && !b.compare(8, 4, "WEBP")) {
        t = "image/webp";
        if (!b.compare(12, 4, "VP8X")) {
            w = 1 + (u(24) | u(25) << 8 | u(26) << 16);
            h = 1 + (u(27) | u(28) << 8 | u(29) << 16);
        } else if (!b.compare(12, 4, "VP8 ")) {
            w = (u(26) | u(27) << 8) & 0x3FFF;
            h = (u(28) | u(29) << 8) & 0x3FFF;
        } else if (!b.compare(12, 4, "VP8L")) {
            const unsigned v = u(21) | u(22) << 8 | u(23) << 16 | u(24) << 24;
            w = 1 + (v & 0x3FFF);
            h = 1 + (v >> 14 & 0x3FFF);
        }
    }
    return t && w && h && w <= 4096 && h <= 4096 ? t : nullptr;
}
// GTA VI has three ids, one for each region. The code of a version is the same in all of them; if it is not, the marks
// of the code say so.
inline const char *const TITLES[] = {"PPSA38500", "PPSA01547", "PPSA29660"};
inline std::atomic<int> g_title{0};
inline const char *title() {
    return TITLES[g_title];
}
inline std::string g_about; // a test's own file instead of the console's
inline std::string about() {
    return g_about.empty() ? std::string("/user/appmeta/") + title() + "/param.json" : g_about;
}                               // the console's own notes on the installed game
inline void title_installed() { // the one that is on this console
    for (int i = 0; i < 3; i++)
        if (!access((std::string("/user/appmeta/") + TITLES[i] + "/param.json").c_str(), F_OK)) {
            g_title = i;
            return;
        }
}
inline std::string game_version() { // "01.002.001" as installed now, "" = not known
    std::string s;
    if (FILE *f = fopen(about().c_str(), "rb")) {
        char b[16384];
        s.assign(b, fread(b, 1, sizeof b, f));
        fclose(f);
    }
    size_t p = s.find("\"contentVersion\"");
    if (p == std::string::npos) return "";
    p += 16;
    while (p < s.size() && (isspace((unsigned char)s[p]) || s[p] == ':')) p++;
    if (p >= s.size() || s[p] != '"') return "";
    std::string v;
    for (p++; p < s.size() && v.size() < 16 && (isdigit((unsigned char)s[p]) || s[p] == '.'); p++) v += s[p];
    return v;
}
inline std::string status_json() {
    std::string r = "{\"mods\":[";
    bool first = true;
    const std::vector<Mod> all = scan_mods();
    const std::vector<std::string> cl = clash::find(all);
    for (auto &m : all) {
        r += (first ? "" : ",") + std::string("{\"id\":") + js(m.id) + ",\"on\":" + (m.on ? "true" : "false") +
             ",\"scripts\":" + std::to_string(m.scripts + (int)m.plugs.size()) +
             ",\"cover\":" + js(cover_of(m.id).tag) + ",\"set\":" + (sets_json(m.id).size() > 2 ? "true" : "false") +
             "}";
        first = false;
    }
    const std::string gv = game_version();
    std::lock_guard<std::mutex> l(g_mu);
    r += "],\"clash\":[";
    for (size_t i = 0; i < cl.size(); i++) r += (i ? "," : "") + js(cl[i]);
    r += "],\"time\":" + meter::json(all) + ",\"crash\":" + js(g_crash) + ",\"game\":" + js(g_game) +
         ",\"state\":" + js(g_state) + ",\"version\":" + js(version()) + ",\"game_version\":" + js(gv) +
         ",\"folder\":" + js(g_dir + "/mods") + ",\"log\":[";
    first = true;
    for (auto &s : g_lines) {
        r += (first ? "" : ",") + js(s);
        first = false;
    }
    return r + "]}";
}
inline std::string undo_pct(const std::string &s) {
    std::string r;
    for (size_t i = 0; i < s.size(); i++)
        if (s[i] == '%' && i + 2 < s.size()) {
            r += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else
            r += s[i];
    return r;
}
inline std::map<std::string, std::string> g_sets,
    g_chosen; // script -> what it lets the player set (its own JSON list) | what was chosen since, "id tab value" lines
inline std::set<std::string>
    g_live; // scripts that told their settings since the game started: only those can be sent something
// the settings are kept on the disk too: they can be seen and changed while the game is closed, a script gets what was
// chosen when it runs again. All with g_mu held
namespace sets {
inline std::string path(const std::string &script, const char *end) {
    std::string n;
    for (char c : script) n += c == '/' ? '~' : c;
    return g_dir + "/saves/settings/" + n + end;
}
inline void store(const std::string &p, const std::string &t) {
    if (t.empty()) {
        remove(p.c_str());
        return;
    }
    const std::string w = p + ".new";
    FILE *f = fopen(w.c_str(), "wb");
    if (!f) return;
    bool ok = fwrite(t.data(), 1, t.size(), f) == t.size();
#ifndef _WIN32
    ok = !fflush(f) && !fsync(fileno(f)) && ok;
#endif
    ok = !fclose(f) && ok;
#ifdef _WIN32
    remove(p.c_str());
#endif
    if (ok) rename(w.c_str(), p.c_str());
}
inline bool list(const std::string &t) {
    return t.size() > 3 && t.front() == '[' && t.back() == ']';
}
// a new value into the script's own list. false = no such setting, or a value of another kind
inline bool put(std::string &t, const std::string &id, const std::string &v) {
    size_t i = 0;
    auto word = [&](std::string &o) {
        o.clear();
        if (i >= t.size() || t[i] != '"') return false;
        const size_t a = i++;
        while (i < t.size() && t[i] != '"') i += t[i] == '\\' ? 2 : 1;
        if (i >= t.size()) return false;
        o = t.substr(a, ++i - a);
        return true;
    };
    auto gap = [&] {
        while (i < t.size() && isspace((unsigned char)t[i])) i++;
    };
    const std::string want = js(id);
    if (!list(t)) return false;
    i = 1;
    for (;;) {
        gap();
        if (i < t.size() && t[i] == ',') {
            i++;
            continue;
        }
        if (i >= t.size() || t[i] != '{') return false;
        i++;
        bool mine = false;
        size_t from = 0, len = 0;
        std::string kind;
        for (;;) {
            gap();
            if (i < t.size() && t[i] == ',') {
                i++;
                continue;
            }
            if (i < t.size() && t[i] == '}') {
                i++;
                break;
            }
            std::string k;
            if (!word(k)) return false;
            gap();
            if (i >= t.size() || t[i] != ':') return false;
            i++;
            gap();
            const size_t a = i;
            std::string x;
            if (i < t.size() && t[i] == '"') {
                if (!word(x)) return false;
            } else {
                int deep = 0;
                while (i < t.size() && (deep || (t[i] != ',' && t[i] != '}'))) {
                    if (t[i] == '"') {
                        if (!word(x)) return false;
                        continue;
                    }
                    deep += t[i] == '[' || t[i] == '{';
                    deep -= t[i] == ']' || t[i] == '}';
                    i++;
                }
                x = t.substr(a, i - a);
            }
            if (k == "\"id\"")
                mine = x == want;
            else if (k == "\"kind\"")
                kind = x;
            else if (k == "\"value\"")
                from = a, len = i - a;
        }
        if (!mine) continue;
        if (!from) return false;
        std::string n = js(v);
        if (kind == "\"switch\"") {
            if (v != "0" && v != "1") return false;
            n = v == "1" ? "true" : "false";
        }
        if (kind == "\"slider\"") {
            char *e = nullptr;
            const double d = strtod(v.c_str(), &e);
            if (v.empty() || *e || !(d > -1e15 && d < 1e15) ||
                v.find_first_not_of("-.0123456789e+") != std::string::npos)
                return false;
            char b[40];
            snprintf(b, sizeof b, "%.10g", d);
            n = b;
        }
        t.replace(from, len, n);
        return true;
    }
}
// every setting only once, the newest value
inline void wait(std::string &t, const std::string &id, const std::string &v) {
    const std::string k = id + "\t";
    for (size_t a = 0; a < t.size();) {
        const size_t e = t.find('\n', a);
        if (e == std::string::npos) break;
        if (!t.compare(a, k.size(), k))
            t.erase(a, e + 1 - a);
        else
            a = e + 1;
    }
    if (t.size() < 16384) t += k + v + "\n";
}
inline bool choose(const std::string &script, const std::string &id, const std::string &v) {
    auto s = g_sets.find(script);
    if (s == g_sets.end() || !put(s->second, id, v)) return false;
    std::string &w = g_chosen[script];
    wait(w, id, v);
    store(path(script, ".wait"), w);
    if (!g_live.count(script)) store(path(script, ".json"), s->second);
    return true;
}
inline void told(const std::string &script,
                 const std::string &t) { // from the script itself; what still waits for it stays on top
    if (script.find("..") != std::string::npos) return;
    if (!list(t)) {
        g_sets.erase(script);
        g_live.erase(script);
        store(path(script, ".json"), "");
        return;
    }
    std::string n = t;
    auto w = g_chosen.find(script);
    if (w != g_chosen.end())
        for (size_t a = 0; a < w->second.size();) {
            const size_t e = w->second.find('\n', a), k = w->second.find('\t', a);
            if (e == std::string::npos || k > e) break;
            put(n, w->second.substr(a, k - a), w->second.substr(k + 1, e - k - 1));
            a = e + 1;
        }
    const bool other = g_sets[script] != n;
    g_sets[script] = n;
    g_live.insert(script);
    if (other) store(path(script, ".json"), n);
}
// what comes with VISL itself for mods of the Community tab (fixes/public): file name, text. A file of the same name in
// /data/visl/fixes is used in its place
inline std::vector<std::pair<std::string, std::string>> g_own_fixes;
// at the start: what the mods told the last time; for one that never ran, the list next to its fix (fixes/<script, ~
// for />.settings)
inline void load() {
#ifdef _WIN32
    mkdir((g_dir + "/saves").c_str());
    mkdir((g_dir + "/saves/settings").c_str());
#else
    mkdir((g_dir + "/saves/settings").c_str(), 0777);
#endif
    for (int k = 0; k < 2; k++) {
        const std::string d = g_dir + (k ? "/fixes" : "/saves/settings");
        for (auto &f : ls(d)) {
            const size_t e = f.rfind('.');
            if (e == std::string::npos) continue;
            std::string n = f.substr(0, e), x = f.substr(e), t;
            for (auto &c : n)
                if (c == '~') c = '/';
            if (x != (k ? ".settings" : ".json") && (k || x != ".wait")) continue;
            if (!read_file(d + "/" + f, t)) continue;
            while (!t.empty() && isspace((unsigned char)t.back())) t.pop_back();
            if (x == ".wait") {
                if (!t.empty()) g_chosen[n] = t + "\n";
            } else if (list(t))
                g_sets.emplace(n, t);
        }
    }
    for (auto &f : g_own_fixes)
        if (f.first.size() > 9 && !f.first.compare(f.first.size() - 9, 9, ".settings")) {
            std::string n = f.first.substr(0, f.first.size() - 9), t = f.second;
            for (auto &c : n)
                if (c == '~') c = '/';
            while (!t.empty() && isspace((unsigned char)t.back())) t.pop_back();
            if (list(t)) g_sets.emplace(n, t);
        }
}
} // namespace sets
inline std::string sets_json(const std::string &mod) {
    std::string r = "{";
    std::lock_guard<std::mutex> l(g_mu);
    for (auto &s : g_sets)
        if (s.first == mod || !s.first.compare(0, mod.size() + 1, mod + "/"))
            r += (r.size() > 1 ? "," : "") + js(s.first) + ":" + s.second;
    return r + "}";
}
struct Reply {
    const char *code, *type;
    std::string body;
};
extern const char g_page[], g_font[];
extern const unsigned g_page_len, g_font_len;
inline Reply answer(const std::string &req) { // req = the whole request head
    const size_t a = req.find(' '), b = a == std::string::npos ? a : req.find(' ', a + 1);
    if (b == std::string::npos) return {"400 Bad Request", "text/plain", "bad request"};
    const std::string how = req.substr(0, a), url = req.substr(a + 1, b - a - 1);
    if (how == "GET" && url == "/") return {"200 OK", "text/html; charset=utf-8", std::string(g_page, g_page_len)};
    if (how == "GET" && !url.compare(0, 7, "/cover?")) { // /cover?tag&id ; the id must be one of the mods, the file is
                                                         // found here and not named by the page
        const size_t i = url.find('&');
        const std::string id = i == std::string::npos ? "" : undo_pct(url.substr(i + 1));
        bool known = false;
        for (auto &m : scan_mods()) known |= m.id == id;
        std::string b;
        const Cover c = known ? cover_of(id) : Cover();
        const char *t = !c.path.empty() && read_file(c.path, b) ? picture_type(b) : nullptr;
        if (!t) return {"404 Not Found", "text/plain", "no cover"};
        return {"200 OK", t, std::move(b)};
    }
    if (how == "GET" && url == "/font")
        return {"200 OK", "font/woff2", std::string(g_font, g_font_len)}; // Inter, see CREDITS.md
    if (how == "POST" &&
        !url.compare(0, 10, "/api/page?")) { // how smooth the page is on this PS5, for the maker: page.txt beside the
                                             // log, new with every start of the payload, 64 KB at most
        static std::mutex m;
        static size_t n = 0;
        std::lock_guard<std::mutex> l(m);
        std::string t = undo_pct(url.substr(10)).substr(0, 1000);
        for (char &c : t)
            if ((unsigned char)c < 32) c = ' ';
        if (n < 65536)
            if (FILE *f = fopen((g_dir + "/page.txt").c_str(), n ? "ab" : "wb")) {
                n += t.size() + 1;
                fprintf(f, "%s\n", t.c_str());
                fclose(f);
            }
        return {"200 OK", "text/plain", "ok"};
    }
    if (how == "GET" && url == "/api/status") return {"200 OK", "application/json", status_json()};
    if (how == "POST" && url == "/api/seen") {
        {
            std::lock_guard<std::mutex> l(g_mu);
            g_crash.clear();
        }
        remove((g_dir + "/crash.txt").c_str());
        remove((g_dir + "/newgame.txt").c_str());
        return {"200 OK", "application/json", status_json()};
    }
    if (how == "POST" &&
        !url.compare(0, 9, "/api/set?")) { // /api/set?on=1&id=MyMod ; the own header keeps other web pages out
        std::string low = req;
        for (auto &c : low) c = (char)tolower((unsigned char)c);
        if (low.find("\r\nx-visl: 1") == std::string::npos) return {"403 Forbidden", "text/plain", "no"};
        const size_t i = url.find("&id=");
        const std::string id = i == std::string::npos ? "" : undo_pct(url.substr(i + 4));
        const bool on = url.find("?on=1") != std::string::npos;
        bool known = false;
        for (auto &m : scan_mods()) known |= m.id == id;
        if (!known) return {"404 Not Found", "text/plain", "no such mod"};
        {
            std::lock_guard<std::mutex> l(g_mu);
            if (on)
                g_enabled.insert(id);
            else
                g_enabled.erase(id);
        }
        const bool ok = save_enabled();
        logf("%s: %s%s", id.c_str(), on ? "on" : "off", ok ? "" : " (could not be saved)");
        return {ok ? "200 OK" : "500 Internal Server Error", "application/json", status_json()};
    }
    if (how == "GET" && !url.compare(0, 14, "/api/settings?"))
        return {"200 OK", "application/json", sets_json(undo_pct(url.substr(14)))};
    if (how == "POST" && !url.compare(0, 12, "/api/choose?")) { // /api/choose?script&id&value, each %-coded
        std::string low = req;
        for (auto &c : low) c = (char)tolower((unsigned char)c);
        if (low.find("\r\nx-visl: 1") == std::string::npos) return {"403 Forbidden", "text/plain", "no"};
        const std::string q = url.substr(12);
        const size_t i = q.find('&'), k = i == std::string::npos ? i : q.find('&', i + 1);
        if (k == std::string::npos) return {"400 Bad Request", "text/plain", "bad request"};
        const std::string s = undo_pct(q.substr(0, i)), id = undo_pct(q.substr(i + 1, k - i - 1)),
                          v = undo_pct(q.substr(k + 1));
        for (unsigned char c : id + v)
            if (c < 32) return {"400 Bad Request", "text/plain", "bad request"};
        if (id.size() > 64 || v.size() > 200) return {"400 Bad Request", "text/plain", "too long"};
        std::lock_guard<std::mutex> l(g_mu);
        if (!sets::choose(s, id, v)) return {"404 Not Found", "text/plain", "no such setting"};
        return {"200 OK", "application/json", "{}"};
    }
    return {"404 Not Found", "text/plain", "not found"};
}
#include "clash.hpp"
#include "meter.hpp"
