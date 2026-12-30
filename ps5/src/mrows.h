// Rows of mods in the list on the left of the pause map (vise.gameui.map.row_add), with groups inside them; after
// VISE's map_rows.cpp and game_ui.cpp (letilav0, MIT), places of the PS5 game found by us. Off with "map" in off.txt.
// The list belongs to a script of the game: it fills nine rows into an array with room for sixteen and hears of every
// move of the light through the game's event call.
//   0x52502EA, 0x2FAEFC1 and 0x6D575FB (one function on the Xbox; on the PS5 built into the place that hands a script
//   its waiting messages - the map's come that way -, the game's own sender and the scripts' command for sending) call
//   of the script's listener ({ listener, event }): our rows go in after the script filled its own; a move onto one of
//   ours never reaches the script 0x8C2BDDD call of the script's "fill rows a to b of the strip on the right" ({
//   listener, a, b }): ours are laid over what it filled 0x6D56760 the script's own look for messages, every frame
//   while the map is open: all work on its lists is done there, on its own thread 0x528D900 (map, mark, filter): may
//   this mark be seen; while the light is on a row of ours only its marks and the ones that always show
struct mr_row {
    u32 slot, parent, label, pad;
    u64 pic;
}; // slot from 1; parent: slot of the row it stands in, 0 none
struct mr_item {
    u32 kind, v;
    bool operator==(const mr_item &o) const {
        return kind == o.kind && v == o.v;
    }
}; // 0 a mark (its number), 1 a group, 2 a heading (words)
enum : u32 {
    MR_ROWS = 64,
    MR_TOP = 7,
    MR_MARKS = 256,
    MR_STRIP = 330,
    MR_BLIPS = 512,
    MR_QUEUE = 0x7EE5DFB9u,
    MR_LIST = 0x2992CAE8u,
    MR_RLIST = 0x612EC968u,
    MR_RIGHT = 0x79B7A4BCu,
    MR_LEFT = 0x37418674u,
    MR_BACK = 0x48DA7A6Du,
    MR_FOCUS = 0x984750E7u,
    MR_PICK = 0xB841988Cu
};
enum : u32 {
    K_SOURCE = ~0xFA813B87u,
    K_LIST = 0x847B8FC4u,
    K_WRAP = 0x3300F2B0u,
    K_ITEM = 0xF8111D1Cu,
    K_STRIP = 0x06B581ACu,
    K_ITEMS = 0x4EAF4AFEu,
    K_BOUND = 0x937D990Fu,
    K_ARR = 0xE4BF15E8u
};
static const u32 MR_KIND[3] = {0x3529322Bu, 0xF22A9866u, 0x30E31F2Du},
                 MR_LOOK[3] = {0x797E3F4Bu, 0x994B3E98u, 0xA9317F68u};
