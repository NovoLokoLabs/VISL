# NovoLokoLabs VISL Core 1

This development branch builds on VISL 0.2.1. It keeps the upstream game runtime, phone app and ViceHook API in one loader. The source includes the compatibility work previously tested in separate builds. Console validation for this combined revision is pending.

## What changed

- Startup logs distinguish early startup, the instance lock and web initialization. Starting a second copy leaves the first instance running. Startup errors go to `/data/visl-startup-021.log`.
- The Windows bridge provides plugin-local file mappings, environment variables, registry values, module resources, window properties, basic regions and monitor information. This state is separate from the host and is cleared on unload.
- The image path accepts read-only memory streams. The bridge tracks up to 64 streams with a combined 16 MiB data budget. The title renderer supports single-line text on a bitmap using VISL glyphs. File and memory sound requests use the existing WAV path.
- Older XInput names share the current controller adapter. `XInputGetCapabilities` reports one connected controller when available, with buttons, sticks and triggers. The new query advertises neither voice nor rumble. Existing button bindings stay in the mods.
- Some Windows calls deliberately return errors, including forced thread termination, unavailable Windows thread timing and COM initialization. Export counts measure API coverage. They cannot establish gameplay compatibility.

## Mod status

| Target | Evidence | Remaining work |
| --- | --- | --- |
| [Kerosene 0.15.6-alpha](https://github.com/ACDevkit/Kerosene/releases/tag/v0.15.6-alpha) | The named imports resolve. A missing executable query can return normally for `Kerosene/Kerosene.asi`. | Confirm UI and worker startup, open and close the menu, then check that unrelated scripts keep ticking. PC-specific features remain limited. |
| [BikeLife 1.5](https://github.com/TheDonBro/TDBBikeLife/releases/tag/1.5) | Named imports resolve. Bitmap titles and WAV dispatch have offline tests. | Custom bike registration, streaming, rider positioning, handling and engine audio need game-specific support. |
| [Homestead 0.6.0](https://git.gtahub.st/seven/homestead/releases/tag/v0.6.0) | Named imports resolve. The stream adapter can decode ordinary supported images. | DLL discovery, the ordinary 32 MiB limit, packed assets and the game's platform-specific interface remain blockers. One loose property JPEG also failed decoding. |

Kerosene logs use the prefix `[Core 1]`. Each of the two registered scripts reports entry and its first wait. A first wait can happen before initialization completes. Check the mod's own ready message and menu behavior too.

## Verification

Run `python tools/check_bridge.py` from the repository root with Python 3 and Clang on a 64-bit x86 host. Set `CXX` to the path of clang++ if necessary. The tests use synthetic inputs and require no game, commercial assets, console or SDK. They cover plugin isolation, mapping lifetimes, registry values, resources, controller masks, missing-module handling, image streams, text output and error paths. Host services such as glyph generation and audio output are simulated.

For a full build follow [the build script](../build.sh). By default the phone and loader link the startup object supplied by the SDK. A developer with a different compatible startup object can provide an absolute path in `VISL_CRT1`. Use a short path without spaces if required by the SDK linker. No startup object ships in this repository.

After building, run `python tools/check_bridge.py --built` to compare the console and emulator export tables for both adapters. The initial Core 1 build has 820 distinct Windows names and 1,176 in the ViceHook variant.

## Bringing in future fixes

1. Record the upstream project, exact revision, license and affected interface. Keep upstream synchronization separate from local adaptations.
2. Check the caller's data layout, return values, ownership and cleanup. Prefer a small adapter that uses VISL's existing services. Report unsupported features accurately.
3. Add a regression case and run both host and compiled-table checks. Compare prior names and verify controller behavior on disconnect and unload.
4. Test changes in story mode before claiming support. Keep saved profiles, private paths, external plugins, SDK objects and game data out of commits.

Core 1 incorporates the upstream 0.2.1 source snapshot `d4774c19101e1a7b9721831d45737b1ed38ffcbe`. [VIModLoader's input support](https://github.com/flashierpeak/VIModLoader/blob/2aa644d991f6bea54df35df366b626f3955a3b3d/port/pe/win_input.cpp) informed the controller compatibility review. VISL implements the [XInput capability query](https://learn.microsoft.com/en-us/windows/win32/api/xinput/nf-xinput-xinputgetcapabilities) with its own pad data.
