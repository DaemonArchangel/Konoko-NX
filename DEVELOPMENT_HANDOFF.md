# Konoko-NX — persistent development handoff

Snapshot: 2026-11-29. Reviewed source revision: `19459aa8cd8fe26f03437f98d96adc5b51e0a518`. This document is an engineering continuity record, not a release announcement. Read it first when resuming work in a new chat or development session.

## Stock-clock performance policy (maintainer directive, 2026-11-29)

A playable experience at Nintendo's normal operating clocks is a non-negotiable project requirement. No mandatory CPU, GPU or memory overclock, no automatic clock changes, and no dependency on sys-clk or other clock-control tools. Normal handheld/docked frequency behavior is supported; do not force a docked clock profile in handheld mode. Optimize actual engine and driver workload, frame pacing and efficiency rather than increasing clock speeds. All release acceptance and comparative performance tests must use stock clocks, document hardware/power mode/quality and identify the build; explicitly distinguish reported settings from independently measured clock telemetry. Target the original Switch family (V1, V2, Lite, OLED); OLED testing is not proof of the other models. Aim toward consistent 60 FPS at maximum quality without sacrificing original visual fidelity, but this is an engineering aspiration, not a release guarantee. Retain the original quality slider for demanding scenes and user choice. Prioritize stable gameplay and visual correctness over benchmark gains.

The maintainer reports no visual errors or downgrades during the revision 1 mesh batching tests on levels 3 and 4, and considers the optimization solid. This is positive hardware feedback for those scenes, not exhaustive validation. Preserve the measured gains and regression baseline; next investigate logging-induced stutter and remaining environment submission costs before considering broader changes.

## Active experimental branch — performance profiling (2026-11-29)

