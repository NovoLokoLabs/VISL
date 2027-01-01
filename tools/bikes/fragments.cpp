#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include "bike_layout.h"

namespace fs = std::filesystem;
// Build ready-to-stream plain fragments against VIModLoader's external
// payload/convert library. No game files or archive readers are linked.
int main(int argc, char **argv) try {
    check(argc == 3, "usage: fragments INPUT_BIKES OUTPUT");
    const fs::path root(argv[1]), out(argv[2]);
    check(!fs::exists(out), "output already exists");
    Repairs total;
    size_t count = 0, meshes = 0, vertices = 0;
    std::set<std::string> names;
    for (auto &dir : fs::directory_iterator(root)) {
        if (!dir.is_directory()) continue;
        const auto id = dir.path().filename().string();
        check(names.insert(id).second && fs::exists(dir.path() / "bike.txt"), "invalid bike");
        for (const auto suffix : {"", "_mid", "_hi"}) {
            const auto file = id + suffix;
            const auto path = dir.path() / (file + ".zft");
            const auto len = fs::file_size(path);
            uint32_t h[4]{};
            std::ifstream in(path, std::ios::binary);
            check(in.read(reinterpret_cast<char *>(h), 16) && h[0] == 0x38435352 && h[1] == 0x1f62 &&
                      16ull + (h[2] & convert::kSize) + (h[3] & convert::kSize) == len && len < (64u << 20),
                  "invalid header");
            convert::Bytes raw(len - 16);
            check(bool(in.read(reinterpret_cast<char *>(raw.data()), raw.size())), "truncated");
            auto fixes = normalizeBike(raw, h[2], h[3]);
            total.counts += fixes.counts;
            total.records += fixes.records;
            auto second = normalizeBike(raw, h[2], h[3]);
            check(!second.counts && !second.records, "non-idempotent normalization");
            convert::Changed changed{};
            if (auto why = convert::model(raw, h[2], h[3], &changed)) throw std::runtime_error(why);
            convert::Body model(raw, h[2], changed.gfxinfo);
            std::vector<convert::Geometry> gs;
            check(model.whole() && convert::geometries(model, &gs) && !gs.empty(), "invalid geometry");
            for (auto g : gs) {
                convert::Span span;
                check(model.buffer(g.vertex, &span) && model.buffer(g.index, &span), "invalid buffer");
            }
            h[3] = changed.gfxinfo;
            check(raw.size() == uint64_t(h[2] & convert::kSize) + (h[3] & convert::kSize), "converted size mismatch");
            fs::create_directories(out / id);
            std::ofstream dst(out / id / (file + ".pft"), std::ios::binary);
            dst.write(reinterpret_cast<char *>(h), 16);
            dst.write(reinterpret_cast<char *>(raw.data()), raw.size());
            dst.close();
            check(bool(dst), "failed to stage");
            ++count;
            meshes += changed.meshes;
            vertices += changed.vertices;
            std::printf("%s %zu geometries %u changed\n", file.c_str(), gs.size(), changed.meshes);
        }
    }
    std::printf("%zu bikes, %zu models, %zu mesh changes, %zu vertex changes\n", names.size(), count, meshes, vertices);
    std::printf("Corrected %zu vertex counts, %zu records\n", total.counts, total.records);
    return count == 21 && names.size() == 7 ? 0 : 1;
} catch (const std::exception &e) {
    std::fprintf(stderr, "Model error: %s\n", e.what());
    return 1;
}
