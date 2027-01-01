// Offline only. The Windows DLL is always data, never loaded or executed.
#include <cassert>
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#define access _access
#define F_OK 0
#define strncasecmp _strnicmp
#else
#include <unistd.h>
#include <strings.h>
#endif
#include "asi.hpp"
#include "big.hpp"
#include "asset_files.h"
#include "home_test.inc"

#include "native_context.inc"
using u64 = uint64_t;
using u32 = uint32_t;
#define MS
constexpr int VISE_OK = 0;
struct Mock {
    void *ctx = nullptr;
    unsigned calls = 0;
    int mode = 0;
    uint64_t id;
    uint32_t args;
    int invoke_native(void *, uint64_t command, vise_native_ctx_v1 *k) {
        ++calls;
        assert(id == command && k->arg_count == args && k->size == sizeof *k);
        for (unsigned i = 0; i < args; ++i) assert(k->args[i] == 100 + i);
        k->returns[0] = 12;
        k->returns[1] = 19;
        k->return_count = mode == 1 ? 1 : 2;
        return mode == 2 ? -1 : VISE_OK;
    }
} mock;
static int now = 0;
static Mock *host(int) { return &mock; }
#include "native_dispatch.inc"

static void check_call(const std::string &line) {
    mock.id = std::stoull(line.substr(0, 16), nullptr, 16);
    mock.args = std::stoul(line.substr(43));
    unsigned nr = std::stoul(line.substr(line.rfind('\t') + 1));
    assert(mock.args <= VISE_NATIVE_MAX_ARGS && nr <= 2);
    for (mock.mode = 0; mock.mode < 3; ++mock.mode) {
        uint64_t slots[VISE_NATIVE_MAX_ARGS];
        for (unsigned i = 0; i < VISE_NATIVE_MAX_ARGS; ++i) slots[i] = 100 + i;
        pcall_ call{mock.args ? slots : nullptr, nr ? slots : nullptr, mock.args, nr};
        game_door(&call, mock.id);
        assert(slots[nr] == 100 + nr);
        if (nr) assert(slots[0] == (mock.mode == 2 ? 0 : 12));
        if (nr == 2) assert(slots[1] == (mock.mode ? 0 : 19));
    }
}

int main(int argc, char **argv) {
    assert(argc == 3);
    plugs::Plug p;
    p.name = "Homestead/homestead.dll";
    p.path = g_dir + "/mods/" + p.name;
    assert(!vh_dll(p.path));
    assert(read_file(argv[1], p.game, 1 << 20));
    fs::create_directories(g_dir + "/fixes");
    std::ofstream(g_dir + "/fixes/Homestead.game", std::ios::binary) << p.game;
    assert(vh_dll(p.path));
    assert(read_file(p.path, p.file, DLL_MAX));
    assert(asi::says_vh(p.file));
    own_files(p);
    assert(asi::open(p) && p.vh && !p.sh);
    big::Plan plan;
    std::string error;
    if (!big::plan(p, plan, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    size_t off = 0, len = 0;
    assert(plugs::command_file(p, "HOMESTEAD\\Natives.TSV", off, len));
    assert(len == 18877);
    auto rejects = [&](const char *why) {
        big::Plan rejected;
        error.clear();
        assert(!big::plan(p, rejected, error));
        assert(error.find(why) != std::string::npos);
    };
    p.own[off + 8] ^= 1;
    rejects("does not match");
    p.own[off + 8] ^= 1;
    const auto saved = p.own;
    p.own.resize(off + len - 1);
    rejects("invalid game commands");
    p.own = saved;
    p.own[off - strlen("Homestead/natives.tsv") - 1] |= 0x80;
    rejects("invalid game commands");
    p.own = saved;
    // Only construct byte arrays. No executable mappings, module loads or calls.
    // The host symbols below are inert sentinels, not a test of the PS5 services.
    plugs::Plug library;
    assert(read_file(argv[2], library.file, DLL_MAX));
    assert(plugs::open(library));
    library.at = 0x40000000;
    assert(plugs::link(library, [](const std::string &) -> uint64_t { return 0x50000000; }));
    asi::Win windows;
    assert(asi::win(library, library.extra, windows));
    for (const char *symbol : {"scriptRegister", "scriptWait", "XInputGetState", "GetForegroundWindow",
                               "GetWindowThreadProcessId", "GetClientRect"})
        assert(windows.f.count(symbol) && windows.f.at(symbol));
    p.game_at = 0x10000000;
    p.at = p.game_at + plan.image;
    std::string note;
    if (!asi::link(p, windows, note) || !note.empty()) {
        fprintf(stderr, "%s %s\n", p.err.c_str(), note.c_str());
        return 1;
    }
    asi_desc desc{};
    assert(plugs::get(p.img, p.desc - p.at, desc));
    assert(desc.vh && desc.game == p.game_at + GAME_LIST);
    assert(desc.screen == (1280u | 720u << 16));
    // Preserve the complete command ABI. Verify the linked copy rather than
    // counting IDs in the archive, which would miss truncated final rows.
    std::string linked = p.img.substr(desc.own - p.at + off, len);
    std::string original = p.own.substr(off, len);
    size_t row = original.find('\n') + 1;
    assert(row && original.substr(0, row) == linked.substr(0, row));
    unsigned count = 0;
    while (row < original.size()) {
        size_t next = original.find('\n', row);
        assert(next != std::string::npos && next > row + 42);
        assert(original.compare(row, 34, linked, row, 34) == 0);
        assert(original.compare(row + 42, next - row - 41, linked, row + 42, next - row - 41) == 0);
        assert(std::stoul(linked.substr(row + 34, 8), nullptr, 16) == GAME_DOORS + count * 32);
        check_call(linked.substr(row, next - row));
        ++count;
        row = next + 1;
    }
    assert(count == 401 && mock.calls == 3 * count);
    uint64_t stale = 9;
    pcall_ invalid{nullptr, &stale, 1, 1};
    game_door(&invalid, 0);
    assert(!stale && mock.calls == 3 * count);
    printf("PASS %u linked command rows with original IDs and argument counts\n", count);
    printf("PASS static link with %zu Windows exports available\n", windows.f.size());
    assert(plan.bytes > (32u << 20));
    assert(plan.bytes < (64u << 20));
    printf("PASS Homestead profile discovery, %u indexed files, %zu ranges, %llu bytes planned\n",
           p.n_own, plan.run.size(), (unsigned long long)plan.bytes);
}
