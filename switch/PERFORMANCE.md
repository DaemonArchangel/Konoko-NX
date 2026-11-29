# Switch performance investigation — Phase 1 (2026-11-29)

Baseline: 2756eaa (engine identical to 19459aa), validated client-array path unchanged. Experimental branch switch-performance-profile; no optimization or hardware measurements yet.

## Build and capture

Run Switch engine development build against this branch (Actions > Run workflow > branch), or compile with the established toolchain. ONI_SWITCH_PROFILE defaults ON on this branch; -DONI_SWITCH_PROFILE=OFF compiles hooks away. Back up current NRO and persist.dat, use application mode, stock data and stock clocks. Install the profiling artifact's oni.nro in sdmc:/switch/oni/oni.nro. It creates sdmc:/switch/oni/oni_profile.csv on first eligible gameplay frame, overwriting prior CSV. Batches of 120 rows are appended with no persistent SD handle; pause screen, win/lose transition and normal gameplay return flush the partial batch. Abrupt shutdown can lose up to 119 rows. Copy CSV before next launch. If the file fails to open/write, profiling disables itself. No remote telemetry.

Optional empty flags alongside NRO, restart between modes:
- oni_perf_off.flag: disable instrumentation at runtime for overhead control.
- oni_perf_cpu_only.flag: disable GL timer queries if unsupported or intrusive.
- oni_perf_draw_timing.flag: separately time every affected client-array submission (additional overhead).
Remove all flags for normal baseline, including prior renderer diagnostic flags. Do not use immediate-mode fallback in regular profiling.

## CSV interpretation

One row per eligible gameplay loop; frame_id increasing, gaps possible. level and quality are engine enum values. game_ticks counts game update ticks. loop_ms covers input through frame end inclusive of swap, excluding later loop logic and CSV writes. interval_ms is start-to-start elapsed time associated with the preceding frame (-1 after known breaks/quality or level changes), includes logger overhead and unrecognized OS/menu stalls. prior_flush_ms gives append cost of preceding interval; report flush influence separately. Main-thread CPU time from Horizon svcGetInfo thread ticks using ARM system tick frequency; unavailable=-1. main_cpu_pct is main-thread runtime / loop wall time, not aggregate CPU or per-core load. Small boundary overhead can affect estimates. Subphase wall timings include waits and are nested: AI/character/physics/particle update inside update; visibility/environment/character/object/decals/particle/overlay/idle inside display; sort and swap inside frame_end if engine order matches. Depth and array timings overlap phases. Do not sum parents and children. Array counts cover the validated textured vertex-color client-array frontend, not all GL draws. State updates count gl_private_state_update calls. sorted_objects counts replayed entries. depth_reads counts valid point-visibility GL reads; depth_read_ms covers glReadPixels only. array_submit_ms meaningful only when detailed_draw=1.

GPU: optional GL_TIME_ELAPSED every eighth frame, one pending query, nonblocking availability check before reading. gpu_status: 0 disabled/not initialized, -1 unavailable, 1 query allocated (not proof valid results). gpu_sample_frame identifies earlier sampled frame, 0 with gpu_span_ms=-1 if no result. Join by frame_id (discard samples with absent IDs). Query encloses rendering before swap; elapsed span can include GPU starvation/idle between submissions; NOT GPU busy percent, shader occupancy or raw hardware counter. No forced glFinish, clock changes, GPU register probing or VSync change. Validate results on hardware, use CPU-only flag if errors/instability. External hardware monitor can independently provide busy percentages, clocks and per-core load if available; not part of this build.

## Test matrix

Same stock data, OLED, checkpoint, camera, mode and clocks; settle after loading. Capture 30–60 seconds per scenario. Separate sessions and descriptive CSV filenames. Quiet training/warehouse vs heavy Bio Lab fight/effects. Repeat heavy scene at maximum and reduced quality. Repeat default capture for reliability, then CPU-only same scene. Detailed per-array timing only as targeted repeat. Compare original NRO or profiler-off against profile build to evaluate overhead; avoid concurrent setting changes. Optional later matched particle/alpha diagnostic flag tests (visual omissions intentional). Avoid sleep/HOME/pause during measurement. Exit normally and copy oni_profile.csv, startup.txt and debugger.txt. Record level/checkpoint, quality, actions, handheld/docked, clocks and any issues.

Compute median/p95/p99 of loop/interval, FPS as frames / elapsed time (not mean instantaneous FPS), isolate flush and discontinuity influence, align GPU results by sampled frame ID. At 60 FPS budget 16.67ms; 30 FPS 33.33ms. High main-thread runtime with many array draws suggests CPU frontend limits; high readback time suggests synchronization; long GPU spans with low CPU runtime warrant GPU investigation but don't prove GPU saturation. Swap wait may be VSync, buffer acquisition or GPU backpressure. CPU wall timings alone do not prove CPU execution time. Profile before changing renderer; batch only compatible state/order if evidence warrants. Raw GPU busy/aggregate CPU usage unavailable in this capture. Do not merge without testing.

