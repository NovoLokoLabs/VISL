// C++ errors (exceptions) of an .asi, the Windows x64 way: tables in the file say how to undo each function. After
// Microsoft's public description of the unwind data and the C++ tables. Only the mod's own functions are walked. An
// error nobody in the mod catches ends the mod, not the game. Faults of the processor (a wrong address) are not passed
// on, only errors that are thrown.
struct fnrow {
    u32 a, b, info;
};
struct ctx {
    u64 home[6];
    u32 flags, mxcsr;
    u16 seg[6];
    u32 eflags;
    u64 dr[6];
    u64 r[16];
    u64 rip;
    u8 fl[0xA0];
    alignas(16) u8 xmm[16][16];
    u8 rest[0x4D0 - 0x1A0 - 256];
}; // r: rax rcx rdx rbx rsp rbp rsi rdi r8 ..
static_assert(offsetof(ctx, r) == 0x78 && offsetof(ctx, rip) == 0xF8 && sizeof(ctx) == 0x4D0, "");
static_assert(offsetof(ctx, xmm) == 0x1A0, "");
struct xrec {
    u32 code, flags;
    xrec *more;
    u64 at;
    u32 n, pad;
    u64 info[15];
};
struct disp {
    u64 pc, base;
    const fnrow *fn;
    u64 frame, target;
    ctx *c;
    void *handler;
    const void *data;
    void *hist;
    u32 scope, fill;
};
typedef MS i32 (*handler_t)(xrec *, u64, ctx *, disp *);
struct xnode {
    xnode *up;
    ctx c;
    u64 sp;
    i32 state;
    xrec *held;
    void (*drop)(xnode *);
}; // the place where a catch part was started from: seen from inside it, the next one out is c
extern "C" {
__attribute__((visibility("hidden"))) void seh_go(const ctx *);
__attribute__((visibility("hidden"))) u64 seh_call(u64 fn, u64 a, u64 b, u64 *sp);
__attribute__((visibility("hidden"))) extern const char seh_back[];
MS void w_RtlCaptureContext(ctx *);
MS void w_RaiseException();
MS void w_RtlUnwindEx();
MS void w_RtlUnwind();
MS void w__CxxThrowException();
MS u64 w_setjmp(u64 *, u64);
MS void w_longjmp(u64 *, i32);
}
#define SAVE_REGS(at)                                                                                                  \
    "mov %rbx," #at "+0x90(%rsp)\nmov %rbp," #at "+0xA0(%rsp)\nmov %rsi," #at "+0xA8(%rsp)\nmov %rdi," #at             \
    "+0xB0(%rsp)\nmov %r12," #at "+0xD8(%rsp)\nmov %r13," #at "+0xE0(%rsp)\nmov %r14," #at                             \
    "+0xE8(%rsp)\nmov %r15," #at "+0xF0(%rsp)\n"                                                                       \
    "movaps %xmm6," #at "+0x200(%rsp)\nmovaps %xmm7," #at "+0x210(%rsp)\nmovaps %xmm8," #at                            \
    "+0x220(%rsp)\nmovaps %xmm9," #at "+0x230(%rsp)\nmovaps %xmm10," #at "+0x240(%rsp)\nmovaps %xmm11," #at            \
    "+0x250(%rsp)\nmovaps %xmm12," #at "+0x260(%rsp)\nmovaps %xmm13," #at "+0x270(%rsp)\nmovaps %xmm14," #at           \
    "+0x280(%rsp)\nmovaps %xmm15," #at "+0x290(%rsp)\nstmxcsr " #at "+0x34(%rsp)\nmovl $0x10000B," #at "+0x30(%rsp)\n"
#define THUNK(n, to)                                                                                                   \
    ".globl " #n "\n.hidden " #n "\n" #n ":\nsub $0x508,%rsp\n" SAVE_REGS(                                             \
        0x30) "lea 0x510(%rsp),%r10\nmov %r10,0x30+0x98(%rsp)\nmov 0x508(%rsp),%r10\nmov %r10,0x30+0xF8(%rsp)\nlea "   \
              "0x30(%rsp),%r10\nmov %r10,0x20(%rsp)\ncall " #to "\nadd $0x508,%rsp\nret\n"
