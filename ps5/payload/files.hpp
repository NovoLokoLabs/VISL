// game files a mod replaces: <mod>/mods/<place>/<path> = <place>:/<path> in the game (the folder layout of VISE's
// vise-vfs, MIT). Needs mods.hpp
#pragma once
#include "mods.hpp"
namespace files {
struct Item {
    std::string path, name, mod;
    uint64_t size;
};
inline std::string low(std::string s) {
    for (auto &c : s) c = c == '\\' ? '/' : (char)tolower((unsigned char)c);
    return s;
}
inline bool xbox_kind(const std::string &n) {
    const size_t d = n.rfind('.');
    return d != std::string::npos && n[d + 1] == 'z' && n.size() - d >= 4 && n.compare(d, 4, ".zip");
} // .zdr .ztd ...: made for the Xbox's graphics chip
inline void walk(std::vector<Item> &v, const std::string &dir, const std::string &name, const std::string &mod,
                 int depth) {
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f, n = name + low(f);
        if (is_dir(p)) {
            if (depth < 10) walk(v, p, n + "/", mod, depth + 1);
            continue;
        }
        if (xbox_kind(n) || ends(n, ".dgtex")) {
            logf("files: %s stays out: this kind only works from the stream folder", p.c_str());
            continue;
        }
        struct stat s;
        if (stat(p.c_str(), &s) || s.st_size <= 0) {
            logf("files: %s is empty or cannot be read", p.c_str());
            continue;
        }
        if (n.size() > 95) {
            logf("files: the name is too long, left out: %s", p.c_str());
            continue;
        }
        bool twice = false;
        for (auto &o : v)
            if (o.name == n) {
                logf("files: %s is in %s and in %s, the first one counts", n.c_str(), o.mod.c_str(), mod.c_str());
                twice = true;
                break;
            }
        if (!twice) v.push_back({p, n, mod, (uint64_t)s.st_size});
    }
}
inline void find(std::vector<Item> &v, const std::string &id) { // every folder in <mod>/mods/ is a place in the game;
                                                                // stream and textures have their own ways in
    const std::string d = g_dir + "/mods/" + id + "/mods";
    if (!is_dir(d)) return;
    for (auto &f : ls(d)) {
        const std::string n = low(f);
        if (n == "stream" || n == "textures" || !is_dir(d + "/" + f)) continue;
        walk(v, d + "/" + f, n + ":/", id, 0);
    }
}
} // namespace files
