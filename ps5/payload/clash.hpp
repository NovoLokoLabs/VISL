// Mods that are on together and want the same thing, for the page, before the game starts. Two sure kinds and one
// "can": the same game file replaced twice (one of them counts), and game commands where the last one to speak wins
// (weather, time, ..). The mods are only read: Luau text by the command's name or number, .asi / .visl by its number.
// Kept until a file or a switch changes.
#pragma once
#include "mods.hpp"
namespace clash {
static const char *const WHAT[] = {"change the weather",
                                   "change the time of day",
                                   "change the game speed",
                                   "change how your character looks",
                                   "change the colours of the picture",
                                   "change how many stars you can get",
                                   "change how many people are around",
                                   "change how much traffic there is"};
static const struct {
    int what;
    const char *name;
    uint64_t id;
} CALLS[] = {
    {0, "MISC::SET_WEATHER_TYPE", 0x01F6A4A5A6E8B0E5ull},
    {0, "MISC::SET_CURR_WEATHER_STATE", 0x5E2192A205C1C357ull},
    {0, "MISC::SET_RANDOM_WEATHER_TYPE", 0x1354C38D91A58041ull},
    {0, "MISC::_SET_WEATHER_TYPE_FROZEN", 0x247EEB5028B53208ull},
    {0, "MISC::_SET_WEATHER_SEASON", 0x297621194AA4E314ull},
    {1, "CLOCK::SET_CLOCK_TIME", 0x04D21127C5AD3A60ull},
    {1, "CLOCK::_SET_CLOCK_TIME_FROM_DAY_FRACTION", 0xB8D92EFD5703A770ull},
    {1, "CLOCK::ADVANCE_CLOCK_TIME_TO", 0x1772F4E2FE7B8AF5ull},
    {1, "CLOCK::PAUSE_CLOCK", 0x6D40C881B2E5A6F3ull},
    {2, "MISC::SET_TIME_SCALE", 0xAF7AB7A9697D509Full},
    {3, "PLAYER::SET_PLAYER_MODEL", 0x895CEAF912BFC7FFull},
    {4, "GRAPHICS::_SET_TIMECYCLE_MODIFIER_BY_HASH", 0xDF6B189FEBC2F881ull},
    {5, "PLAYER::SET_MAX_WANTED_LEVEL", 0x11DC91E6D75B42D3ull},
    {5, "PLAYER::_SET_MAX_WANTED_SCORE", 0xEA51341D15921F32ull},
    {6, "PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME", 0x20E10293D13ADD21ull},
    {6, "PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME", 0x5E3FC76785AA9EBCull},
    {7, "VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", 0x03D84ECC9F9C8B14ull},
    {7, "VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", 0x6F1E15F3E06E2BBBull},
};
inline std::string lower(std::string s) {
    for (auto &c : s) c = c == '\\' ? '/' : (char)tolower((unsigned char)c);
    return s;
}
inline std::string
no_comments(const std::string &s) { // Luau: -- to the end of the line, --[[ .. ]]; not inside "" or ''
    std::string r;
    r.reserve(s.size());
    char q = 0;
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (q) {
            r += c;
            if (c == '\\' && i + 1 < s.size())
                r += s[++i];
            else if (c == q || c == '\n')
                q = 0;
            continue;
        }
        if (c == '-' && i + 1 < s.size() && s[i + 1] == '-') {
            size_t e;
            if (!s.compare(i, 4, "--[[")) {
                e = s.find("]]", i);
                if (e != std::string::npos) e += 1;
            } else {
                e = s.find('\n', i);
                if (e != std::string::npos) e -= 1;
            }
            if (e == std::string::npos) break;
            i = e;
            continue;
        }
        if (c == '"' || c == '\'') q = c;
        r += c;
    }
    return r;
}
inline uint32_t wants(const std::string &path, bool text) { // one bit for each of WHAT
    std::string t;
    if (!read_file(path, t, 48u << 20)) return 0;
    uint32_t r = 0;
    std::string l;
    if (text) {
        t = no_comments(t);
        l = lower(t);
    }
    for (auto &c : CALLS) {
        if (r >> c.what & 1) continue;
        bool yes;
        if (text) {
            const std::string n = c.name;
            yes = false;
            for (size_t a = 0; !yes && (a = t.find(n, a)) != std::string::npos; a += n.size()) {
                const char e = a + n.size() < t.size() ? t[a + n.size()] : 0;
                yes = !(isalnum((unsigned char)e) || e == '_');
            }
            char h[24];
            snprintf(h, sizeof h, "%016llx", (unsigned long long)c.id);
            yes |= l.find(h) != std::string::npos;
        } else
            yes = t.find(std::string((const char *)&c.id, 8)) != std::string::npos;
        if (yes) r |= 1u << c.what;
    }
    return r;
}
inline void walk(std::vector<std::string> &v, const std::string &dir, const std::string &name, bool flat,
                 int depth = 0) {
    for (auto &f : ls(dir)) {
        const std::string p = dir + "/" + f;
        if (is_dir(p)) {
            if (depth < 10) walk(v, p, name + lower(f) + "/", flat, depth + 1);
        } else
            v.push_back(flat ? lower(f) : name + lower(f));
    }
}
inline std::string stamp(const std::string &p) {
    struct stat s;
    return stat(p.c_str(), &s) ? ""
                               : std::to_string((long long)s.st_mtime) + "/" + std::to_string((long long)s.st_size);
}
inline std::vector<std::string> find(const std::vector<Mod> &mods) { // what the page says, one line for each
    static std::mutex mu;
    static std::map<std::string, std::pair<std::string, uint32_t>> had;
    std::lock_guard<std::mutex> l(mu);
    std::vector<std::string> r;
    std::vector<const Mod *> on;
    for (auto &m : mods)
        if (m.on) on.push_back(&m);
    if (on.size() < 2) return r;
    std::map<std::string, std::vector<std::string>> file;
    std::vector<std::vector<std::string>> who(sizeof WHAT / sizeof *WHAT);
    for (auto *m : on) {
        const std::string d = g_dir + "/mods/" + m->id + "/mods";
        std::set<std::string> mine;
        if (is_dir(d))
            for (auto &f : ls(d))
                if (is_dir(d + "/" + f)) {
                    const std::string n = lower(f);
                    std::vector<std::string> v;
                    walk(v, d + "/" + f, n + ":/", n == "stream" || n == "textures");
                    mine.insert(v.begin(), v.end());
                }
        for (auto &f : mine) file[f].push_back(m->id);
        uint32_t w = 0;
        for (int k = 0; k < 2; k++)
            for (auto &s : k ? m->plugs : m->files) {
                const std::string t = stamp(s.path);
                auto &h = had[s.path];
                if (h.first != t) h = {t, wants(s.path, !k)};
                w |= h.second;
            }
        for (size_t i = 0; i < who.size(); i++)
            if (w >> i & 1) who[i].push_back(m->id);
    }
    auto names = [](const std::vector<std::string> &v) {
        std::string s;
        for (size_t i = 0; i < v.size(); i++) s += (i ? i + 1 == v.size() ? " and " : ", " : "") + v[i];
        return s;
    };
    std::map<std::string, std::pair<int, std::string>> same;
    for (auto &f : file)
        if (f.second.size() > 1) {
            auto &x = same[names(f.second)];
            if (!x.first++) x.second = f.first;
        }
    for (auto &s : same)
        r.push_back(s.first + " replace the same game file" +
                    (s.second.first > 1 ? "s (" + std::to_string(s.second.first) + ", such as " + s.second.second + ")"
                                        : " (" + s.second.second + ")") +
                    ". Only one of them will show. Turn one off.");
    std::map<std::string, std::vector<std::string>> can;
    for (size_t i = 0; i < who.size(); i++)
        if (who[i].size() > 1) can[names(who[i])].push_back(WHAT[i]);
    for (auto &c : can) {
        std::string s;
        for (size_t i = 0; i < c.second.size(); i++) {
            const std::string x = i ? c.second[i].substr(7) : c.second[i];
            s += (i ? i + 1 == c.second.size() ? " and " : ", " : "") + x;
        }
        r.push_back(c.first + " can both " + s + ". If something looks wrong, turn one off.");
    }
    for (auto &s : r) {
        size_t a;
        if (s.find(", ") < s.find(" can both ") && (a = s.find(" can both ")) != std::string::npos)
            s.replace(a, 10, " can all ");
    }
    return r;
}
} // namespace clash
