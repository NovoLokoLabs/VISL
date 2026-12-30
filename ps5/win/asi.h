/* shared by the payload (which lays an .asi out) and win.cpp (which runs it) */
#pragma once
#include <stdint.h>
#define ASI_MAGIC 0x31495341u
struct asi_win {
    uint32_t magic, n;
    uint64_t start, stop, missing, list, door, art, fast;
}; /* list: n times { name, function } */
struct asi_desc {
    uint64_t image, size, entry, init, shut, tls_calls;
    char name[64];
    const void *host;
    void *cbs, *old;
    uint64_t atexit[3];
    uint32_t dead, in, told, pad;
    uint8_t table[384];
    uint64_t own;
    uint32_t n_own, fseq;
    uint64_t files, threads, tls_from;
    uint32_t tls_n, tls_zero, pdata, n_pdata, ticking, hush, waving, load;
    uint64_t win, vh, game;
    uint32_t fonts, n_lib;
    uint64_t lib, art;
    uint32_t n_art, screen;
};
/* load: place of ViceHookOnLoad (a mod for ViceHook.dll) or shvi_plugin_load (one for ScriptHook VI); vh: 1 or 3
 * (ScriptHook VI) from the payload, then what win/vh.h keeps for it */
/* the mod's own files: `own` = n_own times { u32 name length, u32 size, name, bytes } as the payload brought them;
   `files` = list the Windows part keeps. fseq is odd while it changes, rev counts a file's changes (0 = as brought).
   Top bit of size: only the start of a picture or sound came, its first 4 bytes are the real size (asi_file.full):
   enough to know it is there and how big a picture is */
/* `screen`: width | height << 16 of the screen this mod is told about, 0 = 1920 x 1080 */
/* `art`: pictures packed into the mod itself (n_art times asi_art, sorted). Most of their bytes are not in memory
 * (payload/art.hpp): the mod's one function that reads them asks for them first */
struct asi_art {
    uint32_t at, n, file;
};                       /* place in the image, bytes, place in the file on the disk */
#define GAME_ART 0xF000u /* the little code for that, in the pieces of the game */
/* `lib`: files that stayed on the disk (n_lib times { u64 hash of the name, u32 size; size ~0 = a folder }, sorted, no
 * gaps): one that is opened is fetched then */
static inline uint64_t asi_hash(const char *s) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (; *s; s++) {
        const char c = *s == '\\' ? '/' : *s >= 'A' && *s <= 'Z' ? *s + 32 : *s;
        h = (h ^ (uint8_t)c) * 0x100000001b3ull;
    }
    return h;
}
#define ASI_TEB 0x400u /* behind the description: what Windows keeps for the running thread */
#define ASI_FILES 256u
#define ASI_FILE_MAX (512u << 10)
struct asi_file {
    asi_file *next;
    uint64_t data;
    uint32_t n, cap, rev, gone, dir, open;
    char name[160];
    uint32_t full;
};
/* the pieces of the PC game a mod looks at (payload/game.hpp): `page` = places of the 4 KB pieces that are there,
 * sorted. Behind the image GAME_POOL places of 4 KB, 64 KB apart, for the mod's own code */
#define GAME_LIST 0x2000u
#define GAME_DOORS 0x4000u
#define GAME_FREE 0x10000u
#define GAME_PAGES 500u
#define GAME_POOL 32u
#define GAME_ROOM(size) (((size) + 0xffffu) & ~0xffffu) /* Windows gives memory at full 64 KB only */
#define GAME_SAME 64u
struct asi_same {
    uint64_t from;
    uint32_t place, n;
}; /* copied from this game to the piece: every frame, with the top bit of n only at the start */
/* a function of the PC game the mod may hook, and the one of this game that does the same (same arguments): `place`
 * holds the first bytes as the mod knows them, behind them the way to `to`; first = those bytes, slot = where the
 * address of that way goes */
#define GAME_HOOKS 24u
struct asi_hook {
    uint64_t to;
    uint32_t place, slot, flat, arg, want, pad;
    uint8_t first[16];
}; /* flat: this game does it inside the command itself, with so many numbers | arg: only calls whose argument number
      `arg` points to `want` */
/* script: what a mod reads to find the script that runs (as the PC game has it) stands there: +0 a table whose entry
   +0x20 is the function at +0x40, +0x80 the object that has it, +0x200 the thread's two words, +0x400 eight tables of
   strong handles. step: the mod's own function (base of the PC game) that makes the next thing */
#define GAME_TABLES 8u
#define HOOK_PIN 0x101u
#define HOOK_UNPIN 0x102u
struct asi_game {
    uint64_t base;
    uint32_t size, n, used, n_same, n_hook, script, step, pad;
    uint32_t page[GAME_PAGES];
    asi_same same[GAME_SAME];
    asi_hook hook[GAME_HOOKS];
};
