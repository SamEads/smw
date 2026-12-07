# Porting smw to the Game Boy Advance with butano: feasibility

December 2026. Against butano 21.10.1 (commit d8e7e19) and this repository at `a8f2bea`.

## Verdict

**Feasible.** Nothing in the game needs hardware the GBA lacks.

- **Art:** it fits the GBA's colour, tile and sprite limits once the converter deduplicates tiles, but `test.json` already uses all 4 background layers.
- **Music:** most of it can be exported by script from `resources/music/compose.py`, and a prototype exporter exists. It needs two gitignored SPC files, loses the SNES echo, needs a higher channel limit or thinner arrangements, and hasn't yet been played through butano's music player.
- **Size:** the finished ROM would be about 1–2 MB of the 32 MB allowed.

**It is not a small port, though.** About 5,100 of the 7,250 source lines are gameplay logic. Most of it carries over with mechanical type changes, except:

- the collision passes in `physicsentity.cpp`, which must be restructured;
- object ownership and type checks, which change throughout.

Those two items are phases 1–2, about 40% of the effort. Everything around the logic has to change too, because the PC build relies on things the GBA doesn't have:

| The PC build relies on | The GBA has |
|---|---|
| a floating-point unit | no FPU (16.78 MHz ARM7, every `float` operation is a library call) |
| a collision pass that checks every object in the level | about 280,000 CPU cycles per frame |
| `new`, STL containers, RTTI, exceptions | 256 KB of slow RAM, and butano builds with `-fno-rtti -fno-exceptions` |
| JSON and PNG files read at runtime | no filesystem: everything is converted at build time |
| a 256×224 view | a 240×160 screen (67% of the area, 71% of the height) |
| any number of layers and sounds | 4 backgrounds, 128 sprites, and audio mixed in software at a CPU cost |

**The one real blocker is collision.** It has to be restructured before the game can run at full speed. Today each moving object scans every object in the level two or three times per tick, using a `dynamic_cast` per object, and does it all in software floats. The busiest moment in `test.json` would need at least 2–4 GBA frames of CPU per game tick, and probably more. After the rework, the estimate is roughly 10–20% of one frame on a normal tick. Every other item is ordinary porting work.

