#pragma once

// Script-thread only. Include the slot because independent pose slots may have
// identical versions after a remount. All 36 bits fit exactly in a Luau number.
static inline double pose_token(unsigned slot, unsigned version) {
    return 1.0 + 16.0 * version + slot;
}

static inline bool pose_available(unsigned slot, unsigned version, bool live, bool additive, bool same,
                                  double previous) {
    return !live || (additive && same && previous == pose_token(slot, version));
}