static const u16 MR_SIZE[3] = {0x22, 0x2C, 0x1C};
struct mcell {
    u64 *a, *r;
    i32 n, pad;
};
static volatile u32 mr_n, mr_seq;
extern "C" {
__attribute__((used)) volatile u32 mr_vis_on, mr_due;
}
static volatile u32 mr_made, mr_shown_n, mr_laid, mr_failed;
static const char *volatile mr_why;
static volatile int mr_busy;
static volatile u64 mr_by;
struct mr_due_t {
    u8 kind;
    i32 cat, open, group;
    u32 entry, back;
    bool moved, has_back;
}; // kind 0 none, 1 add, 2 light on, 3 keep, 4 give back
struct mr_shown_t {
    bool on, in, head_wait;
    u32 cat, head, n, was_n, was_at, was_head;
    mr_item r[MR_STRIP];
};
struct mr_state { // the map that is open
    u32 titles, listed, all;
    mr_row row[MR_ROWS];
    u8 top[MR_TOP];
    u32 groups_n;
    u8 group[MR_ROWS];
    u64 cls[3], cls_of;
    bool focused, fills, preview, add, moved, show, ctx;
    i32 ours, open, back;
    u32 entry, col, marks, groups, depth;
    mr_due_t due;
    mr_shown_t shown;
}; // col 0 the rows, 1 the strip, 2 inside a group
static struct mr_all { // 16 KB, taken when the first mod asks for a row
    mr_row rows[MR_ROWS], fresh[MR_ROWS];
    volatile u64 blip[MR_BLIPS]; // what the mods want; mark number | slot << 32
    struct {
        volatile u32 seq, n;
        u32 h[MR_MARKS];
    } vis;
    u32 h[MR_MARKS];
    mr_state now;
    mr_shown_t next;
} *mr_p;
#define mr mr_p->now
#define mr_next mr_p->next
#define mr_vis mr_p->vis
#define mr_blip mr_p->blip
#define mr_rows mr_p->rows
#ifdef VM_PC
extern "C" {
void pc_mcall(u32 rva, u64 *a, u64 *r, int n);
u64 pc_mnew(u64 kind);
u64 pc_marr(u64 kind, u32 n);
u32 pc_mthread();
u8 pc_mseen(u8 *, u8 *, const void *);
}
static u64 mr_new(u64 kind) {
    return pc_mnew(kind);
}
static u64 mr_arr(u64 kind, u32 n) {
    return pc_marr(kind, n);
}
static void mr_call(u32 rva, u64 *a, u64 *r, int n) {
    pc_mcall(rva, a, r, n);
}
static u32 mr_thread() {
    return pc_mthread();
}
#define vm_mshow_game pc_mseen
#else
extern "C" u8 vm_mshow_game(u8 *map, u8 *mark, const void *filter);
static u64 mr_new(u64 kind) {
    return ((u64 (*)(u64, u64))(S.base + 0xF9A650u))(kind, 0);
}
static u64 mr_arr(u64 kind, u32 n) {
    return ((u64 (*)(u32, u32, u64))(S.base + 0xF869C0u))(n, n, kind);
}
static void mr_call(u32 rva, u64 *a, u64 *r, int n) {
    mcell c = {a, r, n, 1};
    ((void (*)(mcell *))(S.base + rva))(&c);
}
static u32 mr_thread() {
    u8 *fs;
    __asm__("mov %%fs:0, %0" : "=r"(fs));
    const u8 *t = *(u8 **)(fs - 0x180), *i = t ? *(u8 **)(t + 8) : 0;
    return i ? *(const u32 *)(i + 0x350) : 0;
}
#endif
#define M8(a) (*(volatile u64 *)(a))
#define M4(a) (*(volatile u32 *)(a))
static bool m_ok(u64 o, u32 n) {
    return !(o & 7) && !(o >> 47) && readable(o, n);
}
static u64 m_class(u64 o) {
    if (!m_ok(o, 0x18)) return 0;
    const u64 k = M8(o) & 0xFFFFFFFFFFFFFFull;
    return m_ok(k, 0x88) ? k : 0;
}
static bool m_is(u64 o, u32 what) {
    const u64 k = m_class(o);
    return k && M4(k + 0x18) == what;
}
static u32 m_size(u64 k) {
    return *(volatile u16 *)(k + 0x70);
} // bytes behind the first eight
static void m_ref(u64 at,
                  u64 v) { // as the game's scripts store an object in an object: the collector must hear of young ones
    M8(at) = v;
    const u64 y = M8(S.base + 0xE7C5210u), d = at - M8(S.base + 0xE7C5280u);
    if (v >= y && v <= y + 0x1FFFFF && d < 0x1000000) *(volatile u8 *)(M8(S.base + 0xE7C5290u) + (d >> 9)) = 1;
}
static u64 m_at(u64 arr, u32 i) {
    return arr + 0x28 + 8ull * i;
}
static bool m_tell(u32 rva, u64 field) {
    u64 a[1] = {field}, r[1] = {};
    mr_call(rva, a, r, 1);
    return true;
}
static bool m_field(u64 field) {
    return m_tell(0x6D604F0u, field);
}
static u64 m_handle(u32 h) { // number of a held object -> where it is now
    const u64 o = script_heap();
    if (!o || (i32)h >= 0) return 0;
    const u64 b = o + 0x15A8 + (h & 15) * 0x40ull, rows = M8(b);
    const u32 i = h >> 4 & 0xFFFF, n = M4(b + 8), size = M4(b + 0xC);
    if (i >= n || size < 8 || size > 4096 || !readable(rows + (u64)i * size, 8)) return 0;
    return M8(rows + (u64)i * size) & 0xFFFFFFFFFFFFFFull;
}
static u64 m_source(u32 *thread = 0) { // the object the map's list and strip hang on
    glock g;
    const u32 n = M4(S.base + 0xC31F960u);
    const u64 at = M8(S.base + 0xC31F968u);
    if (!n || n > 4096 || !readable(at, (u64)n * 0x190)) return 0;
    for (u32 k = 0; k < n; k++)
        for (u32 i = 0; i < 16; i++) {
            const u64 e = at + k * 0x190ull;
            if (*(volatile u8 *)(e + i) & 0x80 || M4(e + 0x10 + i * 0x18) != 0x2E7CBED6u) continue;
            const u64 b = M8(e + 0x18 + i * 0x18);
            if (!m_ok(b, 0x4D0) || M4(b + 0x4C8) != K_SOURCE) return 0;
            if (thread) *thread = M4(b + 0x4C4);
            const u64 o = m_handle(M4(b + 0x4C0));
            return m_is(o, K_SOURCE) ? o : 0;
        }
    return 0;
}
static bool m_fail(const char *why) {
    mr_why = why;
    __atomic_add_fetch(&mr_failed, 1, __ATOMIC_RELAXED);
    return false;
}
struct m_list {
    u64 list, arr;
    u32 n, room;
};
static bool m_read(u64 field, u32 kind, m_list &o) {
    o.list = M8(field);
    if (!m_is(o.list, kind)) return false;
    o.arr = M8(o.list + 8);
    o.n = M4(o.list + 0x10);
    if (!m_is(o.arr, K_ARR) || M4(o.arr + 0x10) != 8) return false;
    o.room = M4(o.arr + 8);
    return o.n <= o.room && o.room <= 4096 && readable(o.arr, 0x28 + 8ull * o.room);
}
static bool m_titles(m_list &o) {
    const u64 s = m_source();
    return s && m_read(s + 0x20, K_LIST, o);
}
static u64 m_item(const m_list &o, u32 i, u64 *wrap = 0) {
    const u64 w = i < o.room ? M8(m_at(o.arr, i)) : 0;
    if (!m_is(w, K_WRAP)) return 0;
    if (wrap) *wrap = w;
    const u64 r = M8(w + 8);
    return m_is(r, K_ITEM) ? r : 0;
}
static void m_count(const m_list &o, u32 n) {
    M4(o.list + 0x10) = n;
    M4(o.list + 0x14) = M4(o.list + 0x14) + 1;
}
struct m_strip {
    m_list l;
    u64 items;
};
static bool m_right(u64 s, m_strip &o) {
    if (!s) return false;
    const u64 p = M8(s + 0x28);
    if (!m_is(p, K_STRIP)) return false;
    o.items = M8(p + 8);
    return m_is(o.items, K_ITEMS) && m_read(p + 0x10, K_BOUND, o.l);
}
// our array in the place of the strip's: the rows, the game's own array, the rows once more (what the script overwrites
// is put back from there)
static u64 m_past(const m_strip &s, u32 n) {
    if (s.l.room != 2 * n + 1) return 0;
    const u64 t = M8(m_at(s.l.arr, n));
    return m_is(t, K_ARR) ? t : 0;
}
static bool m_same(u64 e, const mr_item &r) {
    return m_is(e, MR_KIND[r.kind]) && !M4(e + 8) && M4(e + (r.kind ? 0x10 : 0x20)) == r.v;
}
static bool m_ours(u64 e) {
    const u64 k = m_class(e);
    if (!k || M4(e + 8)) return false;
    const u32 h = M4(k + 0x18);
    return h == MR_KIND[0] || h == MR_KIND[1] || h == MR_KIND[2];
}
static u64 m_title(const m_strip &s, const mr_shown_t &w) {
    if (s.l.n != w.n) return 0;
    const u64 t = m_past(s, w.n);
    if (t)
        for (u32 i = 0; i < w.n; i++)
            if (!m_same(M8(m_at(s.l.arr, i)), w.r[i])) return 0;
    return t;
}
static bool m_look(u64 rows, u32 i, u32 &v) {
    const u64 r = rows + 0x28ull * i;
    if (!readable(r, 0x28) || !M8(r + 0x18)) return false;
    v = M4(r + 0x20);
    return true;
}
static bool m_bound(u64 items, const mr_item *r,
                    u32 n) { // do the rows on the screen have the looks of ours, from any place of the list on
    const u32 k = M4(items + 0x114);
    const u64 rows = M8(items + 0x118);
    if (!n) return true;
    if (!rows || !k || k > n) return false;
    for (u32 from = 0; from < n; from++) {
        u32 i = 0, v;
        while (i < k && m_look(rows, i, v) && v == MR_LOOK[r[(from + i) % n].kind]) i++;
        if (i == k) return true;
    }
    return false;
}
static void m_reset(u64 items, u32 n, u32 at) {
    u64 a[3] = {items, n, at}, r[1] = {};
    mr_call(0x8C2B6B0u, a, r, 3);
}
static bool m_put_back(u64 s, const m_strip &t, u64 title, mr_shown_t &w) {
    if (!w.in) m_ref(t.l.list + 8, title);
    w.in = true;
    m_count(t.l, w.was_n);
    M4(s + 0x18) = w.was_head;
    m_field(s + 0x18);
    s = m_source();
    m_strip n;
    if (!m_right(s, n)) return false;
    m_reset(n.items, w.was_n, w.was_at);
    return true;
}
static void
m_classes(u64 item) { // the kinds of the strip's rows, out of the table of the script file the list's rows come from
    const u64 c = m_class(item);
    if (!c || (mr.cls_of == c && mr.cls[0])) return;
    mr.cls_of = c;
    mr.cls[0] = mr.cls[1] = mr.cls[2] = 0;
    const u64 own = M8(c + 0x50) & 0xFFFFFFFFFFFFFFull;
    if (!m_ok(own, 0x180)) return;
    const u32 n = M4(own + 0x28), at = M4(c + 0x1C);
    const u64 t = M8(own + 0x30) & 0xFFFFFFFFFFFFFFull;
    if (!n || n > 200000 || at >= n || t + 0x88ull * at != c || !m_ok(t, n * 0x88)) return;
    for (u32 i = 0; i < n; i++) {
        const u64 k = t + 0x88ull * i;
        const u32 h = M4(k + 0x18);
        for (int j = 0; j < 3; j++)
            if (h == MR_KIND[j] && !mr.cls[j] && M4(k + 0x1C) == i && (M8(k + 0x50) & 0xFFFFFFFFFFFFFFull) == own &&
                !(M4(k + 0x6C) & 0x405C) && m_size(k) >= MR_SIZE[j])
                mr.cls[j] = k;
    }
}

