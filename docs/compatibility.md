# Compatibility

What VISL can do, function by function. The state is that of VISL 0.1.0 with GTA VI 01.002.001.

## Overview

| Interface | Functions | State |
| :--- | :--- | :--- |
| Game commands (natives) | 6,827 found | Called by name or number |
| VISE, Luau functions | 319 of 319 names | Some answer "not supported", see below |
| VISE, `VISE::` commands | 166 of 166 names | |
| VISE plugin SDK | Ticks, events, natives, hooks, drawing | Supported |
| Windows functions | 1,084 | See below |
| ViceHook | 255 of 351, and 40 with limits | See below |
| ScriptHook VI | 24 of 41 | See below |

## VISE functions by area

| Area | Names | State |
| :--- | ---: | :--- |
| `vise.on_tick`, `wait`, `log`, `timer`, `events`, `exports`, `storage`, `hot` | 23 | Supported |
| `vise.native`, `vise.memory` | 7 | Supported |
| `vise.input` | 11 | Controller. No keyboard |
| `vise.anim` | 28 | Clips, own clips and poses |
| `vise.audio` | 11 | `.wav` files up to 32 MB. |
| `vise.ui` | 33 | Drawing. The overlay menu does not open |
| `vise.gameui` | 40 | Messages, texts, pictures and save data. |
| `vise.gameui.map` | 7 | Supported |
| `vise.gameui.pause` | 2 | Rows with a page of their own. 4 for all mods |
| `vise.gameui.phone` | 36 | Apps, contacts and messages. Five answer "not supported" |
| `vise.gameui.radio` | 3 | Stations are silent |
| `vise.gameui.settings` | 4 | Supported |
| `vise.item`, `vise.shop`, `vise.modshop` | 22 | Items, prices, and shop entries of mods |
| `vise.wardrobe` | 4 | Supported |
| `vise.weapon` | 20 | Reading and changing |
| `vise.vehicle`, `vise.vehicle_addons` | 11 | Parts, handling, own cars |
| `vise.spawn` | 10 | Control of who appears in the world |
| `vise.story` | 14 | Reading missions and starting story parts. Save a copy of your story first |
| `vise.timecycle` | 14 | Changing colours |

### Functions that say no

These names exist, so a script does not stop, but they do nothing on the PS5:

| Function | Answer |
| :--- | :--- |
| `vise.input.is_key_down`, `is_down`, `just_pressed` | `false`. They are about a keyboard |
| `vise.input.mods_key` | `nil` |
| `vise.ui.on_menu` | Accepted, but the menu never opens |
| `vise.menu.sync`, `poll_cmd` | `false` and `nil`. The VISE menu is not on the PS5 |
| `vise.screen.capture_png`, `save_rgba_png` | `false`, "not on PS5" |
| `vise.gameui.phone.reminder_add`, `reminders`, `message_send`, `feed_post`, `picture_set` | `false`, "not_supported" |
| `set_vehicle_dent_scale` | `false`, "not_supported" |

### Additions of VISL

