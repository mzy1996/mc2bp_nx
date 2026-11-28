# Modern Combat 2: Black Pegasus — Nintendo Switch

**[English](README.md) | [中文](README.zh-CN.md)**

An unofficial port of Gameloft's *Modern Combat 2: Black Pegasus* (Android
**armeabi-v7a**) to the Nintendo Switch, running the game's own 32-bit native
engine — no emulator and no Java VM.

```
64-bit launcher NRO  ──installs──▶  32-bit game program (ExeFS override)
      (libnx)                          libnx32 + Mesa 32-bit (nouveau)
```

The game's `libsandstorm2.so` runs as an AArch32 process on the console's own
32-bit execution support, with libnx32 underneath it and Mesa 20.1's nouveau
driver for graphics. The Java layer the engine expects is answered in C by the
port (`JNI` by name), which is what makes the engine's audio, media player and
device queries work.

## Status

Tested on Atmosphère 1.12.1 / firmware 23.0.1, handheld, 1280×720 at 60 fps.

| | |
|---|---|
| Boot, engine init, 60 fps | working |
| Graphics (nouveau, GLES 2) | working |
| Audio (music and effects) | working |
| Menus and in-game HUD | working |
| Touch screen, virtual stick, buttons | working |
| Intro video | works via `logo.mjpeg` (see below); the engine has no decoder of its own |
| Crosshair position | **off by 160 px horizontally** -- cause fully traced, not fixed; see below |
| Loading stutter | first load is slow (Mesa compiles 100+ shaders); the driver reports no program-binary formats, so only the GLSL cache helps |

## The crosshair offset

The aiming crosshair is drawn 160 px right of centre at 1280x720 (800 instead of
640). Everything below was measured on hardware, not guessed.

**Where it comes from.** The engine lays the HUD out with a horizontal basis of
1024 while the screen is 1280, and it places the crosshair at *screenWidth/2*
inside that basis. So the value it stores is `640`, and the draw multiplies by
`1280/1024`: `640 * 1.25 = 800`. Vertically the basis is the screen height, so
`360` stays `360` -- which is why only x is wrong.

**Why the obvious fixes do not work.**

| approach | outcome |
|---|---|
| report the design size (1024x600 / 960x540) | the Flash menu lays out for a different stage and overflows the screen |
| render offscreen and scale up | the engine renders one frame into the target and then stops drawing into it while still running at 60 fps (six variants tried) |
| patch the `1600`/`900` HUD rectangle constants | they live in `.rodata`, read-only after `so_finalize`; once made writable they turn out not to drive the layout |
| patch `Hud::GetAbsPixelsPositionForReticle`'s ratios | the symbol survives but the call sites are inlined, so patching it changes nothing |
| move the control that receives the screen centre | that control is the invisible look/touch area (animation object is NULL); moving it kills the right stick and leaves the crosshair alone |
| move the real crosshair control | it is written every frame with `x = screenWidth^2/2048`; recentring it makes the weapon swing right and back, because the aiming code reads that value |

**What is known about the real crosshair control.** It is written every frame
with `y = screenHeight/2` and `x = screenWidth^2/2048`, carries an animation
object, and its id is 0. The value that would centre it (`screenWidth/2`) is also
the value the aiming code consumes, which is the knot that is not untied yet.

**Useful when picking this up.** The runtime has a writable phase
(`so_map_writable()` ... `so_finalize()`) in which the engine image is RW at its
final addresses; a patch laid down there survives into the sealed image. That is
how the position hook above was installed at all. The stock A32 branch call
(an ARM `ldr pc,[pc,#-4]` stub) is an undefined instruction in Thumb code -- use
the Thumb form (`ldr.w pc,[pc,#0]`).

## What you need

* The game's APK (a build whose `lib/armeabi-v7a/libsandstorm2.so` is either
  6394280 bytes (1.0.0, the PS Vita release) or 7931887 bytes (1.0.5)), and
  the matching data files.
* A Switch with Atmosphère, and sphaira (or any launcher that can install a
  forwarder for an NRO).

Nothing of the game is in this repository: no APK, no data, no textures. The
APK and its data are yours to supply.

## Building

Requires devkitPro with devkitA64 and devkitARM, and MSYS2.