// ---- which marks
static u32 blip_ok(u32 h) { // is it still there
    const u64 p = M8(S.base + 0xE769488u);
    const u32 i = h >> 8;
    if (!p || !h || h >> 31 || i >= M4(p + 0xC)) return 0;
    const u32 f = M4(M8(p + 0x20) + 4ull * i);
    if (f >> 24 != (h & 0x7F) || (M4(p + 0x28) & ~f)) return 0;
    const u64 b = M8(p) + (u64)i * M4(p + 8);
    return M4(b + 0x140) == h && !*(volatile u8 *)(b + 0x14A);
}
static u32 mr_marks(u32 slot, u32 *to, u32 n) {
    for (u32 i = 0; i < MR_BLIPS && n < MR_MARKS; i++) {
        const u64 v = mr_blip[i];
        if (v >> 32 == slot && blip_ok((u32)v)) {
            u32 k = 0;
            while (k < n && to[k] != (u32)v) k++;
            if (k == n) to[n++] = (u32)v;
        }
    }
    return n;
}
static void mr_see(const u32 *h, u32 n, bool on) {
    __atomic_add_fetch(&mr_vis.seq, 1, __ATOMIC_ACQ_REL);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    for (u32 i = 0; i < n; i++) mr_vis.h[i] = h[i];
    mr_vis.n = n;
    __atomic_add_fetch(&mr_vis.seq, 1, __ATOMIC_ACQ_REL);
    mr_vis_on = on;
}
extern "C" u8 vm_mshow(u8 *map, u8 *mark, const void *filter) { // the threads that draw the map; only while mr_vis_on
    if (!map || !mark || !filter) return vm_mshow_game(map, mark, filter);
    const void *a = *(const void **)(map + 0x4A8), *b = *(const void **)(map + 0x4B0);
    if (filter != a && filter != b) return vm_mshow_game(map, mark, filter);
    const u32 h = *(u32 *)(mark + 0x140);
    bool ours = false;
    for (int t = 0; t < 8; t++) {
        const u32 s = __atomic_load_n(&mr_vis.seq, __ATOMIC_ACQUIRE);
        if (s & 1) continue;
        ours = false;
        const u32 n = mr_vis.n;
        for (u32 i = 0; i < n && i < MR_MARKS; i++)
            if (mr_vis.h[i] == h) {
                ours = true;
                break;
            }
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (mr_vis.seq == s) break;
    }
    if (ours || filter != a) return ours;
    static const u32 always[10] = {0, 0x1C2B877Du};
    return vm_mshow_game(map, mark, always);
}

