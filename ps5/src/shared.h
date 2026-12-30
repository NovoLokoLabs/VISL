/* VISL: what the payload and the in-game core share. The payload writes the image + this header, then the hook. */
#pragma once
#include <stdint.h>
#define VM_RVA 0xF000000u  /* own memory of VISL in the game (another payload has 0xE800000..0xE840000) */
#define VM_SIZE 0x0098000u /* image + state, in the game's small pool (2 MB free on the console, 6 MB is not) */
#define VM_TEX_GAME 0x26u  /* in the small code below: here the game's own reader goes on */
#define VM_TEX_STUB                                                                                                    \
    (VM_RVA + VM_SIZE -                                                                                                \
     0x100) /* small code in front of the game's texture reader, stays when a newer VISL comes: +0x60 our file (1 =    \
               none), +0x68 who reads it, +0x70 who looks at the reads of all other files (0 = nobody) */
/* working memory from the game's main allocator: natives table, mailbox in, mailbox out, sound ring, first piece of the
 * Luau heap */
#define WK_MAIL 0x0030000u
#define VM_MAILSZ 0x0010000u /* bigger things come in parts */
#define WK_OUT 0x0040000u
#define VM_OUTSZ 0x0010000u
#define WK_PCM 0x0050000u
#define PCM_N 8192u       /* frames, s16 stereo, 48 kHz */
#define WK_MDL 0x0058000u /* the list of mod models (struct vm_mdl) */
#define WK_HEAP 0x005C000u
#define WK_SIZE 0x0180000u /* to begin with; the heap grows in pieces of 1 MB when a mod needs more */
#define MORE_N 40u
#define SND_N 64u
#define VOICE_N 32u
#define VM_MAGIC 0x32534956u /* "VIS2" */
#define LOG_SZ 0x4000u
#define VM_IMPORTS(X)                                                                                                  \
    X(sin)                                                                                                             \
    X(cos) X(tan) X(asin) X(acos) X(atan) X(atan2) X(sinh) X(cosh) X(tanh) X(exp) X(log) X(log2) X(log10) X(pow)       \
        X(fmod) X(modf) X(frexp) X(ldexp) X(strtod) X(strtoul) X(strtoull) X(snprintf) X(vsnprintf) X(strftime)        \
            X(gmtime_r) X(localtime_r) X(time) X(clock) X(difftime) X(clock_gettime) X(scePadReadState)                \
                X(sceKernelQueryMemoryProtection) X(sceAudioOutInit) X(sceAudioOutOpen) X(sceAudioOutOutput)           \
                    X(sceAudioOutClose) X(scePthreadCreate) X(scePthreadDetach) X(scePthreadSetprio) X(sceKernelStat)  \
                        X(sceKernelOpen) X(sceKernelPread) X(pipe) X(sceKernelRead) X(sceKernelWrite)                  \
                            X(sceKernelClose) X(sceMouseInit) X(sceMouseOpen) X(sceMouseRead)                          \
                                X(sceUserServiceGetInitialUser)
enum {
    OP_NONE,
    OP_PUT,
    OP_START,
    OP_STOP,
    OP_STOP_ALL,
    OP_PIC,
    OP_MODEL,
    OP_TEX,
    OP_PLUG,
    OP_FILE,
    OP_VFS
}; /* PUT = bytecode of a module or script; PIC = a picture as BC7 blocks; START / STOP by name */
#pragma pack(push, 1)
struct vm_nat {
    uint64_t key;
    uint32_t rva;
}; /* sorted by key; key = native id or fnv1a64(name); top bit of rva = key is a name */
#pragma pack(pop)
enum { SND_PLAY = 1, SND_MOVE, SND_STOP, SND_EARS, SND_FILE, SND_LOOP, SND_TUNE };
struct vm_snd {
    uint32_t op, id;
    float x, y, z, vol, near_, far_;
    uint32_t flat, pad;
    char path[152];
}; /* path: "Mod|sounds/x.wav"; SND_FILE: a plugin asks for a file of its mod, the payload sends it with OP_FILE, name =
      id */