```sh
./tools/setup_deps.sh     # fetch and build libnx32 + Mesa 32-bit (once)
./build.sh                # the 32-bit game program (build/mc2bp_nx.nsp)
./launcher/build.sh       # the 64-bit launcher NRO (launcher/mc2bp_nx.nro)
./package.sh              # both, plus a release zip in dist/
./tools/run_tests.sh      # the host-side tests
```

`build.sh` ends with the port's own artifact checks (`tools/check_nso.py`,
`tools/check_npdm.py`), so a broken NSO or NPDM fails the build instead of the
console.

## Controls

The game build this port runs (1.0.5) has no keyboard: its actions are HUD
controls drawn on the screen, and the engine ignores key-down entirely. So each
button is sent twice — as an Android key code (which a 1.0.0 build understands)
and as a touch on the matching on-screen control (which 1.0.5 needs). Touch
coordinates come from the HUD data (`menus/HUDs/HUD1.array`), in its 1024x600
design space.

| Switch | Action | Key code | On-screen control |
|---|---|---|---|
| **ZR** | fire | `BUTTON_R1` (103) | `Fire` (944, 480) |
| **ZL** | aim / iron sight | `BUTTON_L1` (102) | `iron_sight` (990, 566) |
| **A** | crouch | `DPAD_CENTER` (23) | `crouch` (33, 572) |
| **Y** | reload | `BUTTON_X` (99) — the PS Vita port's SQUARE | — |
| **X** | — | `BUTTON_Y` (100) | — |
| **L** | switch weapon | — | `Weapon0` (762, 489) |
| **R** | grenade | — | grenade button (972, 342) |
| **B** | — | — | `Weapon1` (762, 489) |
| **+** | pause | `BACK` (4) | — |
| **−** | select | `BUTTON_SELECT` (109) | — |
| **D-pad** | directions | `DPAD_*` (19–22) | — |
| **Left stick** | move | `DPAD_*` (1.0.0) | synthetic drag on the thumbstick, centre (128, 475), radius 88 |
| **Right stick** | look | — | synthetic drag on the look area |
| **Touch screen** | menus, on-screen buttons | — | passed straight through |
| **R + L + −** | save a frame as `capture-NNN.bmp` | — | — |

Two details that took measuring rather than guessing:

* The left stick's synthetic touch starts at the *centre* of the thumbstick's
  control box (design 128, 475). At the box's edge — the first guess — pushing
  up left the control and the engine read the drag as camera movement.
* A lift is held for a few frames after the stick returns to centre. Releasing
  and pressing the same touch point again at once is ignored by the engine, so
  without that hysteresis the stick worked for a moment and then stopped.

Both sticks are read from every npad slot plus the handheld one: which slot a
controller lands in is hid's business, and this is a single-player game, so a
docked Pro Controller and the handheld Joy-Cons are read the same way.

## Layout

| path | |
|---|---|
| `source/` | the port: boot sequence, JNI answers, GL, audio, input, config |
| `launcher/` | the 64-bit NRO that installs and starts the 32-bit program |
| `runtime/` | the android32/dcr32 runtime this port is built on (vendored) |
| `tools/` | build, packaging, checking and asset-preparation scripts |
| `docs/` | design notes, bring-up log, build notes |

## Intro video

The engine has no video decoder: on Android the intro was played by the
platform's `MediaPlayer`, and the PS Vita port used `sceAvPlayer`. This port
carries a small player of its own (`source/mc2_intro.c`) that reads a simple
MJPEG container, so the logo and the intro still play:

```sh
python3 tools/make_intro.py Intro.mp4 logo.mjpeg      # needs ffmpeg
# copy logo.mjpeg to sdmc:/switch/mc2bp_nx/
```

## Credits

* [android32 / dcr32](https://github.com/aks796/android32) — the 32-bit proper
  runtime this port is built on.
* [MC2BPegasus-Vita](https://github.com/WolffsRoom/MC2BPegasus-Vita) — the PS
  Vita port; its boot sequence, JNI answers and input model were the reference.
* [mc3_nx](https://github.com/Kaays/mc3_nx), [mc4_nx](https://github.com/Kaays/mc4_nx),
  [nova3-nx](https://github.com/markaurel13/nova3-nx) — layout, config, and
  launcher conventions.
* Mesa (nouveau), libnx, devkitPro.
* `stb_vorbis` and `stb_image` (public domain).

*Modern Combat 2: Black Pegasus* and all of its assets are (c) Gameloft. This
repository contains none of them; the port's own code is MIT -- see [LICENSE](LICENSE).
