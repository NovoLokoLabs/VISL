# Native mods

There are two ways to run compiled code.

| | `.visl` | `.asi` / `.dll` |
| :--- | :--- | :--- |
| **What it is** | C or C++ source, built for the PS5 | A mod made for PC. Only some work without changes |
| **Needs the source code** | Yes | No |
| **Interface** | VISE plugin SDK | VISE plugin SDK, ViceHook or ScriptHook VI |
| **Can hook game code** | Yes, at PS5 places | No |
| **Best for** | New mods, and mods with open source code | Mods without source code |

## Build a .visl plugin

You need Clang, LLD, Python 3 and the ps5-payload-sdk. Set its folder first: `export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk`. The SDK of VISE is included in `third/vise`.

```bash
python tools/mkvisl.py out.visl file.cpp [more.cpp ...] [-I folder ...]
```

A complete plugin:

```cpp
#include <vise.hpp>

static const vise_host_api_v1 *H;
static vise_handle_t tick;
static unsigned long frames;

static void on_tick(void *, double) {
    if (++frames % 600 == 0) vise::Host(H).log(VISE_LOG_INFO, "600 more frames");
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info) {
    H = host;
    if (vise::Host(host).check() != VISE_OK) return VISE_ERR_ABI_MISMATCH;
    vise::fill_info(info, "My Plugin", "1.0", "Your name");
    return host->register_tick(host->ctx, on_tick, nullptr, &tick);
}
```

Copy `out.visl` to `/data/visl/mods/MyPlugin/` and turn the mod on.

VISE's own example `hello-asi` builds and runs this way without changes.

### Rules

- C++20, without exceptions and without RTTI.
- `VISL_PS5` is defined, so you can write `#ifdef VISL_PS5`.
- Use the plugin SDK for the game, and the C and C++ library for the rest.
- Return `VISE_OK` if your mod decides to do nothing. Write the reason to the log.

### Hooks

`register_hook` works in a `.visl`. The places are those of the **PS5 game**, not of the Xbox game. Always give the bytes you expect at the place (`expected`, `expected_len`). If they differ, the hook is refused and nothing is changed.

All plugins together can have 64 hooks. A hook may run on any thread of the game, so keep it short.

### Other game versions

When your source contains places in the game, `mkvisl.py` builds the plugin twice and stores where each place is used. VISL can then look for the same places in another game version. For this step the tool needs data made from your own copy of the game.

Every long number in the source counts as a place. For a number that is not one, add a comment to its line:

```cpp
u32 color = 0x5B2790F;   // no place 0x5B2790F
```

## Windows mods

Only some PC mods work by copying their folder. The PS5 runs the code directly, and VISL provides the Windows functions it knows. A mod that needs anything else has to be changed, or built for the PS5 from its source code.

### What works

- Reading and writing the mod's own files, `.ini` files, text, time, and threads
- C++ exceptions
- Drawing text, shapes and pictures through ViceHook
- Playing sound with `waveOut`
- Mods that call game commands

### What does not work

- Reading, searching or patching the code of the Xbox game
- Hooks inside the game's code
- DirectX, and anything drawn with it
- Network connections

A function that VISL does not have gets a stand-in. If the mod calls it, the mod ends and the log says which function it was. The game goes on.

### Files of a Windows mod

- The mod sees text files in its folder: `.ini`, `.cfg`, `.conf`, `.txt`, `.json`, `.toml`, `.xml`, `.yaml`, `.yml`, `.csv`, `.tsv`, `.dat`, `.lang`.
- Each file can be 512 KB at most, and 128 files are read.
- What the mod writes goes to `/data/visl/saves/files/<Mod>/`. Its own folder is never changed. Delete the saved files to go back to the original settings.

### Memory

16 native mods can be on at the same time. Small ones sit next to the game's code (1.25 MB). Bigger ones go into the game's main memory, 32 MB for all of them together. VISL decides this by itself.

A larger mod can get its own memory when it has a `.game` file. Only one such mod can run at a time. See [Fix files](fix-files.md#game-files).

### ViceHook and ScriptHook VI

You do not need the files `ViceHook.dll` or ScriptHook VI. VISL answers for them. Look up a function in [Compatibility](compatibility.md#vicehook).
