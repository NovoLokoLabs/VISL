// VISL: the Community tab. The list of VISL-Community, and installing, updating and removing its mods.
// All work is done by one thread. A mod is unpacked beside the old one first; it takes its place only when every file
// is right.
#pragma once
#include "fetch.hpp"
#include "mods.hpp"
#include "unzip.hpp"
#include <condition_variable>
#include <deque>
#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <pthread.h>
#else
#include <fcntl.h>
#include <pthread.h>
#endif

namespace community {
inline std::string g_list_url = "https://github.com/Darkjt9/VISL-Community/releases/download/mods/list.json";
inline bool (*game_open)() = nullptr;
inline void (*say)(const char *) = nullptr; // into the log
struct Row {
    std::map<std::string, std::string> t; // name, maker, version, text, use (its lines are steps), license, visl,
                                          // source, credits, sha256, url, strip, image
    std::string pic;                      // the file name of the picture, empty = none
    long long size = 0;
    bool native = false;
};
struct Job {
    char what; // l = the list, i = install or update, r = remove
    std::string id;
};
inline std::mutex g_m;
inline std::condition_variable g_wake;
inline std::map<std::string, Row> g_rows;
inline std::deque<Job> g_jobs;
inline std::string g_err, g_now, g_step,
    g_done; // the last mistake | the mod being worked on | what is done | a mod that just got in
inline std::atomic<long long> g_got{0}, g_all{0};
inline std::atomic<bool> g_stop{false};
inline bool g_loaded = false, g_running = false;
inline long long g_asked = 0;
inline std::deque<std::string> g_pics;            // pictures to fetch
inline std::map<std::string, long long> g_pic_no; // no picture: file name -> when it was tried
inline std::set<std::string> g_pic_now;           // being fetched, up to four at once
inline int g_pic_runs = 0;

inline std::string home() {
    return g_dir + "/community";
}
inline std::string work() {
    return home() + "/work";
}
inline std::string place(const std::string &id) {
    return g_dir + "/mods/" + id;
}
inline void folder(const std::string &p) {
#ifdef _WIN32
    _mkdir(p.c_str());
#else
    ::mkdir(p.c_str(), 0777);
    chmod(p.c_str(), 0777);
#endif
}
inline bool good_id(const std::string &s) {
    if (s.size() < 2 || s.size() > 32 || !isalnum((unsigned char)s[0])) return false;
    for (unsigned char c : s)
        if (c > 126 || (!isalnum(c) && c != '-' && c != '_')) return false;
    return s != "lib";
}
inline bool exists(const std::string &p) {
    struct stat s;
    return !stat(p.c_str(), &s);
}
inline void wipe(const std::string &p, int deep = 0) { // a folder with all in it; links are taken away, never followed
#ifdef _WIN32
    struct stat s;
    if (stat(p.c_str(), &s)) return;
#else
    struct stat s;
    if (lstat(p.c_str(), &s)) return;
#endif
    if (!S_ISDIR(s.st_mode) || deep > 40) return void(remove(p.c_str()));
    std::vector<std::string> in;
    if (DIR *d = opendir(p.c_str())) {
        while (dirent *e = readdir(d))
            if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) in.push_back(e->d_name);
        closedir(d);
    }
    for (auto &n : in) wipe(p + "/" + n, deep + 1);
#ifdef _WIN32
    _rmdir(p.c_str());
#else
    rmdir(p.c_str());
#endif
}
inline void settle(FILE *f) { // really on the disk: without it a restart of the console leaves files full of zeros
    fflush(f);
#ifndef _WIN32
    fsync(fileno(f));
#endif
}
inline void settle(const std::string &dir) {
#ifndef _WIN32
    const int d = ::open(dir.c_str(), O_RDONLY);
    if (d >= 0) {
        fsync(d);
        ::close(d);
    }
#endif
}