#define MDL_N 160u
#define MDL_MAGIC 0x314C444Du
struct vm_mdl {
    char name[64];
    uint64_t data;
    uint32_t len, got, idx, pad;
}; /* a mod model inside the game: never given back, kept for the next VISL; idx 0: not registered */
typedef char vm_mdl_fits[sizeof(struct vm_mdl) * MDL_N <= WK_HEAP - WK_MDL ? 1 : -1];
/* native plugins (.visl): own memory behind VISL's, first the places for hooks, then the plugins; mapped only when a
 * mod has one */
#define PLUG_RVA 0xF0C0000u
#define PLUG_MAX 0x0140000u
#define PLUG_HEAD 0x4000u
#define PLUG_N 16u
#define SLOT_N 64u
#define VFS_MAGIC 0x31534656u
#define BIG_MAGIC 0x31474942u
#define WIDE_MAGIC 0x45444957u
#define WIDE_MOST (32u << 20)  /* what mods that do not fit near the game's code may take together */
#define PLUG_MAGIC 0x47554C50u /* "PLUG" */
struct vm_slot {
    uint32_t live, rva, n, pad;
    uint64_t to;
    uint8_t was[24];
    uint8_t code[80];
}; /* a hook: live = in the game now, was = the game's own first bytes, code = those moved here + the way back */
typedef char vm_slots_fit[sizeof(struct vm_slot) == 128 && SLOT_N * 128 <= PLUG_HEAD ? 1 : -1];
struct vm_plug_in {
    uint64_t init, shut, start_at;
    uint32_t starts, pad;
};
struct vm_export {
    char name[24];
    void *at;
};
/* the mod speed meter (meter.h): one row for each mod folder, us in a frame */
#define MT_N 32u
struct vm_time {
    uint32_t key, mean, most;
}; /* key: meter_key of the mod's folder, 0 = no mod; mean over the last second, most in one frame of the last 8 to 10
    */
