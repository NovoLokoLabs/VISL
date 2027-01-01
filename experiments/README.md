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

## Vehicle streams and property services

Run from the repository root with Python 3.10+, a Luau CLI path and a C++17 compiler in CXX. The converter uses an external checkout of [VIModLoader's conversion library](https://github.com/flashierpeak/VIModLoader/tree/2aa644d991f6bea54df35df366b626f3955a3b3d/payload/convert). Only use reviewed source. The local conversion command builds and runs that C++ library. No upstream binary, model, table or property data is included here.

```sh
python -B tools/bikes/prepare_stream.py TDBBikeLife.v1.5.zip VIModLoader/payload/convert BikeStreams
python -B tools/check_bridge.py --built --bike-cache BikeStreams --assets TDBBikeLife.v1.5.zip Homestead-0.6.0.zip
python -B tools/property_data.py Homestead-0.6.0.zip property_data.luau
python -B tools/check_services.py --luau PATH_TO_LUAU --archive Homestead-0.6.0.zip --cache BikeStreams --built
```

The first and third commands require new output paths. Optional `--base INPUT` on the first uses the matching PSIN pair described above. Run the service checks without `--built` to check the source libraries or with it to exercise the libraries in a freshly built `ps5/build/kit.c`. Omit both asset arguments for synthetic service tests. The game responses are simulated in both cases.

### BikeLife

The local output corresponds to `TDBBikeLife/VISL/` in a mod folder. The converter checks the vertex and index ranges and revalidates geometry after conversion. The 21 PFT files are read through VISL's paged file service. `registry.json` lists file hashes, resource names, paint byte ranges, donors and optional table outputs. It references data in the original archive too. It is a local audit file. The game does not consume that JSON.

The payload reads `bikes.tsv` separately when a script uses `vise.vehicle_addons`. Seven supported identifiers are eligible. Vehicle Forge keeps priority for an existing ID. Within the calling script, a maximum of one candidate per 150 ms is checked against CD image membership, validity and vehicle type. `list()` and `has()` only gain a candidate after all three succeed. Polling removes it when recognition is lost. `bike_status()` returns a copy with each candidate's first failed check, unchecked, unavailable or registered. Registered means recognized by the game. It says nothing about installed paint, handling or rider fit.

Only call `request_bike(id)` from a script tick. It returns a boolean and a status, including unregistered, pending or loaded. Poll pending requests until loaded. Call `release_bike(id)` when done. Requests expire after 12 seconds, on loss of recognition or on script unload. No automatic request or spawn occurs. This path cannot create an absent engine registration. Neither the stock handling nor the 32 MiB drawable path is changed.

### Homestead

A private Luau consumer can load the generated file from its own `lib/property_data.luau` and construct `require("property_services")(require("property_data"), context)`. The PC DLL does not call these functions. The hooks below are application callbacks supplied by the consumer, all returning true only when the condition holds. Missing callbacks block actions.

- `screen()` checks pause, loading, cutscene, fade, phone and `context.screenClear()`. The caller still needs to check other modal UI. This does not read the Windows screen stack.
- `lamp(home, handle, operation, value, g, b)` requires `owns(home)` and `placed(home, handle)`, a live object and one of 28 lamp model IDs. Options are power (boolean), intensity (0 to 1) and rgb (three bytes). Sent means a call succeeded. Visibility and internal lighting still need runtime verification.
- `inspect(home, id)` reads live position, flags and ratios. `door(home, id, ratio)` checks the door list, coordinates if present, ownership and `clear(home, id, ratio)`. It refuses broken and permanently locked doors. Ratios range from -1 to 1. Use string IDs, with eight hex digits for homes and sixteen for doors.
- `survey(home)` returns a read-only iterator over a snapshot. Call once per tick until done. Each call checks up to eight records and only reports candidates within 15 game units. Avoid other snapshot calls during a survey. `garage(home, id, open)` also requires an explicit `shutter(home, id)` confirmation from the consumer. No safehouse in this release has a matching property door list. A nearby door alone is insufficient. This only supports shutters exposed as ordinary world doors.
- Poll a requested operation while appropriate. Door and garage operations return true only after both measured and target ratios agree. A sent unlock waits for a later poll before movement. Repeated commands are suppressed for 2.5 seconds. No background action, ownership inference or save edits run.

The optional [survey script](survey.luau) belongs in its own mod folder with the generated `lib/property_data.luau` and just the candidate file `TDBBikeLife/VISL/bikes.tsv`. It logs registry changes and surveys once when entering a garage radius. It never requests a model, changes a door or lamp, reads saved ownership, or assigns a button. Do not interpret a survey candidate as a verified shutter.

### Tandem Garage and registry checks

The [Tandem companion](homestead_garages.luau) goes in a separate mod directory with the generated
`lib/property_data.luau`. Use the updated payload or include the matching garage_shutters
library in that directory's lib folder. GTA opens and closes each bay through normal proximity.
There is no button, unlock operation, or ownership change. This is an event source for property
scripts, separate from the PC plugin.

Listen for **homestead.shutter** with vise.events.on. The payload has garage, side, id and state.
Left and right face the building from outside. States are opening, open, closing, closed, partial
or unavailable. Direction is inferred from the target relative to the measurement. It does not
prove that a shutter is moving. Losing a reading never implies closed. The reader enters at 18 m,
leaves at 23 m and polls the two verified doors at most five times per second while nearby.
It invalidates readings during pause, loading, phone use or a cutscene.

The updated survey also needs bike_registry in the payload or local lib folder. It reads
CD image membership, validity and vehicle type independently for each model. Compare each result
with the stock donor. A question mark means no usable boolean. A hash mismatch skips the calls.
One model is checked per 200 ms while active, with 30 seconds between passes. Only changes log.
A failed stock control makes the corresponding custom result inconclusive.

Run **python -B tools/bikes/registration.py TDBBikeLife.v1.5.zip BikeStreams --output plan.json**
with CXX set to a host compiler. This checks the pinned package, donor and model keys, and the
paths and digests of 21 fragments and 42 metadata files, plus the optional catalogue and handling pair.
The output is an offline inventory. It neither mounts streams nor registers vehicles. Paint and
handling inputs are processed separately during preparation. Even a complete plan needs an engine
registration provider before the seven custom bikes can be used.