// ---- pictures: community/pic/<id>-<fingerprint of the link>
inline std::string pics() {
    return home() + "/pic";
}
inline std::string pic_name(const std::string &id, const std::string &url) {
    std::string host, path;
    if (url.empty() || !fetch::split(url, host, path)) return "";
    fetch::Sum s;
    s.add(url.data(), url.size());
    return id + "-" + s.hex().substr(0, 12);
}
// What a file really is, by its first bytes. nullptr = no picture, or one that is too large to draw.
inline const char *pic_kind(const std::string &b) {
    const auto *p = (const unsigned char *)b.data();
    const size_t n = b.size();
    unsigned w = 0, h = 0;
    const char *kind = nullptr;
    if (n > 24 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8) && !memcmp(p + 12, "IHDR", 4)) {
        kind = "image/png";
        w = (unsigned)p[16] << 24 | p[17] << 16 | p[18] << 8 | p[19];
        h = (unsigned)p[20] << 24 | p[21] << 16 | p[22] << 8 | p[23];
    } else if (n > 30 && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBPVP8", 7)) {
        kind = "image/webp";
        if (p[15] == ' ') w = (p[26] | p[27] << 8) & 0x3FFF, h = (p[28] | p[29] << 8) & 0x3FFF;
        if (p[15] == 'L') w = 1 + (p[21] | (p[22] & 0x3F) << 8), h = 1 + (p[22] >> 6 | p[23] << 2 | (p[24] & 15) << 10);
        if (p[15] == 'X') w = 1 + (p[24] | p[25] << 8 | p[26] << 16), h = 1 + (p[27] | p[28] << 8 | p[29] << 16);
    } else if (n > 4 && p[0] == 0xFF && p[1] == 0xD8 && p[2] == 0xFF) {
        for (size_t i = 2; i + 9 < n && p[i] == 0xFF;) {
            const unsigned char m = p[i + 1];
            if (m == 0xFF) {
                i++;
                continue;
            }
            if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
                kind = "image/jpeg";
                h = p[i + 5] << 8 | p[i + 6];
                w = p[i + 7] << 8 | p[i + 8];
                break;
            }
            const size_t k = p[i + 2] << 8 | p[i + 3];
            if (k < 2 || m == 0xDA) break;
            i += 2 + k;
        }
    }
    return w && h && w <= 4096 && h <= 4096 ? kind : nullptr;
}

