<div align="center">

<img src="docs/assets/oni-icon-256.png" alt="Oni" width="150" />

# Konoko-NX

*A native Nintendo Switch port of Bungie West's Oni (2001).*

![Platform](https://img.shields.io/badge/platform-Nintendo%20Switch-e60012)
![OS](https://img.shields.io/badge/OS-Horizon-blue)
![Architecture](https://img.shields.io/badge/arch-AArch64-lightgrey)
![Status](https://img.shields.io/badge/status-playable%20alpha-orange)

</div>

---

## About

Konoko-NX is an independent fan development project dedicated to bringing the original *Oni* experience to Nintendo Switch. The game runs natively on the console's ARM64 hardware under Horizon OS, using the original engine and user-provided retail PC version game data. No PC or console emulator is required.

The project builds upon [andiyar/OniARM64](https://github.com/andiyar/OniARM64), whose work on modern ARM64 compatibility provides an important foundation. Konoko-NX shares that technical heritage but pursues a separate goal: adapting Oni to the Nintendo Switch's Tegra X1 hardware, operating system and controls.

### A personal note

*I originally started this as a simple test to see if it was possible to run Oni and it's Motoko Engine on Switch hardware, eventually it became all of this...*
*Konoko-NX is and will always be at heart a pure labor of love for both Oni itself and 2000s era gaming.*

*Overall, nothing is perfect and there's a lot of cool stuff I'd like to add and change for the better in the near future... but in the meantime, I hope you can enjoy and have fun with the project! Thank you!*

## Project philosophy

- **Native execution:** Run directly on Horizon OS, rather than relying on emulation or streaming.
- **Fidelity:** Preserve the original combat, atmosphere, visuals, music, dialogue and cinematics wherever practical.
- **Console usability:** Adapt input, menus and control instructions to the Switch.
- **Stability first:** Keep the working renderer intact and retain adjustable graphics quality. Stock clocks are the testing baseline; no mandatory overclock.
- **Respect for the original game:** Users provide their own legitimately obtained game data. Retain upstream attribution and review distribution rights before release.

## Current status

**Playable development alpha — not feature complete or ready for public distribution.**

Development builds have been tested on a physical Nintendo Switch OLED. The original Switch and Switch Lite are intended targets but have not been independently validated. The current rendering baseline is 1280×720.

| Area | Current status |
| --- | --- |
| Native Horizon OS build | Working |
| Hardware-accelerated Motoko / OpenGL renderer | Working in tested scenes |
| Menus, HUD and gameplay | Working in tested sections |
| Melee, firearms, AI and scripted encounters | Tested |
| Music, dialogue and sound effects | Working in tested sections |
| Controller input, tutorials and Data Comlink Help | Adapted for Switch; English text tested |
| Graphics quality slider | Working; useful for demanding scenes |
| Checkpoint restoration | Tested after death during the Airport mission |
| In-engine cinematics | Tested in several levels |
| Original Bink intro and outro | Both played smoothly in hardware tests, with no noticeable A/V desync (outro preview) |
| Full campaign from start to finish | Not yet verified on Switch |

The port aims for a stable 60 FPS experience throughout the game, current performance patches have allowed us to achieve that target quite well! But we're always open to testing and refining the project.

See the [Switch development notes](switch/README.md) for the detailed engineering history and test results.

## Screenshots

*Switch screenshots to be added soon.*


## Running a development build

These instructions are for authorized private development and testing, not a public release.

### Requirements

- A homebrew-capable Nintendo Switch with hbmenu available.
- A Konoko-NX development build (`oni.nro`).
- An unmodified Windows retail copy of Oni and its `GameDataFolder`. 

*NOTE* The stock Windows retail data is the recommended version to pick. Anniversary Edition and other modifications are experimental; do not mix them with different data sets. Back up your saves before switching data.

### Installation

1. Open the repository's [Actions](https://github.com/DaemonArchangel/Konoko-NX/actions) page and select a successful **Switch engine development build** on `horizon-switch-port`.
2. Download and extract the `oni-engine-experimental` artifact.
3. Copy `oni.nro` to `sdmc:/switch/oni/` and place your retail data in the same directory as shown below.
4. Start the game through hbmenu in application mode (title takeover, rather than applet mode).

```text
sdmc:/switch/oni/
├── oni.nro
└── GameDataFolder/
    ├── level0_Final.dat
    ├── level0_Final.raw
    ├── intro.bik
    ├── outro.bik
    └── ... (all remaining original game data)
```

The NRO contains the homebrew executable, not the retail game data. The original movies are read directly when present; no video conversion is required. The engine creates state and diagnostic files alongside the NRO. Back up `persist.dat` before replacing data or experimenting with saves.

### Controls

| Input | Default action |
| --- | --- |
| Left stick | Move |
| Right stick | Aim / look |
| A | Interact / menu select |
| B | Jump / menu back |
| Y / X | Punch / kick |
| ZR / ZL | Primary / secondary fire |
| L / R | Pick up or swap weapon / reload |
| L3 | Crouch |
| Forward + R3 | Dash |
| D-pad up / down | Use hypo / drop weapon |
| − / + | Data Comlink / pause |

In menus, the left stick or D-pad moves the virtual cursor. L3 and R3 refer to clicking the analog sticks. Default English gameplay hints and the Comlink Help page reflect these mappings; localization, custom bindings and every embedded control hint have not been exhaustively validated.

### Building from source

The Switch workflow uses devkitPro's `devkita64:20260219` container, Switch portlibs (SDL2, Mesa/EGL, OpenAL Soft and FFmpeg), libnx and CMake. With the corresponding toolchain/dependencies installed and configured, run from the repository root:

```sh
cmake -S . -B build-switch \
  -DCMAKE_TOOLCHAIN_FILE=switch/cmake/horizon.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-switch --target Oni -j2
```

The build produces `build-switch/bin/oni.nro` and `oni.nacp`. See the [CI workflow](.github/workflows/switch-engine.yml) for the exact dependency setup, including the SDL header alias, and the [Switch development notes](switch/README.md) for implementation details. The inherited desktop build paths are not Konoko-NX's primary testing target.

## Roadmap

- [x] Native ARM64/Horizon build and SDL/OpenGL compatibility.
- [x] Retail data loading, menu navigation and training gameplay.
- [x] Stabilize world geometry, clipping, particles and transparency in tested scenes.
- [x] Switch controller prompts and Data Comlink Help.
- [x] Original Bink intro and ending preview playback.
- [ ] Play through the complete stock campaign.
- [ ] Validate fresh save restoration across restarts and final-victory outro/exit.
- [ ] Verify cinematic skipping, missing-movie fallback and suspend/resume behavior.
- [ ] Investigate remaining asset-reference and occasional OpenAL diagnostics.
- [ ] Expand hardware and docked-mode testing.
- [ ] Resolve source provenance and dependency licensing; prepare release packaging only if distribution is permitted.

Major renderer optimization is deferred unless necessary for a release-blocking problem. Maintaining the visual and gameplay experience takes priority.

## Development and feedback

For private testing, report the build commit, console model, stock or modified game data, affected level/checkpoint, reproduction steps and any relevant settings. Include `startup.txt`, `debugger.txt` and, when useful, `key_config.txt` from `sdmc:/switch/oni/`. Avoid sharing game data or personal information in diagnostics. *Thanks for helping the project!*

- [Konoko-NX issues](https://github.com/DaemonArchangel/Konoko-NX/issues)
- [Switch development notes](switch/README.md)
- [Inherited upstream development history](HISTORY.md)
- [Original OniARM64 project](https://github.com/andiyar/OniARM64)

## Credits

Konoko-NX is a derivative work, not an engine written from scratch. Its Git history retains the work of the original and upstream contributors. The project is grateful to the developers and community whose efforts made this port possible.

- **Bungie / Bungie West** — original Oni game and engine (2001).
- **[andiyar and the OniARM64 contributors](https://github.com/andiyar/OniARM64)** — modern ARM64 engine compatibility and the direct technical foundation for Konoko-NX.
- **[hogsy/OniFoxed](https://github.com/hogsy/OniFoxed)** — earlier upstream codebase.
- **[Iritscen](https://iritscen.oni2.net/)** — icon and Anniversary Edition work.
- **[Oni Mod Depot](https://mods.oni2.net/)** and **[oni2.net community](https://oni2.net/)** — modding, documentation, OniSplit, OUP, Daodan research, Anniversary Edition and Team Chrysalis.
- **[devkitPro](https://devkitpro.org/)**, **[Switchbrew](https://switchbrew.org/)** and the homebrew community — toolchains, libnx and platform infrastructure.
- **[DaemonArchangel](https://github.com/DaemonArchangel)** — Konoko-NX project development, direction and physical hardware testing.

## Bundled third-party software

The Switch development build uses SDL2, Mesa/Nouveau and EGL, libnx, OpenAL Soft and FFmpeg. Its FFmpeg configuration differs from the upstream desktop bundle: Bink demuxing/decoding, video conversion and audio resampling are required in addition to the inherited audio decoder.

The inherited [third-party notices](THIRD_PARTY_LICENSES.md) describe the upstream macOS bundle, not the complete Switch static-link dependency set. The Switch portlib FFmpeg recipe enables GPL components. A Switch-specific dependency and license inventory, including applicable notices, source obligations and configuration details, is required before any public binary distribution.

## Legal and distribution status

Konoko-NX is an unofficial fan development project and is not affiliated with Bungie, Take-Two Interactive or Nintendo.

The original game's source provenance and permission to redistribute derivative code or binaries have not been established. Public availability of upstream code alone is not permission to redistribute it. Private development is not a substitute for obtaining any necessary rights. This repository does not assert an open-source license for the original game engine. No public release is planned until applicable rights and licensing obligations have been reviewed and resolved.

Users must supply their own legitimately obtained retail game data and original cinematics. Retail data and movie files are not to be included in Switch release packages. Existing third-party assets and inherited documentation also require review before publication.

---

<div align="center">

<sub>Oni © 2001 Bungie / Take-Two Interactive. All respective rights belong to their owners.</sub>

</div>