## Handoff

Read DEVELOPMENT_HANDOFF.md and switch/README.md for established baseline. Existing upstream debug timing infrastructure informed phase selection but independent low-overhead CSV avoids enabling unrelated debug mode. Source-only first pass; build and hardware tests pending.


## First on-device capture — 2026-11-29

Build eabebee, CI 46288191928 success, artifact 15321251842. User provided oni_profile.csv, startup.txt, debugger.txt and key_config.txt. CSV has 22,674 frames, quality enum 4 throughout, level IDs 11 (15,613) and 3 (7,061). GPU queries successfully returned 2,834 unique samples; detailed_draw=0. Logs confirm 1280x720, Mesa 20.1.0-rc3 NV120 GL 4.3 compatibility, arrays rev5, normal visibility aging, particle/environment alpha enabled, intro skipped. No reported Switch GL error in supplied logs. No raw logs committed.

Analysis: exclude four loops >=100 ms (frames 1=392.576, 3274=100.620, 15613=13134.397, 16141=128.210 ms), leaving 22,670 regular loops. Frame 15613 spans nested rendering during update/level selection (481,218 array draws); phase counters double count here. Exclusion is for representative throughput, not denial of stalls. Align interval_ms with preceding frame, exclude -1/discontinuous or different level. 22,666 valid regular-frame intervals, 540.822s; overall 41.91 FPS including CSV append overhead, 43.10 FPS excluding intervals with a recorded append. Not a matched benchmark and no clocks/power-mode telemetry. All data at quality 4; no quality A/B.

| Metric | Level 11 | Level 3 |
| --- | ---: | ---: |
| Regular frames | 15610 | 7060 |
| Interval FPS incl. logger | 42.85 | 39.97 |
| Interval FPS excl. append | 44.10 | 41.04 |
| Median loop ms | 21.477 | 23.618 |
| p95 loop ms | 33.229 | 34.930 |
| p99 loop ms | 43.686 | 41.400 |
| Median main CPU ms | 20.970 | 22.867 |
| Median main CPU occupancy % | 97.84 | 98.06 |
| Median display ms | 19.385 | 22.041 |
| Median character draw ms | 10.976 | 13.956 |
| Median environment draw ms | 2.646 | 3.284 |
| Median visibility ms | 2.665 | 2.077 |
| Median update ms | 1.146 | 0.731 |
| Median array draws | 1998 | 2279 |
| Median state updates | 511 | 433 |
| GPU elapsed median ms | 1.459 | 1.337 |
| GPU elapsed p95 ms | 9.403 | 12.729 |
| Correlation draws vs loop time | 0.937 | 0.939 |

Combined regular-loop averages: 23.198 ms loop, 22.323 main CPU ms (96.23% aggregate runtime ratio); display 20.969 ms (90.39% of loop), character draw 12.038 (51.89%), env draw 3.595 (15.50%), visibility 2.600 (11.21%), overlay 1.750, update 1.158, sort replay 0.624, swap 0.338, particles draw 0.296, audio 0.039. Display subphases nested; do not add parent and children. No point visibility depth read occurred. Median GPU query 1.418 ms, p95 10.631, p99 16.162; query spans not raw GPU utilization. GPU limits in other scenes remain possible. Median per-frame CPU occupancy 97.9%, strong main-thread CPU rendering bottleneck evidence. Array count/loop correlation not causality: scene complexity increases transform, clipping, state changes, and submissions together. Per-polygon timing absent, so cannot assign all character draw time to GL calls. Lowest/highest draw quartiles: level 11 1213/2902 median draws and 16.730/28.198 ms median loop; level 3 1733/3209 draws and 18.339/31.778 ms. Current array frontend makes 12 GL calls per polygon plus other state changes.

Profiler overhead: 189 observed CSV append timings, median 79.698 ms, total 15.057s, p95 92.973 ms; periodic logging causes hitching. Overall interval p99 51.384 ms vs 43.582 ms without recorded append. Future profiler should buffer larger captures or defer writes to safe points, avoid blocking gameplay and distinguish nested menu/load rendering from simulation frames. Existing upstream diagnostic logs [131] (396 lines) and [128] (108 lines) can also distort cutscene measurements. Debugger: 809 failed instance lookup lines, 11 emitter warnings, two AL_INVALID_OPERATION, one path graph correction, not shown to dominate runtime. Key config is unchanged input context.

Next experiment: existing oni_perf_draw_timing.flag, matched checkpoint/camera at quality 4, one short capture and one flag-free control. Optionally CPU-only control. Measure array_submit_ms relative to display and loop (nested, inclusive), quantify overhead. Then target conservative array submission batching/state minimization if justified, preserve projective UV, colors, primitive semantics, draw order and existing corruption workaround. If array time is modest, instrument character transforms/clipping/lighting before redesign. No change to engine code in this analysis session. No measured speedup claimed.