// ---- the list: { "list": 1, "mods": [ { "id": "..", ... } ] }, only flat entries
struct Json {
    const std::string &s;
    size_t i = 0;
    bool bad = false;
    void gap() {
        while (i < s.size() && isspace((unsigned char)s[i])) i++;
    }
    bool is(char c) {
        gap();
        if (i < s.size() && s[i] == c) return i++, true;
        return false;
    }
    void must(char c) {
        if (!is(c)) bad = true;
    }
    std::string word() {
        std::string o;
        must('"');
        while (!bad && i < s.size() && s[i] != '"') {
            char c = s[i++];
            if ((unsigned char)c < 32) bad = true;
            if (c != '\\') {
                o += c;
                continue;
            }
            c = i < s.size() ? s[i++] : 0;
            if (c == 'n')
                o += '\n';
            else if (c == 't' || c == 'r' || c == 'b' || c == 'f')
                o += ' ';
            else if (c == '"' || c == '\\' || c == '/')
                o += c;
            else if (c == 'u' && i + 4 <= s.size()) {
                const unsigned u = (unsigned)strtoul(s.substr(i, 4).c_str(), nullptr, 16);
                i += 4;
                if (u < 32)
                    o += ' ';
                else if (u < 128)
                    o += (char)u;
                else if (u < 2048)
                    o += (char)(192 | u >> 6), o += (char)(128 | (u & 63));
                else if (u >= 0xD800 && u < 0xE000)
                    o += '?';
                else
                    o += (char)(224 | u >> 12), o += (char)(128 | (u >> 6 & 63)), o += (char)(128 | (u & 63));
            } else
                bad = true;
        }
        must('"');
        return o;
    }
    std::string plain() { // a number, true, false, null
        gap();
        const size_t a = i;
        while (i < s.size() && (isalnum((unsigned char)s[i]) || strchr("+-.", s[i]))) i++;
        if (a == i || i - a > 24) bad = true;
        return s.substr(a, i - a);
    }
};
inline bool parse(const std::string &text, std::map<std::string, Row> &out) {
    Json j{text};
    std::map<std::string, Row> r;
    bool mods = false;
    j.must('{');
    do {
        const std::string k = j.word();
        j.must(':');
        if (k != "mods") {
            j.gap();
            if (j.i < text.size() && text[j.i] == '"')
                j.word();
            else if (j.plain() != "1" && k == "list")
                return false; // a list of a later kind
            continue;
        }
        mods = true;
        j.must('[');
        if (j.is(']')) continue;
        do {
            Row w;
            std::string id;
            j.must('{');
            do {
                const std::string f = j.word();
                j.must(':');
                j.gap();
                if (j.i < text.size() && text[j.i] == '"') {
                    const std::string v = j.word();
                    if (v.size() > 4000) j.bad = true;
                    if (f == "id")
                        id = v;
                    else {
                        w.t[f] = v;
                        if (f != "use") // only "use" (how to use it) has lines
                            for (char &c : w.t[f])
                                if (c == '\n') c = ' ';
                    }
                } else {
                    const std::string v = j.plain();
                    if (f == "size") w.size = atoll(v.c_str());
                    if (f == "native") w.native = v == "true";
                }
            } while (!j.bad && j.is(','));
            j.must('}');
            std::string host, path;
            const std::string &sha = w.t["sha256"], &strip = w.t["strip"];
            if (!j.bad && good_id(id) && sha.size() == 64 &&
                sha.find_first_not_of("0123456789abcdef") == std::string::npos &&
                fetch::split(w.t["url"], host, path) && w.size > 0 && w.size <= (500ll << 20) &&
                (strip.empty() || (strip.back() == '/' && unzip::good_name(strip + "x"))) && !w.t["name"].empty()) {
                w.pic = pic_name(id, w.t["image"]);
                r[id] = w;
            }
        } while (!j.bad && r.size() < 5000 && j.is(','));
        j.must(']');
    } while (!j.bad && j.is(','));
    j.must('}');
    if (j.bad || !mods) return false;
    out.swap(r);
    return true;
}

// ---- what this console has: community/<id>.txt = version, fingerprint
inline bool mine(const std::string &id, std::string &ver, std::string &sha) {
    std::string t;
    if (!read_file(home() + "/" + id + ".txt", t)) return false;
    const size_t a = t.find('\n'), b = a == std::string::npos ? a : t.find('\n', a + 1);
    if (b == std::string::npos) return false;
    ver = t.substr(0, a);
    sha = t.substr(a + 1, b - a - 1);
    return true;
}
inline std::string json() {
    std::unique_lock<std::mutex> l(g_m);
    const auto rows = g_rows;
    const auto no = g_pic_no;
    const long long now = time(nullptr);
    std::string wait;
    for (auto &j : g_jobs)
        if (j.what != 'l') wait += (wait.empty() ? "" : ",") + js(j.id);
    std::string r = "{\"loaded\":" + std::string(g_loaded ? "true" : "false") + ",\"error\":" + js(g_err) +
                    ",\"now\":" + js(g_now) + ",\"step\":" + js(g_step) + ",\"done\":" + js(g_done) + ",\"wait\":[" +
                    wait + "],\"got\":" + std::to_string(g_got.load()) + ",\"all\":" + std::to_string(g_all.load()) +
                    ",\"mods\":[";
    l.unlock();
    bool first = true;
    for (auto &x : rows) {
        std::string ver, sha;
        const bool in = exists(place(x.first)), ours = in && mine(x.first, ver, sha);
        r += (first ? "" : ",") + std::string("{\"id\":") + js(x.first);
        first = false;
        for (const char *k : {"name", "maker", "version", "text", "use", "license", "source", "credits"}) {
            auto f = x.second.t.find(k);
            if (f != x.second.t.end()) r += ",\"" + std::string(k) + "\":" + js(f->second);
        }
        auto bad = no.find(x.second.pic);
        if (!x.second.pic.empty() && (bad == no.end() || now - bad->second > 600 || now < bad->second))
            r += ",\"pic\":" + js(x.second.pic.substr(x.first.size() + 1)) +
                 ",\"here\":" + (exists(pics() + "/" + x.second.pic) ? "true" : "false");
        r += ",\"size\":" + std::to_string(x.second.size) + ",\"native\":" + (x.second.native ? "true" : "false") +
             ",\"in\":" + (in ? "true" : "false") + ",\"ours\":" + (ours ? "true" : "false") + ",\"have\":" + js(ver) +
             ",\"update\":" + (ours && sha != x.second.t.at("sha256") ? "true" : "false") + "}";
    }
    return r + "]}";
}