The maintainer requested evidence-driven CPU/GPU bottleneck analysis. An isolated branch [switch-performance-profile](https://github.com/DaemonArchangel/Konoko-NX/tree/switch-performance-profile) was created from 2756eaa, with first instrumentation commit eabebee3e40cc7c6dc1d3699651be49c13e0f2fa. See [performance capture instructions](https://github.com/DaemonArchangel/Konoko-NX/blob/switch-performance-profile/switch/PERFORMANCE.md). The branch captures per-frame CSV timing, main-thread kernel execution ticks, optional asynchronous GL elapsed queries, draw/state/readback/sorted-object counts and nested engine phases. No rendering optimization or clock change made; stable engine code remains untouched. GPU span is not GPU busy percentage; no aggregate CPU usage claimed. Cross-build and hardware results must be verified before using the data or merging. Next step: build artifact, capture matched stock-clock quiet and heavy scenes at multiple graphics qualities, quantify overhead, analyze logs, then select an optimization.

### Performance capture result (2026-11-29)

CI 46288191928 passed. First hardware CSV analyzed: 22,674 frames across level IDs 11 and 3, quality 4; 22,670 regular loops after excluding four >=100ms outliers. Median main-thread occupancy 97.9%, display 19.92ms, character draw 12.00ms, GPU timer span 1.42ms; 2,091 median array draws, zero depth reads. Strong CPU rendering bottleneck evidence; character rendering and submission are first targets, but per-array timing wasn't enabled so causation remains unproven. CSV appends cause ~80ms median stalls. Next test matched scenes using oni_perf_draw_timing.flag vs flag-free control. Full metrics, filtering, caveats and next steps recorded in [switch/PERFORMANCE.md at 8789fb4](https://github.com/DaemonArchangel/Konoko-NX/blob/8789fb4ac17617973906748f0b262a3502cbd17e/switch/PERFORMANCE.md). No engine changes in results-analysis session.

### Detailed timing and mesh batching experiment (2026-11-29)

Second hardware capture: 8,400 frames, quality 4, detailed timing enabled; 8,397 regular loops (exclude three >=100ms). Levels 3/4. Mean loop 24.764ms, mean array submission 13.394ms (54.09% loop; 58.97% display), median CPU occupancy 98.01%, weighted 5.623us/draw, GPU query median 1.303ms, zero depth reads. Strong evidence to reduce CPU GL submission. Experimental commit ca0a6eb57c2d76bfde5cd33a9cadbde830b793f1 on switch-performance-profile implements opt-in bounded triangle batching for two unclipped vertex-shaded object mesh loops, preserving original array path by default. Enable oni_gl_mesh_batch.flag, compare same build with/without flag at matched workload, record CSV batch_draws and batched_triangles. See [PERFORMANCE.md](https://github.com/DaemonArchangel/Konoko-NX/blob/ca0a6eb57c2d76bfde5cd33a9cadbde830b793f1/switch/PERFORMANCE.md). Hardware/CI validation pending; no proven speedup. Four oversized manual decal warnings in latest debugger are separate issue. Stable engine untouched.

### Mesh batching hardware results (2026-11-29)

First opt-in mesh batching capture: 11,640 rows, levels 3/4, quality 4, detailed timing; 11,638 regular loops. Batching active in every regular frame, 83.16% logical polygon coverage and 81.12% actual array draw reduction (2392 logical -> 452 physical/frame). Compared with prior separate unbatched detailed capture: 39.37 -> 54.84 interval FPS (+39.3%), 40.37 -> 56.84 excluding append intervals; mean loop 24.764 -> 17.588ms, submission 13.394 -> 3.199ms, character draw 14.053 -> 4.774ms, main CPU median occupancy 98.01 -> 72.02%. User reported only mild subjective improvement; 77ms median SD appends every ~2.2s remain intrusive. Slow loops >20ms still ~98% CPU occupied, environment draw 7.16ms, array submit 7.36ms, visibility 3.12ms (nested). No controlled same-camera A/B or exhaustive visual regression yet. Preserve opt-in; next address logging overhead, instrument environment/state boundaries and residual submission, then consider bounded environment batching. Full results and caveats [PERFORMANCE.md at 5545503](https://github.com/DaemonArchangel/Konoko-NX/blob/55455030ae44af365c5be2481e3142a6f5b975ba/switch/PERFORMANCE.md). No engine changes in analysis session.

## 1. Session protocol

- Read this file, root README.md, switch/README.md, and recent commits before proposing changes. HISTORY.md describes inherited OniARM64 work; do not confuse upstream desktop validation with Switch validation.
- Inspect the current branch/head and CI results; this snapshot can become stale. Treat source and actual logs as authoritative over summaries.
- Preserve the known-good NRO and identify every test build by commit and CI run. Make narrowly scoped changes, preferably gated by __SWITCH__ where platform-specific. Do not change unrelated desktop behavior.
- Record each behavior-changing commit, rationale, hypotheses, tests, results, regressions and remaining work in switch/README.md and update this handoff's current-state summary. Never label a successful build as a hardware pass. Distinguish tester reports, log evidence, source defects and hypotheses.
- Do not publish binaries or retail assets until provenance and dependency redistribution obligations are resolved. Do not expose private logs or repository contents without permission.
- Ask the maintainer for hardware tests when necessary; AI cannot independently test physical Switch hardware. Avoid repeating failed experiments without new evidence.

## 2. Identity and goals

Konoko-NX is an independent native AArch64 Horizon OS port of Bungie West's Oni (2001), derived from andiyar/OniARM64 and preceding upstream work. Not emulation, recompilation of a console binary, streaming or an engine recreation. Preserve original gameplay, art, combat, audio and cinematics; adapt controls and UI to Switch. Target original Switch family at stock clocks, handheld and docked. OLED is the tested device; original/V2/Lite are not independently validated. Use user-supplied unmodified Windows retail GameDataFolder. AE/mods are experimental; do not mix installations. No retail assets or movies in distributed packages. Retain upstream attribution. Current status: playable development alpha, not release-ready.

## 3. Architecture and build

Original Oni game logic and Bungie Framework/Motoko software geometry engine remain intact. SDL2 platform/input, libnx Horizon services, Mesa/Nouveau EGL desktop OpenGL compatibility (hardware reported Mesa 20.1.0-rc3, NV120, GL 4.3 compatibility), OpenAL Soft audio, FFmpeg Bink decode. Initial engine/window/drawable baseline 1280x720; docked output tested, not a claim of native 1080p. SDL requests GL 3.3 compatibility and 24-bit depth before window creation. Native AArch64 devkitA64 aarch64-none-elf-gcc, armv8-a+crc+crypto, Cortex-A57 tuning, PIE, soft thread pointer. UUmPlatform_Linux selects existing POSIX branches temporarily; __SWITCH__ gates real differences, no forged __linux__. Horizon buffered file mappings replace mmap; close SD handle after read, preserve heap-owned writable copy.

Build workflow: .github/workflows/switch-engine.yml, pinned devkitpro/devkita64:20260219 container, static Switch SDL2/OpenAL/FFmpeg portlibs, EGL/glapi/drm_nouveau/libnx. CMake isolates target libraries/pkg-config from host. Workflow creates build-local SDL2 header alias when needed. Configure with cmake -S . -B build-switch -DCMAKE_TOOLCHAIN_FILE=switch/cmake/horizon.cmake -DCMAKE_BUILD_TYPE=Release; build cmake --build build-switch --target Oni -j2 -- -k. Ensure DEVKITPRO and toolchain PATH are set. CI installs missing switch-openal-soft and switch-ffmpeg; avoid needless package refresh (HTTP 403 observed). Outputs build-switch/bin/oni.nro and oni.nacp, artifact oni-engine-experimental. Current NACP metadata still Oni (development), OniARM64 contributors, 0.0.1; branding/icon/version pending.

Repository migration build: 8ff37b7, Actions run 46234544736, all steps successful, artifact 15299283241 (11,568,473 bytes, available at review). Latest reviewed commit 19459aa is documentation. Default branch horizon-switch-port; private repository; no published releases at review. CI success does not establish a fresh hardware test of the migrated artifact.

## 4. Runtime layout and testing

Use hbmenu application/title takeover mode for full memory. SD layout:
```text
sdmc:/switch/oni/
  oni.nro
  GameDataFolder/
    intro.bik
    outro.bik
    ... original retail data ...
  persist.dat
  startup.txt
```
Engine establishes working directory before initialization; gamedata is also accepted by resolver. Back up persist.dat before changing data or fresh-save tests. Capture startup.txt and debugger output immediately after a failure, before relaunch; record data edition, level/checkpoint, build hash, quality tier, docked/handheld, marker flags, reproduction and expected/actual result. Normal tests use no markers. Never confuse diagnostic probe NRO with engine NRO.

## 5. Regression baselines and critical findings

| Commit | Evidence |
|---|---|
| 5197034 | Direct EGL diagnostic: red triangle, correct readback, 1280x720 native dimensions despite EGL 0x0 |
| e72b44c | First successful training gameplay, CI 46197698783 |
| de0e4b8 | Stock level 1 to level 2 transition succeeded, bounded environment clipper active |
| 36e874a | 24-bit depth and corrected masked clear, improved lobby |
| bb885ac | Client arrays opt-in eliminated severe Bio Lab corruption, CI 46213713651 |
| 96f8910 | Default client arrays regression pass, CI 46214424241 |
| 3e73401 | Comlink/training console QoL validated, CI 46220000127 |
| 4b3c3b7 | Intro and outro preview playback reported working, CI 46222138047 |
| 8ff37b7 | Independent repository migration build passed, CI 46234544736 |

Rendering: SDL default GLES failed fixed-function drawing; desktop compatibility via EGL then SDL succeeded. Geometry corruption persisted after bounded world clipping, visibility experiments, explicit triangles vs fans, disabling particle drawing and environment alpha. Depth clear correction improved some scenes. Other retained fixes: bounded active-vertex iteration, full texture snapshot preservation and NULL replay, real mesh scratch bounds and allocation guards, bounded decal clipping, valid lens flare depth coordinates. Client arrays for split/unified textured vertex-color polygons preserved screen positions, projective UVs, colors, alpha and order, while replacing glBegin/glEnd submission. Severe corruption disappeared in tested scenes with effects intact. Strong evidence implicates submission frontend or state interaction, not proof of internal Mesa defect. Other rendering modes still use legacy paths. Keep revision 5 client arrays default; do not rewrite renderer or disable effects speculatively.

Performance policy: retain original five-tier graphics slider (character polygon budgets 1500/2200/3000/3400/4000; rays 16/18/20/20/20; lights 1/1/2/2/2; feature thresholds for shadows/reflections/filtering/textures/corpses). Preference persisted by ONrPersist_SetGraphicsQuality and particle quality update. Tester estimated ~25 FPS in heavy Bio Lab scene at early arrays baseline, ~60 in light views and after reducing quality later. No measured frame times or locked FPS claim. Maximum quality reportedly playable at stock clocks. Defer invasive batching until after first release unless blocking; profile before optimizing, preserve order/state boundaries. No automatic overclock.

## 6. Controls and UI

Default physical Switch buttons: A interact/select, B jump/back, Y punch, X kick, ZR primary fire, ZL secondary fire, R reload, L pickup/swap, D-pad up hypo, down drop, L3 crouch, forward + R3 dash, minus diary/Comlink, plus pause. Left stick move, right stick aim. Menu virtual cursor uses left stick/D-pad; SDL east/south mapping differs from physical labels. Right-stick Y base sign corrected for stock saved inversion default; verify both inversion settings. English PC hints translated at display boundary, including training console dotted rows and Comlink Help replacement. No retail data edits. Dynamic rebinding, localization, embedded images/audio and all possible hints not exhaustively covered.

## 7. Movies

Oni_Cinematic_Switch.c implements original Bink playback through stdio-backed custom AVIO (sdmc colon is not a URL protocol), FFmpeg demux/decode, libswscale RGBA, temporary SDL desktop GL context, aspect-correct letterbox, OpenAL 32-buffer stereo 48 kHz PCM queue and timestamp-based pacing. Bounded audio waits/drain, nonfatal missing files, skip on controller/key, cleanup and prior GL context restore. Oni_Bink.c routes Switch calls to player. Original intro/outro triggers retained; actual ending runs after Motoko teardown. Both movies reported smooth with no noticeable desync using intro and developer outro preview; no new logs for that report. Actual victory outro, skip, missing file, post-movie gameplay and suspend behavior still require explicit tests. Potential review targets include audio clock drift, lifecycle and cleanup on failure; not established bugs.

## 8. Diagnostics

All markers are empty files alongside oni.nro; restart between runs and remove afterward.
- oni_gl_immediate.flag: old corruption-prone submission.
- oni_visibility_hold.flag: disables visibility aging; first A/B activation unverified, normal preferred.
- oni_triangles.flag: explicit triangles; confirmed no improvement.
- oni_no_particles.flag: skips particle display/lens flare draw, not simulation.
- oni_no_env_alpha.flag: skips environment alpha; missing translucent surfaces expected.
- oni_test_outro.flag: startup outro preview, not actual ending.
- oni_gl_arrays.flag: obsolete, arrays now default.

## 9. Current hardware coverage and open issues

OLED: training and warehouse completed; stock progression to level 2; Industrial opening/lobby and Bio Lab first boss chapter/escape tested without corruption on arrays; partial Regional Offices and Airport (motorcycle cutscene, NPC combat, smoke/fire, civilian interactions, checkpoint restore after death). Menus, music/dialogue/effects, combat, weapons, portraits, subtitles, in-engine cinematics, docked output, HOME/settings switching and sleep/wake reported working in tested cases. Completed save used; fresh-save persistence across full restart and full campaign completion not established. AE transition failure reported without corresponding log; stock is supported baseline. Latest QoL logs: 1071 failed instance lookups, 22 emitter warnings across repeated sessions, two AL_INVALID_OPERATION (IsPlaying/Stop). Earlier path graph correction noted. No user-visible audio failure reported. Counts are not distinct bugs. Compare identical data on upstream desktop before changing lookup semantics; isolate audio independently. Oversized 268-byte particle class addressed with Switch 320-byte class; warning absent in later log. No evidence warrants AI changes for reported continuous fire.

## 10. Next work and release gates

1. Preserve current regression artifact; smoke-test migrated NRO without markers.
2. Verify intro skip, missing movies, post-movie gameplay, suspend/resume during FMV.
3. Fresh stock campaign from new save; test every level transition, checkpoint death/restore, save and graphics quality across full restart; actual final victory outro and clean exit.
4. Investigate reproducible asset/emitter/audio failures without speculative changes.
5. Test original/V2/Lite when hardware available, handheld/docked transitions, stock clocks, max/reduced quality. Collect measured performance if making claims.
6. Finish README personal development story and genuine hardware screenshots if maintainer wants; NACP branding/icon/version, installation package and release notes.
7. Resolve source provenance and redistribution rights, dependency licenses and static-link obligations before public binary release. devkitPro switch-ffmpeg recipe enables GPL components; evaluate minimal LGPL-compatible decoder build and required compliance materials. No assumption that dependency compliance resolves original engine rights.
8. Only then consider public release. Renderer batching/profiling and dedicated Horizon abstraction are deferred unless a blocker emerges.

## 11. Source map

- switch/README.md: detailed chronological Switch engineering log.
- switch/probe/: standalone asset-free graphics diagnostic.
- switch/cmake/horizon.cmake and root CMakeLists.txt: toolchain/dependency isolation.
- OniProj/OniCMakeProjs/OniProj/CMakeLists.txt: target sources/link/package.
- OniProj/OniGameSource/Platform_SDL/Oni_Platform_SDL.c: SDL/window setup.
- BungieFrameWork/BFW_Source/BFW_Motoko/Engines/DrawEngine/OpenGL/: gl_engine.c, gl_geometry_draw_method.c, gl_sdl.c, gl_utility.c.
- BungieFrameWork/BFW_Source/BFW_Motoko/Engines/GeomEngine/Software/: MS_GC_Method_Env.c, MS_GC_Method_Geometry.c, MS_Geom_Clip.c, MS_Geom_Transform.c.
- BFW_Akira/BFW_Akira_Render.c and Motoko/Manager/Motoko_Sort.c: visibility/sorted rendering (under BFW_Source).
- BFW_FileManager/Platform_Linux/BFW_FileManager_Linux.c and BFW_FileManager_Common.c: buffered maps.
- BFW_LocalInput/Platform_SDL/BFW_LI_Gamepad_SDL.c: input/menu.
- BFW_Console/BFW_Console.c and Oni_InGameUI.c: text adaptation.
- Oni.c, Oni_Bink.c, Platform_SDL/Oni_Cinematic_Switch.c: startup/movie lifecycle.
- HISTORY.md: inherited upstream history; THIRD_PARTY_LICENSES.md: dependency attribution.
- tests/test_gamepad_logic.c and tests/test_oni_gamedata.c: existing host test sources, not evidence of Switch test execution.

## 12. Switch commit chronology

Compared against pre-Switch baseline 95da444336a1847622c1c676f1b7112f157983b1: 38 commits, 42 changed files at reviewed head. Full history remains in Git. 

- `29973a84f8d65414f0ceee19d368891fc81570b7` — Switch: add native SDL legacy OpenGL probe and fail-fast initialization (2026-11-28T21:35:42Z)
- `0fd78f43cdcf493d4765e4ba094fbd175dd0f0e9` — CI: cross-compile the asset-free Switch OpenGL probe (2026-11-28T21:37:52Z)
- `faffa0b5e1e2db6e0928f715a2f6b195e959b908` — Switch: use libnx appletMainLoop API in graphics probe (2026-11-28T21:39:52Z)
- `a068a52b47627091db950486325673d3e9af2849` — Switch: reuse buffered file mapping and clean up failed reads (2026-11-28T21:40:50Z)
- `ffa2e74365a6ce1a37143e0efc1200b585c39d12` — Switch: link libm after SDL and Mesa static dependencies (2026-11-28T21:41:12Z)
- `9d33e0a7f58e923c9c28d36a620e7facb162e90f` — Document successful Switch probe build and verified audio portlib (2026-11-28T21:42:22Z)
- `777dccdad7b2f481b730d41f46463b7440814a4a` — Switch: probe desktop compatibility via direct EGL instead of SDL (2026-11-28T21:51:24Z)
- `1dfb42aced94ec60cbe9f4499b024afb13575175` — Record first hardware test and direct EGL diagnostic strategy (2026-11-28T21:51:45Z)
- `5197034828429d9c87e3dadfaef309a4dd5af9f6` — Switch: configure native framebuffer dimensions before EGL initialization (2026-11-28T21:59:44Z)
- `4c5827129df649568fdf6939c13c08fbe53bc1be` — Document desktop GL compatibility result and framebuffer sizing test (2026-11-28T22:00:02Z)
- `5792e6152ea7003bef1880aa17c97c40236fbf0a` — Switch: explicitly select SDL desktop compatibility and native viewport fallback (2026-11-28T22:08:07Z)
- `f7f28afb2787fa6b27bc86642b1ffb41d2115963` — Record successful OLED hardware test and SDL compatibility experiment (2026-11-28T22:08:25Z)
- `ebe399e8ed7f21211a366a7e5543e4643cf2c311` — Switch: add experimental full-engine cross-compilation target and CI (2026-11-28T22:13:34Z)
- `0eb643c3e4c20f3f5f4466b611972d810f625a85` — CI: reuse installed Switch portlibs before attempting repository refresh (2026-11-28T22:15:26Z)
- `3811dbbca316eafc55fc4e4b2266faecacfa4262` — Switch: guard optional dladdr tracing and collect independent compiler errors (2026-11-28T22:17:04Z)
- `c9fc335398b9af4a040a2a9de0516a46226f9ab9` — Switch: resolve retail game data and writable state on SD card (2026-11-28T22:18:14Z)
- `944a743dfbf4e5c0b5194a1a779cd82e80b87011` — Switch: resolve required desktop GL functions through SDL after context creation (2026-11-28T22:19:27Z)
- `31514222b1b840b6b53c847f46e8bfc79f31c788` — Switch: release buffered mapping handles and diagnose level-zero file lookup (2026-11-28T22:28:57Z)
- `e72b44c59c58f5bfeb3cc57168e9ab7713c55a06` — Switch: lock initial 720p mode and implement gamepad menu cursor (2026-11-28T22:38:49Z)
- `d4411be90fa1a46283c3dbee8c4e240c037534d9` — Switch: document first gameplay milestone and extend ARM64 particle size class (2026-11-28T22:54:52Z)
- `5af9adbe9fccff5278df17ee16b48cd1e96a7f4e` — Document qualitative PC versus Switch training-level comparison (2026-11-28T22:59:04Z)
- `de0e4b8b6f8c7951e92e320176564b7e3d315ab5` — Switch: bound environment clipping and trace campaign level transitions (2026-11-28T23:54:12Z)
- `36e874ab38f3799ba67de7bf535954ce625517b7` — Switch: ensure depth clears and instrument geometry/visibility; recommend stock data (2026-11-29T00:33:06Z)
- `97b0146ded907c331a2d12fe015bcd792bed82df` — Switch: bound active vertex iteration and add opt-in visibility aging diagnostic (2026-11-29T00:52:12Z)
- `c2f3bcf964feedb8ba164f75c4023155182004f2` — Switch: preserve texture state and add verified environment triangle submission diagnostic (2026-11-29T01:19:00Z)
- `4a3cb4248baa3ee25b53f5697c5a1bd941d7ef48` — Switch: correct mesh clipping capacity and use bounded decal clipping (2026-11-29T01:29:53Z)
- `c917fa9b7578c00a82aa77c1d88175c4f95ebe7d` — Switch: isolate particle and world alpha rendering; correct lens flare depth sampling (2026-11-29T01:50:58Z)
- `bb885acd7ecee617ec65809a28596d31791b8f52` — Switch: compare client-array and immediate-mode GL geometry submission (2026-11-29T02:00:01Z)
- `96f89106e0eb7b25ee21704bd8c9d256c4c421dc` — Switch: default to hardware-validated client array submission (2026-11-29T02:08:54Z)
- `daf8e6128c27a31e68b0bc61a2333fe4b178091d` — Document client-array regression pass and stock boss fight validation (2026-11-29T02:25:41Z)
- `e9c0f4ea6f57e20b4e40319bd6f6fb888d00efd4` — Switch: conventional right-stick aiming and English controller prompt adaptation (2026-11-29T02:59:19Z)
- `3e734011ce2e509327ce3f38030d35cd2cb2e7f0` — Switch: adapt Comlink Help and training console control reference (2026-11-29T03:21:34Z)
- `4b4681bb114c0545355085a4cad80e3365d1501e` — Document quality slider performance and prioritize stable initial release (2026-11-29T03:37:03Z)
- `4b3c3b7bc1d71def327bf3a81ed2d0c1ea707fa3` — Switch: play original Bink cinematics with FFmpeg and OpenAL (2026-11-29T03:50:12Z)
- `fb70f05454dc0ca4aa4b1404e599ec37d039584f` — Document successful Switch Bink cinematic hardware playback (2026-11-29T04:28:00Z)
- `8ff37b76f9fc39c095c79ecfb571b81b2349b8dc` — CI: verify Konoko-NX private repository build (2026-11-29T06:40:32Z)
- `81669c268bc8f33419b291f161695a4bf67824e3` — Update README.md (2026-11-29T06:51:21Z)
- `19459aa8cd8fe26f03437f98d96adc5b51e0a518` — Document Konoko-NX identity, Switch status and upstream attribution (2026-11-29T07:09:17Z)

## 13. Audit scope and archival record

This handoff reconstructs repository history, cumulative diff inventory, key source implementations, CI metadata and recorded hardware observations. It is not a line-by-line audit of every inherited source file or upstream commit. The complete prior chat transcript was unavailable; unrecorded decisions may be missing. The following verbatim snapshot preserves the detailed Switch notes at the reviewed revision, including intermediate hypotheses and superseded instructions. For current operation use the summary above and latest live notes, not historical instructions in isolation.

---

## Appendix A — Switch engineering notes at 19459aa

# Nintendo Switch (Horizon OS) development

Status: playable development build, **not release-ready**. Hardware tests on
Switch OLED confirm training and warehouse gameplay, stock-data progression
to level 2, docked output, and HOME/sleep/resume. Geometry glitches remain.
Original Switch and Lite have not been independently tested. The target is
native AArch64 homebrew on the original Switch family; retail data is
user-provided.

**Recommended game data:** use an unmodified Windows retail Oni GameDataFolder
at `sdmc:/switch/oni/GameDataFolder`. Do not mix files from different installs.
Anniversary Edition and other mods are experimental, not supported baselines;
AE had a reported level progression failure. Back up saves before changing
data sets. Do not distribute the retail files with the NRO.

## Milestone 1: prove the graphics stack

Install devkitPro's Switch toolchain and SDL/Mesa portlibs (using the devkitPro
pacman executable for your host):

```sh
dkp-pacman -S switch-dev switch-sdl2 switch-mesa
make -C switch/probe
```

The Makefile follows the Switch SDL2 example's switch_rules and sdl2-config
conventions: https://github.com/switchbrew/switch-examples/tree/master/graphics/sdl2/sdl2-simple

Copy the resulting `switch/probe/oni-gl-probe.nro` to `sdmc:/switch/`, launch
from hbmenu (prefer title takeover for full application memory), and look for a
red triangle on a dark background. Press + to exit. Retrieve
`sdmc:/switch/oni-gl-probe.log` even on failure. The probe requests desktop GL
2.1 and checks actual fixed-function drawing via pixel readback; a non-null
function pointer alone is not proof of compatibility. No retail data is needed.

## Source audit and next work

- `OniProj/OniGameSource/Platform_SDL/Oni_Platform_SDL.c` owns SDL initialization
  and the window. It now reports initialization failures instead of continuing
  with a null window. Existing SDL gamepad logic is a reuse candidate.
- `.../DrawEngine/OpenGL/gl_sdl.c` owns context creation and buffer swaps;
  `gl_geometry_draw_method.c` uses immediate-mode desktop GL, including
  glBegin/glEnd, glColor4ub, glTexCoord4f and glVertex3f. A core-only or GLES
  context is not a drop-in substitute. Probe results decide whether to reuse
  this path or implement a shader-based compatibility renderer.
- `BungieFrameWork/BFW_Headers/BFW.h` currently recognizes Linux, macOS and
  Windows only. Introduce Horizon identification and audit each OS-dependent
  conditional, rather than pretending Horizon is Linux globally.
- `BungieFrameWork/BFW_Source/BFW_FileManager/Platform_Linux/BFW_FileManager_Linux.c`
  uses POSIX mmap. Audit mapping lifetime, alignment, and memory cost; implement
  a Horizon backend before loading retail level data.
- Root CMake and `OniProj/OniCMakeProjs/OniProj/CMakeLists.txt` need a dedicated
  cross-compile target and dependency discovery without host library leakage.
  Current SDL target links OpenGL, SDL2, OpenAL, libavcodec and libavutil.
  Confirm Switch-compatible builds; do not link host libraries.
- macOS cinematic playback lives in `Oni_Cinematic_macOS.mm` and uses
  AVFoundation. Preserve intro/outro playback with a portable decoder and
  audio/video synchronization; existing in-engine cutscenes remain separate.
  Do not ship the macOS repository's movie assets in a Switch package.
- Add applet lifecycle handling, SD paths, logging, controller testing,
  NACP/NRO packaging and CI. Validate handheld and docked modes before release.

The probe is intentionally separate from the desktop build. Its success would
verify only the tested graphics calls, not all of Oni's renderer or the game.

## Filesystem implementation notes

The shared POSIX file manager now excludes the mmap path when compiled with
`__SWITCH__` and reuses BFrFile_MapClassic via BFrFile_Map_Default. The
classic helper also releases the file and allocated buffer on error. This is
not a complete Horizon filesystem implementation: validate SD paths, file size
limits, and memory pressure (particularly persistent level data) on hardware.
Host mmap behavior is intentionally unchanged. No cross-build of the full
engine has been attempted yet.

## Dependency research

- devkitPro's official examples use Mesa/Nouveau and EGL:
  https://github.com/switchbrew/switch-examples/tree/master/graphics/opengl
- FFmpeg is available as a Switch portlib; verify the installed headers,
  version, static dependencies and supported decoders in the selected CI image:
  https://docs.libretro.com/development/retroarch/compilation/switch-libnx/
- devkitPro provides `switch-openal-soft` (package recipe: 1.21.1, static,
  SDL2 audio backend). Verify its headers and static link dependencies in CI:
  https://github.com/devkitPro/pacman-packages/blob/master/switch/openal-soft/PKGBUILD
- The devkitPro `switch-ffmpeg` recipe enables GPL components. Review source
  provenance and redistribution obligations before releasing a linked binary;
  prefer a minimal LGPL-compatible decoder-only build if needed:
  https://github.com/devkitPro/pacman-packages/blob/master/switch/ffmpeg/PKGBUILD
- A separate newer Mesa port exists (not yet selected or tested):
  https://github.com/danfromtico/mesa-switch/blob/main/docs/switch-opengl.rst
  Keep the existing devkitPro Mesa stack as the initial test baseline.

## Verified probe build

GitHub Actions run 46192845943 completed successfully using devkitPro's
`devkita64:20260219` image. The job compiled and linked the diagnostic,
created NACP and NRO files, checked that both were nonempty, and uploaded
`oni-gl-probe.zip` (artifact ID 15281613371).

https://github.com/DaemonArchangel/OniARM64/actions/runs/46192845943

This verifies native cross-compilation and packaging only. The on-device
triangle/readback test is still outstanding; it requires a real Switch.

## First physical Switch test and v0.2 diagnostic

The v0.1 NRO was launched through hbmenu in application mode. The supplied log
reported OpenGL ES 3.2 Mesa 20.1.0-rc3, NV120, 1280x720, error 0x502 and
center RGBA 8 13 31 255. This is the cleared background; the legacy drawing
failed and the program exited intentionally. It does not establish that Mesa
cannot create a desktop GL context.

v0.2 bypasses SDL video initialization and calls EGL directly using
`nwindowGetDefault()`, `eglBindAPI(EGL_OPENGL_API)` and an EGL_OPENGL_BIT
window config. It requests desktop GL 2.1, then 3.3 compatibility if context
creation fails. It logs the EGL client APIs, context version and readback.
The graphics test remains the same. On a drawing/readback failure it now
presents the frame and waits for + rather than immediately returning.
An EGL initialization or context creation failure still exits with a log.

The direct EGL approach follows the official Switch examples' desktop GL
context setup: https://github.com/switchbrew/switch-examples/tree/master/graphics/opengl/simple_triangle

If desktop compatibility works, use native EGL for the engine graphics
context, auditing SDL video ownership and input separately. Otherwise test a
shader-based renderer on GLES; the existing legacy OpenGL renderer is not
GLES-compatible as-is. No engine renderer changes have been made yet.

## Second physical test and v0.3 diagnostic

v0.2 reported desktop OpenGL 4.3 (Compatibility Profile), Mesa 20.1.0-rc3,
NV120 and EGL drawable 0 x 0. Context creation succeeded; no draw was
attempted. v0.3 configures the libnx native window to 1280x720 before EGL
initialization, logs native dimensions, uses those dimensions if the initial
EGL size is zero, and queries EGL again after the first successful swap.
This follows the explicit native sizing approach in the official dynamic
resolution example:
https://github.com/switchbrew/switch-examples/tree/master/graphics/opengl/dynamic_resolution

Hardware confirmation of fixed-function drawing and presentation is still
required. The desktop compatibility context alone is not a renderer test.

## First successful hardware rendering (v0.3)

User-confirmed on Switch OLED in hbmenu application mode: visible red triangle,
1280x720 viewport, Mesa 20.1.0-rc3 desktop OpenGL 4.3 Compatibility Profile,
NV120, GL_NO_ERROR, center RGBA 255 0 0 255. EGL reports 0x0 both before and
after the swap; libnx window dimensions are authoritative for this test.
The standalone direct-EGL diagnostic is preserved at commit 5197034828429d9c87e3dadfaef309a4dd5af9f6.

## v0.4: SDL integration experiment

The devkitPro SDL2 2.28.5 patch sets the default GL profile to ES 2.0.
SDL's EGL configuration selects EGL_OPENGL_API and EGL_OPENGL_BIT when the
profile is not ES. Set SDL_GL_CONTEXT_PROFILE_COMPATIBILITY and request 3.3
before creating the window. The engine SDL startup now requests those same
attributes on Switch only, with an initial 1280x720 window and native-size
fallback in gl_sdl.c. These engine changes are not full-engine compiled yet.

The new probe tests SDL-owned desktop GL creation, the same triangle and
pixel readback, and SDL controller detection/button events. Press A/B/X/Y
and then + to exit; retrieve the log. If SDL fails, retain direct EGL as the
validated graphics path and investigate SDL input without a second window.

Sources:
- https://github.com/devkitPro/pacman-packages/blob/master/switch/SDL2/SDL2-2.28.5.patch
- https://github.com/libsdl-org/SDL/blob/release-2.28.5/src/video/SDL_egl.c

No retail assets included. Hardware validation of the complete renderer,
resolution changes, audio/video, input and full engine cross-build remains.

## SDL v0.4 hardware result and engine build

Switch OLED hardware log confirms SDL's Switch video driver, desktop OpenGL
4.3 compatibility, 1280x720 SDL drawable, red pixel readback (255,0,0,255),
GL_NO_ERROR and controller button events. SDL exposes eight mapped slots;
this is not eight connected physical controllers. Analog axes were not logged.

The experimental full engine CI target uses the official Switch static SDL2,
OpenAL Soft and FFmpeg libraries and a dedicated cross-toolchain. It selects
existing POSIX/SDL source branches via UUmPlatform_Linux temporarily, with
__SWITCH__ for actual Horizon-specific differences. No host Linux preprocessor
macro is defined. Desktop utilities and OniSweep are excluded from this target.
The build is for private development/testing only: FFmpeg package licensing
and source provenance must be resolved before distributing a game binary.
No full engine compilation or runtime success is claimed until CI and hardware
logs confirm it. Cinematic playback is not implemented on Horizon yet.

## Planned SD card layout (engine development build)

```text
sdmc:/switch/oni/
  oni.nro
  GameDataFolder/   (user-supplied retail files, never bundled)
  startup.txt      (created by the engine, if startup logging succeeds)
  persist.dat      (state file, when created)
```

The Switch entry point establishes this working directory before engine init.
The data resolver accepts GameDataFolder or gamedata here and retains its
existing content validation. State files resolve to the same directory.
This path convention is implemented but still needs full-engine compilation
and an on-device test. Do not copy the diagnostic over oni.nro.

## First full-engine OLED hardware run

Build 944a743 initialized SDL, controller, OpenAL device/context, template
registration, physics, animation, scripting, AI and window manager. It found
retail level data on SD but returned error 0x0301 (BFcError_FileNotFound) while
duplicating the buffered level0_Final.dat reference to derive its raw companion.
This occurs before drawing setup. The previous log incorrectly suggested a
long filename. libnx fsdev_stat opens a read handle to obtain file metadata;
a retained read/write mapping handle may prevent reopening. Switch mappings
now open read-only and close the handle after reading, preserving the heap copy.
The cause remains a hypothesis until hardware testing. Added path/errno and
map-size logs and sdmc:/ absolute-path support.

## First main menu boot (OLED)

Build 3151422 loaded level zero (.dat 12130153 bytes, .raw 160165194 bytes,
30527 instances), initialized legacy GL dispatch, and reached the out-of-game
UI. User confirmed visible Anniversary Edition menu and audible menu music.
Menu was clipped/off-center and controller buttons did not navigate it.
The existing SDL menu pump was a stub; implement a Switch-only virtual cursor
with left stick or D-pad movement, east face button (physical A) click, south
face button (physical B) escape. Gameplay key bindings remain unchanged.
Restrict initial display mode to 1280x720 32-bit and avoid desktop SDL resize/
fullscreen mode transitions; log engine, window and drawable dimensions.
720p is an initial handheld baseline, not a final docked mode implementation.
Particle warnings include a 268-byte class exceeding the 256-byte allocator
class, and missing emitter references. Investigate separately before gameplay.

## First successful gameplay baseline (2026-11-28)

Commit e72b44c59c58f5bfeb3cc57168e9ab7713c55a06, CI run 46197698783,
was tested on Switch OLED. The user confirmed correctly scaled menus,
controller navigation, music, and completion of the training level with
combos, throws, kicks, punches, dashes, slides and jump flips. Screenshots
show the training environment, Konoko, Shinatama portrait and subtitles.
Startup log confirms 1280x720 game/window/drawable, successful level1 load
(1528 instances), main script result 0 and entry into the gameplay loop.
User reports persist.dat was created; restart/restore remains unverified.
Retain this tested commit as a fallback while developing the next fixes.

Known issues: debugger log rejects w10_sni_p01 (268 bytes versus 256 limit)
and contains 393 missing-instance messages (including furniture and lights).
Missing data versus lookup compatibility is not established; compare with the
same data on upstream desktop before changing asset lookup. The Switch-only
allocator adds a 320-byte class, preserving 64-byte alignment and the existing
memory budget. This change is not yet hardware validated. Verify the particle
warning disappears, and test effects and combat in later levels. No claim of
full campaign compatibility, performance, or movie playback yet.

### Comparative gameplay feedback

For the hardware-tested e72b44c build, the tester compared training-level
play with their existing PC Anniversary Edition installation. They reported
matching lighting, textures, models, audio and gameplay features, no noticeable
rendering problems or audio stutter, and subjectively smooth play near 60 FPS.
This is a qualitative comparison, not a measured frame-rate benchmark or a
pixel-exact comparison. The d4411be particle allocator build has not yet been
hardware-tested. Prioritize campaign coverage, persistence and movie playback
before optimizing the renderer; collect frame-time data before publishing FPS
claims.

## Campaign and docked test (2026-11-28)

Tester completed the Syndicate Warehouse mission, with docked and handheld
presentation and in-engine cutscenes. Screenshots show stretched polygons,
missing surfaces and distorted geometry, particularly when the camera crosses
geometry and in the crane cutscene. The issue persists with stock Windows data
as well as AE. Latest supplied log is a stock-data run: level0 9347 instances,
level1 9356 instances. It has no next-level load attempt; the AE transition
failure is reported by the tester but its log is unavailable. The oversized
w10_sni_p01 warning is no longer present; missing furniture/emitter references
remain. No evidence yet identifies the cause of the next-level failure.

Experiment: Switch-only bounded homogeneous clipping for partially clipped
world triangles, preserving original UV/shade interpolation and untouched
fully visible geometry. This avoids the original recursive clipper's scratch
index growth and unhandled cases; it does not change object clipping or prove
that this is the sole cause. Added level-unload, progression and menu-load
traces; return behavior unchanged in this diagnostic build. Reproduce the
warehouse crane and capture startup.txt immediately after a failed transition
before another launch overwrites it. Back up persist.dat before swapping data.

## Stock campaign progression and rendering follow-up (2026-11-28)

Hardware test of de0e4b8 confirms the bounded environment clipper was active,
but geometry glitches persisted. Stock level 1 unload finished successfully;
level 2 (9892 instances) loaded and its main script returned 0. The transition
returned 0x0. Tester reports audio, portraits, in-engine cinematics, HOME /
settings switching and sleep/wake all functioned on OLED. This is not exhaustive
lifecycle or campaign validation. Missing furniture references still occur with
stock data and require separate investigation.

Next experiment: ensure glClear can actually clear depth even if the last draw
pass disabled depth writes; save/restore the prior GL_DEPTH_WRITEMASK to avoid
desynchronizing the state cache. Record actual framebuffer depth bits, first
masked clear, invalid projected vertex samples, and visible-GQ cap overruns.
The correction is a real GL state hazard, but its relationship to the observed
artifacts is not yet established. The previous clipper remains in place for
controlled comparison. If artifacts persist, isolate Akira visibility and
object/geometry clipping with separate tests. No retail assets included.

## Industrial lobby follow-up (2026-11-28)

Hardware testing of 36e874a on stock data confirms a 24-bit depth buffer,
masked frame depth clear correction and active bounded clipping. Level 2
loads 9892 instances and its main script returns 0. The tester reports
substantially improved lobby rendering, with transient glitches on stairs.
No invalid projected vertex or visibility capacity warnings were recorded
in the supplied startup log. Missing furniture references remain separate.

Fix the environment active-vertex iteration's inclusive endpoint by using
its bounded word iterator on Switch. This avoids reading one bit beyond the
allocated vector when the vertex count is a multiple of 32 and avoids
transforming a nonexistent vertex. Whether this affects visible glitches
is unconfirmed. Depth clearing correction remains enabled.

Optional A/B test: create an empty file named oni_visibility_hold.flag in
sdmc:/switch/oni/ before launching. This disables temporal visibility aging,
while retaining normal raycasting, frustum clipping and the existing visible
GQ cap. Revisit the same staircase in a fresh session, then compare without
the marker. It can increase workload and eventually hit the visibility cap;
it is diagnostic only, not recommended for normal play. Delete the marker
and restart to restore normal behavior. No game data or saves are modified
by this marker. Log identifies selected mode and any cap overrun.

## Visibility A/B result and primitive isolation (2026-11-28)

The tester reports no meaningful difference between normal and hold modes;
normal seemed more stable. Both startup sessions show the masked depth clear
and bounded clipper messages but neither contains the expected visibility
mode message. Therefore the hold-mode activation is not verified. Keep normal
visibility as the default and remove oni_visibility_hold.flag. The mode is
now reported at frame start, and an actual aging skip has its own log entry.

A separate OpenGL state bug: gl_private_state_update cleared texture0 even
when a valid base texture was present in the full state snapshot, solely
because the base pointer dirty bit was clear. On Switch use the current
snapshot and explicitly restore NULL base maps during sorted replay. This
is a texture-state correction, not proof of the stretched-geometry cause.

Optional new diagnostic: with oni_visibility_hold.flag absent, run normally,
then place an empty oni_triangles.flag alongside oni.nro, restart, and revisit
the same spot. The second run uses the engine's existing two-triangle helper
for fully visible environment quads, preserving vertex/UV/shade order; clipped
triangles, meshes, and visibility are unchanged. The actual environment draw
entry logs [Switch submission] environment quads=triangle fan or explicit
triangles (revision 2). Remove the marker after testing. This may cost more
CPU draw submissions. Back up the working NRO. Neither change is hardware
validated. One isolated OpenAL AL_INVALID_OPERATION was also recorded;
track independently of graphics.

## Confirmed primitive A/B and mesh/decal clipping (2026-11-28)

Two stock level 2 test sessions at 22:22 and 22:24 confirm triangle fan
and explicit triangles (revision 2) respectively, with normal visibility and
masked depth clear in both. Tester reports identical remaining errors. No
invalid projected vertex or visible-GQ cap warnings. Keep original fan mode
and remove diagnostic marker files. One isolated OpenAL error remains separate.

The mesh draw setup set maxClipVertices from a 0x5555 sentinel instead of
pointArray->numPoints, defeating the intended scratch bound. Correct it to
min(real vertex count + M3cExtraCoords, M3cMaxObjVertices) on Switch and add
release-build allocation guards to recursive object triangle/quad clipping.
This is a proven source defect, not proof of an overflow in the supplied run.
Decals still used the old environment recursive clipper with temporary arrays;
use the bounded split-triangle clipper already used for world geometry, with
three source points/UVs and existing scratch storage. Avoid assigning the
object UV pointer to the decal's stack-local array on Switch. Log the first
clipped decal and any object scratch exhaustion. No change to assets, depth
clear, visibility or normal primitive submission. These changes need CI and
hardware validation; no claim that they resolve the remaining artifacts.

## Bio-Research Lab effects isolation (2026-11-28)

Stock level 3 loaded 9505 instances and its main script returned zero. The
hardware tester reports major stretched and missing geometry when looking at
the armed boss and flashing police vehicles, disappearing when looking away.
The startup log shows SIREN and police vehicle textures, the masked depth
clear correction, bounded environment clipping and bounded decal clipping.
No object scratch exhaustion, invalid vertex or visibility cap reports.
Particle emitter and furniture resolution warnings remain. Continuous weapon
fire is a separate unverified gameplay observation; do not change AI yet.

The lens flare point-visibility depth read previously used height-y instead
of height-1-y and uninitialized depth storage. On Switch, reject invalid or
out-of-frame points, use valid integer pixel coordinates and handle GL errors.
Report pending GL errors at frame end and depth read, and sorted-object cap
exhaustion, with bounded logs. This is a concrete edge-coordinate correction,
not proof of the geometry corruption cause.

Reproduce the level 3 opening using the stock data and completed test save.
First run normally (all marker files absent). Then independently test an empty
oni_no_particles.flag (suppresses P3rDisplay normal and lens-flare draws) and
an empty oni_no_env_alpha.flag (suppresses the environment-alpha draw call),
placed alongside oni.nro, restarting between runs. Never combine them for the
initial comparison. The startup log reports both selected modes (revision 3).
The particle flag does not disable simulation, but skips render-time particle
bookkeeping, so use only for short diagnostic runs. Decals and sky lens flare
are not suppressed. Missing translucent surfaces in the second diagnostic are
expected. Remove markers after testing. These are not release settings.

## Effects isolation result and GL frontend experiment (2026-11-28)

Tester reports identical corruption in level 3 with normal rendering, either
of the effects flags, and both together. Startup sessions at 22:54:26,
22:55:36 and 22:56:19 explicitly confirm off/off, on/off and off/on;
normal on/on is reported but not in the supplied log. No GL, clipping
scratch exhaustion, invalid vertex or alpha-capacity diagnostics appear.
This deprioritizes P3rDisplay and environment alpha as necessary causes;
particle simulation, decals, other transparent objects and sky remain active.

Previous fan/triangle A/B still used immediate-mode GL for both paths.
New optional oni_gl_arrays.flag selects client arrays for the split and
unified textured vertex-color polygon modes (including world geometry).
The same screen coordinates, color, alpha and projective UVs are submitted
through glDrawArrays instead of glBegin/glEnd; no projection or asset changes.
Other modes (including sprites, flat and reflection passes) retain the old
path. New core compatibility entry points are loaded via SDL. Logs distinguish
selected frontend and first actual client-array draw. Remove old diagnostic
flags, launch with oni_gl_arrays.flag and revisit the level 3 opening. If the
artifacts persist, a more complete CPU-side vertex/UV index audit and a
standalone Mesa reproduction are preferable to further speculative fixes.
Client arrays are a diagnostic, not yet a measured performance improvement.

## Rendering breakthrough: client arrays become the Switch default (2026-11-28)

Hardware-tested baseline: bb885acd7ecee617ec65809a28596d31791b8f52,
CI run 46213713651. The tester used oni_gl_arrays.flag and revisited the
Bio-Research Lab level 3 opening with stock Windows data. They reported no
stretched or missing geometry in the previously severe corruption scene,
with the boss's plasma particles, police sirens and alpha effects intact.
Startup log confirms client arrays (revision 4), first actual client-array
polygon, normal visibility, triangle fans, particle draw=on and environment
alpha=on. No GL runtime, vertex, clip exhaustion or visibility-cap warnings
were recorded. Existing missing instance and particle emitter warnings
remain separate. This is strong evidence implicating the old submission
path or its interaction with GL state, not a proven internal Mesa bug or
full campaign graphics validation.

Tester estimates roughly 60 FPS in lighter views and 25 FPS facing the
heavy effects scene, with stable and playable behavior. These are subjective
estimates, not instrumented benchmarks. The current client-array path makes
one draw call, three pointer setups and several enable/disable and attribute
restoration calls per polygon. This is a plausible CPU/driver overhead source,
not yet a profiled bottleneck. Preserve this baseline before optimizing.

Client arrays are now the default on Switch; oni_gl_arrays.flag is obsolete
and can be removed. No effects are disabled by default. For developer-only
comparison, oni_gl_immediate.flag opts back into the original corruption-prone
path. Delete it and restart to restore the default. All other rendering modes
and previous correctness changes are unchanged. This default-only change
needs CI and a short no-marker regression test. Next performance work should
measure frame times and draw counts, then batch compatible polygons while
preserving order and all state boundaries; no effects reductions or clock
changes are required for this baseline.

## Default client-array renderer regression pass (2026-11-28)

Hardware-tested baseline: 96f89106e0eb7b25ee21704bd8c9d256c4c421dc
(CI run 46214424241, successful). Stock Windows data, Switch OLED. Startup
session 23:12:37 confirms client arrays revision 5, first actual client-array
polygon, normal visibility, triangle fans, particles on and environment
alpha on. Level 3 (9505 instances) initialized successfully, unloaded, and
level 2 (9892 instances) initialized successfully; both main scripts returned
0. No Switch GL runtime error, invalid vertex, scratch exhaustion, alpha
capacity or visibility cap diagnostics in the supplied startup log.

Tester reports completing the Bio-Research Lab first chapter boss fight,
including special attacks, power-up particles/alpha effects, and the scripted
escape with a particle trail, without geometry corruption. The industrial
level opening cutscene, previously problematic, also rendered without
artifacts. The tester reports a seamless skybox on Switch where their PC
Anniversary Edition installation shows black seams; this is a qualitative
comparison across different assets/renderer/driver configurations, not a
controlled proof of a skybox fix. No new measured FPS data. Preserve the
working renderer as the baseline for future opt-in profiling and batching.

Remaining diagnostics: 553 failed instance lookups, 11 particle emitter
warnings, a path-graph connection correction, and one AL_INVALID_OPERATION
in SS2rPlatform_SoundChannel_IsPlaying. No user-visible audio problem reported.
These are separate open investigation items, not proof of failed gameplay.
Full campaign, persistence and prerendered movie validation remain pending.
This documentation-only update makes no engine changes.

## Airport/Regional Offices hardware test and controller QoL (2026-11-28)

Tester reports no rendering errors during partial Regional Offices and Airport
playthroughs using the client-array baseline. Airport opening motorcycle/vehicle
cutscene, crowded NPC combat and civilian interactions, weapons and melee, item
gifts, damaged-area lighting, overlapping smoke/fire/alpha effects all worked.
Frame rate was below 60 in demanding views but reportedly playable without
major stutter; no measured FPS or full-level completion claimed. Keep the
renderer unchanged for now; prioritize controller usability.

Switch-only right-stick Y sign is reversed relative to previous builds. With
the stock saved inversion option enabled (the retail default), physical up
should look up; the existing option still toggles direction. Horizontal aim,
dead zone, curve, menus and keyboard/mouse paths remain unchanged. A save with
the opposite inversion setting may need that setting toggled. Hardware test
both directions before declaring the adjustment verified.

English on-screen messages and in-game subtitles now translate explicit PC
control hints at the display boundary, using the default Switch mapping:
A action, B jump, Y punch, X kick, ZR primary fire, ZL secondary fire,
R reload, L swap/pickup, D-pad up hypo, down drop, left-stick click crouch,
right-stick click while holding forward dash, minus diary. The conversion is
bounded, preserves original markup for matched hints, and never edits the
GameDataFolder. Contextual melee alternatives precede generic mouse-button
hints. Based on stock English prompt vocabulary documented at
https://wiki.oni2.net/Quotes/Prompts. This is a first pass, not dynamic rebinding
or localization: journal pages, console documents, HUD help and baked-in
images/audio are not all covered. Unmatched text is retained. Check training,
interaction, pickup, hypo and diary notifications on hardware. No renderer,
asset, save format or gameplay simulation changes.

## Comlink and training console QoL follow-up (2026-11-29)

Tester confirms e9c0f4e on-screen training and interaction hints display
Switch buttons correctly. Comlink Help and training data-console text still
showed PC layouts. Startup log confirms level 11 and level 1 initialization,
both main scripts returning 0, revision 5 client arrays and both effects
passes enabled. Existing asset/emitter and isolated OpenAL warnings remain.

Reuse the existing bounded prompt translator in IGPG page text and hints.
Recognize dotted training-control rows (including alternate keyboard layout)
and render their default Switch equivalents without changing retail assets.
The Help tab now draws an original compact Switch control reference in its
existing main and hint text regions; the HUD overlay remains intact. This
intentionally replaces the PC Help page content, not other Comlink content.
Training table vocabulary based on OniGalore Quotes/Consoles. Unknown wording
and embedded images are not guaranteed adapted. Verify text fits the original
window and check all training console pages, Help and normal prompts on real
hardware. No controller mapping, save or renderer changes in this update.

## Release performance policy and QoL validation (2026-11-29)

Hardware tester confirms the Comlink/console QoL build 3e73401 (successful
CI run 46220000127) works well across the tested levels. The supplied startup
logs include three level 3 initializations with main script err=0, revision 5
client arrays, 24-bit depth, normal visibility, and both effects passes enabled.
No Switch GL error, invalid vertex, scratch exhaustion, or visibility/alpha
capacity warning appears. The debugger contains 1071 failed instance lookups,
22 emitter warnings across repeated sessions, and two AL_INVALID_OPERATION
reports (IsPlaying and Stop). These remain open diagnostic items.

The tester reports approximately 60 FPS in the previously demanding Bio Lab
boss scene after lowering the existing graphics quality slider, and finds
maximum quality playable at stock clocks in tested scenes. Exact slider tier,
frame timings, and all-level performance are not measured. This is qualitative
hardware evidence, not a guaranteed locked 60 FPS across the campaign.

Release decision: retain the current correct client-array renderer and the
original user-adjustable quality slider. Defer invasive batching/renderer
optimization until after the first public release unless a release-blocking
problem emerges. Do not require or automatically apply an overclock. Validate
at stock clocks, with maximum and reduced quality, including persistence of
quality preference, and document tradeoffs. The five engine quality tiers
configure character polygon budgets (1500/2200/3000/3400/4000), ray counts
(16/18/20/20/20), directional lights (1/1/2/2/2), and feature thresholds
for shadows, reflection mapping, trilinear filtering, high-quality textures,
cosmetic corpses and high-quality corpses. ONrPersist_SetGraphicsQuality
persists the preference and invokes ONrParticle3_UpdateGraphicsQuality.
These are existing engine settings, not new Switch-specific changes.

Prioritize campaign and checkpoint validation, prerendered movies, remaining
compatibility issues and packaging/licensing review. Preserve this successful
build as the regression baseline. Documentation only; no engine changes.

## Prerendered cinematics: first Switch FFmpeg implementation

Original Bink intro.bik/outro.bik were silently skipped: the legacy BINK_VIDEO
path is disabled on ARM64. Add a Switch-only FFmpeg demux/decode player with
stdio-backed AVIO for sdmc paths, RGBA conversion, aspect-correct letterboxing
at the drawable size, and a temporary SDL desktop GL context. It uses OpenAL
queued stereo PCM on the existing audio context, with bounded queue waits;
if audio is unavailable the video continues and logs that limitation. Video
pacing uses frame timestamps (fallback nominal frame rate); A/V sync and
suspend behavior require hardware testing. Controller button/key presses
skip playback. Missing movie files are nonfatal. Preserve normal game renderer
and original intro/outro triggers; the ending still runs after Motoko teardown.

Supply your own original intro.bik and outro.bik in GameDataFolder. Start the
app without markers to test intro, then restart and press a controller button
to test skip. For an easy ending-video test create an empty oni_test_outro.flag
alongside oni.nro; it plays outro instead of intro at startup and then opens
the normal menu. Delete it after the preview. The actual final-victory teardown
path still requires testing. Logs include [Switch movie] opening, decoder/audio
availability, first frame, and completion/skip frame counts. No shipped movies.
FFmpeg link dependencies now include avformat, swscale and swresample; retain
private-testing-only status pending dependency/source licensing review.

## Bink cinematics hardware validation (2026-11-29)

Baseline 4b3c3b7bc1d71def327bf3a81ed2d0c1ea707fa3 built successfully in CI
run 46222138047. The Switch OLED tester reports both original Bink movies
play correctly, without noticeable audio/video desynchronization or FMV
slowdown. This is a qualitative playback pass for the opening and ending
preview, not instrumented timing data. No new logs were supplied for this
report. Controller skipping, missing-file fallback, post-playback gameplay,
and the actual final-victory outro/exit lifecycle are not individually
confirmed by this report and remain explicit release validation items.

Earlier hardware reports confirm Airport checkpoint restoration after death
and use of a completed save file. Full campaign completion and fresh-save
persistence across restarts still require validation. Keep the stable renderer
and quality slider unchanged. Remove oni_test_outro.flag after previewing.
This documentation-only update changes no runtime code.

