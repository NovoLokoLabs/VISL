# Fix files

A fix file helps a mod run on the PS5 without changing the mod. VISL applies it while the mod is loaded, and the files of the mod stay as the author made them.

Put fix files in `/data/visl/fixes/`. They are plain text.

| File | For | What it does |
| :--- | :--- | :--- |
| `<Mod>.fix` | Scripts | Replaces lines of a script |
| `<Mod>.game` | Windows mods | Gives the mod the few pieces of the Xbox game it looks for |
| `<Mod>~<script>.settings` | Any script | Shows settings in the app before the mod ran for the first time |

`<Mod>` is the name of the mod's folder.

## Script fixes

Example: `/data/visl/fixes/MyMod.fix`

```text
VISL-FIX 1
mod MyMod

# a comment
fix start later, when the world is ready
in MyMod/main
find
|vise.wait(1000)
|start_everything()
with
|vise.wait(20000)
|start_everything()
```

| Line | Meaning |
| :--- | :--- |
| `VISL-FIX 1` | Must be the first line |
| `mod <Mod>` | The mod this file is for |
| `fix <title>` | Starts a fix. The title appears in the log |
| `in <Mod>/<script>` | The script, without `.luau`. A file in `lib` is `<Mod>/lib/<name>` |
| `find` | The next lines that start with `\|` are the text to look for |
| `with` | The next lines that start with `\|` are the new text |
| `# ...` | A comment |

**Rules**

- The text after `find` must be in the script **exactly once**. Different spaces and line ends do not matter.
- One fix can have several `find` / `with` pairs. Either all of them go in, or none.
- If a fix does not fit, the log says `another version, left out`, and the mod runs without it.
- An empty file `/data/visl/no_fixes` turns off all `.fix` files.

## Game files

A `.game` file is for a Windows mod that reads fixed places of the Xbox game. VISL builds a small copy with only the pieces you list, so the mod finds what it expects. Everything else is empty. Writing one takes knowledge of both versions of the game.

```text
# example only, the numbers are made up
image 10000000 65A1B2C3
put 1234560 48 8B 05 ? ? ? ? C3
same 2345000 3456000 8
screen 1280 720
buttons ps
```

Places are in hex and count from the start of the game.

| Line | Meaning |
| :--- | :--- |
| `image SIZE STAMP` | Size and time stamp of the PC program the mod was made for, in hex. Always needed |
| `natives FILE` | The mod's own list of game commands. Each place in it leads to the same command here |
| `put PLACE HEX ...` | Bytes at a place. `?` is 0, `>PLACE` is the distance to another place |
| `same PLACE HERE N` | `N` bytes that always hold what this game has at `HERE`, 256 at most |
| `take PLACE HERE N` | The same, but copied only once, 65,536 at most |
| `hook PLACE HERE HEX = HEX` | A function the mod may hook, and the same one here. `@ID` stands for a game command |
| `hook PLACE pin HEX = HEX` | The function that holds a task of a script. `unpin` lets it go |
| `only PLACE ARG VALUE` | The hook hears only calls whose argument `ARG` (1 to 4) points to `VALUE` |
| `flat PLACE N` | The mod's function takes `N` numbers and gives one |
| `script PLACE STEP HEX` | For a mod that makes things inside the running script |
| `words PLACE` | For a mod that gives texts to the game as objects of its own |
| `art PLACE HEX` | The mod's function that unpacks its pictures |
| `set PLACE OLD = NEW` | Changes bytes of the **mod**, 4 or more. The old bytes must match |
| `screen W H` | The size the mod draws in, 16:9, from 640 × 360 to 1920 × 1080 |
| `buttons ps` | Xbox button names are shown as those of the PS5. One press of L3 + D-pad Left stands for a held View button |

- Only one mod with a `.game` file can run at a time.
- The file `ps5/payload/game.hpp` reads this format and explains each line.
- If a line is wrong, the log gives its number and the reason.

## Settings files

VISL learns the settings of a mod when it runs. With a `.settings` file they are in the app from the start.

Example: `/data/visl/fixes/MyMod~main.settings` for the script `MyMod/main`

```json
[
  {"id": "on", "name": "Turned on", "section": "Main", "kind": "switch", "value": true},
  {"id": "speed", "name": "Speed", "kind": "slider", "min": 0, "max": 10, "step": 1, "value": 3},
  {"id": "look", "name": "Look", "kind": "choice", "choices": ["Red", "Blue"], "value": "Red"}
]
```

- Use the same `id` values as in the script, see [Settings in the app](scripts.md#settings-in-the-app).
- `section` is a heading and can be left out.
- The file only fills the page. The script must still call `vise.settings.add`.
