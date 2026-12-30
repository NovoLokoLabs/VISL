# Getting started

Make a small script mod, run it, and read its log. You need a working VISL, see [Install](../README.md#install).

## 1. Make the folder

A mod is a folder in `/data/visl/mods/`. The name of the folder is the name in the app.

```text
/data/visl/mods/Hello/
└── hello.luau
```

VISL looks for files here:

| Place | What VISL does with it |
| :--- | :--- |
| `<Mod>/*.luau` | Runs each file as a script |
| `<Mod>/scripts/*.luau` | The same |
| `<Mod>/lib/*.luau` | Does not run it. Your scripts load it with `require` |
| `<Mod>/*.visl`, `*.asi`, `*.dll` | Loads it as a native mod |
| `<Mod>/plugins/` | The same |
| `<Mod>/mods/` | [Models, animations and game files](scripts.md#game-files) |

One single `.luau` file directly in `mods/` works too.

## 2. Write the script

```lua
vise.log("Hello is loaded")

local shown = false
vise.on_tick(function()
    if vise.input.pad_is_down("L1") and vise.input.pad_just_pressed("DPAD_UP") then
        shown = not shown
        vise.log(if shown then "text on" else "text off")
    end
end)

vise.ui.on_hud(function()
    if shown then
        -- x, y, text, size, then red, green, blue, alpha from 0 to 1
        vise.ui.draw_text_px(80, 80, "Hello from VISL", 40, 1, 1, 1, 1)
    end
end)
```

- `vise.on_tick` runs your function every frame.
- `vise.ui.on_hud` runs every frame too, and is the place to draw.
- `vise.log` writes to the log, up to 256 letters a line.

## 3. Run it

1. Close the game.
2. Copy the folder to `/data/visl/mods/`.
3. Open the app and turn on **Hello**.
4. Start the game and load your save.
5. Hold **L1** and press **D-pad Up**.

## 4. Read the log

Open the **Log** tab, or get `/data/visl/payload.log` with FTP. You should find your `Hello is loaded` line. If the script has a mistake, the log shows the line number and the reason.

## 5. Change it

Copy the new file over the old one, then restart the game.

## Tips

- **Wait for the player.** The world may not be ready when your script starts. The test mods of VISL wait 20 seconds after the save is loaded.
- **Pause in long work.** One function may run for 60 ms at most. Call `vise.wait(0)` in long loops.
- **Protect risky calls** with `pcall`, so that one mistake does not stop the rest of your script.

Next: [Scripts](scripts.md) or [Native mods](native-mods.md).