// ---- what the player did (VISE's MapRowListState)
static i32 mr_group_at(u32 e) {
    return e < mr.marks || e - mr.marks >= mr.groups ? -1 : (i32)(e - mr.marks);
}
static mr_due_t mr_keep() {
    mr_due_t d = {};
    d.kind = 3;
    d.cat = mr.ours;
    d.open = d.group = -1;
    d.entry = mr.entry;
    d.moved = mr.moved;
    if (mr.col == 2)
        d.open = d.group = mr.open;
    else if (mr.col == 1)
        d.group = mr_group_at(mr.entry);
    return d;
}
static void mr_first() {
    mr.moved = mr.entry != 0;
    mr.entry = 0;
}
static void mr_tell_due() {
    mr_due = !mr.depth && (mr.add || mr.due.kind || mr.preview);
}
static void mr_closed() {
    mr_see(0, 0, false);
    __builtin_memset(&mr, 0, sizeof mr);
    mr.ours = mr.back = -1;
    mr_due = 0;
    S.mrow_open = 0;
}
enum { H_TITLE, H_OURS };
static int mr_hear(u32 what, u32 i, u32 list) {
    if (list == MR_RLIST && mr.ours >= 0) {
        if (what == MR_FOCUS) {
            mr.entry = i;
            mr.moved = false;
            if (mr.col == 1 && !mr.due.kind) mr.preview = true;
        }
        return H_OURS;
    }
    if (mr.ours >= 0 && what == MR_PICK && i == 1) {
        if (list == MR_RIGHT && mr.col == 1) {
            const i32 g = mr_group_at(mr.entry);
            if (g >= 0) {
                mr.col = 2;
                mr.open = g;
                mr.entry = 1;
                mr.due = mr_keep();
                return H_OURS;
            }
        } else if (list == MR_LEFT && mr.col == 2) {
            mr.col = 1;
            mr.entry = mr.marks + (u32)mr.open;
            mr.due = mr_keep();
            return H_OURS;
        } else if (list == MR_RIGHT && mr.col == 2)
            return H_OURS;
        else if (list == MR_RIGHT && mr.col == 0) {
            mr.col = 1;
            mr_first();
        } else if (list == MR_LEFT && mr.col == 1)
            mr.col = 0;
        else if (list == MR_BACK && mr.col) {
            mr.col = 0;
            mr_first();
        }
    }
    if (what != MR_FOCUS || list != MR_LIST) {
        mr.depth++;
        return H_TITLE;
    }
    if (mr.listed && i >= mr.titles && i - mr.titles < mr.listed) {
        mr.ours = (i32)(i - mr.titles);
        mr.entry = 0;
        mr.col = 0;
        mr.due = {};
        mr.due.kind = 2;
        mr.due.cat = mr.ours;
        mr.due.open = mr.due.group = -1;
        return H_OURS;
    }
    if (mr.ours >= 0 || mr.due.kind == 4) {
        mr.ours = -1;
        mr.back = (i32)i;
        mr.due = {};
    }
    mr_vis_on = 0;
    mr.fills = !mr.focused;
    mr.focused = true;
    mr.depth++;
    return H_TITLE;
}
static void mr_heard() {
    if (mr.depth) mr.depth--;
    if (mr.depth) return;
    if (mr.fills) {
        mr.add = true;
        mr.fills = false;
    }
    if (mr.back >= 0) {
        mr.due = {};
        mr.due.kind = 4;
        mr.due.back = (u32)mr.back;
        mr.due.has_back = true;
        mr.back = -1;
    } else if (mr.ours >= 0)
        mr.due = mr_keep();
}

