<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/logo-dark.png">
  <img src="docs/assets/logo-light.png" alt="VI Script Loader" width="420">
</picture>

**VISL (VI Script Loader) runs GTA VI script mods and native mods on a jailbroken PS5.**

[Install](#install) · [Use the app](#use-the-app) · [Community mods](#community-mods) · [Add mods](#add-mods) · [Make mods](#make-mods) · [Status](#status) · [Docs](#documentation) · [Credits](#credits)

</div>

---

Download community mods or add your own, and turn them on and off in the built-in app. You can also make your own with Luau or C++, or port PC mods to the PS5.

## What you need

| | |
| :--- | :--- |
| **Console** | A jailbroken PS5 with an ELF loader (usually port 9021) and an FTP server |
| **Game** | GTA VI, `PPSA38500`, `PPSA01547` or `PPSA29660` |
| **Game version** | Tested on **01.002.001**. Should work on other versions too |

- **Tested on** `PPSA38500` with firmware 13.60.
- **Firmware:** VISL runs the same way on every firmware. None is blocked.
- **Other game versions:** VISL is a script loader, not a mod for one version. It finds what it needs in your game when it starts. If a feature is not found, only that feature is turned off, and the log says so. Phone apps need 01.002.001.

If something does not work on your setup, open an issue with your firmware, game ID and game version. The **Log** tab shows them.

## Install

1. Close GTA VI.
2. Send `visl.elf` to the ELF loader of your PS5. From a PC, for example:
   ```bash
   nc <PS5-IP> 9021 < visl.elf
   ```
3. Wait for the message **VISL ready**.
4. Open the app and download mods in the **Community** tab, or copy your own to `/data/visl/mods/` with FTP.
5. Turn on the mods you want in the **Mods** tab.
6. Start GTA VI and load your story save.

> [!IMPORTANT]
> The order matters: **VISL first, then the game.** Send VISL again each time you restart the PS5.

> [!TIP]
> Make a copy of your story saves before you try new mods.

## Use the app

Open the VISL icon on the home screen, or go to `http://<PS5-IP>:9470` in any browser on the same network.

| Button | What it does |
| :--- | :--- |
| **L1 / R1** | Change the tab |
| **✕** | Choose |
| **○** | Back |

| Tab | What is there |
| :--- | :--- |
| **Mods** | Every mod with an on/off switch, and the settings of the chosen mod |
| **Community** | Mods from [VISL-Community](https://github.com/Darkjt9/VISL-Community) with pictures and how to use them. Download, update and remove them here while the game is closed |
| **Log** | VISL and game version, mods folder, game state, and the log |

- **New mods start off.** Turn mods on or off *before* you start the game.
- **Settings are kept.** You can change them while the game is closed. The mod gets them the next time it runs.
- **Speed labels** show the script time of a mod: **May lower FPS** from 1 ms a frame, **Lowers FPS** above 3 ms.
- **Clash warning:** the app tells you when two mods want the same thing, such as the same game file or the weather.

With no mod turned on, VISL does not touch the game.

## Community mods

The **Community** tab has mods you can download right in the app, with a picture, a description and how to use each one. They come from [VISL-Community](https://github.com/Darkjt9/VISL-Community).

1. Close GTA VI and open the **Community** tab.
2. Choose a mod and press **Download**.
3. Turn it on in the **Mods** tab, then start the game.

Updates show up in the same tab. Your PS5 needs an internet connection for this.

| Mod | What it does | Original author |
| :--- | :--- | :--- |
| **VI-Emotes** | An emote wheel with dances and music | [skicarver522](https://github.com/skicarver522/VI-Emotes) |
| **Agii's Euphoria** | People react to shots, punches and cars the way hurt people do | [Agnar](https://github.com/Agnaren/agiis-euphoria) |
| **Open All Interiors** | Opens places the story keeps shut | [AvixWinner](https://github.com/AvixWinner/open-all-interiors) |
| **District Logos** | Shows the logo of a district every time you enter it | [clemthohere](https://github.com/clemthohere/district-logos-always) |

**Made a mod?** Share it with a pull request, with your own cover picture. The [guide](https://github.com/Darkjt9/VISL-Community#share-your-mod) shows how.

## Add mods

Give each mod its own folder:

```text
/data/visl/mods/
├── MyScriptMod/
│   ├── my_script.luau
│   └── lib/
├── MyPlugin/
│   └── my_plugin.visl
└── MyPCMod/
    ├── my_mod.asi
    └── my_mod.ini
```

| File | What it is | Works? |
| :--- | :--- | :--- |
| `.luau`, `.lua` | A Luau script | Yes, this is the main kind |
| `.visl` | A native plugin, built for the PS5 from its source code | Yes |
| `.asi`, `.dll` | A mod made for PC | Only some. Most need changes, or have to be built for the PS5 |
| `mods/stream/` | Models, textures and animations | Yes, within the [limits](#limits) |
| Other folders in `mods/` | Files that replace files of the game | Yes, within the [limits](#limits) |

A `.dll` counts as a mod only when it uses `ViceHook.dll` or is made for ScriptHook VI.

**Do not expect every PC mod to work by just copying it.** A PC mod will not work by itself if it reads or patches the code of the Xbox game, uses DirectX, or needs a network connection. If the author shares the source code, [building it for the PS5](docs/native-mods.md) is the better way.

**To remove a mod,** turn it off, close the game, and delete its folder.

## Make mods

This script writes your position to the log every ten seconds:

```lua
vise.on_tick(function()
    vise.wait(10000)
    local me = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
    local x, y, z = vise.native.call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", me, true)
    vise.log(string.format("I am at %.0f %.0f %.0f", x, y, z))
end)
```

Save it as `/data/visl/mods/Where/where.luau`, turn on **Where**, and start the game.

The commands start with `vise.` and are built into VISL. You do not need VISE or a PC version of the game.

| You want to | Read |
| :--- | :--- |
| Make your first mod | [Getting started](docs/getting-started.md) |
| Know what scripts can do | [Scripts](docs/scripts.md) |
| Write C++ or try a PC mod | [Native mods](docs/native-mods.md) |
| Check one function | [Compatibility](docs/compatibility.md) |
| Adjust a mod without editing it | [Fix files](docs/fix-files.md) |

## Status

Current version: **0.2.0**.

| Part | Progress | Notes |
| :--- | :--- | :--- |
| Game commands (natives) | 6,827 found | Called by name or number |
| VISE script functions | 485 of 485 names | A few only answer "not supported", [see the list](docs/compatibility.md#functions-that-say-no) |
| VISE plugin SDK | Hooks, events, natives, drawing | For `.visl` files. Windows `.asi` files cannot hook game code |
| Windows functions | 1,084 | Files, threads, text, pictures, sound, C++ errors |
| ViceHook | 255 work, 40 with limits, 56 do not | Of 351 functions |
| ScriptHook VI | 24 of 41 functions | The most used ones |

The full lists are in [Compatibility](docs/compatibility.md).

## Limits

| What | Limit |
| :--- | :--- |
| One script function without a pause | 60 ms, then VISL stops it. Use `vise.wait` |
| Extra game memory for all mods | 96 MB |
| Native mods | 16 files. Bigger ones share 32 MB of the game's memory |
| Models / animations / replaced game files | 32 MB for each kind |
| PNG pictures of a script | 2048 × 2048 |
| JPEG pictures of a Windows mod | 4096 × 4096, files up to 16 MB |
| Rows in the pause menu | 4 for all mods |
| Radio stations | 5 for all mods |
| Settings | 256 for each script |

**The game's code cannot be read on the PS5.** Mods that search the code for patterns do not work as they are.

## Something is wrong?

1. Open the **Log** tab. The same text is in `/data/visl/payload.log`.
2. Turn off all mods, then turn them on one at a time.
3. Read [Troubleshooting](docs/troubleshooting.md).

## Build from source

You need:

- Clang, LLD and the LLVM tools
- [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk)
- Python 3 with Pillow, NumPy and Capstone
- NASM and Bash

```bash
export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
bash build.sh
```

The result is `ps5/build/visl-small.elf`. Rename it to `visl.elf` if you like.
The build was tested on Windows with Git Bash. On Linux, set `VISL_FONT` to a bold `.ttf` font.

| Folder or file | What it is |
| :--- | :--- |
| `build.sh` | Builds everything |
| `ps5/src` | The core that runs inside the game |
| `ps5/payload` | The payload and the app page |
| `ps5/win` | The Windows part, with ViceHook and ScriptHook VI |
| `ps5/lib` | The script functions, in Luau |
| `ps5/phone` | The phone apps of mods |
| `ps5/data` | Tables: game commands, and marks to find places in other game versions |
| `third` | Luau and the parts of VISE that VISL uses |
| `tools/mkvisl.py` | Builds a `.visl` plugin |

## Documentation

- [Getting started](docs/getting-started.md): your first mod, step by step
- [Scripts](docs/scripts.md): events, input, storage, settings, pictures, files
- [Native mods](docs/native-mods.md): `.visl`, `.asi` and `.dll`
- [Compatibility](docs/compatibility.md): what works, function by function
- [Fix files](docs/fix-files.md): `.fix`, `.game` and `.settings`
- [Troubleshooting](docs/troubleshooting.md): log messages, switches, crashes

## Credits

VISL stands on the work of others. The full list is in [CREDITS.md](CREDITS.md).

| Project | Used for |
| :--- | :--- |
| [VISE](https://github.com/letilav0/VISE) | The script commands, the plugin SDK, and the ViceHook and ScriptHook VI bridges |
| [ViceHook](https://github.com/0x000NULL/vicehook) | The interface many Windows mods use |
| [Luau](https://github.com/luau-lang/luau) | The script engine |
| [FruitBasket](https://github.com/hadobedo/FruitBasket) | The phone apps |
| [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu) | Facts and code about places in the game |
| [Vehicle Forge](https://github.com/zexrox/vehicle-forge) | The list format for added cars |
| [stb](https://github.com/nothings/stb) | Letters and JPEG pictures |
| [Inter](https://github.com/rsms/inter) | The letters of the app |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) | The secure connection to GitHub |
| [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) | Building for the PS5 |

## Licence

VISL is free software under the [GNU GPL-3.0](LICENSE). Parts by others keep their own licences, see [CREDITS.md](CREDITS.md).
