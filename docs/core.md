# NovoLokoLabs VISL Core

This development branch builds on VISL 0.2.1. It keeps the upstream game runtime, phone app and ViceHook API in one loader. The source includes the compatibility work previously tested in separate builds. Console validation for this combined revision is pending.

## Vehicle and property experiments

[Offline checks, prerequisites and remaining gaps](../experiments/README.md) cover the BikeLife 1.5 catalogue compiler, rider pose adjustments and Homestead 0.6.0 profile. The experiments stay outside the installed mod and fixes directories.

## Asset and input update

The virtual filesystem indexes the BikeLife bike directory, Homestead picture pack and two large property catalogues. Each entry keeps up to 64 bytes and a logical length. Reads beyond the prefix use the existing mod folder transport in 256 KiB pages with the shared 3 MiB cache. Media decoders still receive whole files. Missing pages report a read error. No writable handle can turn a partial asset into a save.

Save overrides take priority over packaged files, including names that differ only in case. Settings load before media. This matters for BikeLife, whose media alone can reach the old cutoff for settings. Homestead's text data totals over 1 MiB, so designs.tsv and furnishings.tsv are read on demand. The regular loader still skips the oversized Homestead DLL and now reports the limit once per scan cache entry.

The XInput 1.3 and 1.4 module handles resolve ordinal 100 and the GetStateEx name to VISL's pad data. This covers the buttons polled by [Kerosene's menu](https://github.com/ACDevkit/Kerosene/blob/v0.15.6-alpha/src/ui.cpp#L1896-L1907). The system Guide button is unavailable. The adapter preserves the existing shortcut settings.

The JPEG decoder now accounts for valid bits left in the buffer when a progressive scan reaches its end marker. A two-block regression test checks pixel values. See [the upstream report](https://github.com/nothings/stb/issues/2075) and [the proposed change](https://github.com/nothings/stb/pull/2068).

## Core 1 baseline

- Startup logs distinguish early startup, the instance lock and web initialization. Starting a second copy leaves the first instance running. Startup errors go to `/data/visl-startup-021.log`.
- The Windows bridge provides plugin-local file mappings, environment variables, registry values, module resources, window properties, basic regions and monitor information. This state is separate from the host and is cleared on unload.
- The image path accepts read-only memory streams. The bridge tracks up to 64 streams with a combined 16 MiB data budget. The title renderer supports single-line text on a bitmap using VISL glyphs. File and memory sound requests use the existing WAV path.
- Older XInput names share the current controller adapter. `XInputGetCapabilities` reports one connected controller when available, with buttons, sticks and triggers. The new query advertises neither voice nor rumble. Existing button bindings stay in the mods.
- Some Windows calls deliberately return errors, including forced thread termination, unavailable Windows thread timing and COM initialization. Export counts measure API coverage. They cannot establish gameplay compatibility.

## Mod status

| Target | Evidence | Remaining work |
| --- | --- | --- |
| [Kerosene 0.15.6-alpha](https://github.com/ACDevkit/Kerosene/releases/tag/v0.15.6-alpha) | All 269 named imports resolve. All 24 loose images decoded. A missing executable query can return normally for `Kerosene/Kerosene.asi`. | Confirm UI and worker startup, open and close the menu, then check that unrelated scripts keep ticking. PC-specific features remain limited. |
| [BikeLife 1.5](https://github.com/TheDonBro/TDBBikeLife/releases/tag/1.5) | All 143 named imports resolve. The file bridge read all 77 bike data files and decoded six loose images. Bitmap titles and WAV dispatch have offline tests. | Catalogue insertion and handling passed on synthetic base tables. Rider contacts passed on simulated joints. The live vehicle registry, streaming, handling, poses and engine audio are unverified. |
| [Homestead 0.6.0](https://git.gtahub.st/seven/homestead/releases/tag/v0.6.0) | All 245 named imports resolve. The file bridge read the pack and both large catalogues. All 53 loose images decoded. | The experimental profile allows discovery and static linking of the 36,812,288-byte DLL. The 401 commands pass mock dispatch. DLL startup, packed picture display and property interactions remain unverified. |

Kerosene logs use the prefix `[Core 1]`. Each of the two registered scripts reports entry and its first wait. A first wait can happen before initialization completes. Check the mod's own ready message and menu behavior too.

## Verification

Run `python tools/check_bridge.py` from the repository root with Python 3 and Clang on a 64-bit x86 host. Set `CXX` to the path of clang++ if necessary. The tests use synthetic inputs and require no game, commercial assets, console or SDK. They cover plugin isolation, mapping lifetimes, registry values, resources, controller masks, missing-module handling, image streams, text output and error paths. Host services such as glyph generation and audio output are simulated.

For a full build follow [the build script](../build.sh). By default the phone and loader link the startup object supplied by the SDK. A developer with a different compatible startup object can provide an absolute path in `VISL_CRT1`. Use a short path without spaces if required by the SDK linker. No startup object ships in this repository.

After building, run `python tools/check_bridge.py --built` to compare the console and emulator export tables for both adapters. The initial Core 1 build has 820 distinct Windows names and 1,176 in the ViceHook variant.

Optional local release checks use the same compiled host harness. Supply the original ZIPs as arguments to `python tools/check_bridge.py --built --assets`. The check compares all selected data bytes, validates model and metadata headers, and exercises image decoding. It never runs plugins. The three releases above produced 80 data files and 83 loose images in addition to three synthetic image tests. The tests simulate the disk transport. They do not exercise game registration, physics, console timing or the combined plugin budget.

## Related work reviewed

- VIModLoader [save handling](https://github.com/flashierpeak/VIModLoader/pull/114), [ANSI file operations](https://github.com/flashierpeak/VIModLoader/pull/116), [capacity](https://github.com/flashierpeak/VIModLoader/pull/115) and [labels](https://github.com/flashierpeak/VIModLoader/pull/117) informed this review. The file changes here use VISL's own storage model. [Reload protection](https://github.com/flashierpeak/VIModLoader/pull/113) concerns live replacement. VISL already excludes game-profile plugins from its normal reload loop.
- [BikeLife's request](https://github.com/flashierpeak/VIModLoader/issues/109) remains separate from file access. [BikeLife 1.5](https://github.com/TheDonBro/TDBBikeLife/blob/1.5/main.cpp#L8480-L8515) clears the list if its game-specific discovery fails. VISL already has basic per-vehicle handling fields. [GoodLoader's handling adapter](https://github.com/xS3Cx/GoodLoader/blob/14a4c246297256eee74e7c93e407a3084af19592/port/pe/vicehook_handling.cpp) does not supply BikeLife's missing model registry or rider transforms.
- [Homestead PR 31](https://github.com/flashierpeak/VIModLoader/pull/31) and [VIModLoader-HomesteadFixes](https://github.com/rigid94/VIModLoader-HomesteadFixes) cover earlier versions. [Issue 118](https://github.com/flashierpeak/VIModLoader/issues/118) reports interaction problems in 0.6.0. Opening the menu alone is insufficient evidence.
- [Kerosene PR 681](https://github.com/ACDevkit/Kerosene/pull/681) concerns an overlay warning. PC-only features still require appropriate implementations.

## Bringing in future fixes

1. Record the upstream project, exact revision, license and affected interface. Keep upstream synchronization separate from local adaptations.
2. Check the caller's data layout, return values, ownership and cleanup. Prefer a small adapter that uses VISL's existing services. Report unsupported features accurately.
3. Add a regression case and run both host and compiled-table checks. Compare prior names and verify controller behavior on disconnect and unload.
4. Test changes in story mode before claiming support. Keep saved profiles, private paths, external plugins, SDK objects and game data out of commits.

Core 1 incorporates the upstream 0.2.1 source snapshot `d4774c19101e1a7b9721831d45737b1ed38ffcbe`. [VIModLoader's input support](https://github.com/flashierpeak/VIModLoader/blob/2aa644d991f6bea54df35df366b626f3955a3b3d/port/pe/win_input.cpp) informed the controller compatibility review. VISL implements the [XInput capability query](https://learn.microsoft.com/en-us/windows/win32/api/xinput/nf-xinput-xinputgetcapabilities) with its own pad data.

## Optional vehicle and property services

See [local preparation, opt-in APIs and remaining integration limits](../experiments/README.md#vehicle-streams-and-property-services). The loader includes the services. The data, diagnostic script and external plugins remain separate.

The [Tandem reader and vehicle registration checks](../experiments/README.md#tandem-garage-and-registry-checks)
are opt-in. Existing vehicle requests and automatic garage behavior are unchanged.
