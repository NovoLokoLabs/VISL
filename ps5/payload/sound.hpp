// VISL: the sounds of the mods. The core puts orders in a ring; this loads the .wav files, mixes them for the place of
// the listener and writes the result into a second ring that a small thread in the game gives to the speakers. Plain
// C++, the PC test runs it too.
#pragma once
#include <cmath>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include "mods.hpp"
#include "../src/shared.h"
struct Wave {
    std::vector<int16_t> d;
    uint32_t rate = 0;
    size_t n = 0;
    int64_t used = 0;
}; // d: stereo
inline bool wave_load(const std::string &path, Wave &w) {
    std::string b;
    if (!read_file(path, b, 32 << 20) || b.size() < 44 || b.compare(0, 4, "RIFF") || b.compare(8, 4, "WAVE"))
        return false;
    auto u16 = [&](size_t o) {
        uint16_t v;
        memcpy(&v, &b[o], 2);
        return v;
    };
    auto u32 = [&](size_t o) {
        uint32_t v;
        memcpy(&v, &b[o], 4);
        return v;
    };
    uint32_t fmt = 0, ch = 0, bits = 0, al = 0;
    for (size_t o = 12; o + 8 <= b.size();) {
        const size_t sz = u32(o + 4), at = o + 8, have = std::min(sz, b.size() - at);
        if (!b.compare(o, 4, "fmt ") && have >= 16) {
            fmt = u16(at);
            ch = u16(at + 2);
            w.rate = u32(at + 4);
            al = u16(at + 12);
            bits = u16(at + 14);
            if (fmt == 0xFFFE && have >= 26) fmt = u16(at + 24);
        } else if (!b.compare(o, 4, "data")) {
            if (!((fmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32)) ||
                !ch || ch > 8 || al != ch * bits / 8 || w.rate < 4000 || w.rate > 192000)
                return false;
            w.n = have / al;
            w.d.resize(w.n * 2);
            for (size_t i = 0; i < w.n; i++)
                for (int c = 0; c < 2; c++) {
                    const uint8_t *p = (const uint8_t *)&b[at + i * al + (ch > 1 ? c : 0) * bits / 8];
                    float f;
                    int32_t v;
                    if (fmt == 3) {
                        memcpy(&f, p, 4);
                        if (!(f == f)) f = 0;
                        v = (int32_t)(std::clamp(f, -1.f, 1.f) * 32767);
                    } else
                        v = bits == 8    ? (p[0] - 128) * 256
                            : bits == 16 ? (int16_t)(p[0] | p[1] << 8)
                            : bits == 24 ? (int16_t)(p[1] | p[2] << 8)
                                         : (int16_t)(p[2] | p[3] << 8);
                    w.d[i * 2 + c] = (int16_t)v;
                }
            return w.n > 0;
        }
        o = at + sz + (sz & 1);
        if (o < at) break;
    }
    return false;
}
struct SoundIO {
    std::function<bool(size_t, void *, size_t)> rd;
    std::function<bool(size_t, const void *, size_t)> wr;
    std::function<bool(uint32_t, const int16_t *, uint32_t)> pcm;
    std::function<uint32_t()> clock;
};
class Sound {
    struct Voice {
        uint32_t id;
        std::shared_ptr<Wave> w;
        double at;
        float x, y, z, vol, near_, far_;
        bool flat;
        float gl, gr;
        bool fresh, loop;
        float rate;
    };
    std::vector<Voice> v;
    std::map<std::string, std::shared_ptr<Wave>> cache;
    std::map<std::string, bool> bad, told;
    bool ears = false;
    float ex = 0, ey = 0, ez = 0, eh = 0;
    uint32_t r = 0, w = 0, last = 0, clk = 0;
    int64_t still = 0, turn = 0;
    bool said = false;
    int err_state = 0;
    std::shared_ptr<Wave> get(const char *p) {
        const std::string key(p);
        auto c = cache.find(key);
        if (c != cache.end()) {
            c->second->used = ++turn;
            return c->second;
        }
        if (bad.count(key)) return nullptr;
        const size_t b = key.find('|');
        if (b == std::string::npos || key.find("..") != std::string::npos) return nullptr;
        const std::string root = g_dir + "/mods/", mod = key.substr(0, b), f = key.substr(b + 1);
        auto s = std::make_shared<Wave>();
        for (auto &t : {root + mod + "/" + f, root + mod + "/scripts/" + f, root + f})
            if (wave_load(t, *s)) {
                size_t sum = s->d.size() * 2;
                for (auto &q : cache) sum += q.second->d.size() * 2;
                while (sum > (48u << 20) && !cache.empty()) {
                    auto o = cache.begin();
                    for (auto q = cache.begin(); q != cache.end(); ++q)
                        if (q->second->used < o->second->used) o = q;
                    sum -= o->second->d.size() * 2;
                    cache.erase(o);
                }
                s->used = ++turn;
                return cache[key] = s;
            }
        bad[key] = true;
        logf("%s: sound %s not found or not a normal .wav", mod.c_str(), f.c_str());
        return nullptr;
    }
    void gains(const Voice &q, float &l, float &rr) const {
        l = rr = q.vol;
        if (q.flat || !ears) return;
        const float dx = q.x - ex, dy = q.y - ey, dz = q.z - ez, d = std::sqrt(dx * dx + dy * dy + dz * dz);
        float g = std::clamp((q.far_ - d) / (q.far_ - q.near_), 0.f, 1.f);
        g *= g * q.vol;
        // heading 0 looks at +Y, pi/2 at -X: right = (cos h, sin h)
        const float side = d > 0.3f ? (dx * std::cos(eh) + dy * std::sin(eh)) / d : 0, a = (side + 1) * 0.785398f;
        l = g * std::cos(a) * 1.41421f;
        rr = g * std::sin(a) * 1.41421f;
        const float front = d > 0.3f ? (-dx * std::sin(eh) + dy * std::cos(eh)) / d : 1;
        if (front < 0) {
            l *= 1 + 0.25f * front;
            rr *= 1 + 0.25f * front;
        }
    }

