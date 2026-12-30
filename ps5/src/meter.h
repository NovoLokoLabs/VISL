// The mod speed meter: how long each mod's own code runs in a frame. One hand stands on the row of whoever runs now,
// and the clock is read only when it goes to another row: code of mod B that runs while mod A waits for it counts for B
// alone, nothing counts twice. The mean over a second and the most in one frame are what ViceHook's getPluginTime gives
// (MIT). All on the script thread. Rows: 0 VISL itself, 1..MT_N a mod folder each, MT_N + 1 all mods that found no row,
// MT_N + 2 outside our frame: thrown away
struct mrow {
    u32 key, gone, acc, most[5];
    u64 all, from;
}; // acc: us in this frame; most: the most in one frame, 2 seconds each; all: us since its start
#define MT_FN __attribute__((noinline, minsize)) // small: called from many places
enum { MT_REST = MT_N + 1, MT_OUT };
static mrow *mt; /* mt_home: whose time it is when no script is named: VISL's, or the plugin's that called into the
                    script side */
static u32 mt_at = MT_OUT, mt_home = MT_OUT, mt_k, mt_turn, mt_n;
static u64 mt_frames;
static i64 mt_since, mt_from;
static void mt_to(u32 k, i64 t) {
    if (mt) mt[mt_at].acc += (u32)(t - mt_since);
    mt_since = t;
    mt_at = k;
}
MT_FN static u32 mt_go(u32 k) {
    const u32 was = mt_at;
    if (k != was) mt_to(k, now_us());
    return was;
}
MT_FN static u32 mt_find(const char *s, bool file, bool make) { // "Mod/x", "Mod/~vh1" -> the row of Mod; file: a plugin
                                                                // alone in the mods folder is called with its ending
    auto is = [&](const char *p) {
        u32 i = 0;
        while (p[i] && s[i] == p[i]) i++;
        return !p[i];
    };
    if (!*s || is("lib/") || is("VISL/")) return mt_home;
    if (!mt) return MT_OUT;
    const u32 key = meter_key(s, file);
    u32 no = 0;
    for (u32 i = 1; i <= MT_N; i++)
        if (mt[i].key == key)
            return i;
        else if (!mt[i].key && !no)
            no = i;
    if (!make || !no) return MT_REST;
    memset(&mt[no], 0, sizeof *mt);
    mt[no].key = key;
    return no;
}
MT_FN static u32 mt_who(const char *s, bool file) {
    const u32 k = mt_find(s, file, true);
    if (mt) mt[k].gone = 0;
    return mt_go(k);
}
static void mt_gone(const char *s, bool file) {
    const u32 k = mt_find(s, file, false);
    if (mt && k && k <= MT_N) mt[k].gone = 1;
} // its row goes, unless something else of the mod still runs
static void mt_begin(i64 t) {
    if (!mt) {
        mt = (mrow *)h_alloc((MT_OUT + 1) * sizeof(mrow));
        if (!mt) return;
        memset(mt, 0, (MT_OUT + 1) * sizeof(mrow));
        mt_from = t;
    }
    mt_home = 0;
    mt_to(0, t);
}
MT_FN static void mt_end(i64 t) {
    if (!mt) return;
    mt_to(MT_OUT, t);
    mt_home = MT_OUT;
    mt_n++;
    mt_frames++;
    for (u32 i = 0; i < MT_OUT; i++) {
        mrow &r = mt[i];
        r.all += r.acc;
        if (r.acc > r.most[mt_k]) r.most[mt_k] = r.acc;
        r.acc = 0;
    }
    if (t - mt_from < 1000000) return;
    const u32 q = S.time_seq + 1;
    __atomic_store_n(&S.time_seq, q, __ATOMIC_SEQ_CST); // odd: being written
    for (u32 i = 0; i < MT_OUT; i++) {
        mrow &r = mt[i];
        if (r.gone) memset(&r, 0, sizeof r);
        u32 m = 0;
        for (u32 x : r.most)
            if (x > m) m = x;
        S.time[i] = {r.key, (u32)((r.all - r.from) / mt_n), m};
        r.from = r.all;
    }
    S.time_frames = mt_n;
    __atomic_store_n(&S.time_seq, q + 1, __ATOMIC_SEQ_CST);
    mt_n = 0;
    mt_from = t;
    if (++mt_turn & 1) return;
    mt_k = (mt_k + 1) % 5;
    for (u32 i = 0; i < MT_OUT; i++) mt[i].most[mt_k] = 0;
}
struct visl_times {
    float mean, most;
    double all;
    u64 frames;
}; // ms in a frame: over the last second, the most in the last 2 to 4; us since it started, frames so far
extern "C" int
visl_time(const char *plugin,
          visl_times *o) { // a plugin by its name in the log ("Mod/x.asi") -> its whole mod; 0: not known
    if (!mt || !plugin || !o) return 0;
    const u32 k = mt_find(plugin, true, false);
    if (!k || k > MT_N) return 0;
    const mrow &r = mt[k];
    const u32 a = r.most[mt_k], b = r.most[(mt_k + 4) % 5];
    *o = {S.time[k].key == r.key ? S.time[k].mean / 1000.f : 0, (a > b ? a : b) / 1000.f, (double)(r.all + r.acc),
          mt_frames};
    return 1;
}