| Function | What it does |
| :--- | :--- |
| `vise.settings.add`, `get`, `set`, `remove` | [Settings in the app](scripts.md#settings-in-the-app) |
| `vise.modshop.item_picture(item, key)` | The picture of your own item in a shop |

Other VISE hosts do not have these. Check that they exist before you use them.

## Plugin SDK

| Feature | `.visl` | `.asi` |
| :--- | :--- | :--- |
| Log, ticks, events | Yes | Yes |
| Game commands | Yes | Yes |
| Drawing | Yes | Yes |
| Hooks in game code | Yes, 64 for all mods | No |

## Windows functions

| Area | State |
| :--- | :--- |
| Files, folders, `.ini` files | Yes, inside the mod's own folder |
| C++ exceptions | Supported |
| Text, pictures, lines | Supported |
| Sound with `waveOut` | Supported |
| Threads | Yes. They get a part of each frame |
| Network, DirectX, other programs | Not there |

## ViceHook

VISL answers for `ViceHook.dll` 351 functions:

| State | Functions |
| :--- | ---: |
| Work | 255 |
| Work with limits | 40 |
| Unavailable, as in VISE's own bridge | 46 |
| Not there yet | 10 |

`getHookFeature` tells a mod at run time what it can use.

### Work

<details>
<summary>All 255 functions</summary>

| Area | Functions |
| :--- | :--- |
| Scripts and game commands | `scriptRegister`, `scriptRegisterAdditionalThread`, `scriptUnregister`, `scriptWait`, `nativeInit`, `nativePush64`, `nativeExists`, `unloadHandlerRegister`, `eventSubscribe`, `eventUnsubscribe`, `eventEmit`, `scriptSpawnCount`, `scriptSpawnCounts` |
| Input | `keyboardHandlerRegister`, `keyboardHandlerUnregister`, `blockGameInput`, `getPadState`, `getPadKind`, `keyToText`, `keyIsDown`, `holdGamePad`, `inputClaim`, `inputRelease`, `inputConflicts`, `inputClaimsText`, `inputOwnerPush`, `inputOwnerPop`, `inputOwnerIsTop`, `inputOwnerTop` |
| Drawing and pictures | `drawRect`, `drawText`, `drawPoly`, `drawLine`, `beginMask`, `endMask`, `createTexture`, `createTextureFromPixels`, `setTexturePixels`, `drawImage`, `drawImageAdd`, `drawImagePart`, `getImageInfo`, `preloadTextures`, `releaseTexture`, `getTextWidth`, `getTextWidthFont`, `getTextHeight`, `textStyleCreate`, `drawGradient`, `drawBlur`, `clipBegin`, `clipEnd`, `layerBegin`, `layerEnd`, `layerDraw`, `layerFree`, `worldToScreen`, `pictureDictionaryLoad`, `uiPictureSwap`, `uiPictureRestore`, `textureSwapRemove`, `textureReplace`, `textureSwapReads` |
| Loader, settings and log | `memRead`, `memWrite`, `getHookVersion`, `getHookFeature`, `logLine`, `getPluginCount`, `getPluginInfo`, `getPluginTime`, `getHookKey`, `setPerfLog`, `supportBundle`, `configGetInt`, `configGetFloat`, `configGetBool`, `configGetString`, `configSet`, `configVersion`, `modLog`, `configGetStringIn`, `configSetIn`, `configVersionIn`, `modLogIn`, `menuPageAdd`, `menuItemAdd`, `menuItemSet`, `menuPageOpen`, `menuRegistryVersion`, `menuPageList`, `menuPageInfo`, `menuItemInfo`, `menuItemUse`, `menuTakeOpen`, `getHookBuild`, `getGameBuildName`, `gameStoryKnown`, `getNativeCount`, `getLayerName`, `getLogPath`, `getPatterns`, `updatesState`, `updatesAnswer`, `updatesStatus` |
| World and spawning | `gameInView`, `spawnObject`, `spawnVehicle`, `spawnPed`, `spawnPedOutfit`, `worldGetAll`, `worldGetNear`, `poolCapacity`, `raycast`, `gameState`, `cameraViewMode`, `cameraViewModeSet`, `catalogGetError`, `thumbGetError`, `timecycleSet`, `timecycleClear`, `timecycleVarGet`, `timecycleVarSet`, `timecycleVarClear`, `entityOwnerSet`, `entityOwnerGet`, `entitiesOwnedBy`, `animSceneMake`, `animSceneRelease`, `animSceneBind`, `animSceneStart`, `animSceneEnter`, `animSceneState`, `animSceneSet`, `animSceneGet`, `animSceneList` |
| Player, items and money | `giveWeapon`, `giveItem`, `itemCount`, `addStoryCash`, `moneyGet`, `moneyAdd`, `outfitSave`, `outfitApply`, `outfitRelease`, `pedBoneRotationSet`, `pedBoneRotationClear`, `pedBoneTransformSet`, `pedBoneTransformClear`, `pedBonesSet`, `itemInfoAdd`, `itemInfoHas`, `itemPriceAdd`, `itemPriceRemove`, `itemPriceHas`, `wardrobeItems`, `wheelItemAdd`, `wheelItemRemove`, `wheelItemHas`, `pedAmmo`, `pedAmmoSet`, `awardHas`, `pedWorn`, `pedWornRemove`, `pedWornRemoveCategories`, `pedWornKeys`, `pedWornEquip` |
| Vehicles | `getVehicleParts`, `addVehiclePart`, `removeVehiclePart`, `vehicleHandlingSet`, `vehicleHandlingGet`, `vehicleHandlingReset`, `vehiclePlateGet`, `vehiclePlateSet`, `paintNearest`, `vehiclePaintNearest`, `vehiclePedal`, `vehicleSirenTraffic` |
| Story and saves | `getFlowState`, `setFlowRunning`, `getFlowActiveNodes`, `dropHeldSaves`, `autosaveRunning`, `pauseSavesRefused`, `savesState`, `savesInfo`, `savesList`, `savesBackup`, `savesCancel` |
| Phone | `phoneAppAdd`, `phoneAppRemove`, `phoneAppShown`, `phoneAppBadge`, `phoneReminders`, `phoneScreenShow`, `phoneScreenOpen`, `phoneHomeApps`, `phoneFocusedApp`, `phoneHomeGeneration`, `phoneMessageState`, `phoneCall` |
| Map | `mapMarkerAdd`, `mapMarkerAddForEntity`, `mapMarkerMove`, `mapMarkerRemove`, `mapMarkerName`, `mapMarkerColour`, `mapMarkerSprite`, `mapMarkerScale` |
| Screen messages and menus | `showNotification`, `textLabelSet`, `textLabelClear`, `textLabelGet`, `hudPromptPressed`, `hudPromptShown`, `hudPromptDelete`, `hudObjective`, `hudObjectiveClear`, `hudObjectiveGet`, `hudHint`, `hudHintClear`, `hudMessageStatus`, `hudSubtitle`, `hudSubtitleClear`, `hudSubtitleCount`, `hudNotice`, `hudNoticeClear`, `hudTextCardStatus`, `hudTextCardOpened`, `hudTextCardClear`, `pauseRowAdd`, `pauseRowRemove`, `pauseRowPass`, `alertOpen`, `alertUpdate`, `alertPoll`, `alertState`, `alertClose`, `settingsSectionAdd`, `settingsSectionRemove`, `settingsRowAdd`, `settingsRowRemove` |
| Sound and radio | `audioPlay`, `audioPlayAt`, `audioError`, `audioStop`, `audioVolume`, `audioPlaying`, `audioState`, `audioMove`, `radioStationRemove`, `radioStationIcon`, `radioStationTune`, `radioStationNow` |
</details>

### Work with limits

| Functions | Limit |
| :--- | :--- |
| `createFont`, `drawTextFont`, `drawTextStyled`, `drawGameText` | VISL's own letters, plain or bold, for every font |
| `drawImageFrame`, `drawImagePartSdf` | No moving `.gif`, the picture as it is |
| `hudPrompt`, `hudPromptFor` | The button is always D-pad Right |
| `hudTextCard` | Shown, but cannot be opened |
| `pauseRowInfo` | Counts presses. It cannot say if a row is lit or a page is open |
| `vehicleWheels` | Only the radius |
| `vehicleModFits` | Only from the car's list of parts |
| `vehiclePartValue` | Only the player's car |
| `catalogGet` | Only weapons and paints |
| `phoneThreads`, `phoneMessages`, `phoneHomeStatus` | Only messages added by mods |
| `radioStationAdd` | Plays the `.wav` files of the mod while it is tuned in |
| `itemInfoRemove` | The entry stays until the game ends |
| `textureSwapAdd` | Needs the numbers of the PS5 file. Numbers for the Xbox file are refused |
| `updatesCheck`, `updatesList` | No network, so they never find an update |
| `flowRun` | "launch" is refused |
| `pedsDressed` | Looks at four people a frame, so the news comes a little later |
| `weaponStatGet`, `weaponStatSet`, `weaponStatClear` | Only the values VISL knows |
| `getPluginNeeds`, `getModAside`, `turnPluginOn`, `setHookKey` | Accepted, with little or no effect |
| `nativeCall` | Game commands only, not `VISE::` commands by number |
| `holdGameSaves`, `holdPauseSave` | A save is held for 5 minutes at most |
| `savesRestore` | Works when the game is closed |
| `nativeWatch` | 16 commands, 4 watchers each, and not every command |
| `getMouseState` | The PS5 has no pointer, so VISL moves one of its own |
| `thumbGet` | Only pictures made on a PC and copied to the mod's folder |
| `pluginsReload`, `requestPluginReload` | Every 5 seconds at most. A mod that has grown stays as it was |

### Unavailable

VISE's bridge refuses these too:

`presentRegister`, `presentUnregister`, `presentSeen`, `gameFn`, `phoneContacts`, `phoneSims`, `phoneSimThreads`, `mapMarkerInfo`, `rpfModInstall`, `rpfModUninstall`, `rpfModList`, `rpfModJobState`, `rpfModJobOutput`, `rpfModInfo`, `gameAtlas`, `gameAtlasError`, `gameAtlasFont`, `gameAtlasGlyph`, `gameAtlasIcon`, `gameAtlasIconName`, `gameAtlasAt`, `gameAtlasAtError`, `gameAtlasAtGlyph`, `gameAtlasAtIcon`, `gameAtlasSdf`, `gameAtlasSdfError`, `gameAtlasSdfGlyph`, `mapSpriteAdd`, `mapSpriteSwap`, `mapSpriteRestore`, `itemAwardGrant`, `shopItemAdd`, `shopItemRemove`, `shopItems`, `streamFiles`, `scriptList`, `scriptStatics`, `scriptFunctionCall`, `scriptNativeAs`, `gameFieldInfo`, `gameFieldGet`, `gameFieldSet`, `awardAdd`, `awardRemove`, `pedBody`, `pedBodySet`

### Not there yet

| Functions | Why |
| :--- | :--- |
| `hookInstall`, `hookRemove`, `patternFind`, `getGameBase`, `getGameImage`, `getGameVersion`, `gameImageSet` | They are about the Xbox program. Its places mean nothing here, and the PS5's code cannot be read |
| `blockGameKey` | The game does not use a keyboard on the PS5 |
| `captureScreen`, `captureScreenState` | VISL cannot read the finished picture |

## ScriptHook VI

| State | Functions |
| :--- | :--- |
| Work (24) | Log, game name, scripts and waiting, game commands by number or name, ticks, subtitles and help texts, notices, input, pictures, making a person, keyboard and controller handlers. `game_call` reaches only the mod's own functions. `game_build` answers 0 |
| Unsupported, as in VISE (13) | `global_ptr`, `world_get_all`, `entity_ptr`, `static_ptr`, `script_function_call`, `script_object_pin`, `script_object_unpin`, `script_context_enter`, `script_context_leave`, `script_native_task`, `script_task_is_completed`, `game_hook`, `game_unhook` |
| Unsupported on the PS5 (4) | `present_register`, `present_unregister`, `game_image`, `game_find` |

## Game files of mods

| Kind | State |
| :--- | :--- |
| Models `.zdr`, `.ztyp` | Supported |
| Textures `.dgtex` | Supported |
| Clips `.zcd` | Supported |
| Graphs `.mrf`, bone masks `.zfd` | Supported |
| Replaced game files | Supported |
