// Threads of an .asi. A mod's code runs on the game's script thread only, as VISE wants it; a thread of its own is a
// second stack that gets its turn every frame (up to 3 ms together) and whenever the mod waits. It gives the turn back
// when it waits, sleeps, or calls Windows after 2 ms. One that calculates without ever calling Windows holds the game
// up: that is said in the log.
struct xnode;
typedef bool (*pred_t)(void *);
struct ev {
    u32 magic, count, manual, max, kind, owner, rec, code;
    struct thr *t;
    ev *next;
    wc name[40];
    i64 due, every;
}; // kind 0 event / semaphore, 1 mutex, 2 thread, 3 clock
struct thr {
    u64 sp, back;
    u8 *stack;
    asi_desc *d;
    void *fn, *arg;
    u32 id, state, code, depth, script;
    pred_t pred;
    void *pc;
    i64 until;
    void *fls[256];
    guard *top;
    asi_desc *now;
    u32 err;
    i32 eno;
    xnode *cons;
    void *cur_exc, *fly, *walk;
    u64 *tls;
    ev *h;
    thr *next;
}; // state 0 may run, 1 runs, 2 over, 3 not started
#define STACK_N (256u << 10)
#define TEB_AT ASI_TEB
extern "C" void co_swap(u64 *save, u64 to);
extern "C" void co_first();
__asm__(".text\n.globl co_swap\n.hidden co_swap\nco_swap:\npush %rbp\npush %rbx\npush %r12\npush %r13\npush %r14\npush "
        "%r15\nsub $8,%rsp\nstmxcsr (%rsp)\nfnstcw 4(%rsp)\nmov %rsp,(%rdi)\nmov %rsi,%rsp\nldmxcsr (%rsp)\nfldcw "
        "4(%rsp)\nadd $8,%rsp\npop %r15\npop %r14\npop %r13\npop %r12\npop %rbx\npop %rbp\nret\n"
        ".globl co_first\n.hidden co_first\nco_first:\nand $-16,%rsp\ncall co_main\nud2\n");
