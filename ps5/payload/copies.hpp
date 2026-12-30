// Copies of the player's saves, and one of them back in its place (ViceHook's savesState / savesInfo / savesList /
// savesBackup / savesRestore / savesCancel, after its savebackup.cpp, MIT). The rules: a copy counts only when it is
// whole: made under a name that says it is not, on the disk, read again and compared, then renamed. A save is replaced
// only while the game is closed, only after what is there now has been copied and compared too, and always by one
// rename for each file, so at no moment a save is missing. What VISL does not know in the save folder, no room, a game
// that saves right now: nothing is done. The disk comes from the file that includes it: the payload the real one,
// test/copies.cpp a made-up one that can break off at every single step.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>
namespace copies {
typedef std::string str;
struct Sha { // SHA-256
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t b[64];
    uint64_t n = 0;
    static uint32_t r(uint32_t v, int k) {
        return v >> k | v << (32 - k);
    }
    void block(const uint8_t *p) {
        static const uint32_t K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64], v[8];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; i++)
            w[i] = w[i - 16] + (r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] +
                   (r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, h, 32);
        for (int i = 0; i < 64; i++) {
            const uint32_t a = v[7] + (r(v[4], 6) ^ r(v[4], 11) ^ r(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) +
                               K[i] + w[i],
                           c = (r(v[0], 2) ^ r(v[0], 13) ^ r(v[0], 22)) +
                               ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int k = 7; k; k--) v[k] = v[k - 1];
            v[4] += a;
            v[0] = a + c;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    void add(const void *d, size_t m) {
        const uint8_t *p = (const uint8_t *)d;
        while (m) {
            const size_t at = n & 63, k = std::min<size_t>(64 - at, m);
            if (!at && m >= 64) {
                block(p);
                n += 64;
                p += 64;
                m -= 64;
                continue;
            }
            memcpy(b + at, p, k);
            n += k;
            p += k;
            m -= k;
            if (!(n & 63)) block(b);
        }
    }
    str end() {
        const uint64_t bits = n * 8;
        uint8_t one = 0x80, z = 0, l[8];
        add(&one, 1);
        while ((n & 63) != 56) add(&z, 1);
        for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - i * 8));
        add(l, 8);
        char t[65];
        for (int i = 0; i < 8; i++) snprintf(t + i * 8, 9, "%08x", h[i]);
        return t;
    }
};
static str sha(const str &t) {
    Sha s;
    s.add(t.data(), t.size());
    return s.end();
}
struct Info {
    int kind = 0;
    uint64_t size = 0;
    int64_t at = 0;
    uint32_t mode = 0, uid = 0, gid = 0;
}; // kind: 0 nothing there, 1 file, 2 folder, 3 something else; at: when it was written, s
struct Disk {
    virtual ~Disk() {}
    virtual Info info(const str &p) = 0;
    virtual bool list(const str &d, std::vector<str> &o) = 0;
    virtual int64_t read(const str &p, uint64_t at, void *b, size_t n) = 0;     // how much, below 0: broken
    virtual bool write(const str &p, uint64_t at, const void *b, size_t n) = 0; // at 0: a new, empty file first
    virtual bool sync(const str &p) = 0;
    virtual bool move(const str &a, const str &b) = 0; // a file or folder to the disk; b is replaced when it is a file
    virtual bool gone(const str &p) = 0;
    virtual bool folder(const str &p) = 0;
    virtual uint64_t room(const str &d) = 0;               // one file or an empty folder away
    virtual bool same_as(const str &p, const Info &i) = 0; // owner, rights and time as in i
};
struct File {
    str name, hash;
    uint64_t size = 0;
    int64_t at = 0;
};
struct Copy {
    str id, runner, folder;
    int64_t when = 0;
    std::vector<File> f;
    uint64_t bytes() const {
        uint64_t n = 0;
        for (auto &x : f) n += x.size;
        return n;
    }
};
enum { OFF = -1, IDLE, BUSY, PENDING, FINISHING, ASKING };
static const int KEEP = 5, KEEP_BEFORE = 3;
static const uint64_t MOST = 1ull << 30;
static uint64_t BLOCK = 1 << 20;
static const int64_t DAY = 86400, CALM = 8;
struct Keeper {
    Disk &d;
    const str root, runner;
    std::function<std::vector<str>()> folders;
    std::function<bool()> runs, saving;
    std::function<int64_t()> now;
    std::function<void(int)> nap;
    std::function<str(int64_t)> stamp;
    std::function<void(const str &)> say;
    std::mutex mu;
    str last;
    bool busy = false; // what the last start or call did
    Keeper(Disk &d, str root, str runner) : d(d), root(std::move(root)), runner(std::move(runner)) {}
    // ---- small things
    static bool is_id(const str &s) {
        const size_t b = !s.compare(0, 7, "before-") ? 7 : 0;
        if (s.size() != b + 15 || s[b + 8] != '-') return false;
        for (size_t i = b; i < s.size(); i++)
            if (i != b + 8 && (s[i] < '0' || s[i] > '9')) return false;
        return true;
    }
    static bool is_save(const str &n) {
        if (n.size() < 7 || n.size() > 80 || n.compare(0, 6, "sdimg_")) return false;
        for (char c : n)
            if (!isalnum((unsigned char)c) && c != '_' && c != '-') return false;
        return true;
    }
    void tell(const str &t) {
        d.folder(root);
        {
            std::lock_guard<std::mutex> l(mu);
            last = t;
        }
        put(root + "/last.txt", t);
        say(t);
    }
    bool all(const str &p, str &o, size_t most = 1 << 20) {
        const Info i = d.info(p);
        if (i.kind != 1 || i.size > most) return false;
        o.assign(i.size, 0);
        return d.read(p, 0, &o[0], o.size()) == (int64_t)o.size();
    }
    bool put(const str &p, const str &t) {
        str b;
        if (d.write(p + ".new", 0, t.data(), t.size()) && d.sync(p + ".new") && all(p + ".new", b) && b == t &&
            d.move(p + ".new", p) && d.sync(root))
            return true;
        d.gone(p + ".new");
        return false;
    }
    bool wipe(const str &dir) {
        std::vector<str> v;
        if (!d.info(dir).kind) return true;
        if (!d.list(dir, v)) return false;
        bool ok = true;
        for (auto &f : v) ok = d.gone(dir + "/" + f) && ok;
        return d.gone(dir) && ok;
    } // only folders VISL made itself
    // ---- the player's save folder: one, or the one that was used last by far
    str folder(str &why) {
        std::vector<str> v;
        for (auto &f : folders())
            if (d.info(f).kind == 2) v.push_back(f);
        if (v.empty()) {
            why = "save folder is not known";
            return "";
        }
        if (v.size() == 1) return v[0];
        int64_t best = 0, next = 0;
        str at;
        for (auto &f : v) {
            std::vector<File> s;
            str w;
            int64_t t = 0;
            if (look(f, s, w))
                for (auto &x : s) t = std::max(t, x.at);
            if (t > best)
                next = best, best = t, at = f;
            else
                next = std::max(next, t);
        }
        if (runs() && now() - best < 3600 && now() - next > 3600) return at;
        why = "several users of this PS5 have saves, it is not clear whose are meant (save once in the game, then try "
              "again)";
        return "";
    }
    bool look(const str &dir, std::vector<File> &o, str &why) {
        std::vector<str> v;
        o.clear();
        if (!d.list(dir, v)) {
            why = "the save folder cannot be read";
            return false;
        }
        uint64_t n = 0;
        for (auto &f : v) {
            const Info i = d.info(dir + "/" + f);
            if (i.kind != 1 || !is_save(f)) {
                why = "there is something in the save folder VISL does not know: " + f.substr(0, 60);
                return false;
            }
            File x;
            x.name = f;
            x.size = i.size;
            x.at = i.at;
            n += i.size;
            o.push_back(x);
        }
        if (o.empty()) {
            why = "there are no saves yet";
            return false;
        }
        if (n > MOST || o.size() > 64) {
            why = "the saves are bigger than VISL expects";
            return false;
        }
        std::sort(o.begin(), o.end(), [](const File &a, const File &b) { return a.name < b.name; });
        return true;
    }
    static bool alike(const std::vector<File> &a, const std::vector<File> &b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); i++)
            if (a[i].name != b[i].name || a[i].size != b[i].size || a[i].at != b[i].at) return false;
        return true;
    }
    bool still(const std::vector<File> &v) {
        int64_t t = 0;
        for (auto &f : v) t = std::max(t, f.at);
        const int64_t n = now();
        return !saving() && (n - t >= CALM || t > n + 60);
    } // the game is not at it
    bool hash(const str &p, uint64_t size, str &o) {
        std::vector<char> b(BLOCK);
        Sha s;
        uint64_t at = 0;
        for (;;) {
            const int64_t n = d.read(p, at, b.data(), b.size());
            if (n < 0) return false;
            if (!n) break;
            s.add(b.data(), (size_t)n);
            at += (uint64_t)n;
            if (at > size) return false;
            nap(1);
        }
        o = s.end();
        return at == size;
    }
    bool copy(const str &a, const str &b, uint64_t size, str &h) { // b is on the disk and the same, or this says no
        std::vector<char> t(BLOCK);
        Sha s;
        uint64_t at = 0;
        if (!d.write(b, 0, "", 0)) return false;
        while (at < size) {
            const int64_t n = d.read(a, at, t.data(), (size_t)std::min<uint64_t>(BLOCK, size - at));
            if (n <= 0 || !d.write(b, at, t.data(), (size_t)n)) return false;
            s.add(t.data(), (size_t)n);
            at += (uint64_t)n;
            nap(1);
        }
        h = s.end();
        str back;
        return d.sync(b) && hash(b, size, back) && back == h;
    }
    // ---- the copies
    str record(const Copy &c) {
        str t =
            "VISL save copy 1\nrunner " + c.runner + "\nfolder " + c.folder + "\ntime " + std::to_string(c.when) + "\n";
        for (auto &f : c.f)
            t += "file " + std::to_string(f.size) + " " + std::to_string(f.at) + " " + f.hash + " " + f.name + "\n";
        return t + "end " + sha(t) + "\n";
    }
    bool open(const str &id, Copy &c) {
        str t;
        if (!is_id(id) || !all(root + "/" + id + "/record.txt", t) || t.compare(0, 17, "VISL save copy 1\n"))
            return false;
        const size_t e = t.rfind("end ");
        if (e == str::npos || t.size() != e + 69 || t.compare(e + 4, 64, sha(t.substr(0, e)))) return false;
        c = {};
        c.id = id;
        for (size_t a = 17; a < e;) {
            const size_t z = t.find('\n', a);
            const str l = t.substr(a, z - a);
            a = z + 1;
            if (!l.compare(0, 7, "runner "))
                c.runner = l.substr(7);
            else if (!l.compare(0, 7, "folder "))
                c.folder = l.substr(7);
            else if (!l.compare(0, 5, "time "))
                c.when = atoll(l.c_str() + 5);
            else if (!l.compare(0, 5, "file ")) {
                File f;
                unsigned long long s = 0;
                long long w = 0;
                char h[65] = "", n[96] = "";
                if (sscanf(l.c_str(), "file %llu %lld %64s %95s", &s, &w, h, n) != 4 || !is_save(n)) return false;
                f.size = s;
                f.at = w;
                f.hash = h;
                f.name = n;
                c.f.push_back(f);
            }
        }
        return !c.f.empty() && c.runner == runner;
    }
    bool whole(const Copy &c, str &why) { // every byte of it
        std::vector<str> v;
        if (!d.list(root + "/" + c.id, v) || v.size() != c.f.size() + 1) {
            why = "the copy is not whole";
            return false;
        }
        for (auto &f : c.f) {
            str h;
            if (!hash(root + "/" + c.id + "/" + f.name, f.size, h) || h != f.hash) {
                why = "the copy is damaged: " + f.name;
                return false;
            }
        }
        return true;
    }
    std::vector<Copy> list() {
        std::vector<str> v;
        std::vector<Copy> o;
        d.list(root, v);
        for (auto &n : v) {
            Copy c;
            if (is_id(n) && open(n, c)) o.push_back(c);
        }
        std::sort(o.begin(), o.end(),
                  [](const Copy &a, const Copy &b) { return a.when != b.when ? a.when > b.when : a.id > b.id; });
        return o;
    }
    void tidy() {
        std::vector<str> v;
        d.list(root, v);
        for (auto &n : v)
            if (n.size() > 8 && !n.compare(n.size() - 8, 8, ".partial") && is_id(n.substr(0, n.size() - 8)))
                wipe(root + "/" + n);
    }
    void prune(const str &fresh) {
        const str q = queue().id;
        int n[2] = {};
        for (auto &c : list()) {
            const bool b = c.id[0] == 'b';
            if (++n[b] <= (b ? KEEP_BEFORE : KEEP) || c.id == q || c.id == fresh) continue;
            if (d.move(root + "/" + c.id, root + "/" + c.id + ".partial")) wipe(root + "/" + c.id + ".partial");
        }
    }
    bool make(bool before, const str &dir, str &id, str &why, bool only_new = false) {
        std::vector<File> v, w;
        if (!look(dir, v, why)) return false;
        const std::vector<Copy> had = list();
        if (only_new)
            for (auto &c : had)
                if (c.folder == dir) {
                    if (alike(c.f, v)) {
                        id = c.id;
                        return true;
                    }
                    if (c.id[0] != 'b') break;
                } // nothing has changed since
        d.folder(root);
        tidy();
        uint64_t sum = 0;
        for (auto &f : v) sum += f.size;
        if (d.room(root) < sum * 3 + (64u << 20)) {
            why = "not enough free space (three times the size of the saves is needed)";
            return false;
        }
        for (int go = 0; go < 4; go++) {
            for (int i = 0; i < 20 && !still(v); i++) {
                nap(1000);
                if (!look(dir, v, why)) return false;
            }
            if (!still(v)) {
                why = "the game is saving right now";
                return false;
            }
            Copy c;
            c.when = now();
            c.runner = runner;
            c.folder = dir;
            c.id = (before ? "before-" : "") + stamp(c.when);
            if (d.info(root + "/" + c.id).kind) {
                nap(1100);
                continue;
            }
            const str at = root + "/" + c.id + ".partial";
            if (!wipe(at) || !d.folder(at)) {
                why = "the copy cannot be written";
                return false;
            }
            bool ok = true;
            for (auto &f : v) {
                File x = f;
                if (!copy(dir + "/" + f.name, at + "/" + f.name, f.size, x.hash)) {
                    ok = false;
                    break;
                }
                c.f.push_back(x);
            }
            const bool same = look(dir, w, why) && alike(v, w);
            if (ok && same) {
                const str t = record(c), p = at + "/record.txt";
                str b;
                ok = d.write(p, 0, t.data(), t.size()) && d.sync(p) && all(p, b) && b == t && d.sync(at) &&
                     d.move(at, root + "/" + c.id) && d.sync(root);
                if (ok) {
                    Copy r;
                    ok = open(c.id, r);
                }
                if (ok) {
                    id = c.id;
                    prune(id);
                    return true;
                }
            }
            wipe(at);
            if (same) {
                why = "the copy could not be written or did not read back the same";
                return false;
            }
            v = w;
            if (v.empty()) return false; // the game has written in between: again
        }
        why = "the saves keep changing";
        return false;
    }
    // ---- one of them back
    struct Queue {
        bool there = false;
        str id, folder, before;
        int64_t when = 0;
        bool begun = false;
    };
    Queue queue() {
        Queue q;
        str t;
        if (!d.info(root + "/queue.txt").kind) return q;
        q.there = true;
        char id[40] = "", b[40] = "", f[256] = "", h[65] = "";
        long long w = 0;
        int g = 0;
        if (!all(root + "/queue.txt", t, 4096) ||
            sscanf(t.c_str(),
                   "VISL save restore 1\nid %39s\nwhen %lld\nbegun %d\nbefore %39s\nfolder %255[^\n]\nend %64s", id, &w,
                   &g, b, f, h) != 6)
            return q;
        const size_t e = t.rfind("end ");
        if (e == str::npos || sha(t.substr(0, e)) != h || !is_id(id)) return q;
        q.id = id;
        q.when = w;
        q.begun = g != 0;
        q.folder = f;
        q.before = is_id(b) ? b : "";
        return q;
    }
    bool set(const Queue &q) {
        str t = "VISL save restore 1\nid " + q.id + "\nwhen " + std::to_string(q.when) + "\nbegun " +
                (q.begun ? "1" : "0") + "\nbefore " + (q.before.empty() ? "-" : q.before) + "\nfolder " + q.folder +
                "\n";
        t += "end " + sha(t) + "\n";
        return put(root + "/queue.txt", t);
    }
    bool fits(const Copy &c, const std::vector<File> &v, str &why) {
        for (auto &f : c.f) {
            auto i = std::find_if(v.begin(), v.end(), [&](const File &x) { return x.name == f.name; });
            if (i == v.end()) {
                why = "a save of this copy was deleted since (" + f.name +
                      "): the PS5 keeps a list of its saves, VISL cannot bring one back that is not on it";
                return false;
            }
            if (i->size != f.size) {
                why = "a save has another size now: " + f.name;
                return false;
            }
        }
        return true;
    }
    static int64_t newest(const std::vector<File> &v) {
        int64_t t = 0;
        for (auto &f : v) t = std::max(t, f.at);
        return t;
    }
    bool asks(const Queue &q) {
        std::vector<File> v;
        str w;
        const int64_t n = now();
        return n + 300 < q.when || (look(q.folder, v, w) && newest(v) > q.when + (q.begun ? 0 : DAY));
    } // begun, broken off, and the player has saved since: never over that without being asked
    int state() {
        {
            std::lock_guard<std::mutex> l(mu);
            if (busy) return BUSY;
        }
        const Queue q = queue();
        if (!q.there) {
            str w;
            return folder(w).empty() ? OFF : IDLE;
        }
        return q.id.empty() ? PENDING : asks(q) ? ASKING : q.begun ? FINISHING : PENDING;
    }
    bool restore(const str &id) { // looks at the copy and notes it; it goes in when the game is closed
        str why;
        Copy c;
        if (const Queue q = queue(); q.begun && !asks(q)) {
            tell("a copy is being put in already");
            return false;
        }
        if (!is_id(id)) {
            tell("invalid backup id");
            return false;
        }
        if (!open(id, c)) {
            tell("there is no such copy, or its record is damaged: " + id);
            return false;
        }
        const str dir = folder(why);
        std::vector<File> v;
        if (dir.empty() || !look(dir, v, why)) {
            tell(why);
            return false;
        }
        if (c.folder != dir) {
            tell("this copy is from another user of the PS5");
            return false;
        }
        if (!whole(c, why) || !fits(c, v, why)) {
            tell(why);
            return false;
        }
        Queue q;
        q.there = true;
        q.id = id;
        q.folder = dir;
        q.when = now();
        if (!set(q)) {
            tell("it could not be noted (is the disk full?)");
            return false;
        }
        tell("the copy " + id + " is put in when the game is closed");
        return true;
    }
    bool cancel() {
        const Queue q = queue();
        if (!q.there) {
            tell("no copy is waiting");
            return false;
        }
        if (q.begun && !asks(q)) {
            tell("too late: the copy is being put in already");
            return false;
        }
        if (!d.gone(root + "/queue.txt")) {
            tell("it could not be taken back");
            return false;
        }
        d.sync(root);
        tell("the waiting copy was taken back, nothing was changed");
        return true;
    }
    static str stage(const str &dir) {
        const size_t a = dir.rfind('/'), b = a == str::npos || !a ? str::npos : dir.rfind('/', a - 1);
        return (b == str::npos ? dir : dir.substr(0, b)) + "/.visl_saves";
    } // beside the folder of all saves of this user: the same disk, but no place where the PS5 looks for saves
    // everything of the copy that is not there yet: first all of it made ready and compared, then the renames. Whatever
    // broke off before, this goes on from what the disk says
    int place(const Copy &c, const str &dir, const std::function<bool()> &first,
              str &why) { // 1 all in, 0 nothing was changed, -1 some are in
        const str st = stage(dir);
        std::vector<File> need;
        int in = 0;
        if (!whole(c, why)) return 0;
        if (!d.folder(st)) {
            why = "no place to make it ready";
            return 0;
        }
        uint64_t sum = 0;
        for (auto &f : c.f) {
            str h;
            const Info i = d.info(dir + "/" + f.name);
            if (i.kind == 1 && i.size == f.size && hash(dir + "/" + f.name, f.size, h) && h == f.hash) continue;
            need.push_back(f);
            sum += f.size;
        }
        if (d.room(st) < sum + (64u << 20)) {
            why = "not enough free space";
            wipe(st);
            return 0;
        }
        for (auto &f : need) {
            str h;
            Info i = d.info(dir + "/" + f.name);
            i.at = f.at;
            if (i.kind != 1) {
                why = f.name + " is not there any more";
                wipe(st);
                return 0;
            }
            if (!copy(root + "/" + c.id + "/" + f.name, st + "/" + f.name, f.size, h) || h != f.hash ||
                !d.same_as(st + "/" + f.name, i) || !d.sync(st + "/" + f.name)) {
                why = "it could not be made ready: " + f.name;
                wipe(st);
                return 0;
            }
        }
        if (!d.sync(st) || !first()) {
            if (why.empty()) why = "the game was started";
            wipe(st);
            return 0;
        }
        for (auto &f : need)
            if (d.move(st + "/" + f.name, dir + "/" + f.name))
                in++;
            else {
                why = "the PS5 did not take " + f.name;
                d.sync(dir);
                if (!in) wipe(st);
                return in ? -1 : 0;
            }
        d.sync(dir);
        for (auto &f : need) {
            const Info i = d.info(dir + "/" + f.name);
            if (i.kind != 1 || i.size != f.size) {
                why = f.name + " is not right after it was put in";
                return -1;
            }
        }
        wipe(st);
        return 1;
    }
    // with the game closed: called again and again. true: something was done (or given up)
    bool closed() {
        Queue q = queue();
        if (!q.there || q.id.empty() || runs() || asks(q)) return false;
        std::vector<File> v;
        str why;
        Copy c;
        auto drop = [&](const str &t) {
            if (d.gone(root + "/queue.txt")) d.sync(root);
            tell(t);
            return true;
        };
        if (!open(q.id, c))
            return q.begun ? false : drop("nothing was put in: the copy " + q.id + " is gone or damaged");
        if (!look(q.folder, v, why)) return q.begun ? false : drop("nothing was put in: " + why);
        if (!still(v)) return false;
        if (!q.begun && (!fits(c, v, why) || !whole(c, why))) return drop("nothing was put in: " + why);
        if (!q.begun) {
            str id;
            if (!make(true, q.folder, id, why))
                return drop("nothing was put in, the saves of now could not be copied first: " + why);
            q.before = id;
            if (runs()) return false;
            if (!alike_now(q.folder, id)) return false;
        }
        const bool was = q.begun;
        const int r = place(
            c, q.folder,
            [&] {
                std::vector<File> w;
                str x;
                if (runs() || !look(q.folder, w, x) || !alike(v, w)) return false;
                q.begun = true;
                q.when = now();
                if (!set(q)) return false;
                return !runs() || was;
            },
            why);
        if (r == 1) return drop("the copy " + q.id + " was put in; the saves from before it are the copy " + q.before);
        if (!r && !was) {
            if (runs()) {
                q.begun = false;
                set(q);
                return false;
            }
            return drop("nothing was put in: " + why);
        }
        Copy o;
        str y;
        if ((r < 0 || was) && !runs() && open(q.before, o) && place(o, q.folder, [&] { return !runs(); }, y) == 1)
            return drop("it did not work (" + why + "), the saves are as they were before");
        why = "not finished (" + why + "): VISL tries again; the saves from before are the copy " + q.before;
        if (last != why) tell(why);
        return true;
    }
    bool alike_now(const str &dir, const str &id) {
        Copy c;
        std::vector<File> v;
        str w;
        return open(id, c) && look(dir, v, w) && alike(c.f, v);
    }
    // ---- what the game's side is told
    str doc() {
        str l;
        {
            std::lock_guard<std::mutex> g(mu);
            l = last;
        }
        for (auto &c : l)
            if ((unsigned char)c < 32) c = ' ';
        str w;
        const Queue q = queue();
        str t = std::to_string(state()) + "\n" + folder(w) + "\n" + q.id + "\n" + (l.empty() ? w : l) + "\n";
        for (auto &c : list()) {
            const size_t b = c.id[0] == 'b' ? 7 : 0;
            t += "{\"id\":\"" + c.id + "\",\"before\":" + (b ? "true" : "false") + ",\"time\":\"" + c.id.substr(b) +
                 "\",\"runner\":\"" + c.runner + "\",\"bytes\":" + std::to_string(c.bytes()) + ",\"saves\":[";
            for (size_t i = 0; i < c.f.size(); i++) t += (i ? ",\"" : "\"") + c.f[i].name + "\"";
            t += "]}\n";
        }
        return t;
    }
    void begin() {
        str t;
        if (all(root + "/last.txt", t, 4096)) {
            std::lock_guard<std::mutex> l(mu);
            last = t;
        }
    }
};
} // namespace copies
