// A plugin sees the calls the game's own scripts make of one of the game's commands (ViceHook's nativeWatch). Sixteen
// commands at most, four watchers each. The command's function gets a jump to one of sixteen small pieces in imp.S with
// one of the slots for plugins' hooks (the payload puts it in). Calls of mods are not shown; one that comes while the
// scripts of mods run on another thread waits 5 ms at most.
#pragma clang attribute push(__attribute__((minsize)), apply_to = function)
#define WATCH_N 16
typedef void (*watch_fn)(void *user, u64 id, const u64 *args, i32 argc, const u64 *ret);
struct watch {
    u32 rva, slot;
    volatile u64 code;
    struct {
        plug *volatile p;
        u64 id;
        watch_fn fn;
        void *user;
    } by[4];
};
static watch watches[WATCH_N];
static u32 watch_missed; // 16 pieces of 16 bytes
#ifdef VM_PC
static char vm_watch_entry[256];
#else
extern "C" char vm_watch_entry[];
#endif
static plug watch_own; // the owner of these slots
extern "C" void vm_watch_run(cells *x, u32 k) {
    watch &w = watches[k];
    void (*const real)(cells *) = (void (*)(cells *))w.code;
    const i32 n = x ? x->n : -1;
    if (n < 0 || on_script() || !S.on) {
        real(x);
        return;
    }
    u64 a[32];
    const i32 m = n < 32 ? n : 32;
    if (m && x->a)
        memcpy(a, x->a, m * 8);
    else
        memset(a, 0, sizeof a);
    real(x); // the answer may lie where the arguments were
    for (const i64 t = now_us(); __atomic_exchange_n(&busy, 1, __ATOMIC_ACQUIRE); __builtin_ia32_pause())
        if (now_us() - t > 5000) {
            if (!watch_missed++)
                logz("a watched command was called while the mods ran elsewhere: this call was not shown");
            return;
        }
    static const u64 none[4] = {};
    char mod[48];
    memcpy(mod, S.now_mod, 48);
    plug *const was = cur_p;
    for (auto &b : w.by)
        if (plug *p = b.p) {
            cur_p = p;
            memcpy(S.now_mod, p->name, 48);
            b.fn(b.user, b.id, a, m, x->r ? x->r : none);
        } // holder stays 0: no command, no script from in there, as in VISE
    cur_p = was;
    memcpy(S.now_mod, mod, 48);
    __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
}
extern "C" int visl_watch(u64 id, watch_fn fn, void *user) { // 1 watched (the same once more too), 0 no
    if (!pa || !cur_p || !fn || !on_script() || !(S.allow & MAY_WATCH) || id == 0x6471F11FF69D8A77ull) return 0;
    const vm_nat *n = nat_find(id, 0);
    if (!n) return 0;
    const u32 rva = rva_of(n);
    watch *w = 0, *empty = 0;
    for (auto &q : watches)
        if (q.rva == rva)
            w = &q;
        else if (!q.rva && !empty)
            empty = &q;
    if (w) {
        int at = -1;
        for (int i = 0; i < 4; i++)
            if (auto &b = w->by[i]; b.p == cur_p && b.id == id && b.fn == fn && b.user == user)
                return 1;
            else if (!b.p && at < 0)
                at = i;
        if (at < 0) return 0;
        auto &b = w->by[at];
        b.id = id;
        b.fn = fn;
        b.user = user;
        b.p = cur_p;
        return 1;
    }
    if (!empty) return 0;
    w = empty;
    spin(&ev_lock);
    u32 i = 0;
    while (i < SLOT_N && phooks[i].p) i++;
    if (i < SLOT_N) phooks[i] = {&watch_own, 0, i};
    unspin(&ev_lock);
    if (i == SLOT_N) return 0;
    w->slot = i;
    w->code = S.plug_at + i * sizeof(vm_slot) + offsetof(vm_slot, code);
    auto &b = w->by[0];
    b.id = id;
    b.fn = fn;
    b.user = user;
    b.p = cur_p;
    if (const int r = hook_ask(1, i, rva, (u64)vm_watch_entry + (w - watches) * 16, 0, 0, 0)) {
        b.p = 0;
        phooks[i].p = 0;
        logv("nativeWatch: the command at %x cannot be watched (%d)", rva, r);
        return 0;
    }
    w->rva = rva;
    return 1;
}
static void watch_end(plug *p) { // the plugin goes: its watchers, and the jumps nobody needs any more
    for (auto &w : watches)
        if (w.rva) {
            bool any = false;
            for (auto &b : w.by) {
                if (b.p == p) b.p = 0;
                any |= b.p != 0;
            }
            if (!any && !hook_ask(2, w.slot, 0, 0, 0, 0, 0)) {
                phooks[w.slot].p = 0;
                w.rva = 0;
            }
        }
}
#pragma clang attribute pop
