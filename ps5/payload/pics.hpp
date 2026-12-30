// what a mod gets loaded. Pictures: those a script names in full, and all of them when a script puts names together
// ("icons" .. n .. ".png", "%s.png", `icon{n}.png`)
#pragma once
#include <string>
static bool pic_wanted(const std::string &text, const std::string &file) {
    if (text.find(file) != std::string::npos) return true;
    for (size_t p = 0; (p = text.find(".png", p)) != std::string::npos; p += 4) {
        if (!p) return true;
        const char c = text[p - 1];
        if (c == '"' || c == '\'' || c == '}' || c == '`' || c == ']' ||
            (p > 1 && (c == 's' || c == 'd' || c == 'i' || c == 'u') &&
             (text[p - 2] == '%' || (text[p - 2] >= '0' && text[p - 2] <= '9'))))
            return true;
    }
    return false;
}
// the commands that change the world are big: only for mods that name one of them
static bool worldly(const std::string &t,
                    bool kit) { // kit: VISE's drawing libraries only ask gameui for pictures, they do without
    if (!kit && t.find("gameui") != std::string::npos) return true;
    for (size_t a = 0; (a = t.find("VISE::_", a)) != std::string::npos; a += 7)
        if (t.compare(a + 7, 13, "CREATE_OBJECT") || (t[a + 20] != '"' && t[a + 20] != '\''))
            return true; // that one is in the core
    for (const char *k : {"vise.spawn", "vise.timecycle", "vise.weapon", "vise.story", "vise.wardrobe", "vise.shop",
                          "vise.item", "vise.modshop", "vise.vehicle"})
        if (t.find(k) != std::string::npos) return true;
    for (size_t a = 0; (a = t.find("vise.anim", a)) != std::string::npos; a += 9)
        if (t.compare(a + 9, 5, ".pose")) return true;
    return false;
}