static inline uint32_t
meter_key(const char *s,
          int file) { /* "Mod/x" -> Mod; file: an ending goes too ("x.asi" alone in the mods folder is the mod x) */
    uint32_t n = 0, h = 2166136261u;
    while (s[n] && s[n] != '/') n++;
    if (file && !s[n]) {
        uint32_t e = n;
        while (e && s[e] != '.') e--;
        if (e) n = e;
    }
    for (uint32_t i = 0; i < n; i++) h = (h ^ (uint8_t)s[i]) * 16777619u;
    return h ? h : 1;
}
struct vm_shared {
    uint32_t magic, on; /* on: 1 = tick may run (written last) */
    uint64_t base;      /* eboot base in the game */
    uint64_t heap, heap_sz, nat, mail, work, work_sz;
    uint32_t nat_n, mail_cap;
    int32_t pad_handle;
    uint32_t pad_ok;
    /* mailbox: the payload fills it and raises seq; the core answers with ack */
    volatile uint32_t seq, ack;
    uint32_t op, len, off, total;
    char name[96];
    int32_t result;
    uint32_t pad0;
    /* state for the log */
    volatile uint32_t visits, ticks, busy_skips, faults;
    uint32_t last_us, max_us, heap_used, heap_peak;
    uint64_t stack_lo; /* lowest stack address seen in a tick */
    uint64_t stack_end;
    uint32_t stack_room, pad1; /* start of the stack mapping, bytes free at the first tick */
    char now_mod[48];
    uint32_t now_native, now_pad; /* the script and the game command running right now, empty = none */
    uint64_t pin;
    uint32_t pin_id, pin_fr;
    struct {
        uint64_t thread;
        uint32_t id, visits;
    } seen[32];
    uint64_t grow_fn, grow_self, more[MORE_N];
    uint32_t more_sz[MORE_N], more_n,
        grow_no; /* the game's allocator and the pieces it gave (kept for the next VISL) */
    volatile uint32_t out_seq, out_ack;
    uint32_t out_len, out_pad;
    char out_name[96];
    uint64_t out; /* saved settings on their way to the payload */
    /* sound: the core orders, the payload loads + mixes into the ring, a thread of the core gives the ring to the
     * speakers */
    uint64_t pcm;
    volatile uint32_t snd_w, snd_r, pcm_w, pcm_r, snd_last, snd_ok, snd_run, snd_state;
    int32_t snd_err;
    uint32_t snd_pad;
    volatile uint32_t snd_live[VOICE_N];
    struct vm_snd snd[SND_N];
    uint32_t pic_w, pic_h;
    float pic_su, pic_sv;
    uint32_t pics, sprites; /* OP_PIC: size of the picture on its way in; how many are in, sprites drawn */
    volatile uint32_t pose_want, pose_calls, pose_hits,
        pose_bones; /* want: a script holds a pose, the payload puts the second hook in */
    volatile uint32_t pose_why[4];
    uint64_t pose_st[3];
    volatile uint64_t pose_seen[6];
    uint32_t pose_nb, cloth_want; /* not used because: other mode, no bone table, hook 2 calls, (free); the skeletons a
                                     mod wants; others of the same size that went by */
    volatile uint32_t log_w;
    uint32_t log_pad;
    char log[LOG_SZ]; /* ring, one line per \n */
    __attribute__((aligned(16))) uint64_t imp[64];
    uint32_t mdl_magic, mdl_n;
    uint64_t mdl;
    volatile uint32_t mem_n, mem_us; /* reads from memory that waited for their place first, longest wait */
    volatile uint32_t tex_n, tex_bad, tex_err, tex_us, tex_step, prow_in;
    volatile uint64_t tex_bytes; /* reads of mod textures, failed, last error, longest, bytes */
    volatile struct vm_sk {
        uint64_t st;
        uint32_t first, later, alone, table, got, same;
    } pose_sk[6];
    volatile uint32_t pose_came,
        cloth_n; /* skeletons as big as the player's: calls with mode 0 / 1 / hook 2, with a table, most bones by name,
                    1 same parts 2 same shape; pose bones found again on the skeleton << 16 | wanted */
    volatile uint32_t fin_n, fin_none, fin_table, fin_got, draw_n, draw_same, draw_came,
        draw_last; /* the finished frame of a character: poses put in, no frame there, with the bone table, bones found
                      << 16 | wanted; the frame that is drawn: looked at, is the one we wrote, best turns found in it <<
                      16 | wanted */
    volatile uint32_t spawn_want, spawn_in, spawn_seen[2], spawn_no[2], spawn_new[2], spawn_skip,
        save_want; /* a script wants to say who may appear: the payload puts those hooks in; people / cars seen,
                      blocked, replaced; not asked because VISL was busy */
    volatile uint32_t lim_calls, lim_held, fill_turn,
        fill_place; /* small bones kept near their own place: times, most held at once; empty turns / places of a frame
                       a pose was put into */
    volatile uint32_t cloth_calls, cloth_got, cloth_miss,
        save_in; /* cloth_want: a pose that the clothes shall follow, the payload puts that hook in; cloth_n: poses
                    given to the clothes, cloth_calls: the clothes job ran, bones found << 16 | wanted */
    volatile uint32_t pose_way[4],
        pose_got[2]; /* poses written: own skeleton with table / by name, another skeleton of the same body with table /
                        by name; most bones found by name (own, other) */
    uint32_t big_magic, wide_magic;
    uint64_t big_at, big_key; /* memory of a big mod (payload/big.hpp): BIG_MAGIC = it is there, where, and for which
                                 mod (kept for the next VISL) */
    uint32_t plug_magic, plug_pad;
    uint64_t plug_at; /* native plugins: PLUG_MAGIC = this core knows them; where the hook places are, 0 = none */
    volatile uint32_t hk_seq, hk_ack, hk_drop, hk_op, hk_slot, hk_len;
    volatile int32_t hk_res;
    volatile uint32_t prow_want;
    uint64_t hk_rva, hk_to, hk_back;
    uint8_t hk_want[32]; /* a hook a plugin asks for (1 in, 2 out): the payload does it */
    volatile uint32_t tel_state, tel_w, tel_r, tel_past,
        tel_ev[32][4]; /* apps of mods on the phone (payload/tel.hpp): 1 = the host has them; what the player did there:
                          app, what, row */
    volatile uint32_t text_want, text_in; /* a mod has words for a label the game does not have: the payload puts that
                                             hook in; 1 in, 2 refused */
    uint32_t vfs_magic;
    volatile uint32_t vfs_in, vfs_used, allow;
    uint64_t vfs; /* game files replaced by mods: VFS_MAGIC = this core knows them; in: the game asks us now (it must
                     not lose us then); files used so far; the table; allow: new kinds of changes the user has said yes
                     to (/data/visl/off.txt) */
    volatile uint32_t shop_want,
        shop_in; /* a mod adds to the gun shop's lists: the payload puts the two hooks in; 1 in, 2 refused */
    volatile uint32_t rows_want, rows_in, rows_made,
        psave_want; /* a mod has rows for the Settings menu: the payload puts the hook in; 1 in, 2 refused; rows the
                       game made */
    volatile uint64_t lt_at;
    volatile uint32_t lt_n, lt_want, lt_have,
        lt_h; /* letters for the payload to draw: list of 2 bytes each, how many; asked, done, height of the picture */
    volatile uint32_t radio_want,
        radio_in; /* a mod has a radio station: the payload puts the hook in that keeps it silent; 1 in, 2 refused */
    volatile uint32_t rack_want,
        rack_in; /* a mod wants the shelves of a store: the payload puts four hooks in; 1 in, 2 refused */
    volatile uint32_t glass_want, glass_in; /* a mod keeps the windows of bulletproof cars in a crash: the payload puts
                                               three hooks in; 1 in, 2 refused */
    volatile uint32_t pict_want, pict_in;   /* a mod has pictures the game itself may show (pict.h): the payload changes
                                               three places; 1 in, 2 refused */
    volatile uint32_t bend_want, bend_in, thrown_want,
        thrown_in; /* a mod has rules for how far metal bends / keeps people in bulletproof cars (bend.h): the payload
                      changes one and two places; 1 in, 2 refused */
    volatile uint64_t ga_at[2];
    volatile uint32_t ga_n[2], ga_asks, ga_in, ga_want, ga_have, ga_h, ga_bad, ga_tries,
        psave_in; /* the game's own letters and buttons (gfont.h): the two movies, bytes; a mod asks; 1 = the places are
                     known, 2 not; to draw, drawn, height of the picture (0: none); 1 / 2 = that movie is not the right
                     one */
    volatile uint32_t menu_want,
        menu_in; /* a mod has rows in the pause menu (pause.h): the payload changes two places; 1 in, 2 refused */
    volatile uint32_t mrow_want, mrow_in, mrow_open,
        save_held; /* a mod has rows in the list of the map (mrows.h): the payload changes four places; 1 in, 2 refused;
                      open: our rows are in the list right now */
    volatile uint32_t sell_want,
        sell_in; /* a mod has items of its own (sell.h): the payload changes seven places; 1 in, 2 refused */
    volatile uint32_t swap_want, swap_in, sw_seq,
        sw_ack; /* a mod puts its own pixels in the place of one of the game's textures (repaint.hpp, tex.h): the
                   payload makes the small code at the reader look at them; 1 in, 2 refused */
    uint32_t sw_kind, sw_size, sw_n, sw_pad;
    int64_t sw_res;
    uint64_t sw_key, sw_off, sw_at, sw_first, sw_last;
    char sw_store[96], sw_file[160]; /* one order at a time. asked: 1 a picture for a key, 2 finished bytes for a place;
                                        back: 1 made or why not (below 0), the file with the bytes, where they stand in
                                        the store, how many textures it has, its first and last key */
    volatile uint32_t time_seq, time_frames;
    struct vm_time time[MT_N + 2]; /* the mod speed meter: seq odd = being written, 0 = nothing yet; frames in that
                                      second; row 0 VISL itself, the last one all mods that found no row */
    uint64_t box;
    uint32_t box_cap,
        box_pad; /* a second, bigger letter box for files (OP_FILE with more than VM_MAILSZ); 0 = there is none */
    uint64_t wide_at, wide_sz; /* memory for mods that do not fit near the game's code: WIDE_MAGIC = it is there, where,
                                  how big (kept for the next VISL) */
    /* prow_want (behind hk_res), prow_in (behind tex_step): a mod watches a label on a screen of the phone (prow.h):
     * the payload puts one hook in; 1 in, 2 refused */
    /* save_want, save_in, psave_want, psave_in, save_held (they stand where there was room above, so that this stays 32
       KB): a mod holds the game's saves back / the Save of the pause menu (hold.h): the payload changes two places /
       one; 1 in, 2 refused; held: one still waits, VISL must not go before it is made */
};
