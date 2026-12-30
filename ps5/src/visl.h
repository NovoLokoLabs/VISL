// What VISL gives native plugins besides VISE's functions: a character's bones and poses. Call them in a tick or an
// event (script thread).
#pragma once
#include <cstdint>
#include <cstddef>
struct visl_bone {
    int32_t parent;
    uint32_t name, name2, has;
    float rot[4], pos[3], now_rot[4], now_pos[3];
}; // has: 1 turn, 2 place in the frame of now, 4 has a name, 8 in the first part of the skeleton (the body itself)
struct visl_row {
    uint32_t bone, name, name2, f;
    float rot[4], pos[3];
}; // f: 1 turn, 2 place; bits 8-15: this bone less than the rest, 0 = all of the weight, 255 = nothing
extern "C" __attribute__((visibility("default"))) {
    int visl_bones(const void *ped, visl_bone *o,
                   int most); // ped: 16 byte handle -> number of bones (o = null: only the number)
    int visl_pose(const void *ped, const visl_row *r, int n, float weight, double ttl_ms,
                  int player); // 0 = fine; n = 0: over
    int visl_file(const char *path, void (*done)(void *user, const void *bytes, size_t size),
                  void *user); // a file of the plugin's mod folder; done comes some frames later, bytes = 0: not there;
                               // gone after done
    int visl_limit(const void *ped, const visl_row *r, int n, float degrees, float metres,
                   float pin); // while this character has a pose: these bones stay this near to the model's own turn
                               // and place (rot, pos); pin 1 = exactly there. r = null: only a new pin
    uint32_t visl_pose_seen(
        const void *ped); // how many of this character's frames the game has taken with a pose in them
    void visl_pose_state(uint32_t *nine);
    int visl_turn(const void *ped, uint32_t name, uint32_t name2,
                  float *turn);          // one bone's turn in the last finished frame, 1 = there
    void visl_pose_more(uint32_t *four); // see lim_calls in shared.h
}
