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
| Crosshair position | working -- centred, with the arms spreading around it; see below |

## The crosshair

The engine lays the aiming crosshair out 160 px right of centre (800 instead of
640 on a 1280-wide screen). The bullets always leave from the middle of the
screen, so the crosshair has to be drawn 160 px left of where the engine puts it.

Two things made this less obvious than it sounds:

* **It is not one sprite.** The crosshair is a centre dot plus four arms, each
  its own HUD control with its own animation object. Moving the dot alone leaves
  the arms behind.
* **The value also feeds the camera.** Correcting the stored position moves the
  whole view (the weapon model ends up in the middle of the screen), so only the
  value handed to the draw is changed.

How it is done: the dot is recognised by its exact position
(`screenWidth^2/2048`, `screenHeight/2`), the arms join the same table the first
time they are drawn around it, and every piece in that table is drawn 160 px to
the left. The table is capped at six entries, which is what the crosshair is made
of; without the cap the grenade counter's digits were being swept in and dragged
along with it.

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
