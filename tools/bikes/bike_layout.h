#pragma once
#include <map>
#include <set>
#include <algorithm>
#include <stdexcept>
#include "body.h"

inline void check(bool ok, const char *why) {
    if (!ok) throw std::runtime_error(why);
}

// TDB exporter leaves the donor count in the vertex layout. This is
// opt-in, offline preprocessing for these files only. Never relax model().
struct Repairs {
    size_t counts = 0, records = 0;
};
inline Repairs normalizeBike(convert::Bytes &raw, uint32_t sys, uint32_t gfx) {
    using namespace convert;
    Body model(raw, sys, gfx);
    std::vector<Geometry> geometriesFound;
    check(model.whole() && geometries(model, &geometriesFound), "unrecognized resource");
    std::map<uint32_t, uint32_t> fixes;
    Repairs report;
    for (const auto &g : geometriesFound) {
        Span v{}, idx{};
        check(model.buffer(g.vertex, &v) && model.buffer(g.index, &idx) && idx.size >= 12, "invalid mesh buffers");
        const auto &pos = g.lanes[kPosition];
        const auto &normal = g.lanes[4];
        check(pos.size == 8 && pos.offset == 128 && normal.size == 4 && normal.offset > pos.offset &&
                  normal.offset <= v.size && (normal.offset - pos.offset) % pos.size == 0,
              "unexpected position stride");
        const auto count = (normal.offset - pos.offset) / pos.size;
        check(count && count <= 65536, "bad vertex count");
        uint64_t end = 0;
        for (const auto &lane : g.lanes)
            if (lane.size) {
                check(lane.offset >= end, "overlapping vertex streams");
                end = lane.offset + uint64_t{lane.size} * count;
                check(end <= v.size, "truncated vertex stream");
            }
        const auto *buf = model.physical(idx.start);
        auto mesh = load<uint32_t>(buf) & 65535, tri = load<uint32_t>(buf + 4), listed = load<uint32_t>(buf + 8);
        uint64_t start = 12ull + 16ull * mesh + 4ull * tri;
        check(listed && start + 2ull * listed <= idx.size && model.holds(g.record, 16) &&
                  model.get<uint16_t>(g.record + 8) == mesh && model.get<uint16_t>(g.record + 10) == (tri & 65535),
              "invalid cluster record");
        uint32_t low = 65536, high = 0;
        for (uint32_t j = 0; j < listed; j++) {
            uint32_t index = load<uint16_t>(buf + start + 2ull * j);
            low = std::min(low, index);
            high = std::max(high, index);
        }
        check(low == 0 && high + 1 == count, "vertex and index ranges disagree");
        const auto off = model.follow(g.vertex + 0x40);
        check(off != kNone && model.holds(off, 0x140), "bad layout");
        if (g.vertices != count) {
            const auto key = off + 0x138;
            auto packed = model.get<uint64_t>(key);
            check((packed >> 10) <= 65535, "unexpected packed attributes");
            auto value = (uint32_t(packed) & 1023) | (count << 10);
            auto pair = fixes.emplace(key, value);
            check(pair.first->second == value, "conflicting counts");
            report.counts += pair.second;
        }
        const auto old = model.get<uint32_t>(g.record + 12);
        auto declared = (old >> 8) & 0x7fffff;
        if (declared != listed) {
            check(declared == listed + 65536 && listed < 65536, "unknown list count mismatch");
            auto pair = fixes.emplace(g.record + 12, old & ~(1u << 24));
            check(pair.first->second == (old & ~(1u << 24)), "conflicting records");
            report.records += pair.second;
        }
    }
    for (auto [key, value] : fixes) store<uint32_t>(raw.data() + key, value);
    return report;
}