  public:
    std::vector<std::pair<uint32_t, std::string>> files; // what plugins ask for; the main loop sends it
    static bool mod_file(const std::string &key, std::string &out) {
        const size_t b = key.find('|');
        if (b == std::string::npos || !b || key.find("..") != std::string::npos) return false;
        const std::string root = g_dir + "/mods/" + key.substr(0, b) + "/";
        std::string f = key.substr(b + 1);
        if (const size_t at = f.rfind('@'); at != std::string::npos) { // "x.dll@from+bytes" (hex): a part of a big file
            char *e = nullptr;
            const unsigned long from = strtoul(f.c_str() + at + 1, &e, 16), n = *e == '+' ? strtoul(e + 1, &e, 16) : 0;
            if (*e || !n || n > (4u << 20)) return false;
            FILE *o = fopen((root + f.substr(0, at)).c_str(), "rb");
            if (!o) return false;
            out.resize(n);
            const bool ok = !fseek(o, (long)from, SEEK_SET) && fread(&out[0], 1, n, o) == n;
            fclose(o);
            return ok;
        }
        return read_file(root + f, out, 4 << 20) || read_file(root + "scripts/" + f, out, 4 << 20);
    }
    size_t voices() const {
        return v.size();
    }
    bool used() const {
        return r != 0;
    }
    // call it every ~8 ms; false = the game's memory cannot be read
    bool step(const SoundIO &io, int64_t now) {
        uint32_t st[8];
        static_assert(offsetof(vm_shared, snd_state) - offsetof(vm_shared, snd_w) == 28, "order of the sound words");
        if (!io.rd(offsetof(vm_shared, snd_w), st, sizeof st))
            return false; // snd_w snd_r pcm_w pcm_r snd_last snd_ok snd_run snd_state
        if (st[7] != (uint32_t)err_state) {
            err_state = st[7];
            int32_t e = 0;
            io.rd(offsetof(vm_shared, snd_err), &e, 4);
            if (st[7] == 2)
                logf("sound: the game's speaker output is open (%x)", (unsigned)e);
            else if (st[7] == 3)
                logf("sound: no speaker output in the game (%x)", (unsigned)e);
        }
        if (st[0] - r > SND_N) r = st[0] - SND_N;
        bool news = false;
        for (; r != st[0]; r++) {
            vm_snd c;
            if (!io.rd(offsetof(vm_shared, snd) + r % SND_N * sizeof c, &c, sizeof c)) return false;
            c.path[sizeof c.path - 1] = 0;
            news = true;
            if (c.op == SND_PLAY || c.op == SND_LOOP) {
                last = c.id;
                if (v.size() < VOICE_N)
                    if (auto s = get(c.path)) {
                        if (told.insert({c.path, true}).second)
                            logf("sound: %s plays (%.1f s)", c.path, s->rate ? (double)s->n / s->rate : 0.0);
                        v.push_back({c.id, s, 0, c.x, c.y, c.z, c.vol, c.near_, c.far_, c.flat != 0, 0, 0, true,
                                     c.op == SND_LOOP, 1.f});
                    }
            } else if (c.op == SND_MOVE) {
                for (auto &q : v)
                    if (q.id == c.id) {
                        q.x = c.x, q.y = c.y, q.z = c.z;
                        if (c.vol > 0) q.vol = c.vol;
                    }
            } else if (c.op == SND_TUNE) {
                for (auto &q : v)
                    if (q.id == c.id) {
                        if (!c.flat) q.x = c.x, q.y = c.y, q.z = c.z;
                        q.vol = c.vol;
                        q.rate = std::clamp(c.pad / 65536.f, 0.25f, 4.f);
                    }
            } // an engine: loudness (0 = still there, not heard) and speed
            else if (c.op == SND_STOP)
                v.erase(std::remove_if(v.begin(), v.end(), [&](const Voice &q) { return q.id == c.id; }), v.end());
            else if (c.op == SND_FILE)
                files.push_back({c.id, c.path});
            else if (c.op == SND_EARS)
                ears = true, ex = c.x, ey = c.y, ez = c.z, eh = c.vol;
        }
        const uint32_t cl = io.clock();
        if (cl != clk) {
            clk = cl;
            still = now;
        }
        const size_t before = v.size();
        bool wrote = false;
        w = st[2];
        if (st[7] == 2 && !v.empty() && now - still < 150)
            while (w - st[3] < 2560) { // up to 53 ms ahead
                float m[256][2] = {};
                for (auto &q : v) {
                    float l, rr;
                    gains(q, l, rr);
                    if (q.fresh) q.gl = l, q.gr = rr, q.fresh = false;
                    const double add = q.w->rate / 48000.0 * q.rate;
                    const int16_t *d = q.w->d.data();
                    for (int i = 0; i < 256 && q.at < q.w->n;
                         i++, q.at += add, q.at = q.loop && q.at >= q.w->n ? std::fmod(q.at, (double)q.w->n) : q.at) {
                        const size_t a = (size_t)q.at, b = a + 1 < q.w->n ? a + 1 : q.loop ? 0 : a;
                        const float f = (float)(q.at - a), t = i / 256.f, gl = q.gl + (l - q.gl) * t,
                                    gr = q.gr + (rr - q.gr) * t;
                        m[i][0] += (d[a * 2] + (d[b * 2] - d[a * 2]) * f) * gl;
                        m[i][1] += (d[a * 2 + 1] + (d[b * 2 + 1] - d[a * 2 + 1]) * f) * gr;
                    }
                    q.gl = l;
                    q.gr = rr;
                }
                int16_t o[512];
                for (int i = 0; i < 512; i++) {
                    float x = m[i / 2][i & 1] / 32768;
                    if (x > 0.7f)
                        x = 0.7f + 0.3f * std::tanh((x - 0.7f) / 0.3f);
                    else if (x < -0.7f)
                        x = -0.7f + 0.3f * std::tanh((x + 0.7f) / 0.3f);
                    o[i] = (int16_t)(x * 32767);
                }
                if (!io.pcm(w % PCM_N, o, 256)) return false;
                w += 256;
                wrote = true;
                v.erase(std::remove_if(v.begin(), v.end(), [](const Voice &q) { return q.at >= q.w->n; }), v.end());
                if (v.empty()) break;
            }
        if (wrote && !io.wr(offsetof(vm_shared, pcm_w), &w, 4)) return false;
        if (news || v.size() != before) {
            uint32_t live[VOICE_N] = {};
            for (size_t i = 0; i < v.size(); i++) live[i] = v[i].id;
            if (!io.wr(offsetof(vm_shared, snd_live), live, sizeof live) ||
                !io.wr(offsetof(vm_shared, snd_last), &last, 4) || !io.wr(offsetof(vm_shared, snd_r), &r, 4))
                return false;
        }
        return true;
    }
};
