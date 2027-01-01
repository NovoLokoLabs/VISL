// The mod's own files, included by win.cpp. The payload puts what lies next to the .asi (settings, texts) behind its
// image; the mod reads and writes it here in memory and the payload stores what was changed in /data/visl/saves/files
// (asi_file and fseq in asi.h). Only the mod's own folder exists: no other path can be opened.
#include "asset_files.h"
static bool snap_close(H h);
struct fhand {
    u32 magic;
    asi_file *f;
    u64 pos;
    u32 acc, eof, err, app;
    i32 back;
}; // an open file, also what fopen gives
struct fsearch {
    u32 magic, dir;
    char pat[160];
    asi_file *at;
};
static fhand *fh(H h) {
    fhand *f = (fhand *)h;
    return (u64)h > 0x100000 && (i64)h > 0 && size(f) == sizeof(fhand) && f->magic == 0x454C4946 ? f : 0;
}
static void touch0() {
    __atomic_add_fetch(&now->fseq, 1, __ATOMIC_SEQ_CST);
} // odd while something changes: the payload waits
struct change {
    change() {
        touch0();
    }
    ~change() {
        touch0();
    }
};
static bool folder_same(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        const char x = a[i] == '\\' ? '/' : low(a[i]), y = b[i] == '\\' ? '/' : low(b[i]);
        if (x != y) return false;
    }
    return true;
}
static bool
own_path(const char *s, char *o,
         size_t room) { // a Windows path -> the name inside the mod's folder ("" = the folder) | false: somewhere else
    if (!s || !now) return false;
    if (folder_same(s, "//?/", len(s) < 4 ? len(s) + 1 : 4)) s += 4;
    if (*s && s[1] == ':') {
        static const char R[] = "c:/visl/mods/";
        const size_t l = len(s);
        if (l < sizeof R - 1 || !folder_same(s, R, sizeof R - 1)) return false;
        s += sizeof R - 1;
        size_t d = 0;
        for (size_t i = 0; now->name[i]; i++)
            if (now->name[i] == '/') {
                d = i;
                break;
            }
        if (d) {
            if (len(s) < d || !folder_same(s, now->name, d)) return false;
            s += d;
            if (*s && *s != '\\' && *s != '/') return false;
        }
    } else if (*s == '\\' || *s == '/')
        return false;
    size_t n = 0;
    while (*s) {
        while (*s == '\\' || *s == '/') s++;
        const char *e = s;
        while (*e && *e != '\\' && *e != '/') e++;
        const size_t k = e - s;
        if (!k) break;
        if (k == 1 && *s == '.') {
            s = e;
            continue;
        }
        if (k == 2 && s[0] == '.' && s[1] == '.') {
            if (!n) return false;
            while (n && o[n - 1] != '/') n--;
            if (n) n--;
            s = e;
            continue;
        }
        if (n + k + 2 > room) return false;
        if (n) o[n++] = '/';
        for (size_t i = 0; i < k; i++) {
            if ((u8)s[i] < 32 || s[i] == ':') return false;
            o[n++] = s[i];
        }
        s = e;
    }
    o[n] = 0;
    return true;
}
static asi_file *look(const char *n) {
    for (asi_file *f = (asi_file *)now->files; f; f = f->next)
        if (same(f->name, n)) {
            if (!f->gone) return f;
            if (f->rev) return 0;
        }
    if (!now->n_lib || !*n || len(n) > 159) return 0;
    const u64 h = asi_hash(n);
    const u8 *L = (const u8 *)now->lib;
    u32 a = 0, b = now->n_lib;
    while (a < b) {
        const u32 m = (a + b) / 2;
        u64 v;
        memcpy(&v, L + m * 12, 8);
        if (v < h)
            a = m + 1;
        else
            b = m;
    }
    u64 v = 0;
    if (a < now->n_lib) memcpy(&v, L + a * 12, 8);
    if (v != h) return 0;
    asi_file *f = (asi_file *)malloc(sizeof *f);
    if (!f) return 0;
    memset(f, 0, sizeof *f);
    memcpy(f->name, n, len(n) + 1);
    u32 z;
    memcpy(&z, L + a * 12 + 8, 4);
    if (z == ~0u)
        f->dir = 1;
    else
        f->full = z ? z : 1; // one that stayed on the disk
    change c;
    f->next = (asi_file *)now->files;
    now->files = (u64)f;
    return f;
}
// a file that stayed on the disk, or of which only the start came: fetched while this thread waits. The copy belongs to
// whoever opened it
struct fetch_t {
    u8 *b;
    size_t n;
    bool done;
};
extern "C" int WEAK visl_file(const char *path, void (*done)(void *, const void *, size_t), void *user);
static void fetched(void *u, const void *b, size_t n) {
    fetch_t *q = (fetch_t *)u;
    if (b && n && (q->b = (u8 *)malloc(n))) {
        memcpy(q->b, b, n);
        q->n = n;
    }
    q->done = true;
}
// files that were read before stay here for a while (3 MB): a mod's menu shows the same pictures again and again. The
// oldest goes first; what two threads want at once is brought once
static struct seen_t {
    void *d;
    char name[96];
    u8 *b;
    u32 n, used, state;
} seens[96];
static u32 seen_n, seen_t0;
enum { SEEN_ALL = 3u << 20, SEEN_ONE = 512u << 10 }; // state 1 on its way, 2 there
static void seen_off(seen_t &s) {
    if (s.b) {
        seen_n -= s.n;
        free(s.b);
    }
    s = {};
}
static void seen_gone(void *d) {
    for (auto &s : seens)
        if (s.d == d) seen_off(s);
}
static fetch_t *bring1(const char *name);
static fetch_t *bring(const char *name, size_t expected = 0) {
    seen_t *s = 0;
    const size_t l = len(name);
    if (l >= sizeof seens[0].name) return bring1(name);
    for (auto &x : seens)
        if (x.d == now && x.state && same(x.name, name)) s = &x;
    if (s && s->state == 1 && can_leave()) {
        void *const d = now;
        block([](void *p) { return ((seen_t *)p)->state != 1; }, s, 20000000);
        if (s->d != d || s->state != 2 || !same(s->name, name)) s = 0;
    }
    if (s && s->state == 2) {
        fetch_t *q = (fetch_t *)malloc(sizeof *q);
        u8 *b = q ? (u8 *)malloc(s->n) : 0;
        if (!b) {
            free(q);
            return 0;
        }
        memcpy(b, s->b, s->n);
        *q = {b, s->n, true};
        s->used = ++seen_t0;
        return q;
    }
    if (s) return bring1(name);
    for (auto &x : seens)
        if (x.state != 1 && (!s || !x.state || (s->state && x.used < s->used))) s = &x;
    if (!s) return bring1(name);
    seen_off(*s);
    s->d = now;
    memcpy(s->name, name, l + 1);
    s->state = 1;
    const u32 mine = s->used = ++seen_t0;
    fetch_t *q = bring1(name);
    if (s->d != now || s->used != mine) return q;
    if (!q || !q->b || !q->n || (expected && q->n != expected) ||
        q->n > SEEN_ONE || !(s->b = (u8 *)malloc(q->n))) {
        *s = {};
        return q;
    }
    memcpy(s->b, q->b, q->n);
    s->n = (u32)q->n;
    seen_n += s->n;
    s->state = 2;
    while (seen_n > SEEN_ALL) {
        seen_t *o = 0;
        for (auto &x : seens)
            if (x.state == 2 && &x != s && (!o || x.used < o->used)) o = &x;
        if (!o) break;
        seen_off(*o);
    }
    return q;
}
static fetch_t *bring1(const char *name) { // null: not now, or it took too long
    if (!visl_file || !can_leave()) return 0;
    fetch_t *q = (fetch_t *)malloc(sizeof *q);
    if (!q) return 0;
    *q = {};
    int r;
    const i64 end = us() + 5000000;
    while ((r = visl_file(name, fetched, q)) == -3 && us() < end) w_Sleep(5);
    if (r) {
        free(q);
        return 0;
    }
    return block([](void *p) { return ((fetch_t *)p)->done; }, q, 20000000)
               ? q
               : 0; // too late: it may still come, the few bytes stay
}
static asi_file *fetch(asi_file *f) {
    fetch_t *q = bring(f->name);
    if (!q) return 0;
    asi_file *o = q->b ? (asi_file *)malloc(sizeof *o) : 0;
    if (o) {
        *o = *f;
        o->next = 0;
        o->data = (u64)q->b;
        o->n = o->cap = (u32)q->n;
        o->open = 0;
        o->gone = 2;
    } else
        free(q->b);
    free(q);
    return o;
}
static bool in_dir(const asi_file *f, const char *d, const char **rest) {
    const size_t n = len(d);
    if (n) {
        if (len(f->name) <= n || !folder_same(f->name, d, n) || f->name[n] != '/') return false;
    }
    *rest = f->name + n + (n != 0);
    return true;
}
static bool is_dir(const char *n) {
    if (!*n) return true;
    if (asi_file *f = look(n)) return f->dir;
    const char *r;
    for (asi_file *f = (asi_file *)now->files; f; f = f->next)
        if (!f->gone && in_dir(f, n, &r)) return true;
    return false;
}
static asi_file *file_new(const char *n, bool dir) {
    u32 k = 0;
    for (asi_file *f = (asi_file *)now->files; f; f = f->next) {
        if (!f->rev && f->full) continue;
        if (f->gone && same(f->name, n)) {
            change c;
            f->gone = 0;
            f->dir = dir;
            f->n = 0;
            f->rev++;
            return f;
        }
        k++;
    }
    if (k >= ASI_FILES) return 0;
    asi_file *f = (asi_file *)malloc(sizeof *f);
    if (!f) return 0;
    memset(f, 0, sizeof *f);
    memcpy(f->name, n, len(n) + 1);
    f->dir = dir;
    f->rev = 1;
    change c;
    f->next = (asi_file *)now->files;
    now->files = (u64)f;
    return f;
}
static bool resize(asi_file *f, u64 n) { // inside a change
    if (f->full || n > ASI_FILE_MAX) return false;
    if (n > f->cap) {
        u64 c = n + n / 2 + 256;
        if (c > ASI_FILE_MAX) c = ASI_FILE_MAX;
        u8 *q = (u8 *)malloc(c);
        if (!q) return false;
        if (f->n) memcpy(q, (void *)f->data, n < f->n ? n : f->n);
        if (f->cap) free((void *)f->data);
        f->data = (u64)q;
        f->cap = (u32)c;
    }
    if (n > f->n) memset((u8 *)f->data + f->n, 0, n - f->n);
    f->n = (u32)n;
    f->rev++;
    return true;
}
// f->n is always the number of resident bytes. A deferred asset keeps its
// prefix for format checks, even when the rest of the file is many MiB.
static u32 file_length(const asi_file *f) {
    return f->full && f->gone != 2 ? f->full : f->n;
}
static size_t read_asset(const asi_file *f, u64 pos, u8 *dst, size_t count) {
    constexpr u32 page = 256u << 10;
    size_t done = 0;
    while (done < count) {
        const u32 start = (u32)pos & ~(page - 1);
        const u32 bytes = f->full - start < page ? f->full - start : page;
        text key;
        (key << f->name << "@").hex(start);
        (key << "+").hex(bytes);
        const u32 skip = (u32)pos - start;
        const size_t n = count - done < bytes - skip ? count - done : bytes - skip;
        // A parser using fgetc must not allocate and copy an entire page per byte.
        // A cache hit never yields or retains a pointer beyond this copy.
        bool hit = false;
        for (auto &s : seens)
            if (s.d == now && s.state == 2 && s.n == bytes && same(s.name, key.b)) {
                memcpy(dst + done, s.b + skip, n);
                s.used = ++seen_t0;
                hit = true;
                break;
            }
        if (!hit) {
            fetch_t *q = bring(key.b, bytes);
            if (!q) break;
            const bool ok = q->b && q->n == bytes;
            if (ok) memcpy(dst + done, q->b + skip, n);
            free(q->b);
            free(q);
            if (!ok) break;
        }
        pos += n;
        done += n;
    }
    return done;
}
static size_t f_read(fhand *h, void *o, size_t n, bool *failed = nullptr) {
    if (failed) *failed = false;
    size_t k = 0;
    if (h->back >= 0 && n) {
        *(u8 *)o = (u8)h->back;
        h->back = -1;
        k = 1;
    }
    const auto *f = h->f;
    const u64 size = file_length(f);
    const u64 left = h->pos < size ? size - h->pos : 0;
    size_t m = n - k < left ? n - k : left;
    if (m && h->pos < f->n) {
        const size_t resident = f->n - h->pos;
        const size_t take = m < resident ? m : resident;
        memcpy((u8 *)o + k, (u8 *)f->data + h->pos, take);
        h->pos += take;
        k += take;
        m -= take;
    }
    if (m) {
        const size_t got = read_asset(f, h->pos, (u8 *)o + k, m);
        h->pos += got;
        k += got;
        if (got < m) {
            last_error = 30; // ERROR_READ_FAULT, distinct from EOF
            h->err = 1;
            if (failed) *failed = true;
            return k;
        }
    }
    if (k < n) h->eof = 1;
    return k;
}
static size_t f_write(fhand *h, const void *p, size_t n) {
    if (!(h->acc & 2)) {
        h->err = 1;
        last_error = 5;
        return 0;
    }
    if (!n) return 0;
    if (h->app) h->pos = h->f->n;
    if (h->pos > ASI_FILE_MAX || n > ASI_FILE_MAX - h->pos) {
        h->err = 1;
        last_error = 112;
        return 0;
    }
    const u64 need = h->pos + n > h->f->n ? h->pos + n : h->f->n;
    change c; // what the payload brought stays as it is: the first change makes a copy
    if (!resize(h->f, need)) {
        h->err = 1;
        last_error = 112;
        once(6, "a file of it gets bigger than 512 KB: the rest is left out");
        return 0;
    }
    memcpy((u8 *)h->f->data + h->pos, p, n);
    h->pos += n;
    h->f->rev++;
    return n;
}
static fhand *
f_open(const char *path, u32 acc, u32 how,
       bool app = false) { // how: as CreateFile's (1 new, 2 always new, 3 there, 4 there or new, 5 there and emptied)
    char n[160];
    if (!own_path(path, n, sizeof n)) {
        once(6, "it wants the file ", path ? path : "", ": only the mod's own folder can be opened");
        last_error = 2;
        return 0;
    }
    asi_file *f = look(n);
    if (is_dir(n)) {
        last_error = 5;
        return 0;
    }
    if (f && f->full) {
        if (acc & 2 || how == 2 || how == 5 || how == 1 || (!ranged_asset(f->name) && !(f = fetch(f)))) {
            last_error = f ? 5 : 2;
            return 0;
        }
    }
    if (f && how == 1) {
        last_error = 80;
        return 0;
    }
    if (!f && (how == 3 || how == 5)) {
        last_error = 2;
        return 0;
    }
    fhand *h = (fhand *)get(sizeof(fhand), true);
    if (!h) {
        last_error = 8;
        return 0;
    }
    last_error = f && (how == 2 || how == 4) ? 183 : 0;
    if (!f && !(f = file_new(n, false))) {
        put(h);
        last_error = 112;
        return 0;
    } else if (f->n && (how == 2 || how == 5)) {
        change c;
        f->n = 0;
        f->rev++;
    }
    f->open++;
    *h = {0x454C4946, f, 0, acc, 0, 0, app, -1};
    return h;
}
static bool f_close(H p) {
    fhand *h = fh(p);
    if (!h) return false;
    if (h->f->gone == 2) {
        free((void *)h->f->data);
        free(h->f);
        h->f = 0;
    } else if (h->f->open)
        h->f->open--;
    h->magic = 0;
    put(h);
    return true;
}
static bool f_seek(fhand *h, i64 by, u32 from) {
    const i64 b = from == 0 ? 0 : from == 1 ? (i64)h->pos - (h->back >= 0) : (i64)file_length(h->f);
    i64 next;
    if (from > 2 || __builtin_add_overflow(b, by, &next) || next < 0) {
        last_error = 131;
        return false;
    }
    h->pos = next;
    h->back = -1;
    h->eof = 0;
    return true;
}
struct path8 {
    char b[400];
    path8(const wc *w) {
        b[0] = 0;
        if (w) {
            i32 k = w_WideCharToMultiByte(65001, 0, w, -1, b, sizeof b - 1, 0, 0);
            b[k] = 0;
        }
    }
};
static u32 give_w(const char *s, wc *o, u32 room) {
    const i32 k = w_MultiByteToWideChar(65001, 0, s, -1, 0, 0);
    if (!o || (i32)room < k) return k;
    w_MultiByteToWideChar(65001, 0, s, -1, o, room);
    return k - 1;
}
static u32 give_a(const char *s, char *o, u32 room) {
    const u32 k = (u32)len(s) + 1;
    if (!o || room < k) return k;
    memcpy(o, s, k);
    return k - 1;
}
W(H, CreateFileA, (const char *n, u32 a, u32, void *, u32 how, u32 fl, H)) {
    u32 acc = (a & 0x80000001 ? 1 : 0) | (a & 0x40000006 ? 2 : 0);
    if (a & 0x10000000) acc = 3;
    fhand *h = f_open(n, acc, how, (a & 0x40000006) == 4);
    if (h && fl & 0x04000000) h->app |= 2;
    return h ? h : (H)-1;
}
W(H, CreateFileW, (const wc *n, u32 a, u32 b, void *c, u32 how, u32 e, H f)) {
    path8 p(n);
    return w_CreateFileA(p.b, a, b, c, how, e, f);
}
static void f_unlink(asi_file *f) {
    change c;
    f->gone = 1;
    f->n = 0;
    f->rev++;
}
W(i32, ReadFile, (H p, void *o, u32 n, u32 *got, u64 *ov)) {
    fhand *h = fh(p);
    if (got) *got = 0;
    if (!h) {
        last_error = 6;
        return 0;
    }
    if (ov) {
        h->pos = ov[2];
    }
    bool failed;
    const u32 k = (u32)f_read(h, o, n, &failed);
    if (got) *got = k;
    if (failed) {
        if (ov) ov[0] = 0xC0000185u, ov[1] = k;
        return 0;
    }
    if (ov) {
        ov[0] = 0;
        ov[1] = k;
        if (!k && n) {
            last_error = 38;
            return 0;
        }
    }
    return 1;
}
W(i32, WriteFile, (H p, const void *b, u32 n, u32 *did, u64 *ov)) {
    if (did) *did = 0;
    fhand *h = fh(p);
    if (!h) {
        if ((u64)p - 0x100 < 3) {
            line((const char *)b, n);
            if (did) *did = n;
            return 1;
        }
        last_error = 6;
        return 0;
    }
    if (ov) {
        if (ov[2] == ~0ull)
            h->pos = h->f->n;
        else
            h->pos = ov[2];
    }
    const u32 k = (u32)f_write(h, b, n);
    if (did) *did = k;
    if (ov) ov[0] = 0, ov[1] = k;
    return k == n;
}
W(i32, GetFileSizeEx, (H p, i64 *o)) {
    fhand *h = fh(p);
    if (!h) {
        last_error = 6;
        return 0;
    }
    *o = file_length(h->f);
    return 1;
}
W(u32, GetFileSize, (H p, u32 *hi)) {
    fhand *h = fh(p);
    if (!h) {
        last_error = 6;
        return ~0u;
    }
    if (hi) *hi = 0;
    last_error = 0;
    return file_length(h->f);
}
W(i32, SetFilePointerEx, (H p, i64 by, i64 *o, u32 from)) {
    fhand *h = fh(p);
    if (!h) {
        last_error = 6;
        return 0;
    }
    if (!f_seek(h, by, from)) return 0;
    if (o) *o = h->pos;
    return 1;
}
W(u32, SetFilePointer, (H p, i32 by, i32 *hi, u32 from)) {
    fhand *h = fh(p);
    if (!h) {
        last_error = 6;
        return ~0u;
    }
    if (!f_seek(h, hi ? (i64)((u64)(u32)*hi << 32 | (u32)by) : by, from)) return ~0u;
    if (hi) *hi = (i32)(h->pos >> 32);
    last_error = 0;
    return (u32)h->pos;
}
W(i32, SetEndOfFile, (H p)) {
    fhand *h = fh(p);
    if (!h || !(h->acc & 2)) {
        last_error = h ? 5 : 6;
        return 0;
    }
    change c;
    if (!resize(h->f, h->pos)) {
        last_error = 112;
        return 0;
    }
    return 1;
}
W(i32, FlushFileBuffers, (H p)) {
    return fh(p) != 0;
}
W(u32, GetFileType, (H p)) {
    if (fh(p)) return 1;
    last_error = (u64)p - 0x100 < 3 ? 0 : 6;
    return (u64)p - 0x100 < 3 ? 2 : 0;
}
static u32 attr(const char *p, asi_file **o) {
    char n[160];
    if (!own_path(p, n, sizeof n)) {
        last_error = 3;
        return ~0u;
    }
    *o = look(n);
    if (is_dir(n)) return 0x10;
    if (!*o) {
        last_error = 2;
        return ~0u;
    }
    return 0x80;
}
W(u32, GetFileAttributesA, (const char *p)) {
    asi_file *f = 0;
    return attr(p, &f);
}
W(u32, GetFileAttributesW, (const wc *p)) {
    path8 q(p);
    return w_GetFileAttributesA(q.b);
}
W(i32, SetFileAttributesA, (const char *p, u32)) {
    asi_file *f = 0;
    return attr(p, &f) != ~0u;
}
W(i32, SetFileAttributesW, (const wc *p, u32 a)) {
    path8 q(p);
    return w_SetFileAttributesA(q.b, a);
}
static const u64 WHEN = 133801632000000000ull; // one time for all files: 2025-01-01
W(i32, GetFileAttributesExA, (const char *p, u32, u32 *o)) {
    asi_file *f = 0;
    const u32 a = attr(p, &f);
    if (a == ~0u) return 0;
    memset(o, 0, 36);
    o[0] = a;
    for (int i = 0; i < 3; i++) memcpy(o + 1 + 2 * i, &WHEN, 8);
    if (f) o[8] = f->full ? f->full : f->n;
    return 1;
}
W(i32, GetFileAttributesExW, (const wc *p, u32 k, u32 *o)) {
    path8 q(p);
    return w_GetFileAttributesExA(q.b, k, o);
}
W(i32, GetFileInformationByHandle, (H p, u32 *o)) {
    fhand *h = fh(p);
    if (!h) {
        last_error = 6;
        return 0;
    }
    memset(o, 0, 52);
    o[0] = 0x80;
    for (int i = 0; i < 3; i++) memcpy(o + 1 + 2 * i, &WHEN, 8);
    o[7] = 0x5649534C;
    o[9] = file_length(h->f);
    o[10] = 1;
    o[12] = (u32)((u64)h->f >> 4);
    return 1;
}
W(i32, GetFileInformationByHandleEx, (H p, u32 k, void *o, u32 n)) {
    fhand *h = fh(p);
    if (!h) {
        last_error = 6;
        return 0;
    }
    if (k == 0 && n >= 40) {
        u64 *q = (u64 *)o;
        for (int i = 0; i < 4; i++) q[i] = WHEN;
        q[4] = 0x80;
        return 1;
    }
    if (k == 1 && n >= 24) {
        u64 *q = (u64 *)o;
        q[0] = q[1] = file_length(h->f);
        q[2] = 1;
        return 1;
    }
    if (k == 9 && n >= 8) {
        ((u32 *)o)[0] = 0x80;
        ((u32 *)o)[1] = 0;
        return 1;
    }
    last_error = 87;
    return 0;
}
W(i32, SetFileInformationByHandle, (H p, u32 k, const void *v, u32 n)) {
    fhand *h = fh(p);
    if (!h) {
        last_error = 6;
        return 0;
    }
    if (h->f->full) {
        last_error = 5;
        return 0;
    }
    if (k == 6 && n >= 8) {
        change c;
        if (*(const u64 *)v > ASI_FILE_MAX || !resize(h->f, *(const u64 *)v)) {
            last_error = 112;
            return 0;
        }
        return 1;
    }
    if ((k == 4 || k == 21) && n) {
        if (*(const u8 *)v & 1) f_unlink(h->f);
        return 1;
    }
    if (k == 0) return 1;
    last_error = 87;
    return 0;
}
W(i32, file_yes, (H p)) {
    if (fh(p)) return 1;
    last_error = 6;
    return 0;
}
W(i32, DeleteFileA, (const char *p)) {
    asi_file *f = 0;
    const u32 a = attr(p, &f);
    if (a == ~0u) return 0;
    if (a == 0x10 || f->full) {
        last_error = 5;
        return 0;
    }
    f_unlink(f);
    return 1;
}
W(i32, DeleteFileW, (const wc *p)) {
    path8 q(p);
    return w_DeleteFileA(q.b);
}
W(i32, CreateDirectoryA, (const char *p, void *)) {
    char n[160];
    if (!own_path(p, n, sizeof n)) {
        last_error = 3;
        return 0;
    }
    if (is_dir(n) || look(n)) {
        last_error = 183;
        return 0;
    }
    if (!file_new(n, true)) {
        last_error = 112;
        return 0;
    }
    return 1;
}
W(i32, CreateDirectoryW, (const wc *p, void *a)) {
    path8 q(p);
    return w_CreateDirectoryA(q.b, a);
}
W(i32, RemoveDirectoryA, (const char *p)) {
    char n[160];
    const char *r;
    if (!own_path(p, n, sizeof n) || !*n || !is_dir(n)) {
        last_error = 3;
        return 0;
    }
    for (asi_file *f = (asi_file *)now->files; f; f = f->next)
        if (!f->gone && in_dir(f, n, &r)) {
            last_error = 145;
            return 0;
        }
    if (asi_file *f = look(n)) f_unlink(f);
    return 1;
}
W(i32, RemoveDirectoryW, (const wc *p)) {
    path8 q(p);
    return w_RemoveDirectoryA(q.b);
}
static i32 copy_to(const char *a, const char *b, bool over, bool move) {
    char n[160];
    asi_file *f = 0;
    const u32 k = attr(a, &f);
    if (k == ~0u) return 0;
    if (k == 0x10 || !own_path(b, n, sizeof n) || is_dir(n)) {
        last_error = 5;
        return 0;
    }
    asi_file *g = look(n);
    if (g == f) return 1;
    if (f->full || (g && g->full)) {
        last_error = 5; // a deferred header alone is never a valid copy
        return 0;
    }
    if (g && !over) {
        last_error = 183;
        return 0;
    }
    if (!g && !(g = file_new(n, false))) {
        last_error = 112;
        return 0;
    }
    {
        change c;
        if (!resize(g, f->n)) {
            last_error = 112;
            return 0;
        }
        if (f->n) {
            if (!g->cap) return 0;
            memcpy((void *)g->data, (void *)f->data, f->n);
        }
    }
    if (move) f_unlink(f);
    return 1;
}
W(i32, MoveFileExA, (const char *a, const char *b, u32 f)) {
    return copy_to(a, b, f & 1, true);
}
W(i32, MoveFileExW, (const wc *a, const wc *b, u32 f)) {
    path8 p(a), q(b);
    return copy_to(p.b, q.b, f & 1, true);
}
W(i32, MoveFileA, (const char *a, const char *b)) {
    return copy_to(a, b, false, true);
}
W(i32, MoveFileW, (const wc *a, const wc *b)) {
    path8 p(a), q(b);
    return copy_to(p.b, q.b, false, true);
}
W(i32, CopyFileA, (const char *a, const char *b, i32 no)) {
    return copy_to(a, b, !no, false);
}
W(i32, CopyFileW, (const wc *a, const wc *b, i32 no)) {
    path8 p(a), q(b);
    return copy_to(p.b, q.b, !no, false);
}
static void full(const char *p, text &t) {
    char n[160];
    if (!own_path(p, n, sizeof n)) {
        t << p;
        return;
    }
    t << "C:\\visl\\mods";
    const char *s = now->name;
    size_t d = 0;
    for (size_t i = 0; s[i]; i++)
        if (s[i] == '/') {
            d = i;
            break;
        }
    if (d) {
        t << "\\";
        for (size_t i = 0; i < d; i++) {
            char c[2] = {s[i], 0};
            t << c;
        }
    }
    if (*n) t << "\\";
    for (const char *q = n; *q; q++) {
        char c[2] = {*q == '/' ? '\\' : *q, 0};
        t << c;
    }
}
W(u32, GetFullPathNameA, (const char *p, u32 n, char *o, char **file)) {
    text t;
    full(p, t);
    const u32 k = give_a(t.b, o, n);
    if (file) {
        *file = 0;
        if (o && k < n)
            for (char *q = o; *q; q++)
                if (*q == '\\' && q[1]) *file = q + 1;
    }
    return k;
}
W(u32, GetFullPathNameW, (const wc *p, u32 n, wc *o, wc **file)) {
    path8 q(p);
    text t;
    full(q.b, t);
    const u32 k = give_w(t.b, o, n);
    if (file) {
        *file = 0;
        if (o && k < n)
            for (wc *r = o; *r; r++)
                if (*r == '\\' && r[1]) *file = r + 1;
    }
    return k;
}
W(u32, GetCurrentDirectoryA, (u32 n, char *o)) {
    return w_GetFullPathNameA("", n, o, 0);
}
W(u32, GetCurrentDirectoryW, (u32 n, wc *o)) {
    return w_GetFullPathNameW(WNONE, n, o, 0);
}
// lists of files: every name once, folders too
static bool wild(const char *p, const char *s) {
    for (;; p++, s++) {
        if (*p == '*') {
            while (*p == '*') p++;
            if (!*p) return true;
            for (; *s; s++)
                if (wild(p, s)) return true;
            return false;
        }
        if (!*s) {
            while (*p == '*') p++;
            return !*p;
        }
        if (*p != '?' && low(*p) != low(*s)) return false;
    }
}
static bool find_on(fsearch *s, u32 *d, char *name) {
    char *cut = s->pat;
    for (char *q = s->pat; *q; q++)
        if (*q == '/') cut = q;
    const bool sub = cut != s->pat || *cut == '/';
    char dir[160];
    const size_t dn = sub ? cut - s->pat : 0;
    memcpy(dir, s->pat, dn);
    dir[dn] = 0;
    const char *pat = sub ? cut + 1 : s->pat;
    if (same(pat, "*.*")) pat = "*";
    for (; s->at; s->at = s->at->next) {
        asi_file *f = s->at;
        const char *r;
        if (f->gone || !in_dir(f, dir, &r)) continue;
        size_t k = 0;
        while (r[k] && r[k] != '/') k++;
        const bool folder = r[k] || f->dir;
        memcpy(name, r, k);
        name[k] = 0;
        if (!wild(pat, name)) continue;
        if (folder) {
            bool had = false;
            const char *q;
            for (asi_file *g = (asi_file *)now->files; g != f; g = g->next)
                if (!g->gone && in_dir(g, dir, &q) && len(q) >= k && folder_same(q, name, k) && (!q[k] || q[k] == '/'))
                    had = true;
            if (had) continue;
        }
        memset(d, 0, 44);
        d[0] = folder ? 0x10 : 0x80;
        for (int i = 0; i < 3; i++) memcpy(d + 1 + 2 * i, &WHEN, 8);
        d[8] = folder ? 0 : f->full ? f->full : f->n;
        s->at = f->next;
        return true;
    }
    last_error = 18;
    return false;
}
static fsearch *find_new(const char *p) {
    fsearch *s = (fsearch *)get(sizeof(fsearch), true);
    if (!s) return 0;
    s->magic = 0x444E4946;
    if (!own_path(p, s->pat, sizeof s->pat)) {
        put(s);
        last_error = 3;
        return 0;
    }
    s->at = (asi_file *)now->files;
    return s;
}
static fsearch *fs(H h) {
    return (u64)h > 0x100000 && (i64)h > 0 && size(h) == sizeof(fsearch) && *(u32 *)h == 0x444E4946 ? (fsearch *)h : 0;
}
W(H, FindFirstFileA, (const char *p, u32 *d)) {
    fsearch *s = find_new(p);
    if (!s) return (H)-1;
    char n[160];
    if (!find_on(s, d, n)) {
        put(s);
        last_error = 2;
        return (H)-1;
    }
    memset(d + 11, 0, 274);
    memcpy(d + 11, n, len(n) + 1);
    return s;
}
W(i32, FindNextFileA, (H h, u32 *d)) {
    fsearch *s = fs(h);
    char n[160];
    if (!s) {
        last_error = 6;
        return 0;
    }
    if (!find_on(s, d, n)) return 0;
    memset(d + 11, 0, 274);
    memcpy(d + 11, n, len(n) + 1);
    return 1;
}
W(H, FindFirstFileW, (const wc *p, u32 *d)) {
    path8 q(p);
    fsearch *s = find_new(q.b);
    if (!s) return (H)-1;
    char n[160];
    if (!find_on(s, d, n)) {
        put(s);
        last_error = 2;
        return (H)-1;
    }
    memset(d + 11, 0, 548);
    give_w(n, (wc *)(d + 11), 260);
    return s;
}
W(i32, FindNextFileW, (H h, u32 *d)) {
    fsearch *s = fs(h);
    char n[160];
    if (!s) {
        last_error = 6;
        return 0;
    }
    if (!find_on(s, d, n)) return 0;
    memset(d + 11, 0, 548);
    give_w(n, (wc *)(d + 11), 260);
    return 1;
}
W(H, FindFirstFileExW, (const wc *p, u32, u32 *d, u32, void *, u32)) {
    return w_FindFirstFileW(p, d);
}
W(i32, FindClose, (H h)) {
    fsearch *s = fs(h);
    if (!s) {
        last_error = 6;
        return 0;
    }
    s->magic = 0;
    put(s);
    return 1;
}
#include "local_maps.h"
W(i32, CloseHandle, (H h)) {
    if (close_section(h)) return 1;
    if (f_close(h)) return 1;
    if (!ev_close(h)) snap_close(h);
    return 1;
}
// ---- settings files (.ini)
struct slice {
    const char *s;
    size_t n;
};
static slice trim(const char *a, const char *b) {
    while (a < b && (*a == ' ' || *a == '\t' || *a == '\r')) a++;
    while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r')) b--;
    return {a, (size_t)(b - a)};
}
static bool eq(slice a, const char *b) {
    return a.n == len(b) && folder_same(a.s, b, a.n);
}
struct ini {
    asi_file *f = 0;
    const char *s = 0, *e = 0, *line = 0, *next = 0;
    char how = 0;
    slice k = {}, v = {}; // how: 's' section (k), 'v' value
    ini(const char *p) {
        char n[160];
        if (own_path(p, n, sizeof n)) f = look(n);
        if (f && !f->dir) {
            s = (const char *)f->data;
            e = s + f->n;
            if (f->n > 2 && !memcmp(s, "\xef\xbb\xbf", 3)) s += 3;
            next = s;
        }
    }
    bool step() {
        if (!next || next >= e) return false;
        line = next;
        const char *q = line;
        while (q < e && *q != '\n') q++;
        next = q < e ? q + 1 : q;
        slice t = trim(line, q);
        how = 0;
        if (!t.n || *t.s == ';' || *t.s == '#') return true;
        if (*t.s == '[') {
            const char *c = t.s;
            while (c < t.s + t.n && *c != ']') c++;
            k = trim(t.s + 1, c);
            how = 's';
            return true;
        }
        const char *c = t.s;
        while (c < t.s + t.n && *c != '=') c++;
        if (c == t.s + t.n) return true;
        k = trim(t.s, c);
        v = trim(c + 1, t.s + t.n);
        if (v.n > 1 && (*v.s == '"' || *v.s == '\'') && v.s[v.n - 1] == *v.s) v.s++, v.n -= 2;
        how = 'v';
        return true;
    }
    bool find(const char *sec, const char *key) {
        bool in = false;
        while (step()) {
            if (how == 's') {
                if (in) return false;
                in = eq(k, sec);
            } else if (in && how == 'v' && eq(k, key))
                return true;
        }
        return false;
    }
};
static u32 ini_get(const char *sec, const char *key, const char *d, char *o, u32 room, const char *file) {
    if (!room) return 0;
    u32 n = 0;
    auto add = [&](slice x) {
        for (size_t i = 0; i < x.n && n + 2 < room; i++) o[n++] = x.s[i];
        if (n + 1 < room) o[n++] = 0;
    };
    ini i(file);
    if (!sec || !key) {
        bool in = !sec;
        while (i.step()) {
            if (i.how == 's') {
                if (!sec)
                    add(i.k);
                else
                    in = eq(i.k, sec);
            } else if (sec && in && i.how == 'v')
                add(i.k);
        }
        o[n] = 0;
        if (!n && room > 1) o[1] = 0;
        return n;
    }
    slice v = {d ? d : "", d ? len(d) : 0};
    if (i.find(sec, key))
        v = i.v;
    else
        while (v.n && v.s[v.n - 1] == ' ') v.n--;
    while (n < v.n && n + 1 < room) {
        o[n] = v.s[n];
        n++;
    }
    o[n] = 0;
    return n;
}
W(u32, GetPrivateProfileStringA, (const char *s, const char *k, const char *d, char *o, u32 n, const char *f)) {
    return ini_get(s, k, d, o, n, f);
}
W(u32, GetPrivateProfileStringW, (const wc *s, const wc *k, const wc *d, wc *o, u32 n, const wc *f)) {
    path8 a(s), b(k), c(d), e(f);
    if (!n) return 0;
    const u32 m = n < 0x8000 ? n * 3 : 0x18000;
    char *t = (char *)get(m, true);
    if (!t) return 0;
    const u32 l = ini_get(s ? a.b : 0, k ? b.b : 0, d ? c.b : 0, t, m, e.b);
    u32 q = 0;
    for (u32 i = 0; i < l && q + 1 < n;) {
        u32 x = i;
        while (x < l && t[x]) x++;
        const i32 g = w_MultiByteToWideChar(65001, 0, t + i, x - i, o + q, n - q - 1);
        if (x > i && !g) {
            for (; i < x && q + 1 < n; i++) o[q++] = (u8)t[i];
            break;
        }
        q += g;
        if (x < l && q + 1 < n) o[q++] = 0;
        i = x + 1;
    }
    o[q] = 0;
    put(t);
    return q;
}
W(u32, GetPrivateProfileIntA, (const char *s, const char *k, i32 d, const char *f)) {
    char b[64];
    if (!s || !k || !ini_get(s, k, "", b, sizeof b, f)) return d;
    return (u32)sig(b, 0, 0, INT64_MIN, INT64_MAX);
}
W(u32, GetPrivateProfileIntW, (const wc *s, const wc *k, i32 d, const wc *f)) {
    path8 a(s), b(k), c(f);
    return w_GetPrivateProfileIntA(a.b, b.b, d, c.b);
}
W(u32, GetPrivateProfileSectionNamesA, (char *o, u32 n, const char *f)) {
    return ini_get(0, 0, 0, o, n, f);
}
W(u32, GetPrivateProfileSectionA, (const char *s, char *o, u32 room, const char *f)) {
    ini i(f);
    bool in = false;
    u32 n = 0;
    if (!room) return 0;
    while (i.step()) {
        if (i.how == 's')
            in = eq(i.k, s);
        else if (in && i.how == 'v') {
            slice p[3] = {i.k, {"=", 1}, i.v};
            for (auto &x : p)
                for (size_t j = 0; j < x.n && n + 2 < room; j++) o[n++] = x.s[j];
            if (n + 1 < room) o[n++] = 0;
        }
    }
    o[n] = 0;
    return n;
}
W(i32, WritePrivateProfileStringA, (const char *sec, const char *key, const char *v, const char *file)) {
    if (!sec) return 1;
    const char *end0 = 0, *a = 0, *b = 0;
    bool in = false, seen = false;
    {
        ini i(file);
        while (i.step()) {
            if (i.how == 's') {
                if (in && !key) {
                    b = i.line;
                    break;
                }
                in = !seen && eq(i.k, sec);
                if (in) {
                    seen = true;
                    end0 = i.next;
                    if (!key) a = i.line, b = i.e;
                }
            } else if (in && i.how == 'v') {
                end0 = i.next;
                if (key && eq(i.k, key)) {
                    a = i.line;
                    b = i.next;
                    break;
                }
            }
        }
    }
    if (!a && (!key || !v)) return 1;
    fhand *h = f_open(file, 3, 4);
    if (!h) return 0;
    asi_file *f = h->f;
    const char *s = (const char *)f->data;
    const size_t old = f->n;
    text t;
    char cr[3] = "\r\n";
    const char *at = a ? a : end0 ? end0 : s + old;
    const char *to = a ? b : at;
    const bool nl = !a && at > s && at[-1] != '\n';
    const size_t want = (key ? len(sec) + len(key) + (v ? len(v) : 0) : 0) + 16;
    char *add = (char *)get(want, true);
    if (!add) {
        f_close(h);
        return 0;
    }
    size_t n = 0;
    auto w = [&](const char *q) {
        while (*q) add[n++] = *q++;
    };
    if (nl) w(cr);
    if (key && v) {
        if (!a && !end0) {
            w("[");
            w(sec);
            w("]");
            w(cr);
        }
        w(key);
        w("=");
        w(v);
        w(cr);
    }
    const size_t front = at - s, rest = s + old - to;
    u8 *q = (u8 *)malloc(front + n + rest + 64);
    const bool ok = q && front + n + rest <= ASI_FILE_MAX;
    if (ok) {
        memcpy(q, s, front);
        memcpy(q + front, add, n);
        memcpy(q + front + n, to, rest);
        change c;
        if (f->cap) free((void *)f->data);
        f->data = (u64)q;
        f->n = (u32)(front + n + rest);
        f->cap = f->n + 64;
        f->rev++;
    } else {
        if (q) free(q);
        last_error = 112;
    }
    put(add);
    f_close(h);
    return ok;
}
W(i32, WritePrivateProfileStringW, (const wc *s, const wc *k, const wc *v, const wc *f)) {
    path8 a(s), b(k), e(f);
    const size_t n = v ? wlen(v) * 3 + 1 : 1;
    char *t = (char *)get(n, true);
    if (!t) return 0;
    if (v) w_WideCharToMultiByte(65001, 0, v, -1, t, (i32)n, 0, 0);
    const i32 r = w_WritePrivateProfileStringA(s ? a.b : 0, k ? b.b : 0, v ? t : 0, e.b);
    put(t);
    return r;
}
// ---- the C library's files
static fhand *c_open(const char *n, const char *m) {
    u32 acc = 0, how = 3;
    bool app = false;
    for (; m && *m; m++) {
        if (*m == 'r')
            acc |= 1;
        else if (*m == 'w')
            acc |= 2, how = 2;
        else if (*m == 'a')
            acc |= 2, how = 4, app = true;
        else if (*m == '+')
            acc = 3;
        else if (*m == 'x')
            how = 1;
        else if (*m == ',')
            break;
    }
    fhand *h = f_open(n, acc, how, app);
    err_no = h ? err_no : last_error == 80 ? 17 : last_error == 5 ? 13 : 2;
    return h;
}
W(H, fopen, (const char *n, const char *m)) {
    return c_open(n, m);
}
W(i32, fopen_s, (H * o, const char *n, const char *m)) {
    *o = c_open(n, m);
    return *o ? 0 : err_no;
}
W(H, _fsopen, (const char *n, const char *m, i32)) {
    return c_open(n, m);
}
W(H, _wfopen, (const wc *n, const wc *m)) {
    path8 a(n), b(m);
    return c_open(a.b, b.b);
}
W(i32, _wfopen_s, (H * o, const wc *n, const wc *m)) {
    *o = w__wfopen(n, m);
    return *o ? 0 : err_no;
}
W(H, _wfsopen, (const wc *n, const wc *m, i32)) {
    return w__wfopen(n, m);
}
W(i32, fclose, (H p)) {
    return f_close(p) ? 0 : -1;
}
W(size_t, fread, (void *o, size_t a, size_t b, H p)) {
    fhand *h = fh(p);
    size_t n;
    return !h || !a || __builtin_mul_overflow(a, b, &n) || !(h->acc & 1) ? 0 : f_read(h, o, n) / a;
}
W(size_t, fwrite, (const char *s, size_t a, size_t b, H p)) {
    size_t n;
    if (!a || __builtin_mul_overflow(a, b, &n)) return 0;
    if (fhand *h = fh(p)) return f_write(h, s, n) / a;
    line(s, n);
    return b;
}
W(i32, fputs, (const char *s, H p)) {
    if (fhand *h = fh(p)) return f_write(h, s, len(s)) == len(s) ? 0 : -1;
    line(s, len(s));
    return 0;
}
W(i32, fputc, (i32 c, H p)) {
    if (fhand *h = fh(p)) {
        const u8 b = (u8)c;
        return f_write(h, &b, 1) ? b : -1;
    }
    return c;
}
W(i32, fgetc, (H p)) {
    fhand *h = fh(p);
    u8 b;
    return h && h->acc & 1 && f_read(h, &b, 1) ? b : -1;
}
W(char *, fgets, (char *o, i32 n, H p)) {
    fhand *h = fh(p);
    i32 k = 0;
    if (!h || n < 1) return 0;
    while (k + 1 < n) {
        u8 b;
        if (!f_read(h, &b, 1)) break;
        o[k++] = (char)b;
        if (b == '\n') break;
    }
    if (!k) return 0;
    o[k] = 0;
    return o;
}
W(i32, ungetc, (i32 c, H p)) {
    fhand *h = fh(p);
    if (!h || c < 0 || h->back >= 0) return -1;
    h->back = c & 255;
    h->eof = 0;
    return h->back;
}
W(i32, fseek, (H p, i32 by, i32 from)) {
    fhand *h = fh(p);
    return h && f_seek(h, by, from) ? 0 : -1;
}
W(i32, _fseeki64, (H p, i64 by, i32 from)) {
    fhand *h = fh(p);
    return h && f_seek(h, by, from) ? 0 : -1;
}
W(i64, _ftelli64, (H p)) {
    fhand *h = fh(p);
    return h ? (i64)h->pos - (h->back >= 0) : -1;
}
W(i32, ftell, (H p)) {
    return (i32)w__ftelli64(p);
}
W(i32, fgetpos, (H p, i64 *o)) {
    *o = w__ftelli64(p);
    return *o < 0 ? -1 : 0;
}
W(i32, fsetpos, (H p, const i64 *o)) {
    return w__fseeki64(p, *o, 0);
}
W(void, rewind, (H p)) {
    if (fhand *h = fh(p)) {
        f_seek(h, 0, 0);
        h->err = 0;
    }
}
W(i32, feof, (H p)) {
    fhand *h = fh(p);
    return h && h->eof;
}
W(i32, ferror, (H p)) {
    fhand *h = fh(p);
    return h && h->err;
}
W(void, clearerr, (H p)) {
    if (fhand *h = fh(p)) h->eof = h->err = 0;
}
W(i32, remove, (const char *p)) {
    if (w_DeleteFileA(p)) return 0;
    err_no = 2;
    return -1;
}
W(i32, rename, (const char *a, const char *b)) {
    if (copy_to(a, b, false, true)) return 0;
    err_no = last_error == 183 ? 17 : 2;
    return -1;
}
W(i32, _access, (const char *p, i32)) {
    asi_file *f = 0;
    if (attr(p, &f) != ~0u) return 0;
    err_no = 2;
    return -1;
}
W(i32, _waccess, (const wc *p, i32 m)) {
    path8 q(p);
    return w__access(q.b, m);
}
W(i32, _mkdir, (const char *p)) {
    if (w_CreateDirectoryA(p, 0)) return 0;
    err_no = last_error == 183 ? 17 : 2;
    return -1;
}
W(i32, __stdio_common_vfprintf, (u64, H p, const char *f, void *, const u64 *a)) {
    char b[600];
    size_t n = format(b, sizeof b, f, a);
    if (fhand *h = fh(p)) {
        if (n < sizeof b) return f_write(h, b, n) == n ? (i32)n : -1;
        char *q = (char *)get(n + 1, false);
        if (!q) return -1;
        format(q, n + 1, f, a);
        const size_t w = f_write(h, q, n);
        put(q);
        return w == n ? (i32)n : -1;
    }
    line(b, n < sizeof b ? n : sizeof b);
    return (i32)n;
}
// the lowest way of reading and writing (Rust mods use it)
W(u32, NtReadFile, (H p, H, void *, void *, u64 *io, void *o, u32 n, const i64 *at, u32 *)) {
    fhand *h = fh(p);
    if (!h) return 0xC0000008u;
    if (at && *at >= 0) h->pos = *at;
    bool failed;
    const size_t k = f_read(h, o, n, &failed);
    io[1] = k;
    io[0] = failed ? 0xC0000185u : k || !n ? 0 : 0xC0000011u;
    return (u32)io[0];
}
W(u32, NtWriteFile, (H p, H, void *, void *, u64 *io, const void *b, u32 n, const i64 *at, u32 *)) {
    fhand *h = fh(p);
    if (!h) {
        if ((u64)p - 0x100 > 2) return 0xC0000008u;
        line((const char *)b, n);
        io[0] = 0;
        io[1] = n;
        return 0;
    }
    if (at && *at >= 0)
        h->pos = *at;
    else if (at && *at == -1)
        h->pos = h->f->n;
    const size_t k = f_write(h, b, n);
    io[1] = k;
    io[0] = k == n ? 0 : 0xC000007Fu;
    return (u32)io[0];
}
W(u32, RtlNtStatusToDosError, (u32 s)) {
    return s == 0             ? 0
           : s == 0xC0000008u ? 6
           : s == 0xC0000011u ? 38
           : s == 0xC000007Fu ? 112
           : s == 0xC0000022u ? 5
           : s == 0xC0000034u ? 2
                              : 317;
}
