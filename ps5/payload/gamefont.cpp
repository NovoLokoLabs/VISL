#include "gamefont.hpp"
#include <algorithm>
#include <vise/kit_atlas.hpp>
#include <vise/swf_raster.hpp>
namespace gamefont {
Made make(const std::vector<uint8_t> &letters, const std::vector<uint8_t> &buttons) {
    Made m;
    vise::core::KitAtlas a;
    try {
        {
            vise::swf::FontRaster r;
            std::string why;
            const uint32_t code[] = {'H'};
            if (!vise::swf::rasterize_font(letters, "gta_art_deco_regular", 30, code, r, why)) {
                m.bad = 1;
                m.err = why;
                return m;
            }
        }
        if (!buttons.empty()) {
            const auto n = vise::swf::list_exports(buttons);
            if (std::none_of(n.begin(), n.end(), [](const std::string &s) {
                    return s.find(".input_icons.Main_Button_") != std::string::npos;
                })) {
                m.bad = 2;
                m.err = "a movie without buttons";
                return m;
            }
        }
        if (!vise::core::build_kit_atlas(letters, buttons, a, m.err)) return m;
        if (a.height > 2048) {
            m.err = "the picture would be too high";
            return m;
        }
        m.w = a.width;
        m.h = a.height;
        m.px = std::move(a.rgba);
        m.text.reserve(64 << 10);
        m.text = "return{width=" + std::to_string(m.w) + ",height=" + std::to_string(m.h);
        auto list = [&](const char *n, const std::vector<vise::core::KitIcon> &v) {
            m.text += std::string(",") + n + "={";
            for (auto &i : v)
                m.text += i.name + "={" + std::to_string(i.x) + "," + std::to_string(i.y) + "," + std::to_string(i.w) +
                          "," + std::to_string(i.h) + "},";
            m.text += "}";
        };
        list("shapes", a.shapes);
        list("icons", a.icons);
        m.buttons = a.icons.size() > 4 ? (uint32_t)a.icons.size() - 4 : 0;
        m.text += ",fonts={";
        for (auto &f : a.fonts) {
            auto num = [&](const char *n, int64_t v) { m.text += std::string(n) + "=" + std::to_string(v) + ","; };
            m.text += "{face=\"" + std::string(f.face) + "\",";
            num("size", f.size);
            num("line", f.line);
            num("ascent", f.ascent);
            num("descent", f.descent);
            num("pad", f.pad);
            num("cap_top", f.cap_top);
            num("cap", f.cap);
            m.text += "glyphs={";
            for (auto &g : f.glyphs)
                for (int64_t v : {(int64_t)g.code, (int64_t)g.x, (int64_t)g.y, (int64_t)g.w, (int64_t)g.h,
                                  (int64_t)g.xoff, (int64_t)g.advance})
                    m.text += std::to_string(v) + ",";
            m.text += "}},";
        }
        m.text += "}}";
    } catch (...) {
        m = {};
        m.err = "no memory";
    }
    return m;
}
} // namespace gamefont
