// Rows of mods in the list of the pause menu (vise.gameui.pause.row_add); after VISE's game_ui.cpp and
// docs/ui/pause-settings.md (letilav0, MIT), places of the PS5 game found by us. Off with "menus" in off.txt. The game
// reads its menus from a file as a tree of nodes. 0x843C220 (member, node, object) reads one list; for the list of the
// pause menu our rows, copies of its last one (Settings) with other words, hang in the tree during that call only.
//   node 0x68: +0 name, +8 attributes {name, value, kind} of 0x18, +0x10 how many (u16), +0x1A flags (0x20 data is
//   text), +0x28 parent, +0x30 next, +0x38 before, +0x40 last child, +0x48 first child, +0x50 data, +0x58 its size,
//   +0x60 how many children
// A press of the accept button comes to 0x52771B0 (screen, message) from one place, 0x393ED22. If the row with the
// light on it is ours, the game's own message page opens instead, with the row's words and a Back button; it closes
// itself.
//   widget: +0x70 parent, +0x148 bit 0x2000 has the light, table +0x28 is it a (kind); a panel: +0x16C how many
//   children, +0x170 list; words: +0x198 label
struct prow {
    u32 id, key, pass;
};
enum { PROWS = 4, PNODES = 600, PAUSE_WORDS = 0x2226FB22u, PANEL = 0x3600E583u };
static struct {
    volatile u32 seq, n;
    prow r[PROWS];
} prows;
static u32 prow_keys[PROWS], prow_back;
static volatile u32 pause_made, pause_near, pause_bad, pause_open, pause_other, pause_key;
static volatile u8 pause_why;
#ifdef VM_PC
extern "C" {
void pc_list_read(void *m, u8 *node, void *o);
void pc_route(u8 *, u8 *);
u64 pc_message(void *, u64, u32, u32, const char *, const void *, u32, u32, u32);
}
#define vm_plist_game pc_list_read
#define ROUTE pc_route
#define MESSAGE pc_message
#else
extern "C" void vm_plist_game(void *m, u8 *node, void *o);
#define ROUTE ((void (*)(u8 *, u8 *))(S.base + 0x52771B0u))
#define MESSAGE ((u64 (*)(void *, u64, u32, u32, const char *, const void *, u32, u32, u32))(S.base + 0x51C47F0u))
#endif
template <class T> static inline T &at_(void *p, u32 o) {
    return *(T *)((u8 *)p + o);
}
static u32 prow_get(prow *to) {
    for (int t = 0; t < 4; t++) {
        const u32 a = __atomic_load_n(&prows.seq, __ATOMIC_ACQUIRE);
        if (a & 1) continue;
        u32 n = prows.n;
        if (n > PROWS) n = 0;
        __builtin_memcpy(to, prows.r, sizeof prows.r);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (prows.seq == a) return n;
    }
    return 0;
}
static u32 low_hash(const char *s, u32 n) {
    u32 h = 0;
    for (u32 i = 0; i < n && s[i]; i++) {
        h += (u8)(s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i]);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
static bool pn_name(u8 *n, const char *w) {
    const char *a = at_<const char *>(n, 0);
    return a && !strcmp(a, w);
}
static bool pn_panel(u8 *n) {
    u8 *a = at_<u8 *>(n, 8);
    for (u32 i = 0, c = at_<u16>(n, 0x10); a && i < c; i++, a += 0x18) {
        const char *k = at_<const char *>(a, 0), *v = at_<const char *>(a, 8);
        if (k && v && !a[0x10] && !strcmp(k, "type")) return !strcmp(v, "rage__fwuiStackPanel");
    }
    return false;
}
static u32 hexed(const char *s, u32 n) {
    if (n < 3 || s[0] != '0' || (s[1] | 32) != 'x') return 0;
    u32 v = 0;
    for (u32 i = 2; i < n && s[i]; i++) {
        const u8 c = (u8)s[i] | 32;
        if (i > 9 || !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
        v = v << 4 | (c <= '9' ? c - '0' : c - 'a' + 10);
    }
    return v;
}
struct pcopy {
    u8 *at;
    u32 used, room, nodes, key, words;
    char *name;
    bool bad;
}; // room 0: only counts
static void *pc_take(pcopy &c, u32 n) {
    n = (n + 15) & ~15u;
    void *p = c.at + c.used;
    c.used += n;
    if (c.room && c.used > c.room) {
        c.bad = true;
        return 0;
    }
    return p;
}
static u8 *pn_copy(pcopy &c, u8 *n, u8 *parent, int deep) { // a node and all in it, into one piece of memory
    if (deep > 24 || ++c.nodes > PNODES) {
        c.bad = true;
        return 0;
    }
    const u32 an = at_<u16>(n, 0x10), size = at_<u32>(n, 0x58);
    const u8 *data = at_<u8 *>(n, 0x50);
    if (an > 256 || size > 0x4000 || (an && !at_<u8 *>(n, 8))) {
        c.bad = true;
        return 0;
    }
    u8 *to = (u8 *)pc_take(c, 0x68), *as = an ? (u8 *)pc_take(c, an * 0x18) : 0,
       *d = data ? (u8 *)pc_take(c, size + 1 > 24 ? size + 1 : 24) : 0;
    if (c.bad) return 0;
    if (c.room) {
        memcpy(to, n, 0x68);
        at_<u8 *>(to, 0x28) = parent;
        at_<u64>(to, 0x30) = at_<u64>(to, 0x38) = at_<u64>(to, 0x40) = at_<u64>(to, 0x48) = 0;
        at_<u8 *>(to, 8) = as;
        at_<u8 *>(to, 0x50) = d;
        if (as) memcpy(as, at_<u8 *>(n, 8), an * 0x18);
        if (d) {
            memcpy(d, data, size);
            d[size] = 0;
            at_<u32>(to, 0x5C) = size + 1 > 24 ? size + 1 : 24;
        }
    }
    auto ours = [&](char *s, u32 n, u32 room) {
        if (n < 2) return false;
        const bool hex = hexed(s, n) == PAUSE_WORDS;
        if (!hex && low_hash(s, n) != PAUSE_WORDS) return false;
        if (c.room) {
            if (hex)
                snprintf(s, room, "0x%08X", c.key);
            else {
                u32 i = 0;
                while (i < PROWS && prow_keys[i] != c.key) i++;
                snprintf(s, room, "visl_row_%u", i + 1);
            }
        }
        c.words++;
        return true;
    };
    if (data &&
        !at_<u8 *>(
            n,
            0x48)) { // the words may stand there as a name, as a number in a text, or as the four bytes of the number
        char *s = (char *)(c.room ? d : data);
        if (size == 4 && *(const u32 *)s == PAUSE_WORDS) {
            if (c.room) *(u32 *)s = c.key;
            c.words++;
        } else if (size > 2 && size < 64 && (!s[size - 1] || (at_<u16>(n, 0x1A) & 0x20)) && ours(s, size, 24) && c.room)
            at_<u32>(to, 0x58) = (u32)strlen(s) + (data[size - 1] ? 0 : 1);
        if (c.room && deep == 1 && pn_name(n, "Name") && size > 18 && !memcmp(d, "PREFAB_List_Item_", 17))
            c.name = (char *)d;
    }
    if (data == 0)
        for (u32 i = 0; i < an; i++) {
            u8 *a = at_<u8 *>(n, 8) + i * 0x18;
            char *v = at_<char *>(a, 8);
            if (!a[0x10]) {
                if (!v || (hexed(v, 63) != PAUSE_WORDS && low_hash(v, 63) != PAUSE_WORDS)) continue;
                char *w = (char *)pc_take(c, 24);
                if (c.bad) return 0;
                if (c.room) {
                    snprintf(w, 24, "0x%08X", c.key);
                    if (!hexed(v, 63)) {
                        u32 k = 0;
                        while (k < PROWS && prow_keys[k] != c.key) k++;
                        snprintf(w, 24, "visl_row_%u", k + 1);
                    }
                    at_<char *>(as + i * 0x18, 8) = w;
                }
                c.words++;
            } else if (a[0x10] == 2 && at_<u32>(a, 8) == PAUSE_WORDS) {
                if (c.room) at_<u64>(as + i * 0x18, 8) = c.key;
                c.words++;
            }
        }
    u8 *was = 0;
    u32 k = 0;
    for (u8 *q = at_<u8 *>(n, 0x48); q; q = at_<u8 *>(q, 0x30), k++) {
        u8 *w = pn_copy(c, q, to, deep + 1);
        if (c.bad) return 0;
        if (c.room) {
            at_<u8 *>(w, 0x38) = was;
            if (was)
                at_<u8 *>(was, 0x30) = w;
            else
                at_<u8 *>(to, 0x48) = w;
            at_<u8 *>(to, 0x40) = w;
        }
        was = w;
    }
    return to;
}
static u8 *volatile pold[4];
static volatile u32
    pold_i; // the last copies stay a while: something of the game may look back at the tree until the file is read
static bool pause_list(u8 *list) { // six rows and a hidden panel, all in a stack panel; some more or fewer rows after
                                   // an update of the game are fine
    u8 *up = at_<u8 *>(list, 0x28);
    if (!pn_name(list, "Children") || !up || !pn_panel(up)) return false;
    u32 n = 0;
    u8 *last = 0;
    for (u8 *q = at_<u8 *>(list, 0x48); q; q = at_<u8 *>(q, 0x30)) {
        if (++n > 9 || !at_<u8 *>(q, 0x48)) return false;
        last = q;
    }
    return n == at_<u32>(list, 0x60) && last && pn_panel(last) && last == at_<u8 *>(list, 0x40);
}
extern "C" void vm_plist(void *m, u8 *list, void *o) { // on any thread that reads files, for every list of every file:
                                                       // out again at once unless it can be the one
    const u32 kids = list ? at_<u32>(list, 0x60) : 0;
    if (kids < 6 || kids > 9 || !prows.n || !S.on || !pause_list(list)) {
        vm_plist_game(m, list, o);
        return;
    }
    prow r[PROWS];
    const u32 n = prow_get(r);
    u8 *panel = at_<u8 *>(list, 0x40), *row = at_<u8 *>(panel, 0x38), *mem = 0, *first = 0, *last = 0;
    u32 made = 0;
    pcopy c = {};
    c.at = 0;
    if (n && row) pn_copy(c, row, list, 0);
    if (!n || !row || c.bad || !c.words) {
        pause_why = !row ? 1 : c.bad ? 2 : 3;
        __atomic_add_fetch(&pause_near, 1, __ATOMIC_RELAXED);
        vm_plist_game(m, list, o);
        return;
    }
    const u32 one = c.used;
    mem = g_alloc((size_t)one * n);
    if (!mem) {
        __atomic_add_fetch(&pause_bad, 1, __ATOMIC_RELAXED);
        vm_plist_game(m, list, o);
        return;
    }
    for (u32 i = 0; i < n; i++) {
        pcopy d = {};
        d.at = mem + (size_t)one * i;
        d.room = one;
        d.key = r[i].key;
        u8 *w = pn_copy(d, row, list, 0);
        if (d.bad || !w) break;
        if (d.name) {
            char id[9];
            snprintf(id, 9, "%08X", r[i].id);
            memcpy(d.name, id, 8);
        }
        if (last) {
            at_<u8 *>(last, 0x30) = w;
            at_<u8 *>(w, 0x38) = last;
        } else
            first = w;
        last = w;
        made++;
    }
    if (made) {
        at_<u8 *>(first, 0x38) = row;
        at_<u8 *>(last, 0x30) = panel;
        at_<u8 *>(panel, 0x38) = last;
        at_<u8 *>(row, 0x30) = first;
        at_<u32>(list, 0x60) = kids + made;
        vm_plist_game(m, list, o);
        at_<u8 *>(row, 0x30) = panel;
        at_<u8 *>(panel, 0x38) = row;
        at_<u32>(list, 0x60) = kids;
        __atomic_add_fetch(&pause_made, made, __ATOMIC_RELAXED);
    } else
        vm_plist_game(m, list, o);
    u8 *old = __atomic_exchange_n(&pold[__atomic_fetch_add(&pold_i, 1, __ATOMIC_RELAXED) & 3], mem, __ATOMIC_ACQ_REL);
    if (old) g_free(old);
}
static bool of_game(const void *p) {
    const u64 a = (u64)p;
    return a - S.base < 0xF000000u && !(a & 7);
}
static bool sane(const void *p) {
    const u64 a = (u64)p;
    return a > 0x10000 && !(a >> 47) && !(a & 7);
}
static bool is_panel(u8 *w) {
#ifdef VM_PC
    return at_<u32>(w, 0x10) == PANEL;
#else
    void **t = at_<void **>(w, 0);
    if (!of_game(t)) return false;
    const u32 k = PANEL;
    const u64 f = (u64)t[5] - S.base;
    return f < 0x8F6C000u && ((u8 (*)(u8 *, const u32 *))t[5])(w, &k) & 1;
#endif
}
struct pwalk {
    u32 left;
    int which;
    u8 *w;
    u32 skip;
};
static void words_in(pwalk &k, u8 *w, u32 one, int deep) { // the first words below w that are one, or (0) any of ours
    if (k.w || !sane(w) || !k.left || deep > 32) return;
    k.left--;
    if (is_panel(w)) {
        const u32 n = at_<u32>(w, 0x16C);
        u8 **l = at_<u8 **>(w, 0x170);
        if (n && n <= 1024 && sane(l))
            for (u32 i = 0; i < n && !k.w; i++) words_in(k, l[i], one, deep + 1);
        return;
    }
    if (!of_game(at_<void *>(w, 0))) return;
    const u32 key = at_<u32>(w, 0x198);
    if (!key) return;
    if (one) {
        if (key == one) {
            if (k.skip)
                k.skip--;
            else
                k.w = w;
        }
        return;
    }
    for (int i = 0; i < PROWS; i++)
        if (key == prow_keys[i]) {
            k.w = w;
            k.which = i;
        }
}
static volatile u32 pause_lost;
static volatile u8 pause_miss; // presses that were for none of our rows, and why the last one: 1 our words are not on
                               // this screen, 2 there without the light, 3 in the list itself, 4 another row has the
                               // light too, 5 looked at too many parts
static int lit_row(u8 *root) { // which of our rows has the light, -1 none. The game may keep several copies of a list:
                               // each is looked at
    pause_miss = 1;
    for (int i = 0; i < PROWS; i++)
        if (prow_keys[i])
            for (u32 nth = 0; nth < 12; nth++) {
                pwalk k = {16384, -1, 0, nth};
                words_in(k, root, prow_keys[i], 0);
                if (!k.left) pause_miss = 5;
                if (!k.w) break;
                u8 *w = k.w;
                int up = 0;
                while (up < 6 && sane(w) && !(at_<u32>(w, 0x148) & 0x2000)) {
                    w = at_<u8 *>(w, 0x70);
                    up++;
                }
                if (up == 6 || !sane(w)) {
                    pause_miss = 2;
                    continue;
                }
                pwalk o = {512, -1, 0, 0};
                words_in(o, w, PAUSE_WORDS, 0);
                if (o.w) {
                    pause_miss = 3;
                    continue;
                } // the list itself, not a row
                u8 *p = at_<u8 *>(w, 0x70);
                bool two = false;
                if (sane(p) && is_panel(p)) {
                    const u32 n = at_<u32>(p, 0x16C);
                    u8 **l = at_<u8 **>(p, 0x170);
                    if (n <= 64 && sane(l))
                        for (u32 j = 0; j < n; j++) two |= l[j] != w && sane(l[j]) && (at_<u32>(l[j], 0x148) & 0x2000);
                }
                if (!two) return i;
                pause_miss = 4;
            }
    return -1;
}
// UIAPPS::_CLOSE_ALL_UIAPPS, as the game's scripts call it: it puts "close all" in the queue of the menus. Asked on the
// thread of the menus it would run at once, inside the press of the button: so another thread asks, and the menus do it
// at their next turn
static volatile u32 shutting;
#ifdef VM_PC
extern "C" void pc_shut();
static void pause_shut() {
    pc_shut();
}
#else
static void *pause_shutter(void *) {
    u64 none[4] = {}, said[4] = {};
    struct {
        u64 *out, *in;
        u32 n, pad;
        u64 more[4];
    } c = {none, said, 0, 0, {}};
    if (S.on) ((void (*)(void *))(S.base + 0x6D523D0u))(&c);
    __atomic_store_n(&shutting, 0, __ATOMIC_RELEASE);
    return 0;
}
static void pause_shut() {
    if (__atomic_exchange_n(&shutting, 1, __ATOMIC_ACQ_REL)) return;
    void *t = 0;
    if (scePthreadCreate(&t, 0, pause_shutter, 0, "visl menu")) {
        __atomic_store_n(&shutting, 0, __ATOMIC_RELEASE);
        return;
    }
    scePthreadDetach(t);
}
#endif
extern "C" void vm_route(u8 *screen, u8 *msg) { // the game's thread for menus
    if (S.on && prow_back && pause_made && screen && msg && at_<u64>(msg, 0) == S.base + 0xA2C6370u) {
        const int i = lit_row(at_<u8 *>(screen, 0x10));
        if (i < 0) __atomic_add_fetch(&pause_lost, 1, __ATOMIC_RELAXED);
        if (i >= 0) {
            prow r[PROWS];
            const u32 n = prow_get(r), key = prow_keys[i];
            bool live = false, pass = false, shut = false;
            for (u32 k = 0; k < n; k++)
                if (r[k].key == key) live = true, pass = r[k].pass == 1, shut = r[k].pass == 2;
            void *book = *(void **)(S.base + 0xDC90BE0u);
            if (live && shut) {
                pause_key = key;
                __atomic_add_fetch(&pause_open, 1, __ATOMIC_RELAXED);
                pause_shut();
                return;
            } // the pause menu closes, the mod does the rest
            if (live && pass) {
                pause_key = key;
                __atomic_add_fetch(&pause_open, 1, __ATOMIC_RELAXED);
                ROUTE(screen, msg);
                return;
            } // the mod wants what the copied row does (pauseRowPass)
            if (live && book) {
                u32 b[6] = {prow_back, 0, 0, 0, 0, 0};
                MESSAGE(book, (u64)key << 32 | key, key, key, 0, b, 0, 0, 1);
                pause_key = key;
                __atomic_add_fetch(&pause_open, 1, __ATOMIC_RELAXED);
            } else
                __atomic_add_fetch(&pause_other, 1, __ATOMIC_RELAXED);
            return; // never what the copied row would do, unless its mod asked for that
        }
    }
    ROUTE(screen, msg);
}
static int l_prows(lua_State *l) { // {id, slot (+ 16: a press goes on to what the copied row does), ..} | nil -> hook
                                   // (0 asked, 1 in, 2 refused), rows made, lists that were almost right, why, no
                                   // memory, pages opened, the words of the last one
    if (lua_istable(l, 1)) {
        prow r[PROWS] = {};
        u32 n = lua_objlen(l, 1) / 2;
        if (n > PROWS) n = PROWS;
        if (!(S.allow & MAY_MENU)) n = 0;
        for (u32 i = 0; i < PROWS && !prow_keys[i]; i++) {
            char w[16];
            snprintf(w, 16, "visl_row_%u", i + 1);
            prow_keys[i] = low_hash(w, 16);
        }
        prow_back = low_hash("visl_row_back", 16);
        for (u32 i = 0; i < n; i++) {
            lua_rawgeti(l, 1, i * 2 + 1);
            r[i].id = (u32)lua_tonumber(l, -1);
            lua_rawgeti(l, 1, i * 2 + 2);
            const u32 s = (u32)lua_tonumber(l, -1);
            r[i].key = prow_keys[(s & 15) < PROWS ? s & 15 : 0];
            r[i].pass = s >> 4 & 3;
            lua_pop(l, 2);
        }
        __atomic_add_fetch(&prows.seq, 1, __ATOMIC_ACQ_REL);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        __builtin_memcpy(prows.r, r, sizeof r);
        prows.n = n;
        __atomic_add_fetch(&prows.seq, 1, __ATOMIC_ACQ_REL);
        if (n) S.menu_want = 1;
    }
    lua_pushnumber(l, S.allow & MAY_MENU ? S.menu_in : 2);
    lua_pushnumber(l, pause_made);
    lua_pushnumber(l, pause_near);
    lua_pushnumber(l, pause_why);
    lua_pushnumber(l, pause_bad);
    lua_pushnumber(l, pause_open);
    lua_pushnumber(l, pause_key);
    lua_pushnumber(l, pause_lost);
    lua_pushnumber(l, pause_miss);
    return 9;
}