// ---- the work
static u32 mr_get(mr_row *to) {
    for (int t = 0; t < 8; t++) {
        const u32 a = __atomic_load_n(&mr_seq, __ATOMIC_ACQUIRE);
        if (a & 1) continue;
        u32 n = mr_n;
        if (n > MR_ROWS) n = 0;
        __builtin_memcpy(to, mr_rows, sizeof mr_rows);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (mr_seq == a) return n;
    }
    return 0;
}
static void mr_add() {
    mr.all = mr_get(mr.row);
    u32 n = 0;
    for (u32 i = 0; i < mr.all && n < MR_TOP; i++)
        if (!mr.row[i].parent) mr.top[n++] = (u8)i;
    mr.listed = 0;
    if (!n) return;
    m_list l;
    if (!m_titles(l)) {
        m_fail("the map's list is not as expected");
        return;
    }
    const u32 had = l.n;
    if (!had || had + n > l.room) {
        m_fail("the map's list has no room");
        return;
    }
    for (u32 i = 0; i < had; i++) {
        const u64 r = m_item(l, i);
        if (!r || M4(r + 0xC) != i) {
            m_fail("a row of the map's list is not as expected");
            return;
        }
    }
    for (u32 i = had; i < had + n; i++)
        if (M8(m_at(l.arr, i))) {
            m_fail("the map's list is in use behind its end");
            return;
        }
    u64 w = 0;
    const u64 last = m_item(l, had - 1, &w), kw = m_class(w), kr = m_class(last);
    if (m_size(kw) < 0x10 || m_size(kr) < 0x1D || m_size(kw) > 0x80 || m_size(kr) > 0x80) {
        m_fail("the rows of the map's list have another size");
        return;
    }
    u32 put = 0;
    bool ok = true;
    for (; put < n && ok; put++) { // first behind the end, where the collector knows them and the menu does not look
        const u32 at = had + put;
        const mr_row &me = mr.row[mr.top[put]];
        const u64 nw = mr_new(kw);
        if (!nw || !m_titles(l) || l.n != had) {
            ok = false;
            break;
        }
        __builtin_memset((void *)(nw + 8), 0, m_size(kw));
        m_ref(m_at(l.arr, at), nw);
        const u64 nr = mr_new(kr);
        u64 tw = 0, mw = 0, tr;
        if (!nr || !m_titles(l) || l.n != had || !(tr = m_item(l, had - 1, &tw)) ||
            !m_is(mw = M8(m_at(l.arr, at)), K_WRAP)) {
            ok = false;
            put++;
            break;
        }
        __builtin_memcpy((void *)(nr + 8), (void *)(tr + 8), m_size(kr));
        __builtin_memcpy((void *)(mw + 0x10), (void *)(tw + 0x10), m_size(kw) - 8);
        m_ref(mw + 8, nr);
        M4(nr + 0xC) = at;
        M8(nr + 0x10) = me.pic;
        M4(nr + 0x18) = me.label;
    }
    if (!ok) {
        if (m_titles(l) && l.n == had)
            for (u32 i = 0; i < put; i++) M8(m_at(l.arr, had + i)) = 0;
        m_fail("the game made no row for the map's list");
        return;
    }
    for (u32 i = 1; i <= n; i++) {
        if (!m_titles(l) || l.n != had + i - 1) {
            m_fail("the map's list changed meanwhile");
            break;
        }
        m_count(l, had + i);
        m_tell(0x6D617C0u, m_source() + 0x20);
        mr.listed = i;
    }
    mr.titles = had;
    if (mr.listed) {
        S.mrow_open = 1;
        __atomic_add_fetch(&mr_made, mr.listed, __ATOMIC_RELAXED);
    }
}
static bool mr_still() { // is it the same map as before, with our rows in
    m_list l;
    if (!m_titles(l) || l.n < mr.titles + mr.listed) return false;
    for (u32 i = 0; i < mr.listed; i++) {
        const u64 r = m_item(l, mr.titles + i);
        if (!r || M4(r + 0x18) != mr.row[mr.top[i]].label) return false;
    }
    return true;
}
static void
mr_context() { // the game asks "may it be seen" only with a filter: without one, that of a row of its own is taken
    const u64 map = M8(S.base + 0xAFAEF78u);
    m_list l;
    if (!map || M8(map + 0x4A8) || !m_titles(l)) return;
    for (u32 i = 1; i < mr.titles && !M8(map + 0x4A8); i++) {
        const u64 r = m_item(l, i);
        if (!r) return;
        u64 a[1] = {M4(r + 0x18)}, o[1] = {};
        mr_call(0x6BFB910u, a, o, 1);
        mr.ctx = true;
        if (!m_titles(l)) return;
    }
}
static bool mr_strip(const mr_due_t &d, u32 cat, u32 head) { // mr_next.r / n are filled: show them on the right
    mr_shown_t &w = mr.shown, &x = mr_next;
    const u32 n = x.n;
    u64 s = m_source();
    m_strip t;
    if (!m_right(s, t)) return m_fail("the strip of the map is not as expected");
    const u64 had = w.on ? m_title(t, w) : 0;
    const u32 now = M4(s + 0x18);
    u32 pn = t.l.n, pf = M4(t.items + 0x134), ph = now;
    x.cat = cat;
    x.head = head;
    x.on = true;
    x.in = x.head_wait = false;
    if (had) {
        bool same = !(d.kind == 3 && d.moved) && w.cat == cat && w.head == head && now == head && w.n == n;
        for (u32 i = 0; same && i < n; i++) same = w.r[i] == x.r[i];
        if (same && m_bound(t.items, x.r, n)) return true;
        x.was_n = w.was_n;
        x.was_at = w.was_at;
        x.was_head = w.was_head;
    } else {
        if (w.on && w.head == now) ph = w.was_head;
        x.was_n = pn;
        x.was_at = pf;
        x.was_head = ph;
    }
    for (u32 i = 0; i < n; i++)
        if (!mr.cls[x.r[i].kind]) return m_fail("the strip's kind of row is not there");
    const u64 of = M8(t.l.arr + 0x20) & 0xFFFFFFFFFFFFFFull;
    const u64 made = m_ok(of, 0x88) ? mr_arr(of, 2 * n + 1) : 0;
    s = m_source();
    if (!made || !m_right(s, t) || (had && !m_title(t, w))) return m_fail("the strip changed meanwhile");
    for (u32 i = 0; i < 2 * n + 1; i++) M8(m_at(made, i)) = 0;
    m_ref(m_at(made, n), t.l.arr);
    m_ref(t.l.list + 8, made);
    m_count(t.l, 0);
    const char *bad = 0;
    auto look = [&]() {
        s = m_source();
        return m_right(s, t) && m_past(t, n);
    };
    for (u32 i = 0; i < n && !bad; i++) {
        const mr_item &r = x.r[i];
        const u64 k = mr.cls[r.kind], e = mr_new(k);
        if (!e || !look()) {
            bad = "the game made no row for the strip";
            break;
        }
        __builtin_memset((void *)(e + 8), 0, m_size(k));
        M4(e + 0xC) = MR_LOOK[r.kind];
        if (r.kind)
            M4(e + 0x10) = r.v;
        else
            M4(e + 0x20) = M4(e + 0x24) = r.v;
        m_ref(m_at(t.l.arr, i), e);
        m_ref(m_at(t.l.arr, n + 1 + i), e);
    }
    auto kept = [&]() {
        if (!look() || t.l.n != n) return false;
        for (u32 i = 0; i < n; i++)
            if (!m_same(M8(m_at(t.l.arr, i)), x.r[i])) return false;
        return true;
    };
    if (!bad) {
        if (!look())
            bad = "the strip changed meanwhile";
        else {
            m_count(t.l, n);
            M4(s + 0x18) = head;
            m_field(s + 0x18);
            for (u32 i = 0; i < n && !bad; i++) {
                if (!kept()) {
                    bad = "the strip did not keep the rows";
                    break;
                }
                const u32 k = x.r[i].kind;
                m_field(M8(m_at(t.l.arr, i)) + 0xC);
                if (!kept()) {
                    bad = "the strip did not keep the rows";
                    break;
                }
                m_field(M8(m_at(t.l.arr, i)) + (k ? 0x10 : 0x20));
                if (k < 2 && kept()) m_field(M8(m_at(t.l.arr, i)) + (k ? 0x20 : 0x24));
            }
            if (!bad && !kept()) bad = "the strip did not keep the rows";
            if (!bad) {
                m_field(s + 0x38);
                if (!kept()) bad = "the strip did not keep the rows";
            }
            if (!bad) {
                const u32 at = d.kind == 3 ? d.entry : 0;
                m_reset(t.items, n, !n ? 0 : at < n ? at : n - 1);
                if (!look() || t.l.n != n) bad = "the strip changed when it was laid out";
            } // the script fills it now or a little later: vm_mfill lays ours over it either way
            if (!bad && had) {
                m_strip p = t;
                p.l.arr = m_past(t, n);
                if (!m_is(p.l.arr, K_ARR))
                    bad = "the game's own strip is gone";
                else {
                    p.l.room = M4(p.l.arr + 8);
                    p.l.n = w.n;
                    const u64 title = m_title(p, w);
                    if (!title)
                        bad = "the game's own strip is gone";
                    else
                        m_ref(m_at(t.l.arr, n), title);
                }
            }
        }
    }
    if (bad) { // everything as it was
        if (look()) {
            const u64 back = m_past(t, n);
            x.was_n = pn;
            x.was_at = pf;
            x.was_head = ph;
            x.in = false;
            m_put_back(s, t, back, x);
        } else if (s && M4(s + 0x18) == head) {
            M4(s + 0x18) = ph;
            m_field(s + 0x18);
        }
        if (!had) w.on = false;
        return m_fail(bad);
    }
    __builtin_memcpy(&w, &x, sizeof w);
    __atomic_add_fetch(&mr_shown_n, 1, __ATOMIC_RELAXED);
    return true;
}
static u32 mr_label(u32 slot) {
    for (u32 i = 0; i < mr.all; i++)
        if (mr.row[i].slot == slot) return mr.row[i].label;
    return 0;
}
static void mr_light(const mr_due_t &d) { // the light is on a row of ours, or on something in its strip
    if (d.cat < 0 || (u32)d.cat >= mr.listed) return;
    const mr_row &me = mr.row[mr.top[d.cat]];
    if (!(mr.groups_n && (d.open >= 0 || d.group >= 0))) {
        mr.groups_n = 0;
        for (u32 i = 0; i < mr.all; i++)
            if (mr.row[i].parent == me.slot) mr.group[mr.groups_n++] = (u8)mr.row[i].slot;
    }
    if (d.group >= (i32)mr.groups_n || d.open >= (i32)mr.groups_n) return;
    u32 *h = mr_p->h, n = 0;
    if (d.group >= 0)
        n = mr_marks(mr.group[d.group], h, 0);
    else {
        n = mr_marks(me.slot, h, 0);
        for (u32 i = 0; i < mr.groups_n; i++) n = mr_marks(mr.group[i], h, n);
    }
    mr_see(h, n, true);
    mr_context();
    mr_shown_t &x = mr_next;
    x.n = 0;
    u32 marks = 0;
    const u32 open = d.open >= 0 ? mr.group[d.open] : 0;
    if (open) x.r[x.n++] = {2, mr_label(open)};
    n = mr_marks(open ? open : me.slot, h, 0);
    for (u32 i = 0; i < n; i++) x.r[x.n++] = {0, h[i]};
    if (!open) {
        marks = n;
        for (u32 i = 0; i < mr.groups_n; i++) x.r[x.n++] = {1, mr_label(mr.group[i])};
    }
    m_list l;
    if (m_titles(l)) m_classes(m_item(l, 0));
    mr.show = true;
    const bool ok = mr_strip(d, open ? open : me.slot, me.label);
    mr.show = false;
    if (ok) {
        if (!open) {
            mr.marks = marks;
            mr.groups = mr.groups_n;
        }
    } else if (d.open >= 0 && mr.col == 2 && mr.open == d.open) {
        mr.col = 1;
        mr.entry = mr.marks + (u32)d.open;
    }
}
static void
mr_strip_back() { // back on a row of the game: its own strip again, if the script did not already fill it anew
    mr_see(0, 0, false);
    mr_shown_t &w = mr.shown;
    if (!w.on) return;
    const u64 s = m_source();
    m_strip t;
    if (!m_right(s, t)) {
        m_fail("the strip of the map is not as expected");
        return;
    }
    mr.show = true;
    if (const u64 title = m_title(t, w)) {
        if (!m_put_back(s, t, title, w)) m_fail("the strip could not be given back");
    } else if (M4(s + 0x18) == w.head) {
        M4(s + 0x18) = w.was_head;
        m_field(s + 0x18);
    }
    w.on = false;
    mr.show = false;
}
static void mr_give(const mr_due_t &d) {
    mr_strip_back();
    if (!mr.ctx || !d.has_back) return;
    mr.ctx = false;
    m_list l;
    if (!m_titles(l)) return;
    const u64 r = m_item(l, d.back);
    if (!r) return;
    u64 a[1] = {M4(r + 0x18)}, o[1] = {};
    mr_call(0x6BFB910u, a, o, 1);
}
static bool mr_mine() {
    u32 t = 0;
    return m_source(&t) && t && t == mr_thread();
}
extern "C" void vm_mtick() { // before the script looks for messages, only with mr_due
    if (__atomic_load_n(&mr_busy, __ATOMIC_ACQUIRE) || !mr_mine() || __atomic_exchange_n(&mr_busy, 1, __ATOMIC_ACQUIRE))
        return;
    mr_by = me();
    if (mr.listed && !mr_still()) {
        mr_closed();
        goto out;
    }
    for (int i = 0; i < 4 && !mr.depth; i++) {
        mr_due_t d = {};
        if (mr.add) {
            mr.add = false;
            d.kind = 1;
        } else {
            if (mr.preview) {
                mr.preview = false;
                if (!mr.due.kind && mr.ours >= 0) mr.due = mr_keep();
            }
            d = mr.due;
            mr.due = {};
            if (d.kind == 3) mr.moved = false;
        }
        if (!d.kind) break;
        if (d.kind == 1)
            mr_add();
        else if (d.kind == 4)
            mr_give(d);
        else
            mr_light(d);
    }
    mr_tell_due();
out:
    mr_by = 0;
    __atomic_store_n(&mr_busy, 0, __ATOMIC_RELEASE);
}
// the PS5's map script never looks for messages itself, it is handed them (0x52502EA): what is due is done right behind
// that
static void mr_work() {
    mr_tell_due();
    if (mr_due) vm_mtick();
}
static void mr_listener(mcell *c) {
#ifdef VM_PC
    pc_mcall(0xF842B0u, c->a, c->r, c->n);
#else
    ((void (*)(mcell *))(S.base + 0xF842B0u))(c);
#endif
}
extern "C" void vm_mevt(mcell *c, const u32 *who) { // on the thread of the listening script
    if (!mr_p || (!mr_n && !mr.listed) || !c || !c->a || c->n != 2 || !who || who[-1] != MR_QUEUE || !c->a[1] ||
        (mr_busy && mr_by != me()) || !mr_mine()) {
        mr_listener(c);
        return;
    }
    const u32 *e = (const u32 *)c->a[1];
    if (mr.listed && !mr.show && !mr_busy && !mr_still()) mr_closed();
    if (!mr.listed && !mr.focused) mr.ours = mr.back = -1;
    if (mr_hear(e[0], e[1], e[2]) == H_OURS) {
        if (c->r) *(u32 *)c->r = 1;
        mr_work();
        return;
    }
    mr_listener(c);
    mr_heard();
    mr_work();
}
extern "C" void vm_mfill(mcell *c) {
    const bool watch = mr_p && (mr.shown.on || mr.show);
    const u64 from = watch && c && c->a && c->n == 3 ? c->a[0] : 0;
    const u32 a = from ? (u32)c->a[1] : 0, b = from ? (u32)c->a[2] : 0;
    mr_listener(c);
    if (!from || !mr_mine()) return;
    m_strip t;
    if (!m_right(m_source(), t)) return;
    const u32 n = t.l.n;
    if (m_handle(M4(t.items + 0x144)) != (from & 0xFFFFFFFFFFFFFFull)) return;
    if (!m_past(t, n)) {
        if (!mr.show && mr.ours >= 0) {
            if (mr.due.kind != 2) mr.due = mr_keep();
            mr_tell_due();
        }
        return;
    } // the script put its own list there again: ours is due once more
    if (a == b) return;
    for (u32 i = 0; i < n; i++)
        if (!m_ours(M8(m_at(t.l.arr, n + 1 + i)))) return;
    const u32 last = a > b ? n : b, wrap = a > b ? b : 0;
    if (a >= last || b > n) return;
    const u32 many = last - a + wrap;
    const u64 rows = M8(t.items + 0x118);
    if (M4(t.items + 0x114) != many || !rows) {
        m_fail("the strip has another number of rows on the screen");
        return;
    }
    for (u32 k = 0; k < many; k++) {
        const u32 i = k < last - a ? a + k : k - (last - a);
        const u64 mine = M8(m_at(t.l.arr, n + 1 + i));
        if (M8(m_at(t.l.arr, i)) != mine) m_ref(m_at(t.l.arr, i), mine);
        const u32 look = M4(mine + 0xC);
        u64 q[5] = {t.items, i, k, i, look}, r[1] = {};
        mr_call(0x8C2B220u, q, r, 5);
        u32 v = 0;
        if (!m_look(rows, k, v) || v != look) {
            m_fail("a row of the strip did not take its look");
            return;
        }
    }
    __atomic_add_fetch(&mr_laid, 1, __ATOMIC_RELAXED);
}
static void mrows_tick() {
    if (mr_p && (mr.listed || mr.focused || mr_vis_on || S.mrow_open) && !mr_busy && !m_source()) mr_closed();
} // the game runs again: the map is closed
// rows { slot, parent, label, picture, ... } | nil, nil | mark, slot (0: none) -> hooks (0 asked, 1 in, 2 refused),
// rows made, strips shown, laid, failures, why
static int l_mrows(lua_State *l) {
    const bool may = S.allow & MAY_MAP;
    if (lua_istable(l, 1)) {
        if (!mr_p) {
            mr_all *m = (mr_all *)h_alloc(sizeof(mr_all));
            if (!m) {
                lua_pushnumber(l, 2);
                return 1;
            }
            __builtin_memset(m, 0, sizeof *m);
            m->now.ours = m->now.back = -1;
            __atomic_store_n(&mr_p, m, __ATOMIC_RELEASE);
        }
        mr_row *r = mr_p->fresh;
        u32 n = lua_objlen(l, 1) / 4;
        if (n > MR_ROWS) n = MR_ROWS;
        if (!may) n = 0;
        for (u32 i = 0; i < n; i++) {
            r[i] = {};
            const int t = lua_gettop(l);
            for (int k = 1; k <= 4; k++) lua_rawgeti(l, 1, i * 4 + k);
            r[i].slot = (u32)lua_tonumber(l, t + 1);
            r[i].parent = (u32)lua_tonumber(l, t + 2);
            r[i].label = (u32)lua_tonumber(l, t + 3);
            r[i].pic = addr(l, t + 4);
            lua_settop(l, t);
        }
        __atomic_add_fetch(&mr_seq, 1, __ATOMIC_ACQ_REL);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        __builtin_memcpy(mr_rows, r, sizeof mr_rows);
        mr_n = n;
        __atomic_add_fetch(&mr_seq, 1, __ATOMIC_ACQ_REL);
        if (n) S.mrow_want = 1;
    } else if (mr_p && lua_isnumber(l, 1)) {
        const u32 h = (u32)lua_tonumber(l, 1), slot = (u32)num(l, 2, 0, MR_ROWS, "a row");
        u32 at = MR_BLIPS, no = MR_BLIPS;
        for (u32 i = 0; i < MR_BLIPS; i++) {
            const u64 v = mr_blip[i];
            if ((u32)v == h)
                at = i;
            else if (no == MR_BLIPS && (!v || !blip_ok((u32)v)))
                no = i;
        }
        if (at == MR_BLIPS) at = slot ? no : MR_BLIPS;
        if (at < MR_BLIPS) mr_blip[at] = slot ? (u64)slot << 32 | h : 0;
    }
    lua_pushnumber(l, may ? S.mrow_in : 2);
    lua_pushnumber(l, mr_made);
    lua_pushnumber(l, mr_shown_n);
    lua_pushnumber(l, mr_laid);
    lua_pushnumber(l, mr_failed);
    if (const char *w = mr_why)
        lua_pushstring(l, w);
    else
        lua_pushnil(l);
    return 6;
}
// a picture of a mod for a row: 128 x 128 with 26 points of air around, white if only its form counts (VISE's
// map_row_fit_picture)
static int l_rowpic(lua_State *l) { // name, picture, only its form -> picture | nil, why
    const char *name = luaL_checkstring(l, 1);
    const pic_t *in = pic_of(addr(l, 2));
    const bool form = lua_toboolean(l, 3);
    enum { SIDE = 128, AIR = 26, IN = SIDE - 2 * AIR };
    auto no = [&](const char *why) {
        lua_pushnil(l);
        lua_pushstring(l, why);
        return 2;
    };
    if (!in) return no("invalid_arg");
    const int w = (int)lroundf(in->w * in->su), h = (int)lroundf(in->h * in->sv);
    if (w < 1 || h < 1) return no("invalid_arg");
    const u8 *tex = *(u8 **)(in->tex + 0x18);
    u8 *out = (u8 *)h_alloc(SIDE * SIDE * 4);
    if (!out) return no("out_of_memory");
    for (int i = 0; i < SIDE * SIDE; i++) {
        const u8 c = form ? 255 : 0;
        u8 *p = out + i * 4;
        p[0] = p[1] = p[2] = c;
        p[3] = 0;
    }
    const float k = ras::lo((float)IN / w, (float)IN / h);
    int W = (int)lroundf(w * k), H = (int)lroundf(h * k);
    W = W < 1 ? 1 : W > IN ? IN : W;
    H = H < 1 ? 1 : H > IN ? IN : H;
    const int ox = AIR + (IN - W) / 2, oy = AIR + (IN - H) / 2;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const float sx = (x + 0.5f) * w / W - 0.5f, sy = (y + 0.5f) * h / H - 0.5f;
            int x0 = (int)floorf(sx), y0 = (int)floorf(sy);
            x0 = x0 < 0 ? 0 : x0 > w - 1 ? w - 1 : x0;
            y0 = y0 < 0 ? 0 : y0 > h - 1 ? h - 1 : y0;
            const int x1 = x0 + 1 < w ? x0 + 1 : w - 1, y1 = y0 + 1 < h ? y0 + 1 : h - 1;
            const float fx = ras::lo(ras::hi(sx - x0, 0), 1), fy = ras::lo(ras::hi(sy - y0, 0), 1);
            float c[4] = {};
            for (int j = 0; j < 4; j++) {
                const float f = (j & 1 ? fx : 1 - fx) * (j & 2 ? fy : 1 - fy);
                u8 q[4];
                bc_point(tex, in->w / 4, j & 1 ? x1 : x0, j & 2 ? y1 : y0, q);
                const float a = q[3] / 255.0f * f;
                c[0] += q[0] * a;
                c[1] += q[1] * a;
                c[2] += q[2] * a;
                c[3] += q[3] * f;
            }
            u8 *p = out + ((size_t)(oy + y) * SIDE + ox + x) * 4;
            const int a = (int)lroundf(c[3]);
            p[3] = (u8)a;
            if (!form)
                for (int j = 0; j < 3; j++) {
                    const float v = a ? c[j] * 255.0f / c[3] : 0;
                    p[j] = (u8)(v > 255 ? 255 : lroundf(v));
                }
        }
    u64 key = 0;
    const char *why = pixels_put(name, SIDE, SIDE, out, key);
    h_free(out);
    if (why) return no(why);
    push_hex(l, key);
    return 1;
}
#undef mr
#undef mr_next
#undef mr_vis
#undef mr_blip
#undef mr_rows