inline void last_list() { // the list of the last time, at once: the new one may take a while. Under g_m
    std::string t;
    std::map<std::string, Row> n;
    if (g_loaded || !read_file(home() + "/list.json", t) || !parse(t, n)) return;
    g_rows.swap(n);
    g_loaded = true;
}
inline void want_picture(const std::string &id); // under g_m
inline std::string load_list() {
    std::string t;
    const fetch::Result r = fetch::text(g_list_url, 4 << 20, t);
    std::map<std::string, Row> n;
    if (r.ok() && !parse(t, n)) return "This VISL is too old for the list. Update VISL.";
    if (r.ok())
        sets::store(home() + "/list.json", t);
    else if (g_loaded || !read_file(home() + "/list.json", t) || !parse(t, n))
        return r.err; // no internet: the list of the last time
    std::set<std::string> keep;
    for (auto &x : n) keep.insert(x.second.pic);
    for (auto &f : ls(pics()))
        if (!keep.count(f)) remove((pics() + "/" + f).c_str()); // pictures of mods that are gone
    std::lock_guard<std::mutex> l(g_m);
    g_rows.swap(n);
    g_loaded = true;
    int first = 0; // the pictures of the first page, before the page asks for them
    for (auto &x : g_rows)
        if (first < 12 && !x.second.pic.empty() && !exists(pics() + "/" + x.second.pic)) want_picture(x.first), first++;
    return r.err;
}

inline void step(const char *s, long long all) {
    std::lock_guard<std::mutex> l(g_m);
    g_step = s;
    g_got = 0;
    g_all = all;
}
inline std::string install(const std::string &id) {
    Row w;
    {
        std::lock_guard<std::mutex> l(g_m);
        auto f = g_rows.find(id);
        if (f == g_rows.end()) return "This mod is not in the list any more.";
        w = f->second;
    }
    if (game_open && game_open()) return "Close GTA VI first.";
    wipe(work());
    folder(work());
    const std::string zip = work() + "/mod.zip", fresh = work() + "/new", old = work() + "/old", to = place(id);
    step("Downloading", w.size);
    const fetch::Result r =
        fetch::file(w.t["url"], zip, w.size, w.t["sha256"], [](long long have, long long) { g_got = have; }, &g_stop);
    if (!r.ok()) return r.err;
    FILE *f = fopen(zip.c_str(), "rb");
    if (!f) return "The file could not be saved. Is there enough free space?";
    std::vector<unzip::Entry> all;
    std::string e = unzip::read(f, w.t["strip"], all);
    long long sum = 0, done = 0;
    for (auto &x : all) sum += (long long)x.size;
    step("Installing", sum);
    folder(fresh);
    std::set<std::string> made;
    for (auto &x : all) {
        if (!e.empty()) break;
        if (g_stop) {
            e = "Stopped.";
            break;
        }
        for (size_t a = 0; (a = x.name.find('/', a)) != std::string::npos; a++)
            if (made.insert(x.name.substr(0, a)).second) folder(fresh + "/" + x.name.substr(0, a));
        const std::string p = fresh + "/" + x.name;
        FILE *o = fopen(p.c_str(), "wb");
        bool full = !o;
        const bool ok = o && unzip::one(f, x, [&](const uint8_t *b, size_t n) {
                            full = fwrite(b, 1, n, o) != n;
                            g_got = done += (long long)n;
                            return !full;
                        });
        if (o) {
            settle(o);
            if (fclose(o)) full = true;
        }
#ifndef _WIN32
        chmod(p.c_str(), 0666);
#endif
        if (full)
            e = "The mod could not be saved. Is there enough free space?";
        else if (!ok)
            e = "The zip is broken.";
    }
    fclose(f);
    remove(zip.c_str());
    if (!e.empty()) return e;
    if (exists(to)) // what the player wrote into the mod's own .ini files stays
        for (auto &n : ls(to)) {
            std::string t;
            if (n.size() < 5 || n.compare(n.size() - 4, 4, ".ini") || is_dir(to + "/" + n) ||
                !read_file(to + "/" + n, t))
                continue;
            if (FILE *o = fopen((fresh + "/" + n).c_str(), "wb")) {
                fwrite(t.data(), 1, t.size(), o);
                settle(o);
                fclose(o);
            }
        }
    for (auto &d : made) settle(fresh + "/" + d);
    settle(fresh);
    if (game_open && game_open()) return "Close GTA VI first.";
    const bool was = exists(to);
    if (was && rename(to.c_str(), old.c_str())) return "The old version could not be taken away.";
    if (rename(fresh.c_str(), to.c_str())) {
        if (was) rename(old.c_str(), to.c_str());
        return "The mod could not be put in its place.";
    }
    settle(g_dir + "/mods");
    sets::store(home() + "/" + id + ".txt", w.t["version"] + "\n" + w.t["sha256"] + "\n");
    return "";
}
inline std::string take_out(const std::string &id) {
    std::string a, b;
    if (game_open && game_open()) return "Close GTA VI first.";
    if (!good_id(id) || !mine(id, a, b)) return "This mod was not installed here, so VISL does not remove it.";
    wipe(work());
    folder(work());
    if (exists(place(id)) && rename(place(id).c_str(), (work() + "/old").c_str()))
        return "The mod could not be removed.";
    remove((home() + "/" + id + ".txt").c_str());
    settle(g_dir + "/mods");
    return "";
}