__asm__(".text\n" THUNK(w_RaiseException, raise_c) THUNK(w_RtlUnwindEx, unwind_c) THUNK(w_RtlUnwind, unwind4_c) THUNK(
    w__CxxThrowException,
    throw_c) ".globl w_RtlCaptureContext\n.hidden w_RtlCaptureContext\nw_RtlCaptureContext:\nmov %rax,0x78(%rcx)\nmov "
             "%rcx,0x80(%rcx)\nmov %rdx,0x88(%rcx)\nmov %rbx,0x90(%rcx)\nlea 8(%rsp),%rax\nmov %rax,0x98(%rcx)\nmov "
             "%rbp,0xA0(%rcx)\nmov %rsi,0xA8(%rcx)\nmov %rdi,0xB0(%rcx)\nmov %r8,0xB8(%rcx)\nmov %r9,0xC0(%rcx)\nmov "
             "%r10,0xC8(%rcx)\nmov %r11,0xD0(%rcx)\nmov %r12,0xD8(%rcx)\nmov %r13,0xE0(%rcx)\nmov %r14,0xE8(%rcx)\nmov "
             "%r15,0xF0(%rcx)\nmov (%rsp),%rax\nmov %rax,0xF8(%rcx)\n"
             "movups %xmm6,0x200(%rcx)\nmovups %xmm7,0x210(%rcx)\nmovups %xmm8,0x220(%rcx)\nmovups "
             "%xmm9,0x230(%rcx)\nmovups %xmm10,0x240(%rcx)\nmovups %xmm11,0x250(%rcx)\nmovups "
             "%xmm12,0x260(%rcx)\nmovups %xmm13,0x270(%rcx)\nmovups %xmm14,0x280(%rcx)\nmovups "
             "%xmm15,0x290(%rcx)\nstmxcsr 0x34(%rcx)\nmovl $0x10000B,0x30(%rcx)\nmov 0x78(%rcx),%rax\nret\n"
             ".globl seh_go\n.hidden seh_go\nseh_go:\nmov %rdi,%rcx\nldmxcsr 0x34(%rcx)\nmovups "
             "0x200(%rcx),%xmm6\nmovups 0x210(%rcx),%xmm7\nmovups 0x220(%rcx),%xmm8\nmovups 0x230(%rcx),%xmm9\nmovups "
             "0x240(%rcx),%xmm10\nmovups 0x250(%rcx),%xmm11\nmovups 0x260(%rcx),%xmm12\nmovups "
             "0x270(%rcx),%xmm13\nmovups 0x280(%rcx),%xmm14\nmovups 0x290(%rcx),%xmm15\n"
             "mov 0x98(%rcx),%rsp\npush 0xF8(%rcx)\nmov 0x78(%rcx),%rax\nmov 0x88(%rcx),%rdx\nmov 0x90(%rcx),%rbx\nmov "
             "0xA0(%rcx),%rbp\nmov 0xA8(%rcx),%rsi\nmov 0xB0(%rcx),%rdi\nmov 0xB8(%rcx),%r8\nmov 0xC0(%rcx),%r9\nmov "
             "0xC8(%rcx),%r10\nmov 0xD0(%rcx),%r11\nmov 0xD8(%rcx),%r12\nmov 0xE0(%rcx),%r13\nmov 0xE8(%rcx),%r14\nmov "
             "0xF0(%rcx),%r15\nmov 0x80(%rcx),%rcx\nret\n"
             ".globl seh_call\n.hidden seh_call\n.globl seh_back\n.hidden seh_back\nseh_call:\npush %rbp\nmov "
             "%rsp,%rbp\npush %rbx\npush %r12\npush %r13\npush %r14\npush %r15\nsub $0x28,%rsp\nmov %rdi,%rax\nmov "
             "%rdx,%r8\nmov %rsi,%rdx\nmov %r8,%r9\nmov %rsp,(%rcx)\nmov %rsi,%rcx\nmov %r9,%rdx\ncall "
             "*%rax\nseh_back:\nadd $0x28,%rsp\npop %r15\npop %r14\npop %r13\npop %r12\npop %rbx\npop %rbp\nret\n"
             // jmp_buf: frame rbx rsp rbp rsi rdi r12 r13 r14 r15 rip mxcsr, xmm6-15 from 0x60
             ".globl w_setjmp\n.hidden w_setjmp\nw_setjmp:\nmov %rdx,(%rcx)\nmov %rbx,8(%rcx)\nlea 8(%rsp),%rax\nmov "
             "%rax,16(%rcx)\nmov %rbp,24(%rcx)\nmov %rsi,32(%rcx)\nmov %rdi,40(%rcx)\nmov %r12,48(%rcx)\nmov "
             "%r13,56(%rcx)\nmov %r14,64(%rcx)\nmov %r15,72(%rcx)\nmov (%rsp),%rax\nmov %rax,80(%rcx)\nstmxcsr "
             "88(%rcx)\nmovups %xmm6,0x60(%rcx)\nmovups %xmm7,0x70(%rcx)\nmovups %xmm8,0x80(%rcx)\nmovups "
             "%xmm9,0x90(%rcx)\nmovups %xmm10,0xA0(%rcx)\nmovups %xmm11,0xB0(%rcx)\nmovups %xmm12,0xC0(%rcx)\nmovups "
             "%xmm13,0xD0(%rcx)\nmovups %xmm14,0xE0(%rcx)\nmovups %xmm15,0xF0(%rcx)\nxor %eax,%eax\nret\n"
             ".globl w_longjmp\n.hidden w_longjmp\nw_longjmp:\nmov %edx,%eax\ntest %eax,%eax\njnz 1f\ninc "
             "%eax\n1:\nmov 8(%rcx),%rbx\nmov 16(%rcx),%rsp\nmov 24(%rcx),%rbp\nmov 32(%rcx),%rsi\nmov "
             "40(%rcx),%rdi\nmov 48(%rcx),%r12\nmov 56(%rcx),%r13\nmov 64(%rcx),%r14\nmov 72(%rcx),%r15\nldmxcsr "
             "88(%rcx)\nmovups 0x60(%rcx),%xmm6\nmovups 0x70(%rcx),%xmm7\nmovups 0x80(%rcx),%xmm8\nmovups "
             "0x90(%rcx),%xmm9\nmovups 0xA0(%rcx),%xmm10\nmovups 0xB0(%rcx),%xmm11\nmovups 0xC0(%rcx),%xmm12\nmovups "
             "0xD0(%rcx),%xmm13\nmovups 0xE0(%rcx),%xmm14\nmovups 0xF0(%rcx),%xmm15\njmp *80(%rcx)\n");
