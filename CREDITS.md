# Credits

VISL is free software under the GNU GPL-3.0 (see LICENSE).

- **FruitBasket** by hadobedo, GPL-3.0: the phone host and phone kit in `ps5/phone/`. Changed for VISL on 2026-12-29 (no built-in apps, no store, own folder, one screen for all apps of mods; marked "CHANGED for VISL"). `ps5/payload/tel.hpp` follows its client.
- **Luau** by Roblox Corporation, MIT, based on Lua by Lua.org, PUC-Rio, MIT (`licenses/Luau-LICENSE.txt`): the script engine VISL runs mods with.
- **Inter** by The Inter Project Authors (Rasmus Andersson), SIL Open Font License 1.1 (`licenses/Inter-OFL.txt`): the letters of the app page.
- **stb_truetype** by Sean Barrett, public domain: draws letters from the PS5's own fonts.
- **VISE** by letilav0, MIT: the script commands and Luau libraries VISL follows. Map marks, picture drawing, shop lists, giving items, own cars, story jump, crash windows and the checks of animation files follow its source. Rows in the map's list, rows in the pause menu, the bending rules for metal, weapon and kit rows follow it too; `ps5/third/vise/swf_raster.cpp` and `kit_atlas.cpp` (reading the game's own letters) are its files.
- **VISE's ViceHook and ScriptHook VI bridges** by letilav0, MIT: names, structures and rules of `ps5/win/vh*.h`, `ps5/win/shvi.h` and `ps5/lib/visl_vh.luau`, so that mods made for ViceHook.dll or ScriptHook VI run; the line of `setPerfLog` too. The rows on the phone's Settings screen (`ps5/src/prow.h`) follow VISE's `game_ui.cpp`.
- **Vehicle Forge** by zexrox, MIT: the layout of its car list (`addons.tsv`).
- **ViceHook**, MIT: facts about the layout of the story's data; what `getPluginTime` means (mean of a second, most in one frame) for the speed meter in `ps5/src/meter.h`; how copies of saves and the watching of game commands should behave (`ps5/payload/copies.hpp`, `ps5/src/watch.h`).
- **OpenLeonidaMenu** by James St-Pierre, MIT: facts and code for places in the game, missions too.
- **stb_image** by Sean Barrett, public domain: reads JPEG pictures of a mod (`ps5/win/jpeg/stb_image.h`). Progressive scan lookahead accounting adapted from [stb PR 2068](https://github.com/nothings/stb/pull/2068), with the padding counter bounded to the buffer width.
- **Mbed TLS** 3.6.8 by the Mbed TLS Contributors, Apache-2.0 or GPL-2.0-or-later (`third/mbedtls/LICENSE`): the secure connection to GitHub for the Community tab.
- **Mozilla's root certificates**, MPL-2.0, in the form of the curl project (`third/cacert.pem`): show that it really is GitHub.
