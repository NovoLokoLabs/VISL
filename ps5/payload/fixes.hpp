// Small fixes for single mods, done while the mod is loaded: the files on the disk stay as the author made them. Each
// mod has its own text file (fixes/<Mod>.fix), so a fix for a new version of a mod needs no new VISL. A fix goes in
// only when every line it changes is there exactly once (other spaces and line ends do not matter), a model only when
// it is the very file that was looked at. File /data/visl/no_fixes = all off.
#pragma once
#include <map>
#include <memory>
#include "shape.hpp"
namespace fixes {
struct Line {
    std::string what, file, find, with;
};
struct Twin {
    std::string bad, good;
    uint64_t bad_is, good_is;
}; // a model of which one half is broken (one hand, say): the good half as in a mirror
struct All {
    std::vector<Line> lines;
    std::vector<Twin> twins;
};
inline std::shared_ptr<const All> &now() {
    static std::shared_ptr<const All> a = std::make_shared<All>();
    return a;
}
static inline uint64_t fnv(const std::string &b, uint64_t h = 0xcbf29ce484222325ull) {
    for (unsigned char c : b) h = (h ^ c) * 0x100000001b3ull;
    return h;
}
static inline bool parse(const std::string &t, All &a, std::string &err) {
    All n = a;
    std::string mod, what, file;
    Line l;
    int in = 0, no = 0;
    bool first = false;
    size_t p = 0;
    auto done = [&] {
        if (in == 2) n.lines.push_back(l);
        in = 0;
    };
    while (p < t.size()) {
        size_t e = t.find('\n', p);
        if (e == std::string::npos) e = t.size();
        std::string s = t.substr(p, e - p);
        p = e + 1;
        no++;
        if (!s.empty() && s.back() == '\r') s.pop_back();
        const size_t sp = s.find(' ');
        const std::string k = s.substr(0, sp), v = sp == std::string::npos ? "" : s.substr(sp + 1);
        auto bad = [&] {
            err = "line " + std::to_string(no) + " is not understood";
            return false;
        };
        if (no == 1) {
            if (s != "VISL-FIX 1") {
                err = "not a fix file for this VISL";
                return false;
            }
            continue;
        }
        if (!s.empty() && s[0] == '|') {
            if (!in) return bad();
            std::string &o = in == 1 ? l.find : l.with;
            if (!first) o += '\n';
            o += s.substr(1);
            first = false;
            continue;
        }
        if (k == "with" && in == 1) {
            in = 2;
            first = true;
            continue;
        }
        if (in == 1) return bad();
        done();
        if (s.empty() || s[0] == '#') continue;
        if (k == "mod" && !v.empty())
            mod = v;
        else if (k == "fix" && !v.empty())
            what = v, file.clear();
        else if (k == "in" && !v.empty())
            file = v;
        else if (k == "find" && !what.empty() && !file.empty())
            l = {what, file, "", ""}, in = 1, first = true;
        else if (k == "mirror") {
            char x[80], y[80];
            unsigned long long g, h;
            if (sscanf(v.c_str(), "%79s %79s %llx %llx", x, y, &g, &h) != 4) return bad();
            n.twins.push_back({x, y, g, h});
        } else
            return bad();
    }
    if (in == 1) {
        err = "the end is missing";
        return false;
    }
    done();
    for (auto &x : n.lines)
        if (x.find.empty()) {
            err = "a fix with nothing to find";
            return false;
        }
    a = std::move(n);
    return true;
}
// where the words stand in s, spaces and line ends left out: 0 nowhere, 1 once, 2 more often
static inline int seek(const std::string &s, const std::string &w, size_t &from, size_t &len) {
    size_t a = s.find(w);
    if (a != std::string::npos) {
        from = a;
        len = w.size();
        return s.find(w, a + 1) == std::string::npos ? 1 : 2;
    }
    std::string x, y;
    std::vector<uint32_t> at;
    x.reserve(s.size());
    at.reserve(s.size());
    auto sp = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    for (size_t i = 0; i < s.size(); i++)
        if (!sp(s[i])) x += s[i], at.push_back((uint32_t)i);
    for (char c : w)
        if (!sp(c)) y += c;
    if (y.size() < 12 || (a = x.find(y)) == std::string::npos) return 0;
    from = at[a];
    len = at[a + y.size() - 1] + 1 - from;
    return x.find(y, a + 1) == std::string::npos ? 1 : 2;
}
// -> how many fixes went in; miss: those that did not find their lines
static inline int text(const std::string &file, std::string &src, std::string &done, std::string &miss) {
    const auto all = now();
    const std::vector<Line> &L = all->lines;
    int n = 0;
    std::string s;
    s.reserve(src.size());
    for (char c : src)
        if (c != '\r') s += c;
    for (size_t i = 0; i < L.size();) {
        size_t e = i;
        while (e < L.size() && L[e].what == L[i].what && L[e].file == L[i].file) e++;
        if (file == L[i].file) {
            std::string t = s;
            bool ok = true;
            for (size_t k = i; k < e && ok; k++) {
                size_t a = 0, l = 0;
                if (seek(t, L[k].find, a, l) != 1) {
                    ok = false;
                    break;
                }
                std::string w = L[k].with;
                if (t.compare(a, l, L[k].find)) {
                    const char *S = " \t\n";
                    const size_t x = w.find_first_not_of(S);
                    w = x == std::string::npos ? "" : w.substr(x, w.find_last_not_of(S) + 1 - x);
                }
                t.replace(a, l, w);
            }
            std::string &o = ok ? done : miss;
            if (!o.empty()) o += ", ";
            o += L[i].what;
            if (ok) {
                s.swap(t);
                n++;
            }
        }
        i = e;
    }
    if (n) src.swap(s);
    return n;
}
static inline const Twin *twin(const std::string &name, const std::string &b) {
    static thread_local std::shared_ptr<const All> all;
    all = now();
    for (auto &t : all->twins)
        if (name == t.bad && fnv(b) == t.bad_is) return &t;
    return 0;
}
} // namespace fixes
