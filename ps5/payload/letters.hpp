// Letters the kit's own font picture lacks (Greek, Cyrillic, Chinese, Japanese, Korean ..): drawn with the fonts of the
// PS5 itself into one picture, sizes as a small script. The layout is that of VISE's unicode_glyph_atlas (MIT). New
// letters only ever go behind the old ones, so a script that still holds the older list keeps drawing right.
#pragma once
#include <numeric>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third/stb_truetype.h"
namespace letters {
enum { W = 2048, PX = 36, PAD = 2, UP = 35, DOWN = 9, CELL = UP + DOWN + 2 * PAD, TOP = 1024, MOST = 1024 };
static const char *const FONTS[] = {"SST-Medium.otf",      "SSTVietnamese-Medium.otf", "SSTJpPro-Regular.otf",
                                    "DFHEI5-SONY.ttf",     "SCEPS4Yoongd-Medium.otf",  "SSTThai-Medium.otf",
                                    "SSTArabic-Medium.otf"};
struct Made {
    Picture pic;
    std::string text;
    int drawn = 0, missing = 0;
};
struct Font {
    std::string file;
    stbtt_fontinfo i;
    float k;
    bool ok = false;
};
template <class Read> inline Made make(const std::vector<uint16_t> &codes, Read read) { // read(name, out) -> there?
    Made m;
    pic::bytes px((size_t)W * TOP * 4, 0);
    for (size_t i = 0; i < px.size(); i += 4) px[i] = px[i + 1] = px[i + 2] = 255;
    std::vector<int> need(codes.size());
    std::iota(need.begin(), need.end(), 0);
    struct at_t {
        int x = -1, y = 0, w = 0, off = 0, adv = 0;
    };
    std::vector<at_t> at(codes.size());
    std::vector<std::unique_ptr<Font>> open;
    std::vector<int> of(codes.size(), -1);
    int cap = 25;
    for (size_t f = 0; f < sizeof FONTS / sizeof *FONTS;
         f++) { // which font has which letter; a file is only opened while letters are missing
        if (f && need.empty()) break;
        auto q = std::make_unique<Font>();
        if (read(FONTS[f], q->file) && q->file.size() > 64) {
            const uint8_t *d = (const uint8_t *)q->file.data();
            const int o = stbtt_GetFontOffsetForIndex(d, 0);
            q->ok = o >= 0 && stbtt_InitFont(&q->i, d, o);
        }
        if (q->ok) {
            q->k = stbtt_ScaleForMappingEmToPixels(&q->i, PX);
            int a, b, c, e;
            if (!f && stbtt_GetCodepointBox(&q->i, 'H', &a, &b, &c, &e)) cap = (int)lroundf(e * q->k);
            std::vector<int> left;
            for (int n : need)
                if (stbtt_FindGlyphIndex(&q->i, codes[n]))
                    of[n] = (int)open.size();
                else
                    left.push_back(n);
            need.swap(left);
        }
        open.push_back(std::move(q));
    }
    int x = 0, y = 0;
    for (size_t n = 0; n < codes.size(); n++) {
        if (of[n] < 0) {
            m.missing++;
            continue;
        }
        const Font &f = *open[of[n]];
        const int g = stbtt_FindGlyphIndex(&f.i, codes[n]);
        int adv, lsb, x0, y0, x1, y1;
        stbtt_GetGlyphHMetrics(&f.i, g, &adv, &lsb);
        stbtt_GetGlyphBitmapBox(&f.i, g, f.k, f.k, &x0, &y0, &x1, &y1);
        const int bw = std::clamp(x1 - x0, 0, 4 * PX), bh = std::clamp(y1 - y0, 0, 4 * PX),
                  w = std::max(1, bw + 2 * PAD);
        if (x + w > W) x = 0, y += CELL + 1;
        if (y + CELL > TOP) {
            m.missing++;
            continue;
        }
        if (bw && bh) {
            std::vector<uint8_t> a((size_t)bw * bh);
            stbtt_MakeGlyphBitmap(&f.i, a.data(), bw, bh, bw, f.k, f.k, g);
            for (int r = 0; r < bh; r++) {
                const int Y = PAD + UP + y0 + r;
                if (Y < 0 || Y >= CELL) continue;
                for (int c = 0; c < bw; c++) px[((size_t)(y + Y) * W + x + PAD + c) * 4 + 3] = a[(size_t)r * bw + c];
            }
        }
        at[n] = {x, y, w, x0 - PAD, (int)lroundf(adv * f.k)};
        x += w + 1;
        m.drawn++;
    }
    uint32_t h = 64;
    while ((int)h < y + CELL) h *= 2;
    px.resize((size_t)W * h * 4);
    if (m.drawn)
        m.pic = make_picture(px, W, h);
    else
        m.pic.err = "no font of the PS5 has these letters";
    m.text = "return{width=2048,height=" + std::to_string(h) +
             ",shapes={},icons={},fonts={{face=\"plain\",size=36,line=" + std::to_string(UP + DOWN) +
             ",ascent=" + std::to_string(UP) + ",descent=" + std::to_string(DOWN) +
             ",pad=2,cap_top=" + std::to_string(UP + PAD - cap) + ",cap=" + std::to_string(cap) + ",glyphs={";
    for (size_t n = 0; n < codes.size(); n++)
        if (at[n].x >= 0) {
            char t[96];
            snprintf(t, sizeof t, "%d,%d,%d,%d,%d,%d,%d,", codes[n], at[n].x, at[n].y, at[n].w, (int)CELL, at[n].off,
                     at[n].adv);
            m.text += t;
        }
    m.text += "}}}}";
    return m;
}
} // namespace letters
