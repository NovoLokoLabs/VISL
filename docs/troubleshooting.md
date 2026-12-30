# Troubleshooting

## The log

The log is in the app under **Log**, and in the file `/data/visl/payload.log`. The app shows the last 200 lines. The file is written new each time VISL starts, so save it before you send VISL again.

## Common problems

| Problem | What to do |
| :--- | :--- |
| The app page does not open | Check that you saw **VISL ready**. Use port `9470` and the same network |
| A mod is not in the list | It must be in `/data/visl/mods/<Mod>/`. Folders inside folders are not searched, except `scripts` and `plugins` |
| "No script found" | The folder has no file VISL can run. A `.dll` must use ViceHook or ScriptHook VI |
| Mods do nothing | Send VISL first, then start the game. Check that the mod is on |
| A mod does nothing after a copy | Copy it again, and compare the file size. Do not turn off the console right after a copy |
| Settings of a mod are missing | The mod may have none, or it has to run once first |
| "May lower FPS" or "Lowers FPS" | The mod uses much time in each frame. Turn it off if the game stutters |
| Two mods disturb each other | Read the clash warning in the app, and turn one off |

## Messages in the log

| Message | Meaning |
| :--- | :--- |
| `script ran too long without WAIT` | A function used more than 60 ms. Its author must add a pause |
| `... is not on PS5 yet` | The script called something VISL does not have |
| `picture ... is not used by a script, left out` | The full file name is not in the text of a script |
| `fix: ...: another version, left out` | The [fix file](fix-files.md) was made for another version of the mod |
| `mods have taken 96 MB of the game's memory` | The limit for all mods is reached. Turn some off |
| `too many models for now` | The models are over 32 MB together |
| `the script engine is already changed by another payload` | Another payload uses the same place. Restart the game without it |
| `close it and send VISL again` | The map was open while VISL was exchanged. Close it first |

## The game crashes

1. Open the app. It names the mod that was at work, if there was one. That mod is a suspect, not always the cause.
2. Turn that mod off and try again.
3. No name? Turn all mods off, then turn them on one at a time.
4. Still no answer? Use `off.txt`.

When a mod fails and VISL can catch it, the mod is switched off until the game restarts, and the game goes on.

## Turn off parts of VISL

Make the text file `/data/visl/off.txt` and write one or more of these words in it, one a line. Then restart the game and send VISL again. Delete the file to turn everything on again.

| Word | Turns off |
| :--- | :--- |
| `map` | Icons and rows of mods on the map |
| `shop` | Items of mods in shops |
| `story` | Starting story parts, and data tied to a save |
| `crash` | Rules for windows and metal in car crashes |
| `kits` | Added vehicle parts |
| `hold` | Holding on to people, cars and objects made by mods |
| `anims` | Animations of mods |
| `pictures` | Pictures of mods in the game's menus |
| `menus` | Rows in the pause menu |
| `repaint` | New pixels for textures of the game |
| `saves` | Holding back and copying saves for ViceHook mods |
| `watch` | Watching game commands for ViceHook mods |
| `phone` | Rows in the phone's Settings |
| `mouse` | The mouse for ViceHook mods |
| `big` | Mods with a `.game` file |

## Other switches

| File | What it does |
| :--- | :--- |
| `/data/visl/no_fixes` | An empty file with this name turns off all [`.fix` files](fix-files.md) |
| `/data/visl/enabled.txt` | The mods that are on, one name a line. Delete it to turn all mods off |

## Remove VISL

1. Close the game and restart the PS5. VISL is no longer running.
2. Delete `/data/visl/`. This also deletes your mods and their settings.
3. Delete the icon from the home screen.

## Report a problem

Please include:

- your firmware, the game version and the VISL version (the **Log** tab shows the last two)
- the mods that were on
- what you did just before
- the whole `payload.log`