**Rough effort:** 13–24 weeks for one developer working full time, and about 8–15 weeks to a first playable build of `test.json`. See [Plan and estimate](#plan-and-estimate). These are estimates, not measurements.

## Contents

- [Recommended approach](#recommended-approach)
- [CPU: collision and fixed point](#cpu-collision-and-fixed-point)
- [The 240×160 screen](#the-240160-screen)
- [Graphics on butano](#graphics-on-butano)
- [Levels and the asset converter](#levels-and-the-asset-converter)
- [Music and sound](#music-and-sound)
- [C++ runtime and memory](#c-runtime-and-memory)
- [Input, game loop, tools](#input-game-loop-tools)
- [Budgets](#budgets)
- [Plan and estimate](#plan-and-estimate)
- [Decisions for you](#decisions-for-you)
- [Problems found in the current repo](#problems-found-in-the-current-repo)
- [How this was checked](#how-this-was-checked)

## Recommended approach

Keep one codebase with two front ends. Don't rewrite the gameplay in butano.

```
smw_core      actors, particles, physics, room step, camera
              (no SFML, no float, no RTTI, no exceptions, no heap in the update loop)
platform_pc   SFML rendering, audio and input; JSON loading; hot reload; --check; tests
platform_gba  butano: BGs, sprites, HUD, maxmod music and sound, keypad
tools/        PC-side converter: level/project JSON, PNG, WAV and compose.py -> butano assets
```

Why:

- **The PC build stays the place you develop.** The editor, hot reload and `--check` keep working. So do the 40 tests, once `testMusicAndTime` skips missing music files (see [Problems found](#problems-found-in-the-current-repo)). A test run showed the core already builds without SFML: with a 77-line stub replacing SFML, all 36 non-main sources compiled, and the 12 slope and camera tests passed (3,145 checks, 0 failures).
- **The tests become the regression check for the port.** If the PC build also switches to fixed point (recommended), the PC and GBA physics produce the same numbers, apart from trig. The tests then cover both platforms.
- **A butano-only rewrite would cost more** (an estimated 25–40 days for the gameplay alone). It would lose the tests, and the PC version would have to be maintained separately.

The core is plain C++17 with its own small types. Butano compiles it as C++23. That is almost, but not entirely, backward compatible (`char8_t`, rewritten comparison operators), so build the PC target with `-std=c++23` too.

- **Math:** `Vec2`, `Rect` and a `Fixed` scalar (20.12, the same layout as `bn::fixed`, so converting is free).
- **Containers:** `StaticVector<T,N>` and a pool type. Butano's containers aren't available in the PC build, and the shared core shouldn't use `std::vector` (see [C++ runtime and memory](#c-runtime-and-memory)).
- **IDs:** `Button`, `SfxId`, `SongId` and `AnimId` enums, generated by the converter.

## CPU: collision and fixed point

### Collision has to be restructured (blocker)

`PhysicsEntity::move()` loops over `room->objects` and calls `dynamic_cast<Solid*>` on every object. It does this in the X pass (`physicsentity.cpp:208`), the Y pass (`:307`) and the ground-support pass (`:528`). Nested helpers rescan the whole list again (`:114`, `:141`, `:485`). It also recomputes whether each polygon edge is a floor or a ceiling on every call, using a point-in-polygon test that divides. All of this is float.

Measured on the host by replaying `test.json` through the unmodified `physicsentity.cpp`/`solid.cpp` with a counting number type:

- One `move()`: about 950 adds, 173 multiplies, 68 divides, 850 compares and 80–106 `dynamic_cast`s. That is an estimated 53,000–121,000 ARM7 cycles, or 19–43% of a frame, **for one object**.
  - **These counts come from a walker on flat ground.** It never stood on a slope or under a ceiling, so those paths aren't represented.
  - **The cycle estimate is optimistic.** It assumes cheap soft-float calls, but libgcc runs from ROM. It also leaves out about 126 hidden `%` divisions per `move()` (4,000–13,000 cycles).
- `dynamic_cast` takes 59% of all instructions in `Room::step` on the host: an average of 337 casts per tick, 900 at most. At an estimated 300–900 cycles each on GBA, those casts alone take 36–108% of a frame.
- The cost grows with the whole level, not with what is on screen. A level 4× as wide as `test.json` costs 73–161% of a frame per object.
- `test.json` has up to 10 moving objects at once (the player plus 9 enemies or shells). A throw calls `move()` 14–16 times in one tick (`holdable.cpp:246-256`).
- `atan2` runs on every tick for every object standing on a sloped or polyline floor (`physicsentity.cpp:410`), not only when landing.

The fix keeps the current collision behaviour:

1. **Bake static collision offline.** The converter runs the existing `buildTileCollision` (`tilecollision.cpp:202`) on PC. It stores rects and edges in contiguous fixed-point arrays with precomputed flags (floor/ceiling, gradient, slope class, end slack) and a 64- or 128-px column index.
2. **Only visit nearby geometry.** `move()` reads the 1–3 columns its swept box covers. Moving solids (`SineQBlock`, `BlueBlock`) go in their own short list.
3. **Use typed lists instead of `dynamic_cast`.** Butano has no RTTI, so this is required anyway. The existing `GameObject::getCategory()` (`gameobject.h:33`) isn't enough. `QBlock` derives from `Solid` but reports `GIZMO` (`qblock.h:13`), and `Shell` and `BlueBlock` are both `ITEM`. Add a per-kind tag, or keep typed lists of solids, enemies and holdables.
4. **Replace `atan2` with a slope class** computed from the baked gradient.

**Estimate after the rework (not yet measured):**

- **Per `move()`:** about 2,000–4,000 cycles with fixed point.
- **All gameplay logic:** about 10–20% of a frame on a normal tick. A throw tick adds 14–16 `move()` calls, about another 11–23%. Replacing `release()`'s one-move-per-pixel loop with a single swept cast removes that spike.
- **Floats alone aren't enough:** a float build of the same idea, with a broadphase and cached edge flags, measured 39–49 adds and 4 divides per `move()`. That is about 3,500–7,500 cycles at optimistic soft-float costs and 9,000–22,000 at realistic ones, so fixed point is still required.

Effort: about 5–9 days, then re-validation with the slope and level tests.

The alternative is SMW-style per-tile collision probes. They are faster, but `move()` would have to be rewritten and the polygon-based tests would no longer apply. I don't recommend it unless the rework above turns out too slow.

### Float to fixed point

- **Scope:** about 620 `float` tokens in 61 files, 10 `double`. Trig is one `atan2`, one `sin` and one `cos`. There is no `sqrt`.
- **Constants:** 78 distinct tuning constants. 63 of them are dyadic and need at most 7 fractional bits, so they are exact in 20.12. The other 15 (such as `0.1`, `0.15`, `0.2`, `2.6`, `0.9/1.1`) are off by at most 1/4096 px. Don't use SMW-style 1/16 px subpixels: 30 of the 78 constants would change.
- **`bn::fixed` pitfall:** `operator*` truncates both operands to 6 fractional bits before multiplying (`bn_fixed.h:270-280`). For example, the 1/128 slope acceleration (`player.cpp:1008`) becomes 0 when used as a multiplication operand. `operator/` truncates the divisor to 6 bits and multiplies the dividend by 64 (`bn_fixed.h:369-379`). Divisors below 1/64 then divide by zero, and dividends of 8192 or more overflow. Physics code needs explicit full-precision operations:
  - `unsafe_multiplication` for small values;
  - `safe_multiplication` (64-bit) when a position is multiplied;
  - `safe_division` for the remaining polygon divides. Float literals convert by truncation (`bn_fixed.h:95-105`), so non-dyadic constants should be rounded in a `constexpr` helper.
- **Floors:** `fixed::integer()` truncates toward zero. Use `floor_integer()` wherever the code calls `std::floor` on coordinates that can be negative.
- **Parity:** switch the PC build to the same `Fixed` type. A float PC build compared against a fixed GBA build drifts past 0.01 px:
  - within about 17–20 ticks for the non-dyadic accelerations (gravity `0.2`, decel `0.05`, friction `0.07`);
  - within about 100–200 ticks for the non-dyadic speeds (`2.6`, `0.7`).

  So float-to-fixed comparisons can't be exact. Fixed-to-fixed comparisons are exact. Before switching, record trajectories from the current float build to see how far the feel moves.
- **Other changes:** `std::mt19937` with `random_device` (`mathhelper.cpp:5-8`, 2.5 KB of state) becomes `bn::seed_random` or an xorshift. `std::function` in spawn points becomes a switch-based factory.

Effort: 3–6 days for the type and the conversion, plus 3–5 days for parity checks and retuning.

## The 240×160 screen

Width barely changes (256 → 240). Height drops from 224 to 160, and that changes how levels feel.

- The camera holds Mario's feet at the vertical centre (`room.cpp:236`). On GBA that is y=80. A running jump peaks 82 px up (91 px at P-speed), so Mario leaves the top of the screen. The camera only moves up when Mario is on the floor or in a P-meter jump (`room.cpp:202-206`).
- Lowering the resting line alone doesn't work. With the existing +32 follow-down, the player would see only 16 px below Mario while falling (25 px if the offset drops to 23), against 80 on PC. The camera needs new standing and falling behaviour, not just new constants.
- Content placed more than about 100 px above the floor goes off screen in `test.json`: the `sineqblock` orbit at y 207–271 sits at screen y −81 to −1. A koopa at (272, 320) sits under the HUD.
- Spawn, despawn and hearing ranges already derive from `GAME_WIDTH`/`GAME_HEIGHT` and adapt without changes. The HUD already has small-screen branches (`room.cpp:329`, `:345`, `:356`).
- Scaling 256×224 down to 160 lines isn't an option. Only affine layers can scale, they lose flips and are limited to 256 tiles, and software scaling is far too slow.

Work: make `GAME_WIDTH`/`GAME_HEIGHT` per-platform, redesign the vertical camera, add a 240×160 overlay to the editor (it hard-codes 256×224 at `editor/js/renderer.js:270-283`), and audit levels. Effort: 3–6 days, mostly playtesting. It grows with the number of levels designed for 224 px.

## Graphics on butano

The art already meets the GBA's limits; the work is in the converter and the BG/sprite layer.

**Measured on all 122 PNGs:**

- **No partial alpha anywhere,** so alpha maps to palette index 0.
- **Colours per 8×8 tile:** 7 at most. The 4bpp limit is 15.
- **Unique 8×8 tiles after flip dedupe:** ground 61–70, studded 71, stone 203–261, props 19, `hills_light.png` 25. The BG limit is 1024.
- **Colour depth:** reducing to 15-bit colour merges only visually identical pairs, in 10 files.
- **Sprite colours:** 46 distinct colours in total. Sprites need about 4–5 of the 16 sprite palettes. A level needs about 3–5 of the 16 BG palettes (stone/steel alone needs 5).

**Background layers.** The GBA has 4 BGs, and butano asserts if more are shown. `test.json` uses exactly 4: the hills image, two tile layers and a BG HUD. `level0.tmj` would need 5. Either put the HUD in sprites, or have the converter merge adjacent tile layers that have no object depth between them. Merging `test.json`'s two layers costs 17 extra tiles. The converter should reject levels that go over the limit.

**Wide levels.** `test.json` is 192×56 cells of 8×8 px. Butano's "big maps" handle any size up to 2048 cells, in multiples of 32 cells. They use one 2 KB VRAM block per BG and copy one row or column as the camera crosses each 8 px. Map cells are read from the array you give it, so static layers can be `constexpr` ROM arrays and cost no RAM. Layers the game edits at runtime need an EWRAM copy. Pad heights to 64 cells. The camera moves at most 5 px per tick, so one column per BG per tick is enough. No butano example uses a big regular BG; only `tests/big_regular_bg_maps_tests` does. Build a prototype early.

**Tilesets.** A 320×208 tileset is 1,040 raw 8×8 tiles, just over butano's 1024-tile limit. Butano's `regular_bg_tiles` import doesn't deduplicate. The converter must deduplicate (to 61–261 tiles) and write its own 8×8 map cells with flip bits and palette numbers. Butano has no metatile support, so 16×16 metatiles are expanded at conversion time.

**Themes.** Most themes are palette swaps of one image: all 7 studded themes, and most ground and stone themes. They can share tiles and use a different palette in either of two ways:

- build a `regular_bg_item` from the shared tiles and map plus another `bg_palette_item`, as `examples/regular_bgs/src/main.cpp:531-533` does;
- call `regular_bg_ptr::set_palette(...)`. The exceptions are ground/grass (5 of 260 metatiles differ), stone/steel (35 of 180) and stone/lavender (20 of 180). `docs/level-format.md` says "only the colours differ", which isn't quite true. Sharing tiles is optional: storing every theme separately costs only 79 KB of ROM.

**Tile orientation.** Mirror and flip map to the hardware's h/v-flip bits. The 90° rotate flag has no hardware equivalent. No level uses it yet, but the editor can produce it (`z` key). Either bake rotated tiles for the pairs actually used, or reject rotate in GBA mode.

**Parallax.** `camera_ptr` has no parallax factor, so set the BG position by hand each frame: `x = camX * (1 - parallaxX) - offsetX`, from `backgroundlayer.cpp`. Regular BGs always wrap, so clamp the scroll or pad the image. `hills_light.png` (512×432) fits as a 64×64 map.

**Sprites.**

- **Sizes:** every size in use is a valid hardware size.
- **Animation frames:** butano keeps only the current frame of each sprite in VRAM. So Mario's 59 frames (30 KB) and Luigi's 62 (31 KB) don't have to fit in the 32 KB of sprite VRAM at once. Cropping frames to 16×32 halves their ROM size, but isn't needed.
- **Counts:** at most 11 placed objects per screen in `test.json`. With a sprite HUD, that's about 60 of the 128 sprites.
- **Features:** the game uses no blending, rotation or scaling beyond flips. Plain sprites in mode 0 are enough.
- **Origins:** sprite origins are hard-coded in C++ (`player.cpp:181`, `koopa.cpp:25`, ...). The converter needs a table of them.

**Draw order.** `Room::draw` stable-sorts every object by depth each frame (`room.cpp:269-288`). On GBA that becomes BG priority (4 levels) plus sprite z-order. A workable split:

- HUD: priority 0.
- Front tiles, points and shards: priority 1.
- Actors and the main tile layer: priority 2.
- Far tile layers and the parallax image: priority 3.

Butano sorts sprites into layers, one per distinct (BG priority, z-order) pair. There are at most 16 layers by default (`BN_CFG_SPRITES_MAX_SORT_LAYERS`), and butano asserts beyond that. Within a layer the newest sprite is drawn on top. That matches the creation-order tie-break the current code relies on (`room.cpp:274-277`) only if sprites are created in object order. Changing a sprite's z-order later re-inserts it on top. Map depths to a few fixed z-orders, and use `put_above`/`put_below` where order must be restored, for example for a held item.

**HUD.** It is 31 of 160 lines today. Either use `bn::sprite_text_generator`, with the fonts re-laid out as a strip of at least 94 ASCII glyphs, or use an 8-px-grid BG layer as SMW does. Font tinting (`font.cpp:22`) becomes a second palette. Redraw it only when a value changes. Today `room.cpp:318-379` rebuilds it every frame with string lookups and `std::to_string`.

**Colours.** The original GBA screen shows colours darker than a PC monitor, and many GBA games brightened their palettes. Add a brightness/gamma option to the converter and check in mGBA's GBA colour mode or on hardware.

Effort for the BG/sprite/HUD layer on butano: about 3–5 weeks, including the converter's graphics share.

## Levels and the asset converter

**What has to move offline.** The game reads `project.json` and levels with nlohmann json, scans sprite folders with `std::filesystem`, and looks assets up by path string. None of that can run on a cartridge. On ARM32 the JSON tree for `test.json` alone would be about 124 KB, and it grows about 1.3 KB per level column.

A PC converter (C++ reusing `Level::load` and `buildTileCollision`, or Python) writes:

- **Per level:** a header (size, theme, music, time, backdrop colour); tile layers as 8×8 map cells for butano big maps; baked collision with a column index; a spawn table of `{type, x, y, depth}`.
  - **Size of `test.json`'s two layers:** 10.7 KB as metatile indices (about 1.5 KB with LZ77), or 43 KB as 8×8 cells (49 KB padded to 64 rows).
  - **Storage:** butano can't use compressed big maps. Either store the cells uncompressed in ROM (no RAM), or store compressed metatiles and expand them into EWRAM when the level loads. Uncompressed is fine for any realistic number of levels.
- **From `project.json`:** enums for tilesets, themes, objects, songs and SFX, plus a behaviour table per tileset.
- **Graphics:** indexed 4bpp BMPs plus butano `.json` sidecars. They must have the 40-byte header, be stored bottom-up, and have sizes that are multiples of 8. Butano accepts no PNG. Output names follow the same rules as sounds and must be unique across all graphics folders. Many PNG names repeat (`brown.png` in several tilesets, `idle.png` for Mario and Luigi), so prefix them, e.g. `ground_brown`, `mario_idle`.
- **Sounds:** mono 8-bit WAVs with butano-legal names: start with a lowercase letter, only `[a-z0-9_]`, not a C++ keyword. Six of the files the code uses must be renamed:
  - `1up.wav` (starts with a digit);
  - `hurry-up.wav`, `pipe-power-down.wav`, `spin-recoil.wav` and `spin-stomp.wav` (hyphens);
  - `break.wav` (`break` is a C++ keyword).
- **Checks that fail the build:** at most 4 BGs, 1024 tiles per BG, 16 palettes, no unsupported rotate, sprite sizes. When butano runs out of VRAM or palettes, it stops the game at runtime.

Hook it in with butano's `EXTTOOL` Makefile variable (`examples/external_tool`), which runs before butano's own asset step.

The editor and the JSON format stay as they are; the converter runs after the editor. `--check` keeps working on PC, and the same validation can fail the GBA build.

Effort: 9–16 days, including the editor overlay and checks.

## Music and sound

### Music: export `compose.py` to tracker modules

The real soundtrack is `resources/music/compose.py`: 11 looping songs and 3 jingles, built from note scores and 16 BRR samples taken from `resources/doodle.spc`. (`baci_perugina.ogg` is a placeholder.) Butano's music player, maxmod, plays IT/XM/S3M/MOD modules. It can't play OGG, and it can't stream long PCM.

**A prototype exporter works.** `it_export.py` (258 lines, in the session scratch folder, not in the repo) wrote all 14 songs as IT files.

- **Missing instruments:** athletic, intro and credits used stand-ins (glock for the music box, piano for the upright), because the borrowed samples are missing.
- **Comparison with `compose.py`:** rendered on PC with libopenmpt, the modules match `compose.py`'s output without echo, using the same stand-ins. Timing lag is 0 ms (−20 ms for intro), and loudness envelopes correlate at 0.90–0.998. The productionized version would be about 400–500 lines. It reuses `load_instruments`, the `*_score()` functions and `swung()`.

How the features map to IT and maxmod:

| compose.py | IT / maxmod | Loss |
|---|---|---|
| BRR samples, pitch, loops | 8-bit samples, forward loops | 8-bit quantisation |
| ADSR envelopes | IT volume envelopes (≤25 nodes) | piecewise-linear decay (about 1 dB); attacks round to one tick |
| Velocity, part gain | volume column + instrument global volume | 64 volume steps; fine for all but very quiet doublings |
| Stereo pan | instrument and note pan | linear pan law (centre −6 dB instead of −3 dB) |
| Vibrato (fades in) | auto-vibrato with sweep | no 0.16 s delay; speeds up with tempo |
| Swing, strums, triplets | SDx note delays at 24–48 ticks per beat | onsets off by 2–10 ms |
| Intro + looping body | order list + restart position | none. The two rendered body passes are identical, so one pass is enough |
| Hurry versions (×1.2–1.3, same pitch) | `bn::music::set_tempo(1.2–1.3)` on the same module | envelopes and vibrato also speed up |
| Gaussian interpolation | none: maxmod mixes nearest-neighbour | aliasing on high notes and buzz on low ones; add resampled copies per octave |
| SNES echo | not supported | **the biggest audible change**: every song uses some echo, and underground, ghost house, intro and credits use a lot |
| Limiter | none; mix is hard-clamped to 8 bits | quieter mix needed |

**Channels.** Peak simultaneous notes per song:

| Peak notes | Songs |
|---|---|
| 10–15 | map 13, athletic 15, underground 10, castle 15 (when a repeated note cuts the old one), ghost house 15, final boss 14, title 14, intro 13, death 10 |
| 18 | overworld, boss |
| 20–22 | credits 21, level clear 20, fanfare 22 |

Butano defaults to 16 music + 4 sound channels and gives maxmod the total, 20, as the module channel limit (`bn_hw_audio_maxmod.cpp.h:107,121`).

- **Over 20:** a module **stops playing entirely**. At the defaults that's credits, level clear and fanfare (21–23 channels in the prototype).
- **17–20:** a module still plays, but takes the channels sound effects need. A looped note keeps its channel even after it has faded.

Maxmod's shortest fade after a note ends is about 4 ticks. Letting fades finish pushes the peaks to:

| Song | Channels |
|---|---|
| fanfare | 31 |
| credits | 28 |
| overworld, athletic | 26 |
| boss, level clear | 24 |
| final boss | 23 |

Cutting fades short instead can click. The options are in [Decisions for you](#decisions-for-you).

**CPU.** At the default 16 kHz, mixing costs an estimated 1.0–1.3% of the CPU per voice:

- 20–22 voices: about 20–29%;
- 24 music + 4 sound voices: about 28–36%.

Module processing adds about 1–3%, and short 48-sample loops and a 48-ticks-per-beat grid add more. These figures come from reading maxmod's assembly, not from a measurement. Resampling the 32 kHz instruments to about 16 kHz reduces the cost and the aliasing. Measure in mGBA early with `bn::core::last_cpu_usage()`, as `examples/audio_player` does.

**Jingles.** `bn::jingle` is limited to 4 channels, so the level-clear, death and fanfare jingles either play as music once (which stops the level song) or stay as WAV sound effects.

- **As WAVs:** they take about 0.5 MB at 16 kHz mono. Maxmod caps a sample at 2^20 frames (about 66 s at 16 kHz), so the 18.4 s fanfare fits. The butano FAQ still warns that long WAVs can stop early, so test it.
- **As modules:** they need silent rows at the end, or the final chord is cut off when the order list ends.

**ROM.** The music soundbank comes to about 0.25–0.4 MB.

**PCM fallback.** Mono 8-bit PCM would be about 8–14 MiB for the normal versions (intro plus one loop body), or 12–18 MiB with hurry renders. Butano can't stream audio, but there are two workarounds:

- a song up to 2^20 frames (about 78 s at 13 kHz) can play as one maxmod sample;
- longer songs can be cut into chunks triggered from a module, as the butano FAQ describes.

Either way costs about 1–3% CPU instead of about 20–36% for module mixing. The price is ROM, and hurry either needs separate renders or also raises the pitch. This is the fallback if module mixing costs too much CPU.

**Before this can ship:**

- **The borrowed samples are missing.** `compose.py` loads samples from `resources/original_songs_yi` (gitignored) unconditionally (`compose.py:2317-2318`), so it can't render any song from a clean checkout. Intro, credits and athletic use those samples.
- **The modules haven't been through butano's real converter.** They were checked only with libopenmpt. Maxmod "crashes with some songs" (butano FAQ), and IT and maxmod handle note-off differently, so the PC preview isn't exact. Build a test ROM with the real `mmutil` early.
- **The PC game plays `.ogg` files with loop points in seconds.** Either keep generating both formats, or switch the PC player to modules too (libopenmpt).

Effort, building on the prototype (a judgment call):

- **Finishing the exporter:** about 1–1.5 weeks. That covers jingle padding, fades and channel allocation, unrolling short loops, and testing with `mmutil`.
- **Replacing the borrowed instruments,** if needed: 1–2 days.
- **Arrangement and listening passes:** 1–2 weeks.

### Sound effects

- Only 18 of the 41 WAVs are used by code: 16 `Sound::play` sites, all string paths. As 8-bit mono at 10.5–18 kHz they total 65–113 KB (about 83 KB at 13 kHz).
- `Sound::play(path, vol, pitch)` maps to `sound_item.play(volume, speed, panning)`. Volume can't change after a sound starts, and there's no loop flag.
- SFML plays unlimited simultaneous sounds; butano allows 4 sound channels by default. Give each sound a priority (`play_with_priority`): jump, spin and 1-up high; kicks and scuttle low.
- Butano queues at most 9 audio commands per frame by default and stops the game with an assert beyond that. Merge identical sounds triggered in the same tick, use the `*_optional` play variants, or raise `BN_CFG_AUDIO_MAX_COMMANDS`.

Effort: 2–4 days, including the music player back end.

### Music player logic

`MusicPlayer`'s state machine (`musicplayer.cpp`) is portable:

- **Loops:** loop seconds become the module's restart position.
- **Hurry:** for songs with a hurry version, call `set_tempo` after `play()`, because `play()` resets tempo and pitch to 1. The "faster and higher" fallback is `set_tempo(1.25)` plus `set_pitch(1.25)`. Per-song `pitch` is `set_pitch`.
- **Position:** `bn::music::position()` is an order index, not seconds. Restarting the song after hurry, as the code already does, maps cleanly.

## C++ runtime and memory

**Butano's build settings:**

- **Language flags:** `-std=c++23 -fno-rtti -fno-exceptions -ffast-math`. Code is Thumb by default. Functions declared with `BN_CODE_IWRAM` and defined in a `*.bn_iwram.cpp` file are compiled as ARM code into fast IWRAM. The shared core needs a version of that macro that is empty on PC.
- **Heap:** `new` and `malloc` work, through a best-fit allocator over leftover EWRAM. The butano FAQ calls it slow.
- **Containers:** butano's own containers have fixed capacity and assert when full. Butano has no `std::function` and no ordered map, and `bn::unordered_map` needs a power-of-two size.

**What fails to compile in smw today:**

- 6 files use `dynamic_cast` (12 sites).
- 3 loader files throw (level, project, sprite). The throws move to the PC tools.
- `std::filesystem`, `iostream`, nlohmann json and `std::chrono` are used in loaders, `Timer`, the profiler and the file watcher. All of these are PC-only.

Even with `-fno-exceptions`, standard containers and `std::function` still pull in libstdc++'s throw helpers. `room.o` references five of them. Butano links with `-nodefaultlibs` and warns that standard classes may not work. The shared core should therefore avoid `std::vector`, `std::string` and `std::function` in favour of its own fixed containers. Header-only templates such as `<algorithm>` and `<type_traits>` are fine.

**Allocation.** Every object is a `unique_ptr` in one vector (`room.h:47`), and spawning allocates. Replace this with fixed pools per kind. **Keep creation order:** objects step in vector order, and same-depth draws rely on it (`room.cpp:274-279`). A free-list that reuses low slots would silently change behaviour. Raw pointers between objects (`Holdable::holder`, `Player::held`) need the same lifetime rules they have now. The per-frame allocations in the draw path are all SFML code and disappear.

**Memory (measured sizes on ARM32):**

| Object | Size |
|---|---|
| `GameObject` | 32 B |
| `PhysicsEntity` | 80 B |
| `Enemy` | 156 B |
| `Holdable` | 200 B |
| `Player` | 212 B |
| `Solid` | 60 B |

A full object set (player, 16 actors, 32 particles, 64 dynamic solids) is about 10 KB. **Butano puts static data in IWRAM by default.** Declare the pools with `BN_DATA_EWRAM` (empty on PC), or allocate them once on the heap. In EWRAM that is about 4%; left in IWRAM it would use about a third of the 32 KB. Levels stay in ROM.

IWRAM (32 KB) holds the stack, default static data, butano's sprite tables, the division routines and maxmod's mix buffer (about 1 KB). Only the collision inner loop is worth putting there as ARM code: `PhysicsEntity::move` is about 7.4 KB in ARM mode.

**Code size.** Gameplay is about 46 KB of Thumb code, so ROM space is not a concern.

## Input, game loop, tools

**Input.** Key use today, all in `player.cpp`:

| PC key | Action | GBA |
|---|---|---|
| X | jump | A |
| Z | run, grab, throw | B |
| C | spin jump | R (as in Super Mario Advance 2) |
| LShift | Mario/Luigi swap | Select |
| arrows | move, duck, look up, climb | D-pad |
| (none) | pause (new) | Start |

L is spare. `Keys::held/pressed/released` map directly to `bn::keypad`. Butano has no built-in soft-reset combo; copy `games/butano-fighter/src/bf_keypad_shortcuts.cpp`.

**Game loop.** Already fixed-tick and frame-based. On GBA, one `bn::core::update()` per tick. Render interpolation, `Timer`'s wall clock and the window code go away; `pixelLerp` with alpha 1 already returns `floor(current)`. The game runs 0.45% slower than 60 Hz. The level countdown already counts frames, 45 per unit (`room.cpp:13`).

**Overruns.** Butano normally mixes audio at the end of `core::update()`. If game logic overruns a frame, the V-Blank interrupt mixes that frame instead (`bn_core.cpp:343-348`). So an overrun shows up as slowdown, not as an audio glitch. `bn::audio::set_update_on_vblank(true)` mixes in the interrupt on every frame, which butano says reduces audio noise at the cost of V-Blank time.

**Tools that stay on PC:** hot reload, `--check`, `--at`, `--mute`, the editor and the profiler. On GBA, `--at` and the level argument become a debug level-select, and `--mute` an option. Butano's `BN_CFG_KEYPAD_LOG_ENABLED` plus `core::init(keypad_commands)` replay recorded input, which is useful for comparing GBA and PC runs.

**Build and CI.** Butano needs devkitARM or the Wonderful Toolchain, plus Python. The butano FAQ says the Wonderful Toolchain's `mmutil` handles more songs. CI can build the ROM in the devkitPro Docker image and keep the host `ctest` job. There is no `.github` directory today.

## Budgets

| Resource | Available | Estimated use | Notes |
|---|---|---|---|
| CPU per frame | 280,896 cycles | logic about 10–20% after the rework (more on throw ticks); audio about 20–36% at 20–28 voices plus 1–3% module processing; butano's own work not yet measured. Together that could reach 30–60%. | current collision design: at least 2–4 frames per tick. Measure early. PCM music is the fallback if audio costs too much. |
| ROM | 32 MB | about 1–2 MB | graphics and levels about 0.1 MB, music about 0.25–0.4 MB, SFX 0.1–1 MB, code about 0.2 MB |
| EWRAM | 256 KB | object pools about 10 KB (with `BN_DATA_EWRAM`), editable map layers, butano heap | JSON loading disappears (its tree would be about 124 KB on ARM32 for `test.json`, modelled) |
| IWRAM | 32 KB | stack, default static data, butano tables, maxmod mix buffer about 1 KB, optional hot collision code 7 KB | log `bn::memory::used_static_iwram()` in the first ROM |
| BG VRAM | 64 KB | about 19 KB for `test.json` | two big-map tile layers at 2 KB each, hills 64×64 map 8 KB, HUD map 2 KB, about 5 KB of deduplicated tiles |
| Sprite VRAM | 32 KB | about 10–24 KB | butano keeps only current frames resident |
| BGs | 4 | 4 in `test.json` (hills, 2 tile layers, HUD) | HUD in sprites or layer merge frees one |
| Sprites (OAM) | 128 | about 30 + HUD | |
| BG / sprite palettes | 16 / 16 | 3–5 (up to 12) / 4–5 | |
| Audio channels | 32 max (butano default 20 = 16 music + 4 SFX) | music 10–22 (23–31 with full fades) + SFX 4 | see Decision 6 |

## Plan and estimate

Estimates are for one developer, full time, with ranges. Phases 1–3 can be interleaved, but with one developer that doesn't shorten the total.

| Phase | Work | Days |
|---|---|---|
| 0. Bring-up | Toolchain, butano template, a ROM that shows a big-map BG, a sprite and a song; CI; log CPU and memory in mGBA. Benchmarks of soft-float, `dynamic_cast` and a fixed-point prototype of the baked-edge `move()` on `test.json` geometry. Make the tests pass on a clean checkout. | 4–7 |
| 1. Shared core (on PC) | `Vec2`/`Rect`/`Fixed`, `Button`/`SfxId`/`SongId`/`AnimId`, typed lists instead of `dynamic_cast`, order-preserving pools, POD spawn table, loaders moved to tools. PC build and tests stay green throughout. | 15–25 |
| 2. Collision and fixed point | Baked edges and column index, slope class instead of `atan2`, switch to `Fixed` on both builds, trajectory recorder, parity checks, retuning | 11–20 |
| 3. Converter | Levels, `project.json`, PNG to BMP+json, tile dedupe and theme palettes, layer merge, sprite tables and origins, fonts, WAV conversion, build-time checks, editor overlay and checks | 9–16 |
| 4. Butano front end | Big-map BGs and parallax, sprites with priority and z-order, HUD, music and sound back end, input, pause, debug level-select | 11–21 |
| 5. Music | Production IT exporter, channel budget and thinning, release handling, jingle padding, testing with real `mmutil` on mGBA/hardware, replacing the borrowed instruments if needed | 10–20 |
| 6. Screen and tuning | Vertical camera, HUD layout, level audit for 160 px, GBA colour check, playtesting | 5–10 |
| **Total** | | **65–119 days (about 13–24 weeks)** |

**First playable build of `test.json`** (no music polish, rough camera): phases 0–2 (30–52 days), the level and graphics parts of 3 (about 6–11), and the BG/sprite/input parts of 4 (about 6–12). About 42–75 days, or **8–15 weeks**.

**What could change the estimate:**

- If big regular maps or maxmod modules misbehave in the first ROM, add time for hand-rolled map streaming (`examples/dynamic_regular_bg`) or module fixes.
- If CPU measurements come in worse than estimated, add time for thinning arrangements, lowering the mixing rate, or putting more code in IWRAM.
- More levels mostly add level-audit time for the 160 px screen, not engine work.

## Decisions for you

1. **Keep the PC build as the main development target?** Recommended, and the plan assumes it.
2. **Fixed point on PC too?** Recommended. Physics then matches exactly on both platforms, but the feel shifts slightly from today's float version.
3. **Collision:** keep the polygon/polyline shapes with a baked broadphase (recommended, keeps the tests), or switch to SMW-style tile collision (faster, rewrite)?
4. **Camera and levels for 160 px:** new resting line and upward follow during jumps? Which levels get re-laid out?
5. **HUD:** sprites (keeps the current layout, frees a BG) or an 8-px-grid BG layer (SMW style, frees about 28 sprites)? Should it be slimmer than 31 lines?
6. **Music:**
   - (a) Raise the limit to about 24 music channels and cut note fades short (more CPU, possible clicks).
   - (b) Let fades finish. That needs up to 31 channels, which doesn't fit with 4 SFX under maxmod's 32, so overworld, athletic, credits and fanfare need thinning anyway.
   - (c) Thin overworld, boss, credits, level clear and fanfare to 16.
   - (d) Fall back to PCM for some or all songs: 8–18 MiB of ROM, about 1–3% CPU.

   Is losing the echo acceptable?
7. **Borrowed samples:** can the `resources/original_songs_yi` SPCs be added, or should those instruments be replaced?
8. **The `.tmj` levels** (`level0.tmj`, `level1.tmj`, 192 tiles wide, 2–3 tile layers plus an image layer, so 3–4 BGs): future content or dead? The game can't load them today (it only reads `.json`, version 1).
9. **Rotate flag:** bake rotated tiles, or disallow rotate in GBA mode?
10. **Character swap:** a player feature (on Select) or a debug key?

## Problems found in the current repo

These affect the PC version today, independent of the port.

- **Tests fail on a clean checkout.** `tests/level_tests.cpp:1839-1853` opens every song in `project.json`. 18 of the 19 files are gitignored build outputs (`/assets/music`), so `smw_tests` exits 1 without them. They can't be regenerated without the gitignored borrowed SPCs either. Making the test skip missing files is about half a day.
- **`compose.py` can't render any song from a clean checkout,** because it loads both borrowed SPCs unconditionally (`compose.py:2317-2318`).
- **Every `move()` scans every object, including all level collision** (see [CPU](#cpu-collision-and-fixed-point)). On PC this is fast enough, but per-tick cost grows with level length, about 4.2× for a level 4× as wide.
- **`docs/level-format.md` says themes differ only in colour.** Grass, steel and lavender also differ in some tiles.
- **Long sound effects already in the repo aren't used.** `level-clear.wav`, `death.wav` and `final-boss-fanfare.wav` (`compose.py` outputs) are committed, but nothing in `src/` plays them.

## How this was checked

Three background jobs produced the findings. Each finding was then checked by a separate agent instructed to disprove it:

1. **Code survey:** five readers covered rendering, physics/CPU, runtime/memory, assets, and audio/input/loop. Each was followed by a checker that reopened the cited lines and re-ran the measurements.
2. **Butano research:** three agents read the butano source (core/memory/build, graphics, audio/input), and a checker tested 47 of their claims: 41 confirmed, 6 corrected.
3. **Music:** one analysis of `compose.py` and maxmod, plus a checker: 22 claims confirmed, 7 corrected.

The numbers in this report use the corrected values.

**Measured:**

- the PNG, tile, colour, palette and sprite statistics;
- level and object counts and layer overlaps;
- the collision operation counts (by replaying the real `physicsentity.cpp` on the host, with a walker that stayed on flat ground);
- `dynamic_cast` and allocation counts;
- ARM32 object sizes and Thumb code sizes (clang targeting `thumbv4t`);
- the `-fno-rtti`/`-fno-exceptions` compile failures;
- the headless test run against the SFML stub;
- WAV and OGG properties;
- note polyphony, timing grids and loop structure of every song;
- the prototype IT export and its comparison renders.

**Estimated, not measured on GBA hardware or an emulator** (no mGBA or devkitARM was available):

- all cycle costs: soft-float, `dynamic_cast`, the maxmod mixer, the collision after rework;
- butano's own CPU and IWRAM use;
- whether the generated modules play correctly through the real `mmutil` and maxmod;
- all effort figures.

Phase 0 measures what it can early: maxmod's mixing cost, butano's own CPU and IWRAM use, and benchmarks of soft-float, `dynamic_cast` and a prototype of the reworked `move()`. The full collision cost can only be confirmed after phase 2.

A final review pass checked this report against the raw findings and the butano source, and its corrections are included.
