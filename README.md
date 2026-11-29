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

Konoko-NX is an independent fan development project dedicated to bringing the original *Oni* experience to Nintendo Switch. The game runs natively on the console's ARM64 hardware under Horizon OS, using the original engine and user-provided retail game data. No PC or console emulator is required.

The project builds upon [andiyar/OniARM64](https://github.com/andiyar/OniARM64), whose work on modern ARM64 compatibility provides an important foundation. Konoko-NX shares that technical heritage but pursues a separate goal: adapting Oni to the Nintendo Switch's hardware, operating system and controls.

### A personal note

*To be written by the project maintainer.*

<!--
PERSONAL WRITING SPACE — Why Oni?
Possible talking points (use whichever feel natural):
- How you discovered Oni and what makes the game special to you.
- Why you wanted to play it on a Nintendo Switch in particular.
- Your interest in computers, unusual hardware and native software ports.
- What you hoped to accomplish when you started.
Write this in your own voice; it need not be long or formal.
-->

### The development journey

*To be written by the project maintainer.*

<!--
PERSONAL WRITING SPACE — How Konoko-NX came to be.
- The original goal and the early graphics probe.
- What it felt like to reach the main menu and then play the training level.
- The rendering problems, breakthrough with client arrays and later FMV tests.
- Your experience testing on physical hardware and working with AI-assisted development.
- Why Konoko-NX became an independent project, and what its name means to you.
Feel free to tell the story chronologically or focus on memorable moments.
-->

## Project philosophy

- **Native execution:** Run directly on Horizon OS, rather than relying on emulation or streaming.
- **Fidelity:** Preserve the original combat, atmosphere, visuals, music, dialogue and cinematics wherever practical.
- **Console usability:** Adapt input, menus and control instructions to the Switch.
- **Stability first:** Keep the working renderer intact and retain adjustable graphics quality. Stock clocks are the testing baseline; no mandatory overclock.
- **Respect for the original game:** Users provide their own legitimately obtained game data. Retain upstream attribution and review distribution rights before release.

<!-- OPTIONAL PERSONAL WRITING SPACE: Add your own thoughts on game preservation,
why faithful ports matter, or what you want Konoko-NX to become. -->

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

Training and Warehouse progression, portions of Industrial, Bio-Research Lab, Regional Offices and Airport, including a boss encounter and the Airport motorcycle sequence, have been exercised on hardware. Reduced graphics quality can improve performance substantially; approximately 60 FPS was reported in a demanding Bio Lab boss scene after reducing quality. These are qualitative observations, not a locked-60-FPS guarantee or instrumented benchmark.

See the [Switch development notes](switch/README.md) for the detailed engineering history and test results.

## Screenshots

*Switch screenshots to be added.*

<!-- PERSONAL WRITING SPACE / MEDIA
Add your own captures from actual Switch hardware:
- Main menu or Data Comlink Help
- Konoko in combat
- Bio Lab or Airport
- Original intro/outro cinematic
Example: ![Konoko-NX running on Switch OLED](docs/assets/screenshots/konoko-nx-gameplay.png)
Use only images you have actually added to the repository and label the hardware/build.
The inherited macOS screenshots are not evidence of Switch compatibility.
-->

## Running a development build

These instructions are for authorized private development and testing, not a public release.

### Requirements

- A homebrew-capable Nintendo Switch with hbmenu available.
- A Konoko-NX development build (`oni.nro`).
- An unmodified Windows retail copy of Oni and its `GameDataFolder`.

The stock Windows retail data is the recommended baseline. Anniversary Edition and other modifications are experimental; do not mix different data sets. Back up saves before switching data.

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
- [ ] Expand hardware and docked-mode testing; measure performance at stock clocks.
- [ ] Resolve source provenance and dependency licensing; prepare release packaging only if distribution is permitted.

Major renderer optimization is deferred unless necessary for a release-blocking problem. Maintaining the visual and gameplay experience takes priority.

## Development and feedback

For private testing, report the build commit, console model, stock or modified game data, affected level/checkpoint, reproduction steps and any relevant settings. Include `startup.txt`, `debugger.txt` and, when useful, `key_config.txt` from `sdmc:/switch/oni/`. Avoid sharing game data or personal information in diagnostics.

- [Konoko-NX issues](https://github.com/DaemonArchangel/Konoko-NX/issues)
- [Switch development notes](switch/README.md)
- [Inherited upstream development history](HISTORY.md)
- [Original OniARM64 project](https://github.com/andiyar/OniARM64)

## Credits

Konoko-NX is a derivative work, not an engine written from scratch. Its Git history retains the work of the original and upstream contributors. The project is grateful to the developers and community whose efforts made this port possible.

- **Bungie / Bungie West** — original Oni game and engine (2001).
- **[andiyar and the OniARM64 contributors](https://github.com/andiyar/OniARM64)** — modern ARM64 engine compatibility and the direct technical foundation for Konoko-NX.
- **[hogsy/OniFoxed](https://github.com/hogsy/OniFoxed)** — earlier upstream codebase.
- **The Omni Group** — PowerPC OS X port.
- **[Feral Interactive](https://www.feralinteractive.com/)** — Intel macOS port.
- **[Iritscen](https://iritscen.oni2.net/)** — icon and Anniversary Edition work.
- **[Oni Mod Depot](https://mods.oni2.net/)** and **[oni2.net community](https://oni2.net/)** — modding, documentation, OniSplit, OUP, Daodan research, Anniversary Edition and Team Chrysalis.
- **[devkitPro](https://devkitpro.org/)**, **[Switchbrew](https://switchbrew.org/)** and the homebrew community — toolchains, libnx and platform infrastructure.
- **[DaemonArchangel](https://github.com/DaemonArchangel)** — Konoko-NX project development, direction and physical hardware testing.

<!-- PERSONAL WRITING SPACE — Acknowledgments
Write a personal thank-you to andiyar, the Oni community, homebrew developers,
testers or anyone else who helped you. If desired, describe the role of AI tools
in the development process. Keep the factual credits above intact.
-->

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
