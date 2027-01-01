# Offline compatibility work

Both experiments are excluded from normal installs. The loader changes do not enable either mod. The tests use local release ZIPs as data. They never execute the supplied plugins. Run the commands below from the repository root.

## BikeLife 1.5

Use the [manual 1.5 ZIP](https://github.com/TheDonBro/TDBBikeLife/releases/tag/1.5). The tools check the archive hash. The compiler expects uncompressed PSIN files named `vehiclecontent.zmt` and `vehiclehandling.zmt` from a matching base game export. None are bundled.

```sh
python -B tools/bikes/check_catalogue.py TDBBikeLife.v1.5.zip
python -B tools/check_rider.py --luau luau
# Only with an existing matching pair. OUTPUT must not exist.
python -B tools/bikes/bike_profiles.py TDBBikeLife.v1.5.zip INPUT OUTPUT
```

The compiler appends seven models to five content lists, builds handling rows and checks the serialized output. It preserves shared references to donor components and rejects duplicate models, incompatible layouts and missing donors. Stock uses the shipped handling data. Optional legacy tuning accepts a JSON file via `--profiles`, for example `{"rmz250b":"wheelie","yz450sm":"hooligan"}`. Quads only accept stock. The tests use synthetic base tables with the seven original bike datasets. No stock vehicles are replaced.

**Registration is incomplete.** Generating the two tables does not publish them. VISL's [model store](../ps5/src/model.h) has no vehicle fragment and metadata registration path for this package. A new model still needs a supported way to register the catalogue, handling, fragments, textures and related metadata together, before the game queries them. The original ASI also depends on PC-specific registration services. The compiler does not install a cache or make a vehicle spawnable.

The [rider companion](bikelife/rider.luau) uses VISL's script API independently of the ASI. Once the player exists it queries one model per tick for seven ticks. A recognized name passes the streaming catalogue, validity and vehicle checks. This does not prove the model can spawn. The same checks run at mount. No model is requested or created.

The adjustment applies to the driver of a supported two-wheeler during a wheelie. Five consecutive level riding frames establish joint axes and contact points. The solver reduces the shift if the hands or feet cannot reach. Four presets cover rearward shift, height, side offset and torso angles. The companion omits quad poses, specialist tricks and procedural sway. The tests use synthetic joints and mocked natives. In-game bone conventions and the five seat ranges still need validation.

`vise.anim.pose.try_add(ped, rows, ttl_ms)` requests a short additive batch. The default is 150 ms and the maximum is 250 ms. A live pose from another writer returns `false, "pose_busy"`. A newer animation can take over. The script leaves its adjustment to expire on dismount or unload so it cannot clear the next animation. Existing pose setters keep their existing behavior.

## Homestead 0.6.0

Use the [manual 0.6.0 ZIP](https://git.gtahub.st/seven/homestead/releases/tag/v0.6.0) and a local build of `ps5/build/winvh.visl`. The host check needs a C++17 compiler, configurable via `CXX`.

```sh
python -B tools/check_homestead.py Homestead-0.6.0.zip
```

The test verifies the archive digest and creates a temporary mod directory. It confirms that the ordinary scanner skips this large DLL, then provides the [experimental profile](homestead/0.6.0.profile) to the existing large-mod path. It exercises discovery, size planning, static linking and all 401 command layouts against a mock host. The host responds with complete, partial and failed results. The command table check uses FNV-1a to detect accidental changes to the original TSV bytes. File names accept Windows case and separators. Deferred media, truncated data and stale tables are rejected. The loader still permits just one large-profile mod at a time.

The image metadata follows [VIModLoader's PC build description](https://github.com/flashierpeak/VIModLoader/blob/2aa644d991f6bea54df35df366b626f3955a3b3d/port/win32/pcimage.h) and the build stamped on the mod's table. The fixed screen dimensions describe the virtual client area. They do not expose the game's open-screen list.

**Keep this profile offline.** Static linking uses inert host symbols. It cannot exercise DLL initialization or validate lookups of PC game internals. [VIModLoader PR 31](https://github.com/flashierpeak/VIModLoader/pull/31) describes separate dependencies for screen state, lights, door records, garages, placed equipment and rendering on an earlier version. [Issue 118](https://github.com/flashierpeak/VIModLoader/issues/118) concerns interactions in 0.6.0. The profile supplies no substitute for those services. A successful import check or menu is insufficient to claim that property interactions work.
