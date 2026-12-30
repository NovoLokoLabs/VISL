// ScriptHook VI for .asi mods, included by vh.h: a mod with shvi_plugin_load gets this table of functions
// (sdk/compat/shvi/shvi.h, ABI 1.14). Behaviour after VISE's bridge (compat/scripthookvi, by letilav0, MIT); all of it
// goes through the ViceHook part.
struct stick {
    H mod;
    MS void (*fn)(void *);
    void *user;
    stick *next;
};
#define SH_NO (-4) // "unsupported", as VISE answers it
enum { SH_BAD = -1, SH_LATER = -2, SH_FAIL = -6 };
#define CALL(t, n, a) ((MS t(*) a)(vh_stub + VSTUB * vh_n_##n))
static bool sh_on() {
    return vs()->ticking || in_script();
}
static u32 low_hash(const char *s) {
    u32 h = 0;
    for (; *s; s++) {
        h += (u8)(*s == '\\' ? '/' : low(*s));
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
#define TAG (0x5649ull << 48)
static struct {
    u32 h;
    u64 id;
} sh_had[64];             // the last ones asked for
static u64 sh_id(u64 h) { // "VI" and the hash of a command's name -> its id; what is not such a hash stays
    if (h >> 32 != TAG >> 32) return h;
    auto &k = sh_had[h & 63];
    if (k.id && k.h == (u32)h) return k.id;
    const vh_cell c = cell((u32)h);
    vh_cell o[2] = {};
    if (!visl_call || visl_call("by_name", &c, 1, o, 2) < 2 || o[1].t != 3 || o[1].n != 8) return h;
    k.h = (u32)h;
    memcpy(&k.id, (const void *)o[1].v, 8);
    return k.id;
}
static u64 sh_own(const char *s) {
    return TAG | low_hash(s);
}
W(void, sh_log, (const char *s)) {
    w_logLine(s);
}
W(const char *, sh_name, ()) {
    return "gta6";
}
W(i32, sh_zero, ()) {
    return 0;
}
W(void *, sh_null, ()) {
    return 0;
}
W(i32, sh_no, ()) {
    return SH_NO;
}
W(i32, sh_script, (H m, MS void (*fn)(void *), void *user)) {
    if (!m || !fn) return SH_BAD;
    return vh_add(m, (vh_fn)fn, user) ? 0 : SH_FAIL;
}
W(i32, sh_tick, (H m, MS void (*fn)(void *), void *user)) {
    if (!m || !fn) return SH_BAD;
    stick *t = (stick *)get(sizeof *t, true);
    if (!t) return SH_FAIL;
    *t = {m, fn, user, 0};
    stick **q = &vs()->ticks;
    while (*q) q = &(*q)->next;
    *q = t;
    return 0;
}
W(void, sh_leave, (H m)) {
    if (!m) return;
    for (stick *t = vs()->ticks; t; t = t->next)
        if (t->mod == m) t->fn = 0;
    vh_stop(m);
}
W(void, sh_wait, (u32 ms)) {
    w_scriptWait(ms);
}
W(void, sh_init, (u64 h)) {
    w_nativeInit(h);
}
W(i32, sh_block, (u32 f)) {
    if (f & ~3u) return SH_BAD;
    if (f & 2) {
        CALL(void, blockGameInput, (i32))(2);
    }
    return 0;
}
W(u64 *, sh_call, ()) {
    const u64 h = vnat.id, *a = vnat.a;
    const u32 n = vnat.n;
    auto f = [&](int i) {
        float v;
        memcpy(&v, &a[i], 4);
        return v;
    };
    memset(vnat.r, 0, sizeof vnat.r);
    if (h >> 32 == TAG >> 32) { // the four that ScriptHook VI has itself
        if (h == sh_own("UI_DRAW_RECT") && n >= 5) {
            w_drawRect(f(0), f(1), f(2), f(3), (u32)a[4]);
            return vnat.r;
        }
        if (h == sh_own("UI_DRAW_TEXT") && n >= 7) {
            vtext((const char *)a[0], f(1), f(2), f(3), (u32)a[5], (i32)a[6], 0);
            return vnat.r;
        }
        if (h == sh_own("UI_DISABLE_MENU_CONTROLS")) {
            w_sh_block(3);
            return vnat.r;
        }
        if (h == sh_own("STRING_HASH") && n) {
            if (a[0]) vnat.r[0] = low_hash((const char *)a[0]);
            return vnat.r;
        }
        vnat.id = sh_id(h);
        if (vnat.id == h) {
            once(7, "it calls a game command by a name VISL does not know");
            return vnat.r;
        }
    }
    u64 *r = w_nativeCall();
    vnat.id = h;
    return r;
}
W(i32, sh_exists, (u64 h)) {
    for (const char *s : (const char *[]){"UI_DRAW_RECT", "UI_DRAW_TEXT", "UI_DISABLE_MENU_CONTROLS", "STRING_HASH"})
        if (h == sh_own(s)) return 1;
    return w_nativeExists(sh_id(h));
}
W(i32, sh_keys, (void *fn, void *u)) {
    if (!fn) return SH_BAD;
    keys_for(fn, u);
    return 0;
}
W(i32, sh_present, (void *fn, void *)) {
    if (!fn) return SH_BAD;
    w_presentRegister(0, 0);
    return SH_NO;
}
W(i32, sh_unpresent, (void *, void *)) {
    return SH_BAD;
}
W(i32, sh_pin, (u64, u64 *o)) {
    if (o) *o = 0;
    return SH_NO;
}
W(i32, sh_task, (u64, u64, void *, u32, u64 *o)) {
    if (o) *o = 0;
    return SH_NO;
}
W(i32, sh_done, (u64, i32 *o)) {
    if (o) *o = 0;
    return SH_NO;
}
W(i32, sh_owner, ()) {
    return sh_on() ? 0 : SH_LATER;
}
W(i32, sh_subtitle, (const char *s, i32 ms)) {
    if (!s || len(s) > 511) return SH_BAD;
    if (!sh_on()) return SH_LATER;
    return CALL(i32, hudObjective, (const char *, i32))(s, ms < 0 || ms > 60000 ? 60000 : ms) ? 0 : SH_FAIL;
}
W(i32, sh_unsubtitle, ()) {
    if (!sh_on()) return SH_LATER;
    CALL(i32, hudObjectiveClear, ())();
    return 0;
}
W(i32, sh_help, (const char *s, i32 ms, u64 *o)) {
    if (o) *o = 0;
    if (!s || len(s) > 511) return SH_BAD;
    if (!sh_on()) return SH_LATER;
    const i32 id =
        CALL(i32, hudHint, (const char *, const char *, float))("", s, ms < 0 ? 60 : mn(mx(ms / 1000.f, .1f), 60));
    if (!id) return SH_FAIL;
    if (o) *o = (u32)id;
    return 0;
}
W(i32, sh_unhelp, (u64 id)) {
    if (!sh_on()) return SH_LATER;
    CALL(void, hudHintClear, (i32))((i32)id);
    return 0;
}
W(i32, sh_notify, (const char *s, i32 ms)) {
    if (!s || !*s) return SH_BAD;
    const vh_cell c[3] = {cell(11), {3, (u32)len(s), (u64)s}, cell(ms > 0 ? mn(mx(ms / 1000.f, .5f), 60) : 4)};
    ask("hudNotice", c, 3);
    text t;
    say(t << s);
    return 0;
}
W(i32, sh_picture, (H m, const char *s, u32 *o)) {
    if (o) *o = 0;
    if (!m || !s || !o) return SH_BAD;
    const i32 i = w_createTexture(s);
    if (i < 1) return SH_FAIL;
    *o = (u32)i;
    return 0;
}
W(i32, sh_image, (u32 i, float x, float y, float w, float h, u32 c)) {
    if (!sh_on()) return SH_LATER;
    if (!vt((i32)i) || !box_ok(x, y, w, h) || w <= 0 || !(c & 255)) return SH_BAD;
    vimage((i32)i, 0, 0, 1, 1, x, y, w, h, c, false);
    return 0;
}
W(i32, sh_ped, (u64 model, float x, float y, float z, float turn, u32, vent *o)) {
    if (o) *o = {0, 0};
    if (!o || !model || !fin(x) || !fin(y) || !fin(z) || !fin(turn)) return SH_BAD;
    if (!in_script()) return SH_LATER;
    const float at[3] = {x, y, z};
    vent e = {0, 0};
    if (!CALL(i32, spawnPed, (u64, const float *, float, vent *))(model, at, turn, &e) || !(e.a | e.b)) return SH_FAIL;
    *o = e;
    return 0;
}
W(void *, sh_image_of_game, (size_t *n)) {
    return w_getGameImage(n);
}
W(void *, sh_find, (const char *, u32 *n)) {
    if (n) *n = 0;
    return 0;
}
W(i32, sh_do,
  (void *f, u32 how, const u64 *a, u32 n,
   u64 *r)) { // only the mod's own functions: there is no Xbox code here that a pointer could mean
    if (r) *r = 0;
    if (!f || n > 12 || (n && !a) || how > 1) return SH_BAD;
    if (how) return SH_NO;
    if (!sh_on()) return SH_LATER;
    if ((u64)f - now->image >= now->size) return SH_FAIL;
    u64 b[12] = {};
    memcpy(b, a, n * 8);
    const u64 v = ((MS u64 (*)(u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64))f)(
        b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11]);
    if (r) *r = v;
    return 0;
}
W(i32, sh_hook, (H, void *, void *, void **o)) {
    if (o) *o = 0;
    w_hookInstall(0, 0, 0, 0, 0, 0);
    return SH_NO;
}
static struct {
    u32 size;
    u16 major, minor;
    void *f[41];
} sh_table = {sizeof sh_table,
              1,
              14,
              {
#define S(n) (void *)w_sh_##n
                  S(log),
                  S(name),
                  S(zero),
                  S(zero),
                  S(script),
                  S(leave),
                  S(wait),
                  S(init),
                  (void *)w_nativePush64,
                  S(call),
                  S(null),
                  S(keys),
                  S(tick),
                  S(no),
                  S(null),
                  S(null),
                  S(present),
                  S(unpresent),
                  S(exists),
                  S(no),
                  S(pin),
                  S(no),
                  S(subtitle),
                  S(unsubtitle),
                  S(help),
                  S(unhelp),
                  S(no),
                  S(no),
                  S(task),
                  S(done),
                  S(owner),
                  S(block),
                  S(notify),
                  S(picture),
                  S(image),
                  S(ped),
                  S(image_of_game),
                  S(find),
                  S(do),
                  S(hook),
                  S(no)}};
#undef S
static i32 sh_load(asi_desc *d) {
    return ((MS i32 (*)(const void *))(d->image + d->load))(&sh_table);
}
static void sh_ticks(vmod *m) {
    for (stick *t = m->ticks; t; t = t->next)
        if (t->fn) {
            m->ticking++;
            vrun(m->d, [&] { t->fn(t->user); });
            m->ticking--;
            if (m->d->dead) return;
        }
}
#undef CALL