inline void *run(void *) {
    folder(home());
    for (;;) {
        Job j;
        {
            std::unique_lock<std::mutex> l(g_m);
            g_now.clear();
            g_step.clear();
            g_wake.wait(l, [] { return !g_jobs.empty(); });
            j = g_jobs.front();
            g_jobs.pop_front();
            g_stop = false;
            g_err.clear();
            g_done.clear();
            g_now = j.id;
            g_step = j.what == 'l' ? "Loading" : j.what == 'r' ? "Removing" : "Downloading";
            g_got = g_all = 0;
        }
        const std::string e = j.what == 'l' ? load_list() : j.what == 'i' ? install(j.id) : take_out(j.id);
        wipe(work());
        if (say && (j.what != 'l' || !e.empty()))
            say((std::string("community: ") +
                 (j.what == 'l'   ? "list"
                  : j.what == 'i' ? "install "
                                  : "remove ") +
                 j.id + ": " + (e.empty() ? "done" : e))
                    .c_str());
        std::lock_guard<std::mutex> l(g_m);
        if (e != "Stopped.") g_err = e;
        if (e.empty() && j.what == 'i') g_done = j.id;
    }
    return nullptr;
}
inline bool thread(void *(*f)(void *)) {
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 512 << 10);
    pthread_t t;
    const bool ok = !pthread_create(&t, &a, f, nullptr);
    if (ok) pthread_detach(t);
    pthread_attr_destroy(&a);
    return ok;
}
inline void *draw(void *) { // the pictures, beside the work on mods; ends when there are no more
    folder(home());
    folder(pics());
    for (std::string name;;) {
        std::string url;
        {
            std::lock_guard<std::mutex> l(g_m);
            g_pic_now.erase(name);
            name.clear();
            while (!g_pics.empty() && name.empty()) {
                auto f = g_rows.find(g_pics.front());
                g_pics.pop_front();
                if (f != g_rows.end() && !g_pic_now.count(f->second.pic))
                    name = f->second.pic, url = f->second.t["image"];
            }
            if (name.empty()) return g_pic_runs--, nullptr;
            g_pic_now.insert(name);
        }
        const std::string to = pics() + "/" + name;
        std::string b;
        const bool ok = exists(to) || (fetch::text(url, 2 << 20, b).ok() && pic_kind(b));
        if (ok && !b.empty()) sets::store(to, b);
        std::lock_guard<std::mutex> l(g_m);
        if (ok && exists(to))
            g_pic_no.erase(name);
        else
            g_pic_no[name] = time(nullptr);
    }
}
inline void want_picture(const std::string &id) {
    auto f = g_rows.find(id);
    if (f == g_rows.end() || g_pic_now.count(f->second.pic) || g_pics.size() >= 50) return;
    for (auto &x : g_pics)
        if (x == id) return;
    g_pics.push_back(id);
    if (g_pic_runs < 4 && thread(draw)) g_pic_runs++;
}
inline void picture(const std::string &id, Reply &r) {
    std::string name, b;
    {
        std::lock_guard<std::mutex> l(g_m);
        auto f = g_rows.find(id);
        if (f != g_rows.end()) name = f->second.pic;
    }
    r = {"404 Not Found", "text/plain", "no picture"};
    if (name.empty()) return;
    const std::string p = pics() + "/" + name;
    if (exists(p)) {
        const char *k = read_file(p, b) ? pic_kind(b) : nullptr;
        if (k) return void(r = {"200 OK", k, b});
        remove(p.c_str()); // broken on the disk: fetch it again
    }
    std::lock_guard<std::mutex> l(g_m);
    const long long now = time(nullptr);
    auto bad = g_pic_no.find(name);
    if (bad != g_pic_no.end() && now - bad->second <= 600 && now >= bad->second) return;
    r = {"202 Accepted", "text/plain", "wait"};
    want_picture(id);
}
inline void add(char what, const std::string &id) {
    std::lock_guard<std::mutex> l(g_m);
    if (!g_running) g_running = thread(run);
    if (g_now == id && !id.empty()) return;
    for (auto &j : g_jobs)
        if (j.what == what && j.id == id) return;
    if (g_jobs.size() < 50) g_jobs.push_back({what, id});
    g_wake.notify_one();
}