enum { XF_NONCONT = 1, XF_UNWIND = 2, XF_EXIT = 4, XF_TARGET = 0x20 };
static bool in_mod(u64 p) {
    return now && p >= now->image && p < now->image + now->size;
}
static const fnrow *find_fn(u64 pc) {
    if (!in_mod(pc) || !now->pdata) return 0;
    const fnrow *t = (const fnrow *)(now->image + now->pdata);
    u32 lo = 0, hi = now->n_pdata / 12;
    const u32 r = (u32)(pc - now->image);
    while (lo < hi) {
        const u32 m = (lo + hi) / 2;
        if (r < t[m].a)
            hi = m;
        else if (r >= t[m].b)
            lo = m + 1;
        else {
            const fnrow *f = &t[m];
            if (f->info & 1) f = (const fnrow *)(now->image + (f->info & ~1u));
            return f;
        }
    }
    return 0;
}
extern "C" MS const fnrow *w_RtlLookupFunctionEntry(u64 pc, u64 *base, void *) {
    const fnrow *f = find_fn(pc);
    if (f || in_mod(pc)) *base = now->image;
    return f;
}
static bool stack_ok(u64 p) {
    return p > 0x10000 && !(p & 7) && (i64)p > 0;
}
static handler_t undo(u32 want, u64 base, u64 pc, const fnrow *f, ctx &c, const void **data,
                      u64 &frame) { // one function back; its own handler, if it has one of the wanted kind
    const u8 *u = (const u8 *)(base + f->info);
    const u32 off = (u32)(pc - base - f->a);
    const u8 *const first = u;
    bool mach = false;
    const u32 reg = u[3] & 15;
    frame = !reg ? c.r[4] : c.r[reg] - (u64)(u[3] >> 4) * 16;
    if (reg && off < u[1] && !(u[0] >> 3 & 4)) {
        bool set = false;
        for (u32 i = 0; i < u[2];) {
            const u8 *q = u + 4 + 2 * i;
            const u32 op = q[1] & 15, in = q[1] >> 4;
            if (op == 3 && q[0] <= off) set = true;
            i += op == 1 ? 2 + in : op == 4 || op == 8 ? 2 : op == 5 || op == 9 ? 3 : 1;
        }
        if (!set) frame = c.r[4];
    }
    for (bool chain = false;; chain = true) {
        const u8 *q = u + 4;
        const u64 fr = u[3] & 15 ? c.r[u[3] & 15] - (u64)(u[3] >> 4) * 16 : c.r[4];
        for (u32 i = 0; i < u[2];) {
            const u8 *k = q + 2 * i;
            const u32 op = k[1] & 15, in = k[1] >> 4;
            u16 a, b;
            memcpy(&a, k + 2, 2);
            memcpy(&b, k + 4, 2);
            const bool go = chain || k[0] <= off;
            switch (op) {
            case 0:
                if (go) {
                    c.r[in] = *(u64 *)c.r[4];
                    c.r[4] += 8;
                }
                i++;
                break;
            case 1:
                if (go) c.r[4] += in ? a | (u32)b << 16 : a * 8u;
                i += 2 + (in != 0);
                break;
            case 2:
                if (go) c.r[4] += in * 8 + 8;
                i++;
                break;
            case 3:
                if (go) c.r[4] = c.r[u[3] & 15] - (u64)(u[3] >> 4) * 16;
                i++;
                break;
            case 4:
                if (go) c.r[in] = *(u64 *)(fr + a * 8u);
                i += 2;
                break;
            case 5:
                if (go) c.r[in] = *(u64 *)(fr + (a | (u32)b << 16));
                i += 3;
                break;
            case 8:
                if (go) memcpy((u8 *)&c + 0x1A0 + 16 * in, (void *)(fr + a * 16u), 16);
                i += 2;
                break;
            case 9:
                if (go) memcpy((u8 *)&c + 0x1A0 + 16 * in, (void *)(fr + (a | (u32)b << 16)), 16);
                i += 3;
                break;
            case 10:
                if (go) {
                    const u64 s = c.r[4] + (in ? 8 : 0);
                    c.rip = *(u64 *)s;
                    c.r[4] = *(u64 *)(s + 24);
                    mach = true;
                }
                i++;
                break;
            default:
                i++;
            }
        }
        if (!(u[0] >> 3 & 4)) break;
        const fnrow *n = (const fnrow *)(q + 2 * ((u[2] + 1) & ~1u));
        u = (const u8 *)(base + n->info);
    }
    if (!mach) {
        if (!stack_ok(c.r[4])) end("it threw an error and its stack is damaged");
        c.rip = *(u64 *)c.r[4];
        c.r[4] += 8;
    }
    const u8 *h = first;
    while (h[0] >> 3 & 4) h = (const u8 *)(base + ((const fnrow *)(h + 4 + 2 * ((h[2] + 1) & ~1u)))->info);
    if (!((h[0] >> 3) & want) || (h == first && off < h[1])) return 0;
    const u8 *e = h + 4 + 2 * ((h[2] + 1) & ~1u);
    if (data) *data = e + 4;
    return (handler_t)(base + *(const u32 *)e);
}
extern "C" MS handler_t w_RtlVirtualUnwind(u32 want, u64 base, u64 pc, const fnrow *f, ctx *c, const void **data,
                                           u64 *frame, void *) {
    u64 fr = 0;
    const handler_t h = undo(want, base, pc, f, *c, data, fr);
    if (frame) *frame = fr;
    return h;
}
[[noreturn]] static void not_caught(const xrec *r) {
    text t;
    t << "it threw an error nobody in it catches";
    if (r->code == 0xE06D7363 && r->n >= 4 && r->info[2] && in_mod(r->info[2])) {
        const u32 *ti = (const u32 *)r->info[2];
        const u32 *ca = (const u32 *)(r->info[3] + ti[3]);
        if (in_mod((u64)ca) && *ca) {
            const char *n = (const char *)(r->info[3] + ((const u32 *)(r->info[3] + ca[1]))[1] + 16);
            if (in_mod((u64)n)) t << " (" << n << ")";
        }
    } else if (r->code != 0xE06D7363 && r->code != 0x20474343)
        t.hex(r->code);
    else if (r->code == 0x20474343)
        t << " (C++ exception)";
    end(t);
}
// While a function of the mod is asked what to do with an error, our own functions lie on the stack between it and the
// place of the error: a way back asked for from in there starts at c.
struct walk {
    const ctx *c;
    walk *up;
};
static walk *&walks() {
    return *(walk **)&walking;
}
[[noreturn]] static void go_to(const ctx &c) {
    while (walking && (u64)walking < c.r[4]) walking = walks()->up;
    seh_go(&c);
    __builtin_unreachable();
}
static bool
step(ctx &c, ctx &at, xnode *&n, i32 &state, disp &d, u32 want,
     handler_t &h) { // true: d is filled for the function c stood in, c is now its caller; false: end of the mod's code
    state = -2;
    while (c.rip == (u64)seh_back) {
        if (!n) return false;
        if (c.r[4] != n->sp) return false;
        c = n->c;
        state = n->state;
        n = n->up;
    }
    at = c;
    if (!in_mod(c.rip)) return false;
    d.pc = c.rip;
    d.base = now->image;
    d.fn = find_fn(c.rip);
    h = 0;
    d.data = 0;
    if (!d.fn) {
        d.frame = c.r[4];
        if (!stack_ok(c.r[4])) return false;
        c.rip = *(u64 *)c.r[4];
        c.r[4] += 8;
        return true;
    }
    h = undo(want, d.base, c.rip, d.fn, c, &d.data, d.frame);
    d.handler = (void *)h;
    d.scope = state == -2 ? 0 : (u32)state + 0x40000000;
    return true;
}
static struct {
    asi_desc *d;
    void *fn;
} first_to[16];
static struct {
    asi_desc *d;
    void *fn;
} last_to[16];
extern "C" MS void *w_AddVectoredExceptionHandler(u32, void *f) {
    for (auto &v : first_to)
        if (!v.d) {
            v = {now, f};
            return &v;
        }
    return 0;
}
extern "C" MS u32 w_RemoveVectoredExceptionHandler(void *h) {
    for (auto &v : first_to)
        if (&v == h && v.d == now) {
            v.d = 0;
            return 1;
        }
    return 0;
}
extern "C" MS void *w_SetUnhandledExceptionFilter(void *f) {
    for (auto &v : last_to)
        if (v.d == now) {
            void *was = v.fn;
            v.fn = f;
            if (!f) v.d = 0;
            return was;
        }
    for (auto &v : last_to)
        if (f && !v.d) {
            v = {now, f};
            break;
        }
    return 0;
}
static bool tell(void *list_, xrec *r, ctx *c) {
    auto *l = (__typeof__(&first_to[0]))list_;
    void *q[2] = {r, c};
    for (u32 i = 0; i < 16; i++)
        if (l[i].d == now && ((MS i32 (*)(void **))l[i].fn)(q) == -1) return true;
    return false;
}
static void tell_gone(asi_desc *d) {
    for (auto &v : first_to)
        if (v.d == d) v.d = 0;
    for (auto &v : last_to)
        if (v.d == d) v.d = 0;
}
static void raise(xrec *r, const ctx *from) {
    ctx c = *from, first = *from;
    {
        ctx t = first;
        if (tell(first_to, r, &t)) {
            if (r->flags & XF_NONCONT) end("it threw an error and wanted to go on after it");
            return;
        }
    }
    walk w = {&first, walks()};
    walking = &w;
    xnode *n = cons;
    i32 st;
    disp d;
    memset(&d, 0, sizeof d);
    handler_t h;
    u32 k = 0;
    for (ctx at;;) {
        if (!step(c, at, n, st, d, 1, h) || ++k > 5000) {
            static bool in;
            if (!in) {
                in = true;
                ctx t = first;
                tell(last_to, r, &t);
                in = false;
            }
            not_caught(r);
        }
        if (!h) continue;
        d.c = &c;
        d.hist = &at;
        const i32 a = h(r, d.frame, &first, &d);
        if (a == 0) {
            if (r->flags & XF_NONCONT) end("it threw an error and wanted to go on after it");
            walking = w.up;
            return;
        }
    }
}
extern "C" __attribute__((visibility("hidden"), used)) MS void raise_c(u32 code, u32 flags, u32 n, const u64 *a,
                                                                       ctx *c) {
    if (code == 0x406D1388 || code == 0x40010006) return;
    xrec r;
    memset(&r, 0, sizeof r);
    r.code = code;
    r.flags = flags & 1;
    r.at = c->rip;
    r.n = n > 15 ? 15 : n;
    for (u32 i = 0; a && i < r.n; i++) r.info[i] = a[i];
    raise(&r, c);
}
static void go_catch(ctx &c, xrec *r);
static void unwind(u64 target, u64 ip, xrec *r, u64 ret, const ctx *from) {
    ctx c = walking && walks()->c ? *walks()->c : *from;
    ctx at;
    walk w = {&at, walks()};
    walking = &w;
    i32 st;
    disp d;
    memset(&d, 0, sizeof d);
    d.target = ip;
    handler_t h;
    xrec own;
    if (!r) {
        memset(&own, 0, sizeof own);
        own.code = 0xC0000027;
        r = &own;
    }
    r->flags = (r->flags & ~(u32)XF_TARGET) | XF_UNWIND | (target ? 0 : XF_EXIT);
    for (u32 k = 0;; k++) {
        xnode *n = cons;
        if (k > 5000 || !step(c, at, n, st, d, 2, h)) end("it threw an error and lost its way back");
        while (cons != n) {
            xnode *x = cons;
            cons = x->up;
            if (x->drop) x->drop(x);
        }
        const bool here = d.frame == target;
        if (here) r->flags |= XF_TARGET;
        if (h) {
            d.c = &at;
            h(r, d.frame, &at, &d);
        }
        if (here) {
            ctx to = at;
            if (r->code == 0x80000029 && r->n) go_catch(to, r);
            to.r[0] = ret;
            to.rip = ip;
            go_to(to);
        }
        if (target && d.frame > target && !cons) end("it threw an error and went past the place that catches it");
    }
}
extern "C" __attribute__((visibility("hidden"), used)) MS void unwind_c(u64 frame, u64 ip, xrec *r, u64 ret, ctx *c) {
    unwind(frame, ip, r, ret, c);
}
extern "C" __attribute__((visibility("hidden"), used)) MS void unwind4_c(u64 frame, u64 ip, xrec *r, u64 ret, ctx *c) {
    unwind(frame, ip, r, ret, c);
}
// a catch part runs on top of the old stack; when it is done, the program goes on where it says
static void go_catch(ctx &to, xrec *r) {
    xnode n;
    memset(&n, 0, sizeof n);
    n.up = cons;
    n.c = to;
    n.state = -2;
    cons = &n;
    walk w = {0, walks()};
    walking = &w;
    const u64 ip = seh_call(r->info[0], (u64)r, 0, &n.sp);
    cons = n.up;
    to.rip = ip;
    go_to(to);
}
extern "C" MS void w_RtlRestoreContext(ctx *c, xrec *r) {
    ctx to = *c;
    if (r && r->code == 0x80000029 && r->n) go_catch(to, r);
    go_to(to);
}
// ---- the C++ library's side, for mods that take it from VCRUNTIME140.dll
struct cxx_info {
    u32 magic;
    i32 states;
    u32 undo, n_try, tries, n_ip, ips;
    i32 help;
    u32 es, eh;
};
struct cxx_undo {
    i32 to;
    u32 fn;
};
struct cxx_try {
    i32 lo, hi, last;
    i32 n;
    u32 catches;
};
struct cxx_catch {
    u32 adj, type;
    i32 obj;
    u32 fn, frame;
};
struct cxx_ip {
    u32 ip;
    i32 state;
};
struct cxx_type {
    u32 flags, type;
    i32 md, pd, vd;
    i32 size;
    u32 copy;
};
#define AT(T, o) ((const T *)(base + (o)))
struct cxx_now {
    const cxx_info *f;
    u64 frame;
    i32 state, floor;
}; // floor: how far this function's own part goes (the start of a catch part)
static cxx_now cxx_where(const disp *d, u64 base, u64 frame) {
    cxx_now w = {AT(cxx_info, *(const u32 *)d->data), frame, -1, -1};
    const u32 pc = (u32)(d->pc - base);
    const cxx_ip *ip = AT(cxx_ip, w.f->ips);
    for (u32 i = 0; i < w.f->n_ip && ip[i].ip <= pc; i++) w.state = ip[i].state;
    if (d->scope >= 0x40000000 - 2) w.state = (i32)(d->scope - 0x40000000);
    const cxx_try *t = AT(cxx_try, w.f->tries);
    for (u32 i = 0; i < w.f->n_try; i++) {
        const cxx_catch *c = AT(cxx_catch, t[i].catches);
        for (i32 k = 0; k < t[i].n; k++)
            if (c[k].fn == d->fn->a) {
                w.frame = *(u64 *)(frame + c[k].frame);
                w.floor = t[i].hi + 1;
            }
    }
    return w;
}
static void cxx_undo_to(const cxx_now &w, u64 base, i32 stop) {
    const cxx_undo *u = AT(cxx_undo, w.f->undo);
    for (i32 s = w.state, k = 0; s > stop && s >= 0 && s < w.f->states && k < 100000; k++) {
        const u32 fn = u[s].fn;
        s = u[s].to;
        if (fn) {
            u64 sp;
            seh_call(base + fn, 0, w.frame, &sp);
        }
    }
}
static bool name_same(u64 a, u64 b) {
    const char *x = (const char *)a + 16, *y = (const char *)b + 16;
    while (*x && *x == *y) x++, y++;
    return *x == *y;
}
struct cxx_job {
    const cxx_catch *c;
    const cxx_type *t;
    cxx_now w;
    i32 lo, hi;
    xrec r;
    u64 base;
};
static const cxx_type *fits(const cxx_catch &c, const xrec *r, u64 base) {
    if (!c.type || !*(const char *)(base + c.type + 16)) return (const cxx_type *)1;
    if (r->code != 0xE06D7363 || c.adj & 0x40) return c.adj & 0x40 ? (const cxx_type *)1 : 0;
    const u64 tb = r->info[3];
    const u32 *ti = (const u32 *)r->info[2], *ca = (const u32 *)(tb + ti[3]);
    for (u32 i = 0; i < *ca; i++) {
        const cxx_type *t = (const cxx_type *)(tb + ca[1 + i]);
        if (base + c.type != tb + t->type && !name_same(base + c.type, tb + t->type)) continue;
        if (t->flags & 2 && !(c.adj & 8)) continue;
        if (ti[0] & 1 && !(c.adj & 1)) continue;
        if (ti[0] & 2 && !(c.adj & 2)) continue;
        return t;
    }
    return 0;
}
static u64 shift(u64 o, const cxx_type *t) {
    u64 r = o + t->md;
    if (t->pd >= 0) {
        r += t->pd;
        r += *(i32 *)(*(u64 *)(o + t->pd) + t->vd);
    }
    return r;
}
static void drop_exc(xrec *r) {
    if (r->code != 0xE06D7363 || !r->info[2]) return;
    const u32 fn = ((const u32 *)r->info[2])[1];
    if (fn) {
        u64 sp;
        seh_call(r->info[3] + fn, r->info[1], 0, &sp);
    }
    r->info[2] = 0;
}
static void leave_catch(xnode *x) {
    xrec *h = x->held;
    cur_exc = x->up ? x->up->held : 0;
    if (h && !(flying && ((xrec *)flying)->info[1] == h->info[1])) drop_exc(h);
}
static void do_catch(ctx &to, cxx_job &j) {
    const u64 base = j.base;
    xnode n;
    memset(&n, 0, sizeof n);
    n.up = cons;
    n.c = to;
    n.state = j.hi + 1;
    xrec held = j.r;
    n.held = &held;
    n.drop = leave_catch;
    if (j.c->obj && (u64)j.t > 1) {
        const u64 o = held.info[1], tb = held.info[3];
        u64 *at = (u64 *)(j.w.frame + j.c->obj);
        if (j.c->adj & 8)
            *at = shift(o, j.t);
        else if (j.t->flags & 1) {
            memcpy(at, (void *)o, j.t->size);
            if (j.t->size == 8 && *at) *at = shift(*at, j.t);
        } else {
            const u64 s = shift(o, j.t);
            u64 sp;
            if (!j.t->copy)
                memcpy(at, (void *)s, j.t->size);
            else if (j.t->flags & 4)
                ((MS void (*)(void *, u64, i32))(tb + j.t->copy))(at, s, 1);
            else
                seh_call(tb + j.t->copy, (u64)at, s, &sp);
        }
    }
    cons = &n;
    cur_exc = &held;
    flying = 0;
    walk w = {0, walks()};
    walking = &w;
    const u64 ip = seh_call(base + j.c->fn, 0, j.w.frame, &n.sp);
    cons = n.up;
    cur_exc = cons ? cons->held : 0;
    drop_exc(&held);
    to.rip = ip;
    go_to(to);
}
static void seh_walk(u64 target, xrec *r);
extern "C" MS i32 w___CxxFrameHandler3(xrec *r, u64 frame, ctx *, disp *d) {
    const u64 base = d->base;
    const cxx_now w = cxx_where(d, base, frame);
    if (w.f->magic < 0x19930520 || w.f->magic > 0x19930522)
        end("its C++ error tables are of a kind VISL does not know");
    if (r->flags & XF_UNWIND) {
        if (r->flags & XF_TARGET && r->code == 0x80000029) return 1;
        cxx_undo_to(w, base, w.floor);
        return 1;
    }
    xrec *const cur = (xrec *)cur_exc;
    xrec q = *r;
    const bool cxx = r->code == 0xE06D7363;
    if (cxx && !r->info[2]) {
        if (!cur) end("it threw nothing on (throw; without an error)");
        q = *cur;
    }
    const cxx_try *t = AT(cxx_try, w.f->tries);
    for (u32 i = 0; i < w.f->n_try; i++)
        if (w.state >= t[i].lo && w.state <= t[i].hi) {
            const cxx_catch *c = AT(cxx_catch, t[i].catches);
            if ((!cxx && w.f->eh & 1) || (w.floor >= 0 && t[i].lo <= w.floor)) continue;
            for (i32 k = 0; k < t[i].n; k++)
                if (const cxx_type *m =
                        fits(c[k], &q, base)) { // everything between here and there is undone, then the catch part runs
                    cxx_job j = {&c[k], m, w, t[i].lo, t[i].hi, q, base};
                    flying = &j.r;
                    ctx at = *(ctx *)d->hist; // d->c: this function as it stood
                    xrec u;
                    memset(&u, 0, sizeof u);
                    u.code = 0x80000029;
                    u.flags = XF_UNWIND;
                    seh_walk(frame, &u);
                    cxx_undo_to(w, base, t[i].lo);
                    do_catch(at, j);
                }
        }
    if (cxx && w.f->eh & 4 && w.floor < 0) end("it threw an error out of a part that promised none (noexcept)");
    return 1;
}
static void seh_walk(u64 target, xrec *r) { // undo every function between the throw and the one that catches
    if (!walking || !walks()->c) end("it threw an error and lost its way back");
    ctx c = *walks()->c;
    i32 st;
    disp d;
    memset(&d, 0, sizeof d);
    handler_t h;
    for (u32 k = 0; k < 5000; k++) {
        ctx at;
        xnode *n = cons;
        if (!step(c, at, n, st, d, 2, h)) break;
        while (cons != n) {
            xnode *x = cons;
            cons = x->up;
            if (x->drop) x->drop(x);
        }
        if (d.frame == target) return;
        if (h) {
            d.c = &at;
            h(r, d.frame, &at, &d);
        }
    }
    end("it threw an error and lost its way back");
}
extern "C" __attribute__((visibility("hidden"), used)) MS void throw_c(u64 obj, u64 ti, u64, u64, ctx *c) {
    xrec r;
    memset(&r, 0, sizeof r);
    r.code = 0xE06D7363;
    r.flags = 1;
    r.at = c->rip;
    r.n = 4;
    r.info[0] = 0x19930520;
    r.info[1] = obj;
    r.info[2] = ti;
    r.info[3] = ti ? now->image : 0;
    raise(&r, c);
}
extern "C" MS i32 w___C_specific_handler(xrec *r, u64 frame, ctx *c, disp *d) {
    const u64 base = d->base;
    struct row {
        u32 a, b, fn, to;
    };
    const u32 *p = (const u32 *)d->data;
    const row *t = (const row *)(p + 1);
    const u32 pc = (u32)(d->pc - base);
    for (u32 i = d->scope < 0x1000 ? d->scope : 0; i < *p; i++) {
        if (pc < t[i].a || pc >= t[i].b) continue;
        if (r->flags & XF_UNWIND) {
            if (t[i].to) {
                if (r->flags & XF_TARGET && d->target == base + t[i].to) break;
                continue;
            }
            d->scope = i + 1;
            ((MS void (*)(i32, u64))(base + t[i].fn))(1, frame);
        } else if (t[i].to) {
            i32 v = 1;
            if (t[i].fn != 1) {
                void *q[2] = {r, c};
                v = ((MS i32 (*)(void *, u64))(base + t[i].fn))(q, frame);
            }
            if (v < 0) return 0;
            if (v > 0) {
                ctx from = *c;
                unwind(frame, base + t[i].to, r, r->code, &from);
            }
        }
    }
    return 1;
}
#undef AT