static thr *me;
static xnode *cons;
static void *cur_exc, *flying, *walking;
static u32 thr_ids = 5000;
static i64 turn_at;
static u32 turn_n;
static i32 err_no;
static i64 ns(int k);
static i64 us() {
    return ns(4) / 1000;
}
static thr *&list(asi_desc *d) {
    return *(thr **)&d->threads;
}
static void give_back() {
    thr *t = me;
    co_swap(&t->sp, t->back);
}                            // to whoever let it run
static u64 tls_script;       // what a mod finds in slot 9 of its thread: the script that runs (win.cpp, script_ready)
static bool resume(thr *t) { // true: it is still alive
    if (*(u64 *)t->stack != 0x5649534C5354414Bull) end("a thread of it used more than 256 KB of stack");
    u8 *teb = (u8 *)t->d + TEB_AT;
    const u64 v58 = *(u64 *)(teb + 0x58), v48 = *(u64 *)(teb + 0x48);
    thr *const wm = me;
    guard *const wt = top;
    asi_desc *const wn = now;
    const u32 we = last_error;
    const i32 wo = err_no;
    xnode *const wc_ = cons;
    void *const wx = cur_exc, *const wy = flying, *const wz = walking;
    void **const wf = fls;
    const i64 ws = turn_at;
    if (tls_script && t->tls) ((u64 *)t->tls)[9] = tls_script;
    *(u64 *)(teb + 0x58) = (u64)t->tls;
    *(u64 *)(teb + 0x48) = t->id;
    me = t;
    top = t->top;
    now = t->now;
    last_error = t->err;
    err_no = t->eno;
    cons = t->cons;
    cur_exc = t->cur_exc;
    flying = t->fly;
    walking = t->walk;
    fls = t->fls;
    t->state = 1;
    turn_at = us();
    const i64 from = turn_at;
    co_swap(&t->back, t->sp);
    const i64 took = us() - from;
    t->top = top;
    t->now = now;
    t->err = last_error;
    t->eno = err_no;
    t->cons = cons;
    t->cur_exc = cur_exc;
    t->fly = flying;
    t->walk = walking;
    *(u64 *)(teb + 0x58) = v58;
    *(u64 *)(teb + 0x48) = v48;
    me = wm;
    top = wt;
    now = wn;
    last_error = we;
    err_no = wo;
    cons = wc_;
    cur_exc = wx;
    flying = wy;
    walking = wz;
    fls = wf;
    turn_at = ws;
    if (t->state == 1) t->state = 0;
    if (took > 30000) once(6, "a thread of it calculates for long without a break, that holds the game up");
    return t->state != 2;
}
static void thr_free(thr *t) {
    if (t->h) t->h->t = 0;
    if (t->tls) {
        free((void *)((u64 *)t->tls)[1]);
        free(t->tls);
    }
    free(t->stack);
    free(t);
}
static bool pump(asi_desc *d) { // every thread of this mod that can go on, once
    bool any = false;
    for (thr *t = list(d), *n; t; t = n) {
        n = t->next;
        if (d->dead) return any;
        if (t->state) continue;
        if (t->pred && !t->pred(t->pc) && us() < t->until) continue;
        any = true;
        resume(t);
        n = t->next;
    }
    for (thr **p = &list(d); *p;) {
        thr *t = *p;
        if (t->state == 2) {
            *p = t->next;
            thr_free(t);
        } else
            p = &t->next;
    }
    return any;
}
static bool can_leave() {
    return me && me->depth == 1;
}
static void over() {
    if (now && now->dead) leave();
}
static void yield() {
    if (can_leave()) {
        me->pred = 0;
        give_back();
        over();
    } else if (now) {
        pump(now);
        over();
    }
}
static inline void breath() {
    if (me && !me->script && !(++turn_n & 15) && can_leave() && us() - turn_at > 2000) yield();
}
static bool block(pred_t f, void *c, i64 for_us) { // for_us < 0: as long as it takes. false: time is up
    const i64 from = us(), until = for_us < 0 ? INT64_MAX : from + for_us;
    if (f(c)) return true;
    if (!now) return false;
    if (can_leave()) {
        for (;;) {
            me->pred = f;
            me->pc = c;
            me->until = until;
            give_back();
            me->pred = 0;
            over();
            if (f(c)) return true;
            if (us() >= until) return false;
        }
    }
    asi_desc *const d = now;
    bool alive = false;
    for (thr *t = list(d); t; t = t->next) alive |= t->state == 0;
    const i64 most = alive ? 100000 : 2000;
    for (;;) {
        const bool ran = pump(d);
        over();
        if (f(c)) return true;
        const i64 t = us();
        if (t >= until) return false;
        if (for_us >= 0 && t - from >= most) {
            once(4, "it wants the game to stand still for a while: the wait is cut short");
            return false;
        }
        if (for_us < 0) {
            i64 next = INT64_MAX;
            bool can = false;
            for (thr *q = list(d); q; q = q->next) {
                if (q->state == 1) can = true;
                if (q->state) continue;
                can |= !q->pred;
                if (q->pred && q->until < next) next = q->until;
            }
            if (!ran && !can && next == INT64_MAX) end("it waits for something that can never come");
            if (t - from > 3000000) end("it held the game up for 3 seconds, waiting");
        }
        if (!ran && usleep) usleep(100);
    }
}
static u32 my_id() {
    return me ? me->id : 4243;
}
static void tls_calls(asi_desc *d, u32 why) {
    typedef MS void (*tlsfn)(u64, u32, void *);
    for (const u64 *p = (const u64 *)d->tls_calls; p && *p; p++) ((tlsfn)*p)(d->image, why, 0);
    if (d->entry && !d->hush) ((MS i32 (*)(u64, u32, void *))d->entry)(d->image, why, 0);
}
static MS void (*fls_end[256])(void *);
static void thr_finish(thr *t) {
    for (int k = 0; k < 4; k++) {
        bool any = false;
        for (u32 i = 0; i < 256; i++)
            if (void *v = fls_end[i] ? t->fls[i] : 0) {
                t->fls[i] = 0;
                fls_end[i](v);
                any = true;
            }
        if (!any) break;
    }
    tls_calls(t->d, 3);
}
template <class F> static bool run(asi_desc *d, F f);
extern "C" __attribute__((visibility("hidden"), used)) void co_main() {
    thr *t = me;
    run(t->d, [&] {
        tls_calls(t->d, 2);
        t->code = ((MS u32 (*)(void *))t->fn)(t->arg);
        thr_finish(t);
    });
    t = me;
    t->state = 2;
    if (t->h) {
        t->h->count = 1;
        t->h->code = t->code;
    }
    give_back();
    __builtin_trap();
}
static ev *evn(H h) {
    ev *e = (ev *)h;
    return (u64)h > 0x100000 && (i64)h > 0 && size(e) == sizeof(ev) && e->magic == 0x544E4556 ? e : 0;
}
static ev *ev_new(u32 n, u32 man, u32 max, u32 kind = 0) {
    ev *e = (ev *)get(sizeof(ev), true);
    if (e) {
        e->magic = 0x544E4556;
        e->count = n;
        e->manual = man;
        e->max = max;
        e->kind = kind;
    } else
        last_error = 8;
    return e;
}
static bool big_window(asi_desc *d); // windows.h: its menu fills the screen: it may take more of the frame, so that a
                                     // page is there at once
