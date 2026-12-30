// Did the game crash or was it closed? The PS5 makes a folder /user/devlog/system/sce_coredumps.0/PPSA..._<time> when a
// game crashes and deletes it a few seconds after the game is gone, so it is looked for while the game stands still and
// for some seconds after its end (the same sign as the phone's crash guard uses).
#pragma once
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <string>
namespace ending {
enum { NONE = 0, CRASH = 1, BLIND = -1 }; // BLIND: the folder cannot be read
static int dump(const char *dir, time_t since, std::string &name,
                const std::string &old = "") { // old: a crash that was told already
    DIR *d = opendir(dir);
    if (!d) return BLIND;
    int r = NONE;
    while (dirent *e = readdir(d)) {
        if (std::string(e->d_name).compare(0, 4, "PPSA") || old == e->d_name) continue;
        struct stat st;
        if (!stat((std::string(dir) + "/" + e->d_name).c_str(), &st) && st.st_mtime >= since) {
            name = e->d_name;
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
// mod: the one that was inside its own code while the game stood still, empty = none was
static words tell(int how, const std::string &name, const std::string &mod) {
    if (how == CRASH && !mod.empty())
        return {"GTA VI crashed (" + name + ") while " + mod + " was running",
                "GTA VI crashed while " + mod +
                    " was running. That mod may be the reason, or it was just the one at work at that moment.",
                "🐊 Game crashed while " + mod + " was at work"};
    if (how == CRASH)
        return {"GTA VI crashed (" + name + "), no mod was at work",
                "GTA VI crashed. No mod was at work at that moment, so the reason is not known.",
                "🐊 Game crashed, no mod was at work"};
    if (how == BLIND && !mod.empty())
        return {"GTA VI ended while " + mod + " was running; crash or not cannot be seen",
                "GTA VI ended while " + mod + " was running. VISL could not see if it was a crash.", ""};
    if (how == BLIND) return {"GTA VI is closed (crash or not cannot be seen)", "", ""};
    return {"GTA VI is closed", "", ""};
}
} // namespace ending
