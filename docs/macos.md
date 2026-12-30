# macOS (Apple Silicon)

Tried on an M1 Max with macOS 27.2, Xcode's clang, Homebrew `cmake`, `ninja`,
`ghidra` 12.2, `molten-vk` and `vulkan-loader`.

## Status (2026-12-09)

| Item | State |
| --- | --- |
| Translate the game, build `build/dra2` for arm64 | Works |
| Graphics-card renderer (`gpu-present`, paraLLEl-GS on MoltenVK) | Works |
| Native VU1 program `f091cd9ee4c393ca` (the only one in the game) | 16 of 16 captures match the interpreter |
| Title, main menu, character select | 60 frames/s with scripted input |
| Without the native VU1 program | 11-22 frames/s in the 3D menu scenes |
| Starting a match | Multiplayer and single player reach the arena at 60 frames/s (scripted input) |
| Single player, 5 runs after the freeze fix | No freeze; the character moves with held directions |
| Widescreen (16:10, 16:9, 21:9, 32:9) | 3D view widens, health bars and menus keep their shapes |
| Resolution 2x (1280x896) | Same speed as 1x. The 2026-12-09 picture changes were not slower in a side-by-side run (both runs shared the graphics chip with a second copy of the game) |
| Resolution 4x (2560x1792) | Renders correctly but at 38-44 frames/s in a match on an M1 Max, with the graphics chip at 97-100% (experimental) |
| Picture at 2x and 4x | No dither dots, textures at full detail, sharper scaling to the screen (see below). Checked in captured frames, not yet judged in play |
| HD texture pack (2x and 4x) | Loaded: about 130-180 textures per run (menus, icons, text, characters, arenas) are swapped for the pack's 4x versions, matched by PCSX2's names. Looked at in captured frames of the menu, character select, versus screen, a fight, the arena select and the autosave notice, also with `textures = original`; it stays off at `1x`. Frame rate in the fight with and without the pack: no difference beyond the noise. Not checked: a whole match, graphics memory in a long session, and play by eye |
| Sound | Music, effects and voices play. In a test fight 305 of 307 sound requests got a voice (41 of 335 before `0049`); checked from traces and recordings, not by ear |
| Controllers | A DualSense works in play. The game asks for vibration since `0051`; not confirmed on a real controller |
| Finishing a match | A single-player knockout match reached the results screen, `CONTINUE?` and the next match |
| Saving | A save file is created and loads on the next start |
| Practice, Options | Practice reaches a match; Options (audio, controller) opens |
| Full screen at start | Works when double-clicked: fills the screen below the notch at 3456x2168, 60 frames/s in a match |
| Cmd+F, F11 | Toggle on every press since 0047 (before, every other time); checked by pressing them from inside the game |
| Picture shapes (Cmd+0 to Cmd+5) | Work while playing |
| Other arenas | Locked on a new save; not tried |
| Video decoding (FFmpeg) | Turned off |
| Four fighters on Lava Lake and in the boiler arena (2026-12-26) | 57-60 frames/s, mostly 60, in windowless runs of the profile-guided build; not yet judged in play |

## Picture and sound options

The app and `Play DRA2.command` read `settings.txt` in the folder above this
repository. The same options are environment variables, which win over the
file.

| Setting | Variable | Values |
| --- | --- | --- |
| disc | `DRA2_ISO` | path of the PS2 disc image |
| aspect | `DRA2_ASPECT` | `auto`, `4:3`, `16:10`, `16:9`, `21:9`, `32:9`, `W:H` |
| resolution | `DRA2_RESOLUTION` | `1x`, `2x`, `4x` |
| window | `DRA2_WINDOW` | `fullscreen`, `720p`, `1080p`, `1440p`, `4k`, `WxH` |
| refresh | `DRA2_REFRESH` | `auto`, `keep` (see "Smooth motion"; `report` only logs) |
| hud | `DRA2_HUD` | `keep`, `stretched` |
| textures | `DRA2_TEXTURES` | `full`, `original` (2x and 4x only) |
| hd_textures | `DRA2_HD_TEXTURES` | `on`, `off` (2x and 4x only). The variable holds the pack's folder, or `off` |
| filter | `DRA2_FILTER` | `sharp`, `smooth`, `pixel` |
| volume | `DRA2_VOLUME` | 0 to 100 |
| vibration | `DRA2_VIBRATION` | `on`, `off` |