// /api/community, /api/community/image?id (GET); /api/community/load, /install?id, /remove?id, /stop, /stop?id (POST
// with X-VISL)
inline bool answer(const std::string &how, const std::string &url, const std::string &req, Reply &r) {
    if (url.compare(0, 14, "/api/community")) return false;
    const std::string rest = url.substr(14);
    const size_t q = rest.find('?');
    const std::string what = rest.substr(0, q), id = q == std::string::npos ? "" : undo_pct(rest.substr(q + 1));
    r = {"200 OK", "application/json", ""};
    if (how == "GET" && what.empty()) {
        bool ask;
        {
            std::lock_guard<std::mutex> l(g_m);
            last_list();
            const long long now = time(nullptr);
            if ((ask = !g_asked || now - g_asked > 600 || now < g_asked))
                g_asked = now; // new every 10 minutes while the tab is open
        }
        if (ask) add('l', "");
        r.body = json();
        return true;
    }
    if (how == "GET" && what == "/image") { // what stands behind & only tells the browser that it is another picture
        const std::string one = id.substr(0, id.find('&'));
        return good_id(one) ? picture(one, r) : void(r = {"400 Bad Request", "text/plain", "bad request"}), true;
    }
    std::string low = req;
    for (auto &c : low) c = (char)tolower((unsigned char)c);
    if (how != "POST" || low.find("\r\nx-visl: 1") == std::string::npos)
        return r = {"403 Forbidden", "text/plain", "no"}, true;
    if (what == "/load")
        add('l', "");
    else if (what == "/stop") {
        std::lock_guard<std::mutex> l(g_m);
        for (auto j = g_jobs.begin(); j != g_jobs.end();)
            j = j->what != 'l' && (id.empty() || j->id == id) ? g_jobs.erase(j) : j + 1;
        if (id.empty() || g_now == id) g_stop = true;
    } else if ((what == "/install" || what == "/remove") && good_id(id))
        add(what == "/install" ? 'i' : 'r', id);
    else
        return r = {"400 Bad Request", "text/plain", "bad request"}, true;
    r.body = json();
    return true;
}
} // namespace community
