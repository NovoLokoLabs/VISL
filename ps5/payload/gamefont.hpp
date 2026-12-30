// The game's own letters and buttons for the ui_kit: two movies the core read out of the game's archives (src/gfont.h)
// -> one picture and its sizes as a small script. The drawing is VISE's (third/vise, letilav0, MIT). A translation unit
// of its own; no file of the game is kept.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace gamefont {
struct Made {
    std::vector<uint8_t> px;
    uint32_t w = 0, h = 0, bad = 0, buttons = 0;
    std::string text, err;
}; // bad: 1 the first, 2 the second movie is another one
Made make(const std::vector<uint8_t> &letters, const std::vector<uint8_t> &buttons);
} // namespace gamefont
