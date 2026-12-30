# Scripts

VISL runs [Luau](https://luau.org) scripts. All commands are built in, and you do not need VISE to make or run a script. The commands have the same names as in VISE 1.2.0 and start with `vise.`, so for a description of each function you can use [VISE's documentation](https://github.com/letilav0/VISE/tree/main/docs). This page covers the basics and what is different on the PS5.

## Basics

| Command | What it does |
| :--- | :--- |
| `vise.on_tick(fn)` | Runs `fn` every frame |
| `vise.on_unload(fn)` | Runs `fn` when the script ends |
| `vise.wait(ms)` or `WAIT(ms)` | Pauses the function, 0 to 60,000 ms |
| `vise.log(text)` | Writes a line to the log |
| `vise.timer.after(ms, fn)` | Runs `fn` once, later |
| `vise.timer.every(ms, fn)` | Runs `fn` again and again |
| `vise.timer.cancel(id)` | Stops a timer |
| `require("name")` | Loads `lib/name.luau` of your mod, or a shared library |

VISE's own script libraries, such as `vise_helpers` and `ui_kit`, are part of VISL. You do not have to copy them.

## Game commands

```lua
local me = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
local x, y, z = vise.native.call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", me, true)
```

The second text says what goes in and what comes back:

| Sign | Meaning | Sign | Meaning |
| :--- | :--- | :--- | :--- |
| `h` | A person, car or object | `f32` | A number with decimals |
| `i32` | A whole number | `v3` | Three numbers: x, y, z |
| `u32`, `u64` | A whole number, never negative | `buf` | A buffer, for text and data |
| `b` | true or false | | |

## Controller

```lua
if vise.input.pad_is_down("L1") and vise.input.pad_just_pressed("DPAD_UP") then
    -- your action
end
local steer = vise.input.pad_axis("LX")
```

- **Buttons:** `CROSS`, `CIRCLE`, `SQUARE`, `TRIANGLE`, `L1`, `R1`, `L2`, `R2`, `L3`, `R3`, `DPAD_UP`, `DPAD_DOWN`, `DPAD_LEFT`, `DPAD_RIGHT`, `START`, `TOUCHPAD`. Xbox names such as `A` and `LB` work too.
- **Sticks and triggers:** `LX`, `LY`, `RX`, `RY`, `LT`, `RT`.
- **Keyboard:** the keyboard functions of `vise.input` always answer `false`.

The game uses these buttons as well, so choose a combination.

## Keep data

```lua
local starts = (vise.storage.get("starts") or 0) + 1
vise.storage.set("starts", starts)
```

Each script has its own file in `/data/visl/saves/`. It can hold numbers, text, true/false and tables.

To tie data to one story save, use `vise.gameui.save_get`, `save_set` and `save_reset`. VISL keeps that data beside the save and never changes the save itself.

## Settings in the app

`vise.settings` is an addition of VISL. Your settings appear in the app, and the player can change them while the game is closed.

```lua
vise.settings.add({
    id = "speed", name = "Speed", section = "Main",
    kind = "slider", min = 0, max = 10, step = 1, value = 3,
    on_change = function(v) vise.log("speed is now " .. v) end,
})
local speed = vise.settings.get("speed")
```

| Kind | Extra fields | Value |
| :--- | :--- | :--- |
| `switch` | | `true` or `false` |
| `slider` | `min`, `max`, `step` | A number |
| `choice` | `choices`, 1 to 32 texts | One of the texts |
| `text` | | A text |

- `vise.settings.set(id, value)` and `vise.settings.remove(id)` are there too.
- The value is kept for you. Use `keep = false` if your script keeps it.
- The settings also appear in the game's own Settings menu, under Display. Use `menu = false` to show them only in the app. Text settings are only in the app.
- The function gives back `nil` and a reason when something does not fit.
- For a mod that should also run with VISE on a PC, check `if vise.settings then` first.

## Talk to other scripts

```lua
-- one script
vise.exports.provide("add", function(a, b) return a + b end)
-- another script
if vise.exports.has("add") then vise.log(vise.exports.call("add", 2, 3)) end
```

`vise.events.on(name, fn)` and `vise.events.emit(name, payload)` send messages between scripts and native plugins.

## Pictures

- Put `.png` files in your mod's folder. The limit is 2048 × 2048.
- **Write the full file name in your script**, such as `"icons/star.png"`. VISL loads only the pictures it finds by name in the text of a script. A name put together from parts is not found.
- `vise.gameui.picture_rgba(name, width, height, pixels)` makes a picture from pixels.

## Game files

Put these in the `mods` folder *inside* your mod.

| Place | Files | Notes |
| :--- | :--- | :--- |
| `mods/stream/` | `.zdr`, `.ztyp` | Models. VISL repairs shapes the PS5 cannot draw |
| `mods/stream/` | `.dgtex` | Textures in VISE's format, changed to the PS5 layout by VISL |
| `mods/stream/addon/` | `.zcd`, `.mrf`, `.zfd` | Clips, animation graphs and bone masks |
| `mods/<place>/<path>` | Files of the game | Replaces `<place>:/<path>`. |

- Models, animations and replaced files: 32 MB for each kind, all mods together.
- File names of models and animations: 63 letters at most.
- Files for the Xbox graphics chip work only from `mods/stream/`.
- A replaced file has no effect if the game loads it before VISL is ready.

### Play your own clip

```lua
vise.events.on("vise.vfs.anim_registered", function(e)
    if e.name == "mymod@wave" then vise.log("the clip file is ready") end
end)
-- later
local me = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
vise.anim.play(me, "mymod@wave", "wave", { upper_body = true, secondary = true })
```

## Menus, map and radio

| Command | What it adds | Limit |
| :--- | :--- | :--- |
| `vise.gameui.map.row_add` | A row in the list of the map | |
| `vise.gameui.map.sprite_add`, `style_add` | Your own map icon | |
| `vise.gameui.pause.row_add` | A row in the pause menu | 4 for all mods |
| `vise.gameui.radio.station_add` | A station on the radio wheel. It has no sound of its own | 5 for all mods |
| `vise.gameui.phone.app_add` | An app on the phone | |

## Speed

The app and the log measure the time each mod uses in a frame. A frame at 60 FPS has 16.7 ms.

| Mean time | Label |
| :--- | :--- |
| Under 1 ms | None |
| 1 to 3 ms | May lower FPS |
| Over 3 ms | Lowers FPS |

This counts your script's own work. It does not count what the *game* has to do because of it, such as drawing 50 cars you made.

What works and what does not: [Compatibility](compatibility.md).
