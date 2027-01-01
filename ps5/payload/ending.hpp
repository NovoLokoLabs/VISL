// Did the game crash or was it closed? The PS5 makes a folder /user/devlog/system/sce_coredumps.0/PPSA..._<time> when a
// game crashes and deletes it a few seconds after the game is gone, so it is looked for while the game stands still and
// for some seconds after its end (the same sign as the phone's crash guard uses).
#pragma once
#include <dirent.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <string>
namespace ending {
enum { NONE = 0, CRASH = 1, BLIND = -1 }; // BLIND: the folder cannot be read
static int
dump(const char *dir, time_t since, std::string &name, const std::string &old = "",
     time_t *at = nullptr) { // old: a crash that was told already; at: when the folder was made, its name says it
    DIR *d = opendir(dir);
    if (!d) return BLIND;
    int r = NONE;
    while (dirent *e = readdir(d)) {
        if (std::string(e->d_name).compare(0, 4, "PPSA") || old == e->d_name) continue;
        struct stat st;
        if (!stat((std::string(dir) + "/" + e->d_name).c_str(), &st) && st.st_mtime >= since) {
            name = e->d_name;
            if (at) {
                const size_t u = name.find('_');
                const long long t = u == name.npos ? 0 : atoll(name.c_str() + u + 1);
                *at = t > st.st_mtime - 600 && t <= st.st_mtime + 5 ? (time_t)t : st.st_mtime;
            }
            r = CRASH;
            break;
        }
    }
    closedir(d);
    return r;
}
struct words {
    std::string log, page, note;
}; // page, note: empty = say nothing
// When GTA VI does not answer while it is closed from the PS5's menu, the PS5 waits 40 s, ends it and makes the same
// folder (0xa0024301, CE-108255-1). The scripts stand still from the start of that wait: 42 s before the folder on
// 2026-12-31 02:44, 0 s in a real crash (03:40 the same day).
enum { LATE = 30 };
// mod: the one that was inside its own code while the game stood still, empty = none was; still: seconds the scripts
// stood still before the folder was made (-1 not known); on: how many mods were on
static words tell(int how, const std::string &name, const std::string &mod, int still = -1, int on = 0) {
    const std::string who = mod == "lib" ? "VISL" : mod, sec = std::to_string(still); // lib: VISL's own scripts
    if (how == CRASH && still >= LATE && !mod.empty())
        return {"GTA VI stood still for " + sec + " s while " + who + " was running, then the PS5 ended it (" + name +
                    ")",
                "GTA VI stood still while " + who + " was running, and the PS5 ended it. That mod may be the reason.",
                "🐊 Game stood still while " + who + " was at work"};
    if (how == CRASH && still >= LATE)
        return {"GTA VI did not close in time (" + name + "): it stood still for " + sec + " s, then the PS5 ended it",
                "", "🐊 Game did not close in time, the PS5 ended it"};
    if (how == CRASH && !mod.empty())
        return {"GTA VI crashed (" + name + ") while " + who + " was running",
                "GTA VI crashed while " + who +
                    " was running. That mod may be the reason, or it was just the one at work at that moment.",
                "🐊 Game crashed while " + who + " was at work"};
    if (how == CRASH) {
        const std::string n =
            on == 1 ? "1 mod was on" : (on ? std::to_string(on) : std::string("No")) + " mods were on";
        return {"GTA VI crashed (" + name + "). " + n + ", the cause is not known",
                "GTA VI crashed. " + n + ", the cause is not known.",
                "🐊 Game crashed. " + n + ", the cause is not known."};
    }
    if (how == BLIND && !mod.empty())
        return {"GTA VI ended while " + mod + " was running; crash or not cannot be seen",
                "GTA VI ended while " + mod + " was running. VISL could not see if it was a crash.", ""};
    if (how == BLIND) return {"GTA VI is closed (crash or not cannot be seen)", "", ""};
    return {"GTA VI is closed", "", ""};
}
} // namespace ending