static void t_threads(void *u, double) {
    asi_desc *d = (asi_desc *)u;
    if (!d->threads || me) return;
    run(d, [&] {
        const i64 t = us(), most = big_window(d) ? 7000 : 3000;
        while (pump(d) && us() - t < most);
    });
}
static H thr_new(void *fn, void *arg, u32 flags, u32 *id) {
    asi_desc *d = now;
    u32 n = 0;
    for (thr *t = list(d); t; t = t->next) n++;
    if (n >= 24) {
        once(5, "it wants more than 24 threads: no more");
        last_error = 8;
        return 0;
    }
    thr *t = (thr *)malloc(sizeof(thr));
    u8 *st = (u8 *)malloc(STACK_N);
    ev *h = ev_new(0, 1, 1, 2);
    u64 *tv = (u64 *)malloc(16 * 8);
    const size_t tn = d->tls_n + d->tls_zero + 64;
    u8 *tb = (u8 *)malloc(tn);
    if (!t || !st || !h || !tv || !tb) {
        free(t);
        free(st);
        put(h);
        free(tv);
        free(tb);
        last_error = 8;
        return 0;
    }
    memset(t, 0, sizeof *t);
    memset(tv, 0, 128);
    u8 *a = (u8 *)(((u64)tb + 63) & ~63ull);
    memset(tb, 0, tn);
    if (d->tls_n) memcpy(a, (void *)d->tls_from, d->tls_n);
    tv[0] = (u64)a;
    tv[1] = (u64)tb;
    *(u64 *)st = 0x5649534C5354414Bull;
    u64 *s = (u64 *)(((u64)st + STACK_N) & ~15ull);
    *--s = 0;
    *--s = (u64)co_first;
    for (int i = 0; i < 6; i++) *--s = 0;
    *--s = 0x037F00001F80ull;
    t->sp = (u64)s;
    t->stack = st;
    t->d = d;
    t->fn = fn;
    t->arg = arg;
    t->id = thr_ids += 4;
    t->state = flags & 4 ? 3 : 0;
    t->tls = tv;
    t->h = h;
    h->t = t;
    h->code = 259;
    if (id) *id = t->id;
    thr **p = &list(d);
    while (*p) p = &(*p)->next;
    *p = t;
    if (!d->ticking) {
        vise_handle_t o;
        if (host(d)->register_tick(host(d)->ctx, t_threads, d, &o) == VISE_OK)
            d->ticking = 1;
        else
            say(text() << "its threads only run while it waits: no more ticks are free", VISE_LOG_WARN);
    }
    return h;
}
// ---- what mods call
#define W(t, n, a) static MS t w_##n a
W(H, CreateThread, (void *, size_t, void *f, void *p, u32 fl, u32 *id)) {
    return thr_new(f, p, fl, id);
}
W(u64, _beginthreadex, (void *, u32, void *f, void *p, u32 fl, u32 *id)) {
    return (u64)thr_new(f, p, fl, id);
}
W(u32, ResumeThread, (H h)) {
    ev *e = evn(h);
    if (!e || e->kind != 2) {
        last_error = 6;
        return ~0u;
    }
    if (e->t && e->t->state == 3) {
        e->t->state = 0;
        return 1;
    }
    return 0;
}
W(i32, SetThreadPriority, (H, i32)) {
    return 1;
}
W(i32, GetThreadPriority, (H)) {
    return 0;
}
W(u32, GetCurrentThreadId, ()) {
    return my_id();
}
W(u32, GetThreadId, (H h)) {
    ev *e = evn(h);
    return h == (H)-2 ? my_id() : e && e->t ? e->t->id : 0;
}
W(i32, GetExitCodeThread, (H h, u32 *o)) {
    ev *e = evn(h);
    if (h == (H)-2) {
        *o = 259;
        return 1;
    }
    if (!e || e->kind != 2) {
        last_error = 6;
        return 0;
    }
    *o = e->code;
    return 1;
}
W(void, ExitThread, (u32 c)) {
    if (!can_leave()) end("it wanted to end the game's own thread");
    thr *t = me;
    t->code = c;
    thr_finish(t);
    t->state = 2;
    if (t->h) {
        t->h->count = 1;
        t->h->code = c;
    }
    give_back();
}
W(i32, DisableThreadLibraryCalls, (H)) {
    if (now) now->hush = 1;
    return 1;
}
struct on_wait {
    ev *e[64];
    u32 n;
    bool all;
    u32 which;
};
static bool ready(ev *e, u32 id) {
    return e->kind == 1 ? !e->owner || e->owner == id : e->kind == 3 ? e->due && us() >= e->due : e->count != 0;
}
static void taken(ev *e) {
    if (e->kind == 1) {
        e->owner = my_id();
        e->rec++;
    } else if (e->kind == 3) {
        if (e->every)
            e->due += e->every;
        else if (!e->manual)
            e->due = 0;
    } else if (!e->manual)
        e->count--;
}
struct wait_as {
    on_wait *w;
    u32 id;
};
static bool wait_ok(void *c) {
    wait_as *a = (wait_as *)c;
    on_wait &w = *a->w;
    u32 k = 0;
    for (u32 i = 0; i < w.n; i++) {
        ev *e = w.e[i];
        const bool r = ready(e, a->id);
        if (r && !w.all) {
            w.which = i;
            return true;
        }
        k += r;
    }
    return w.all && k == w.n;
}
static u32 wait_for(const H *h, u32 n, bool all, u32 ms) {
    on_wait w;
    w.n = n;
    w.all = all;
    w.which = 0;
    if (!n || n > 64) {
        last_error = 87;
        return ~0u;
    }
    for (u32 i = 0; i < n; i++)
        if (!(w.e[i] = evn(h[i]))) {
            last_error = 6;
            return ~0u;
        }
    wait_as a = {&w, my_id()};
    if (!ms ? !wait_ok(&a) : !block(wait_ok, &a, ms == ~0u ? -1 : (i64)ms * 1000)) return 0x102;
    if (all)
        for (u32 i = 0; i < n; i++) taken(w.e[i]);
    else
        taken(w.e[w.which]);
    return w.which;
}
W(u32, WaitForSingleObject, (H h, u32 ms)) {
    if (h == (H)-1 || h == (H)-2) return 0x102;
    return wait_for(&h, 1, false, ms);
}
W(u32, WaitForSingleObjectEx, (H h, u32 ms, i32)) {
    return w_WaitForSingleObject(h, ms);
}
W(u32, WaitForMultipleObjects, (u32 n, const H *h, i32 all, u32 ms)) {
    return wait_for(h, n, all, ms);
}
W(u32, WaitForMultipleObjectsEx, (u32 n, const H *h, i32 all, u32 ms, i32)) {
    return wait_for(h, n, all, ms);
}
static bool never(void *) {
    return false;
}
W(void, Sleep, (u32 ms)) {
    if (!ms) {
        yield();
        return;
    }
    block(never, 0, ms == ~0u ? -1 : (i64)ms * 1000);
}
W(u32, SleepEx, (u32 ms, i32)) {
    w_Sleep(ms);
    return 0;
}
W(i32, SwitchToThread, ()) {
    yield();
    return 1;
}
static ev *named;
static ev *by_name(const wc *n) {
    if (n && *n)
        for (ev *e = named; e; e = e->next) {
            size_t i = 0;
            while (i < 39 && n[i] && n[i] == e->name[i]) i++;
            if (i == 39 || n[i] == e->name[i]) return e;
        }
    return 0;
}
static H ev_name(const wc *n, u32 c, u32 man, u32 max, u32 kind) {
    if (ev *e = by_name(n)) {
        last_error = 183;
        e->rec += e->kind != 1;
        return e;
    }
    ev *e = ev_new(c, man, max, kind);
    if (e && n && *n) {
        for (u32 i = 0; i < 39 && n[i]; i++) e->name[i] = n[i];
        e->next = named;
        named = e;
    }
    if (e) last_error = 0;
    return e;
}
struct wide_name {
    wc b[64];
    const wc *p;
    wide_name(const char *s) {
        u32 i = 0;
        for (; s && s[i] && i < 63; i++) b[i] = (u8)s[i];
        b[i] = 0;
        p = s ? b : 0;
    }
};
W(H, CreateEventW, (void *, i32 m, i32 s, const wc *n)) {
    return ev_name(n, s != 0, m != 0, 1, 0);
}
W(H, CreateEventA, (void *, i32 m, i32 s, const char *n)) {
    return ev_name(wide_name(n).p, s != 0, m != 0, 1, 0);
}
W(H, CreateEventExW, (void *, const wc *n, u32 f, u32)) {
    return ev_name(n, f >> 1 & 1, f & 1, 1, 0);
}
W(H, OpenEventW, (u32, i32, const wc *n)) {
    ev *e = by_name(n);
    if (!e) {
        last_error = 2;
        return 0;
    }
    e->rec++;
    return e;
}
W(H, CreateSemaphoreW, (void *, i32 n, i32 m, const wc *s)) {
    return ev_name(s, n, 0, m, 0);
}
W(H, CreateSemaphoreA, (void *, i32 n, i32 m, const char *s)) {
    return ev_name(wide_name(s).p, n, 0, m, 0);
}
W(H, CreateSemaphoreExW, (void *, i32 n, i32 m, const wc *s, u32, u32)) {
    return ev_name(s, n, 0, m, 0);
}
W(H, CreateMutexW, (void *, i32 mine, const wc *n)) {
    ev *e = (ev *)ev_name(n, 1, 1, 1, 1);
    if (e && mine && !e->owner) {
        e->owner = my_id();
        e->rec = 1;
    }
    return e;
}
W(H, CreateMutexA, (void *, i32 mine, const char *n)) {
    return w_CreateMutexW(0, mine, wide_name(n).p);
}
W(i32, SetEvent, (H h)) {
    ev *e = evn(h);
    if (!e) {
        last_error = 6;
        return 0;
    }
    e->count = 1;
    breath();
    return 1;
}
W(i32, ResetEvent, (H h)) {
    ev *e = evn(h);
    if (!e) {
        last_error = 6;
        return 0;
    }
    e->count = 0;
    return 1;
}
W(i32, ReleaseSemaphore, (H h, i32 n, i32 *p)) {
    ev *e = evn(h);
    if (!e || n < 1) return 0;
    if (e->count + (u32)n > e->max) {
        last_error = 298;
        return 0;
    }
    if (p) *p = e->count;
    e->count += n;
    return 1;
}
W(i32, ReleaseMutex, (H h)) {
    ev *e = evn(h);
    if (!e || e->kind != 1 || e->owner != my_id()) {
        last_error = 288;
        return 0;
    }
    if (!--e->rec) e->owner = 0;
    return 1;
}
static bool ev_close(H h) {
    ev *e = evn(h);
    if (!e) return false;
    if (e->kind != 1 && e->name[0] && e->rec) {
        e->rec--;
        return true;
    }
    if (e->t) e->t->h = 0;
    if (e->name[0])
        for (ev **p = &named; *p; p = &(*p)->next)
            if (*p == e) {
                *p = e->next;
                break;
            }
    e->magic = 0;
    put(e);
    return true;
}
// locks: 40 bytes { debug, i32 count, i32 how often, owner, wake, spin }
struct crit {
    u64 dbg;
    i32 n, rec;
    u64 owner, wake, spin;
};
static bool crit_free(void *c) {
    return !((crit *)c)->owner;
}
W(void, EnterCriticalSection, (crit * c)) {
    breath();
    const u64 i = my_id();
    if (c->owner == i) {
        c->rec++;
        return;
    }
    if (c->owner) block(crit_free, c, -1);
    c->owner = i;
    c->rec = 1;
}
W(i32, TryEnterCriticalSection, (crit * c)) {
    const u64 i = my_id();
    if (c->owner && c->owner != i) return 0;
    if (c->owner)
        c->rec++;
    else
        c->owner = i, c->rec = 1;
    return 1;
}
W(void, LeaveCriticalSection, (crit * c)) {
    if (c->rec > 0 && !--c->rec) c->owner = 0;
    breath();
}
W(void, DeleteCriticalSection, (crit * c)) {
    memset(c, 0, sizeof *c);
}
W(i32, InitializeCriticalSectionAndSpinCount, (crit * c, u32)) {
    memset(c, 0, sizeof *c);
    return 1;
}
W(i32, InitializeCriticalSectionEx, (crit * c, u32, u32)) {
    memset(c, 0, sizeof *c);
    return 1;
}
W(void, InitializeCriticalSection, (crit * c)) {
    memset(c, 0, sizeof *c);
}
static bool srw_x(void *p) {
    return !*(u64 *)p;
}
static bool srw_s(void *p) {
    return !(*(u64 *)p & 1);
} // 1 = one alone, else 2 for each reader
W(void, InitializeSRWLock, (u64 * p)) {
    *p = 0;
}
W(void, AcquireSRWLockExclusive, (u64 * p)) {
    breath();
    if (*p) block(srw_x, p, -1);
    *p = 1;
}
W(void, ReleaseSRWLockExclusive, (u64 * p)) {
    *p = 0;
    breath();
}
W(u8, TryAcquireSRWLockExclusive, (u64 * p)) {
    if (*p) return 0;
    *p = 1;
    return 1;
}
W(void, AcquireSRWLockShared, (u64 * p)) {
    breath();
    if (*p & 1) block(srw_s, p, -1);
    *p += 2;
}
W(void, ReleaseSRWLockShared, (u64 * p)) {
    if (*p >= 2) *p -= 2;
}
W(u8, TryAcquireSRWLockShared, (u64 * p)) {
    if (*p & 1) return 0;
    *p += 2;
    return 1;
}
struct cv_as {
    volatile u64 *c;
    u64 was;
};
static bool cv_ok(void *p) {
    cv_as *a = (cv_as *)p;
    return *a->c != a->was;
}
W(void, WakeAllConditionVariable, (u64 * c)) {
    ++*c;
}
W(i32, SleepConditionVariableSRW, (u64 * c, u64 *l, u32 ms, u32 fl)) {
    if (fl & 1)
        w_ReleaseSRWLockShared(l);
    else
        *l = 0;
    cv_as a = {c, *c};
    const bool r = block(cv_ok, &a, ms == ~0u ? -1 : (i64)ms * 1000);
    if (fl & 1)
        w_AcquireSRWLockShared(l);
    else
        w_AcquireSRWLockExclusive(l);
    if (!r) last_error = 1460;
    return r;
}
W(i32, SleepConditionVariableCS, (u64 * c, crit *l, u32 ms)) {
    const i32 n = l->rec;
    l->rec = 0;
    l->owner = 0;
    cv_as a = {c, *c};
    const bool r = block(cv_ok, &a, ms == ~0u ? -1 : (i64)ms * 1000);
    w_EnterCriticalSection(l);
    l->rec = n;
    if (!r) last_error = 1460;
    return r;
}
struct addr_as {
    const volatile u8 *a;
    const void *b;
    size_t n;
};
static bool addr_ok(void *p) {
    addr_as *a = (addr_as *)p;
    return memcmp((const void *)a->a, a->b, a->n) != 0;
}
W(i32, WaitOnAddress, (const volatile void *p, const void *cmp, size_t n, u32 ms)) {
    addr_as a = {(const volatile u8 *)p, cmp, n};
    if (block(addr_ok, &a, ms == ~0u ? -1 : (i64)ms * 1000)) return 1;
    last_error = 1460;
    return 0;
}
W(void, WakeByAddressAll, (void *)) {
    breath();
} // a wait looks at the value itself, there is nobody to call
struct once_as {
    u64 *o;
};
static bool once_ok(void *p) {
    return *((once_as *)p)->o != 1;
}
W(i32, InitOnceExecuteOnce, (u64 * o, MS i32 (*f)(void *, void *, void **), void *p, void **c)) {
    once_as a = {o};
    if (*o == 1) block(once_ok, &a, -1);
    if (*o == 0) {
        *o = 1;
        void *v = 0;
        if (!f(o, p, &v)) {
            *o = 0;
            return 0;
        }
        *o = 2 | (u64)v;
    }
    if (c) *c = (void *)(*o & ~3ull);
    return 1;
}
W(i32, InitOnceBeginInitialize, (u64 * o, u32 fl, i32 *pend, void **c)) {
    once_as a = {o};
    if (*o == 1 && !(fl & 1)) block(once_ok, &a, -1);
    if (*o & 2) {
        *pend = 0;
        if (c) *c = (void *)(*o & ~3ull);
        return 1;
    }
    if (fl & 1) {
        last_error = 31;
        return 0;
    }
    *o = 1;
    *pend = 1;
    return 1;
}
W(i32, InitOnceComplete, (u64 * o, u32 fl, void *c)) {
    *o = fl & 4 ? 0 : 2 | (u64)c;
    return 1;
}
W(H, CreateWaitableTimerExW, (void *, const wc *n, u32 f, u32)) {
    return ev_name(n, 0, f & 1, 1, 3);
}
W(H, CreateWaitableTimerW, (void *, i32 m, const wc *n)) {
    return ev_name(n, 0, m != 0, 1, 3);
}
W(i32, SetWaitableTimer, (H h, const i64 *at, i32 every, void *f, void *, i32)) {
    ev *e = evn(h);
    if (!e || e->kind != 3) {
        last_error = 6;
        return 0;
    }
    if (f) once(9, "a clock that calls a function: that call does not come");
    e->due = us() + (*at < 0 ? -*at / 10 : (*at - (ns(0) / 100 + 116444736000000000ll)) / 10);
    if (!e->due) e->due = 1;
    e->every = (i64)every * 1000;
    return 1;
}
W(i32, CancelWaitableTimer, (H h)) {
    ev *e = evn(h);
    if (!e || e->kind != 3) return 0;
    e->due = 0;
    return 1;
}
#undef W
