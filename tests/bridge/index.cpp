#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <sys/stat.h>
#include <vector>
#include "asi.h"
#include "asset_files.h"

namespace fs = std::filesystem;
using std::string;
namespace plugs {
struct Plug {
    string name, file, game, own;
    std::map<uint64_t, uint32_t> lib;
    uint32_t n_own = 0;
};
}
static string g_dir = "fixtures";
static std::vector<string> ls(const string &path) {
    std::vector<string> out;
    if (fs::exists(path))
        for (const auto &p : fs::directory_iterator(path)) out.push_back(p.path().filename().string());
    return out;
}
static bool is_dir(const string &p) { return fs::is_directory(p); }
static bool ends(const string &s, const string &tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}
static bool read_file(const string &p, string &s, unsigned max) {
    if (!fs::is_regular_file(p) || fs::file_size(p) > max) return false;
    std::ifstream f(p, std::ios::binary);
    s.assign(std::istreambuf_iterator<char>(f), {});
    return !!f;
}
static void logf(const char *, ...) { assert(false && "rejected file"); }
#include "index_test.inc"

static void make(const string &path, size_t n, char c = 'a') {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << string(n, c);
}
static void verify(plugs::Plug &p, unsigned headers, unsigned count) {
    own_files(p);
    assert(p.n_own == count && p.own.size() <= 1 << 20);
    unsigned seen = 0, save = 0;
    size_t at = 0;
    for (unsigned i = 0; i < p.n_own; ++i) {
        uint32_t k[2];
        memcpy(k, p.own.data() + at, 8);
        at += 8;
        const string name = p.own.substr(at, k[0]);
        at += k[0];
        if (k[1] >> 31) {
            ++seen;
            k[1] &= 0x7fffffff;
            uint32_t size;
            memcpy(&size, p.own.data() + at, 4);
            assert(size == fs::file_size("fixtures/mods/" + own_dir(p) + "/" + name));
            assert(k[1] == 4 + std::min(size, 64u));
        } else if (asi::lower(name) == "profile.ini") {
            assert(p.own.substr(at, k[1]) == "sss");
            ++save;
        }
        at += k[1];
    }
    assert(at == p.own.size() && seen == headers && save == 1);
}
int main() {
    assert(!fs::exists(g_dir));
    for (string id : {"Bikes", "Home"}) {
        make("fixtures/mods/" + id + "/profile.ini", 100);
        make("fixtures/saves/files/" + id + "/PROFILE.ini", 3, 's');
    }
    string dir = "fixtures/mods/Bikes/TDBBikeLife/";
    for (int i = 0; i < 7; ++i) {
        string bike = dir + "Bikes/b" + std::to_string(i) + "/";
        for (auto file : {"bike.txt", "b.zft", "b_mid.zft", "b_hi.zft", "b.ctex", "handling.bin",
                          "a.zmt", "b.zmt", "c.zmt", "d.zmt", "e.zmt", "f.zmt"}) make(bike + file, 240);
    }
    for (int i = 0; i < 122; ++i) make(dir + "Sounds/" + std::to_string(i) + ".wav", 80);
    for (int i = 0; i < 6; ++i) make(dir + std::to_string(i) + ".png", 51);
    make(dir + "Bikes/b0/ignored.bin", 1024);
    plugs::Plug bike{"Bikes/Loader.asi", "ViceHook.dll............."};
    verify(bike, 205, 213);
    for (int i = 0; i < 21; ++i) make(dir + "VISL/b" + std::to_string(i) + ".pft", 300);
    make(dir + "VISL/vehiclecontent.zmt", 96);
    make(dir + "VISL/vehiclehandling.zmt", 96);
    make(dir + "VISL/unrelated.zmt", 96);
    plugs::Plug cached{"Bikes/Loader.asi", "ViceHook.dll............."};
    verify(cached, 228, 236);
    const string bikes = dir + "VISL/bikes.tsv";
    std::ofstream(bikes, std::ios::binary) << "ducativ4\tDucati\n";
    make(dir + "VISL/registry.json", 200);
    plugs::Plug withList{"Bikes/Loader.asi", "ViceHook.dll............."};
    verify(withList, 228, 238);
    string list;
    find_addons("fixtures/mods/Bikes", list);
    assert(list == "\2" + bikes + "\nducativ4\tDucati\n\n");
    list.clear();
    std::ofstream(bikes, std::ios::binary) << "\1spoof";
    find_addons("fixtures/mods/Bikes", list);
    assert(list.empty());
    make(bikes, 4097);
    find_addons("fixtures/mods/Bikes", list);
    assert(list.empty());
    dir = "fixtures/mods/Home/Homestead/";
    make(dir + "pictures.pack", 1024);
    make(dir + "designs.tsv", 341785);
    make(dir + "furnishings.tsv", 497917);
    make(dir + "listings.tsv", 350000);
    plugs::Plug home{"Home/homestead.dll", "", "profile"};
    verify(home, 3, 5);
}