While playing: Cmd+F or F11 full screen, Cmd+0 aspect `auto`, Cmd+1 to Cmd+5
for 4:3, 16:10, 16:9, 21:9 and 32:9, Cmd+Q quit.

With `window = fullscreen` the game asks macOS for full screen shortly after
start. macOS drops the request while the screen is locked or another app is in
front, so the game asks again once it is the active app. Leaving full screen
returns to a window of three quarters of the screen.

Widescreen widens the camera's view (`runtime/overrides/dra2_widescreen.cpp`)
instead of stretching the picture. The same file narrows the 2D layer so that
portraits and text keep their proportions; pieces as wide as the screen are
left alone. The community patches for this game
([PCSX2](https://github.com/PCSX2/pcsx2_patches/blob/main/patches/SLUS-21067_568A5C78.pnach),
[OPL](https://github.com/PS2-Widescreen/OPL-Widescreen-Cheats/blob/main/CHT/SLUS_210.67.cht))
were the starting point for where to look.

The pause screen dims the arena with a 3D plane in front of the camera
(`menus\pause\fx_pause_window`, textured with `backdrop_dark`), which is only
wide enough up to about 1.6 times 4:3: at 21:9 and 32:9 a bright strip was left
at each side. The renderer stretches that one draw to the edges of the picture
(`runtime/parallel_gs/dra2_parallel_gs.cpp`, through `patches/parallel_gs/0005`);
4:3 to 16:9 are left as they were.

## Smooth motion

Three things made play stutter, each with its own fix:

- Shaders were compiled when first used, in the middle of a frame: 0.1 to 0.25 s
  each with an empty system cache (first run after a macOS update or a new
  build). paraLLEl-GS also precompiles 3736 variants in the background, which
  kept 5 cores busy for over two minutes then. Now that precompile is off, and
  the shaders the game really uses are compiled together before it starts
  (`runtime/parallel_gs/dra2_shader_list.cpp`, through
  `patches/parallel_gs/0006`). A built-in list covers what test runs used; a new
  one is added to `.cache/shaders.txt` (`DRA2_SHADER_LIST`) and compiled at
  start from then on.
- The screen loop ran on its own 60 Hz timer, beside the game's: about one frame
  in ten was shown twice or not at all. It now shows each game frame once, when
  it is ready (`patches/ps2recomp/0055`).
- A 100 Hz or 144 Hz monitor cannot show 60 frames a second evenly. In full
  screen the game asks macOS for 60 or 120 Hz at the same resolution
  (`patches/ps2recomp/0056`); the change is for this program only, so the old
  rate comes back
  [when it ends](https://developer.apple.com/documentation/coregraphics/cgconfigureoption),
  and also on leaving full screen. `refresh = keep` turns this off.

The opposite fault was rushing: after a stretch the Mac could not keep up with,
the overdue frames were delivered back to back and the game ran fast until it
had caught up (up to 153 frames a second in the menus after a slow match). Late
frames are now dropped: the frame schedule moves forward by whole frames, as
[PCSX2's `VMManager::Internal::Throttle`](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/VMManager.cpp)
does (`patches/ps2recomp/0057`). `DRA2_FRAME_STATS=1` prints, every 300 frames,
the frame rate, how long one frame keeps the game thread busy, the longest frame
and how many took over 20 ms (`0058`).

Heavy matches were also slower than 60 frames a second (four fighters on Lava
Lake or in the boiler arena: 17 to 21 ms of one core per frame). The HD texture
copy of video memory is now filled with precomputed addresses (8-bit textures
64 bytes at a time with NEON; checked against the renderer's own upload on random
data), the game thread runs at user-interactive priority (`0060`), and the hot
code can be built with profile guidance, see [Build](#build). With all of it,
hidden runs of both stages hold 57-60 frames a second, mostly 60 (2026-12-26).

## Picture quality

At `2x` and `4x` the renderer does three things the PS2 did not:

- **No dithering.** The game draws each frame in 32-bit colour and copies it,
  with dithering, into a 16-bit screen buffer. The renderer shows the 32-bit
  original instead (paraLLEl-GS "backbuffer promotion"), only when the copy is
  a plain one: a fade or blend keeps the normal path (`patches/parallel_gs/0003`).
- **Full-detail textures** (`textures = full`). The game switches to smaller
  mipmaps at distances chosen for 640x448; with them off, distant surfaces keep
  their detail. `textures = original` brings them back.
- **Sharper scaling** (`filter = sharp`, also at `1x`): Catmull-Rom
  reconstruction plus sharpening that follows
  [AMD's contrast-adaptive sharpening](https://gpuopen.com/fidelityfx-cas/).

### HD texture pack

Besides those, the renderer swaps the game's textures for a fan-made HD pack
made for PCSX2 ("Digimon Rumble Arena 2 (USA) [SLUS-21067] HD Remaster": 1688
DDS files, DXT5, four times the original size, no mipmaps), listed on
[archive.org](https://archive.org/download/pcsx2-hd-texture-packs) and in a
[GBAtemp thread](https://gbatemp.net/threads/digimon-rumble-arena-2-ps2-hd-texture-pack-xbox-button-texture-pack-100-complete-updated-2024.625734/).
It goes in `textures/SLUS-21067/replacements/`, in the folder above this
repository (never in git). `hd_textures = off` turns it off. It is not used at
`1x`, where it would shimmer when shrunk, having no mipmaps (a 1x run shows the
pack stays off; the shimmer itself was not tried).

- **How a texture is found.** PCSX2 names a replacement
  `TEX0Hash-CLUTHash-bits.dds`
  ([GSTextureCache.cpp](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/GS/Renderers/HW/GSTextureCache.cpp),
  [GSTextureReplacements.cpp](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/GS/Renderers/HW/GSTextureReplacements.cpp)):
  an XXH3-64 hash of the texture's 256-byte blocks in video memory, one of its
  palette, and the pixel format, size and alpha rule. paraLLEl-GS keeps video
  memory on the graphics chip and the runtime's own copy gets no uploads in
  this mode, so `runtime/parallel_gs/dra2_hd_textures.cpp` keeps a 4 MB shadow
  of it, fed by the same transfers, copies and palette loads, and hashes a
  texture when the renderer first needs it. `xxhash.h` (0.8.3) is the only
  outside file it needs.
- **What is replaced.** Plain, full textures with one mip level. Frame buffers
  that the game draws into and then samples are not (in practice one texture,
  the supersampled frame). The image goes up as BC3 through a host buffer,
  because the direct memory copy of a compressed texture trips a Metal check
  on Apple GPUs. Texture coordinates keep the original's units.
- **Alpha.** The pack's alpha sometimes passes the original's, by 3% to 80% on
  translucent textures such as cracks and tile patterns. The loader scales a
  texture's alpha back to the original's highest value.
- **2D drawing.** paraLLEl-GS draws sprites and flat 2D pieces on the game's own
  640x448 grid, so atlases do not bleed. That throws the new detail away (the
  autosave notice's text is drawn that way), so a replaced texture turns it off
  for the primitives that use it (`patches/parallel_gs/0004`).
- **Cost.** About 3% of one processor core for the matching before the
  palette-load speed-up; loading about 180 files took 63 ms in total with the
  files in the system's cache. In the fight of a scripted run, with a second
  copy of the game open at 4x on the same graphics chip, two runs with the pack
  gave 35-47 frames/s and two without gave 32-43: no slowdown beyond the noise.
  Graphics memory in a long session was not measured: loaded textures are
  never evicted, and the whole pack is 598 MB on disk.

## Changes needed for macOS

- `CMakeLists.txt`: fetch `sse2neon` on ARM64.
- `tools/compact_register_table.py`: Apple clang took over 20 minutes on the
  generated function table without finishing; as a data table it builds quickly.
- `patches/parallel_gs/0001`: macOS has no `clock_nanosleep`.
- `patches/parallel_gs/0002`: 4x scanout. Apple GPUs report SIMD groups of 4 to
  32 that cannot be pinned, which capped supersampling at 4x; they always run
  32 wide, so 16x is allowed. The scanout shader gained a path that outputs one
  pixel per sample.
- `patches/parallel_gs/0003`: only an opaque, untinted copy of the frame may
  be replaced by its source, so that fades and blends are not lost.
- `patches/parallel_gs/0004`: texture replacement. Hooks in `GSInterface` for
  uploads, copies, palette loads and texture creation, a flag that stops sprites
  and flat 2D triangles from snapping to 640x448 when the texture is a
  replacement, and `triangle_setup` recompiled with it
  (`gs/shaders/triangle_setup_hd.hpp`, from `glslc --target-env=vulkan1.1 -O`).
- `patches/parallel_gs/0005`: a hook through which the application can move a
  triangle before it is drawn (used for the pause backdrop).
- `patches/ps2recomp/0030`, `0032`: did not apply as published (bad paths, and a
  hunk that an earlier patch already contained).
- `patches/ps2recomp/0038`: `DRA2_SCREENSHOT_DIR=<dir>` saves a frame every 5 s.
- `patches/ps2recomp/0039`: `DRA2_VU_DUMP_DIR=<dir>` saves each VU1 microcode image.
- `patches/ps2recomp/0040`: the VU replay check ignores a dead branch target.
- `patches/ps2recomp/0041`: a match stayed on `LOADING...`. The game learns of
  finished disc reads through an IOP-to-EE call, and a second call overwrote the
  first one's data before its handler ran.
- `patches/ps2recomp/0042`: controller port 2 mirrored port 1. It now needs its
  own gamepad.
- `patches/ps2recomp/0043`: aspect ratio, window size, full screen and frames
  above 640x512.
- `patches/ps2recomp/0044`: SPU2 emulation and sound output. The register and
  mixing behaviour follows the
  [PCSX2 SPU2](https://github.com/PCSX2/pcsx2/tree/master/pcsx2/SPU2) as a
  reference. Reverb, noise and pitch modulation are not emulated.
- `patches/ps2recomp/0045`: the keyboard stays active when a gamepad is present.
- `patches/ps2recomp/0046`: sound effects and voices were silent. The sound
  module fetches them from game memory with `sceSifGetOtherData`, which did
  nothing and reported success.
- `patches/ps2recomp/0047`: macOS loses key releases during the full screen
  animation, so the next Cmd+F looked like a held key and was ignored. Also
  retries a full screen request that macOS started and then dropped.
- `patches/ps2recomp/0048`: controllers are read through the macOS Game
  Controller framework, with vibration through Core Haptics.
  `DRA2_TRACE_PAD=1` prints what the game is told and the vibration it asks
  for.
- `patches/ps2recomp/0049`: hit, jump, footstep and many other sounds never
  played. The game gives them the largest `float` as an unlimited hearing
  distance. Squared, that saturates to the PS2's largest value, which this
  computer reads as "not a number", so the distance test always failed. Float
  compares, `MAX.S` and `MIN.S` now follow the PS2, which has no
  [NaN or infinity](https://israpps.github.io/ps2tek/PS2/EE/COP1Timers.html).
  `MAX.S`/`MIN.S` need the game translated again.
- `patches/ps2recomp/0050`: float to integer conversion (`CVT.W.S`) rounded to
  the nearest number; the PS2 always
  [rounds toward zero](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/FPU.cpp).
  This affects the whole game, not only sound.
- `patches/ps2recomp/0051`: the game never asked for vibration. It turns it on
  only if the pad describes its two motors
  [like a DualShock 2](https://github.com/PCSX2/pcsx2/blob/master/pcsx2/SIO/Pad/PadDualshock2.cpp),
  and the runtime answered 1 to every question.
- `patches/ps2recomp/0052`: frames above native resolution were allocated,
  zero-filled and copied several times per frame on their way to the window.
- `patches/ps2recomp/0053`: the `sharp` scaling filter, now the default.
- `patches/ps2recomp/0054`: `DRA2_HEADLESS=1` runs with no window, so that
  tests can run while the display is locked or asleep; frames are saved with
  `DRA2_SCREENSHOT_DIR`.
- `patches/ps2recomp/0055`, `0056` and `patches/parallel_gs/0006`: stutter (see
  "Smooth motion").
- `runtime/overrides/dra2_overrides.cpp`: the screen could freeze at random. A
  DMA wait loop that was interrupted resumed at an address with no translated
  entry, which ended the game's main thread. All four such loops are covered.
- Set `GRANITE_VULKAN_LIBRARY=/opt/homebrew/lib/libvulkan.1.dylib`. A
  `DYLD_*` variable is dropped when a system tool sits between it and the game.

## Controls

Pair a controller over Bluetooth or plug it in, before or during the game:
DualSense, DualShock 4, Xbox, Switch Pro and other controllers that macOS
supports. The first one is player one, the second player two. Buttons are where
they are on a PS2 pad. The small button on the right (Options, Menu or +) is
Start; the one on the left (Create, Share, View or -), or a click on a Sony
touchpad, is Select. `vibration = off` keeps the motors still. A gamepad that
macOS does not support is still read through raylib, without vibration.

The keyboard works for player one at the same time. As read by
`ps2xRuntime/src/lib/ps2_pad.cpp` (this differs from `controle.md`):

| PS2 | Keyboard |
| --- | --- |
| D-pad | Arrows or WASD |
| Cross / Circle / Square / Triangle | X (or Space) / C (or Esc) / Z / V |
| Start / Select | Enter / Tab |
| L1 / R1 | Q / E |
| L2 / R2 | Left Shift / Right Shift |

Memory card saves go to `game/mc0/`. On the first start the game asks whether
to create a save data file with **No** highlighted: press Down for **Yes**,
then Cross. After that it loads and saves by itself.

## Build

Follow the commands in `CLAUDE.md`, with these differences.

- Ghidra export: set `JAVA_HOME` to Homebrew's `openjdk@25`,
  `GHIDRA_HOME=/opt/homebrew/opt/ghidra/libexec` and
  `EXPORT_SCRIPT_DIR=$PWD/external/PS2Recomp/ps2xRecomp/tools/ghidra`.
- `recomp.toml`: the exported TOML with `output` pointing to `generated/`.
- No `-march` or `mold` flags. Add `-DPS2X_ENABLE_FFMPEG=OFF
  -DPS2X_ENABLE_DEBUG_UI=OFF`.
- Graphics-card renderer: fetch paraLLEl-GS as `tools/build_gs_replay.sh` does,
  apply `patches/parallel_gs/0001` and `0006` inside
  `.cache/parallel-gs-source/Granite`,
  and `0002` to `0005` inside `.cache/parallel-gs-source`, put
  [`xxhash.h`](https://github.com/Cyan4973/xxHash) 0.8.3 in `external/xxhash/`
  (the build stops without it), and add `-DDRA2_ENABLE_PARALLEL_GS=ON`. (`build_gs_replay.sh` itself refuses a
  paraLLEl-GS with local changes.)

For full speed, then run `tools/macos_pgo.sh` (about 20 minutes). It builds the
game instrumented, plays three matches by itself, hidden and muted with a copy
of the save, and rebuilds it with what it recorded (Apple clang's
[profile-guided optimisation](https://clang.llvm.org/docs/UsersManual.html#profile-guided-optimization)).
Run it again after changing the runtime, the overrides or the VU1 program;
`cmake -S . -B build -DDRA2_PGO=` goes back to a plain build.

## Native VU1 program

After playing, if `.cache/vu-images/` holds a new `.bin`, translate all of them
and rebuild:

```bash
python3 tools/vu1_transpile.py generated/vu1_recompiled.cpp .cache/vu-images/*.bin
cmake -S . -B build && cmake --build build --target dra2
```

## Run

Double-click `Digimon Rumble Arena 2.app` or `Play DRA2.command` in the folder
above this repository. A window cannot be created while the display is asleep;
the program then crashes during start-up (`DRA2_HEADLESS=1` runs without a
window). To use the processor renderer
instead:

```bash
DRA2_GS_BACKEND=cpu "../Play DRA2.command"
```

The app is made by this command. Run it again after rebuilding the game,
because the app carries its own copy of `build/dra2`:

```bash
tools/make_macos_app.sh
```

The app's program is the game itself. Opened from inside an app, it reads
`settings.txt` from the folder above this repository, starts the game files
there and writes `.cache/play.log` (`runtime/overrides/dra2_macos_app.cpp`), so
saves and options are shared with `Play DRA2.command`. A script cannot be the
app's program: macOS then sees `/bin/bash` asking for the Desktop and refuses
without a prompt. The app keeps working if moved to Applications, but not if the
project folder is moved or renamed while the app is somewhere else. macOS asks
once for access to the Desktop folder, and may ask again after the app is
remade. Its icon comes from `.cache/app-icon/AppIcon.icns` (game artwork, never
in git).

### Self-contained app (SD card or another drive)

```bash
tools/make_macos_portable_app.sh "/Volumes/CARD/Digimon Rumble Arena 2"
```

makes a folder with one app that holds everything it needs: the program, the
disc image, the HD texture pack, MoltenVK (no Homebrew needed) and, from the
extracted files, only `SLUS_210.67`, `SYSTEM.CNF` and `IOP/` (the game reads all
other data from the disc image). Settings, saves and caches are kept next to it
in `Digimon Rumble Arena 2 Data`, because writing inside an app would break its
signature; keep the two together. Running the command again replaces the app and
keeps those files. It needs an Apple Silicon Mac with the macOS version it was
built on or later, and macOS may ask once for access to the drive. Never put it
in git or share it: it holds the game's files.
