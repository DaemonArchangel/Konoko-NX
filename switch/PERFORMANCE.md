# Switch performance investigation — Phase 1 (2026-11-29)

Baseline: 2756eaa (engine identical to 19459aa), validated client-array path unchanged. Experimental branch switch-performance-profile; no optimization or hardware measurements yet.

## Stock-clock performance policy (maintainer directive, 2026-11-29)

A playable experience at Nintendo's normal operating clocks is a non-negotiable project requirement. No mandatory CPU, GPU or memory overclock, no automatic clock changes, and no dependency on sys-clk or other clock-control tools. Normal handheld/docked frequency behavior is supported; do not force a docked clock profile in handheld mode. Optimize actual engine and driver workload, frame pacing and efficiency rather than increasing clock speeds. All release acceptance and comparative performance tests must use stock clocks, document hardware/power mode/quality and identify the build; explicitly distinguish reported settings from independently measured clock telemetry. Target the original Switch family (V1, V2, Lite, OLED); OLED testing is not proof of the other models. Aim toward consistent 60 FPS at maximum quality without sacrificing original visual fidelity, but this is an engineering aspiration, not a release guarantee. Retain the original quality slider for demanding scenes and user choice. Prioritize stable gameplay and visual correctness over benchmark gains.

The maintainer reports no visual errors or downgrades during the revision 1 mesh batching tests on levels 3 and 4, and considers the optimization solid. This is positive hardware feedback for those scenes, not exhaustive validation. Preserve the measured gains and regression baseline; next investigate logging-induced stutter and remaining environment submission costs before considering broader changes.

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


## Detailed draw timing capture and first optimization experiment — 2026-11-29

Second capture: 8,400 frames, quality 4, detailed_draw=1 throughout. Level 3: 5,042 rows; level 4: 3,358. Exclude 3 loops >=100ms (1: 276.11ms; 521: 191.27ms; 5042: 10,476.81ms, 319,323 draws during level transition), leaving 8,397 regular loops. Same threshold as first capture. 
| Metric | Level 3 | Level 4 | Combined |
| --- | ---: | ---: | ---: |
| Regular frames | 5039 | 3358 | 8397 |
| Mean loop ms | 24.456 | 25.226 | 24.764 |
| Median loop ms | 22.296 | 22.135 | 22.227 |
| p95 loop ms | 36.698 | 48.574 | 42.070 |
| Median main CPU occupancy % | 98.04 | 97.94 | 98.01 |
| Mean display ms | 22.584 | 22.911 | 22.715 |
| Mean character draw ms | 14.126 | 13.943 | 14.053 |
| Mean array submission ms | 12.951 | 14.060 | 13.394 |
| Median array submission ms | 11.152 | 12.298 | 11.924 |
| Mean array draws | 2308 | 2492 | 2382 |
| Array submission / loop (sum ratio) | 52.96% | 55.74% | 54.09% |
| Weighted us per array draw | 5.610 | 5.641 | 5.623 |
| Interval FPS incl logger | 39.83 | 38.69 | — |
| Interval FPS excl logger writes | 40.87 | 39.63 | — |

Combined array time is 58.97% of display time (overlap with character/environment; not additive). Array draw count vs array time Pearson r=0.997; draw count vs loop r=0.940. 1,048 returned unique GPU samples on regular rows, median 1.303ms, p95 13.260ms; not GPU busy percentage. Zero depth reads. 69 observed CSV append intervals, median 77.18ms, total 5.318s. Level 3 previous/new median loop in 2000–2499 draw bin: 23.58/23.38ms, 2500–2999: 27.35/27.10ms. Scene not matched, overhead not isolated. Detailed measurement brackets 12 GL calls (not surrounding gl_set_textures), includes timing perturbation and driver waits. Strong enough to prioritize submissions, no exact savings established. Logs append across sessions; latest startup 14:58:30 confirms arrays rev5, 720p, level 3 then 4, normal effects, intro skip. Latest debugger: 599 failed lookup lines, 11 emitter warnings, one AL_INVALID_OPERATION, four decal size >2048 warnings (2200–2664 bytes), separate correctness issue. No reported Switch GL errors. No raw logs committed.

### Experimental mesh batching revision 1

Opt in with empty oni_gl_mesh_batch.flag beside NRO. Default remains revision 5 individual arrays; old immediate-mode flag not a valid test control. Only two unclipped, vertex-shaded object mesh triangle loops are scoped (BackFaceKeep_ClipAccept_ShadeVertex and active bitvector helper). Within scope only default textured vertex-color mode, constant alpha 255, clean nonadditive texture, and validated array path allowed. Existing GL texture setup remains before every triangle. Queue copies exact three generated vertices into bounded static storage (256 triangles), flush at capacity and before returning from loop. No changes to clipping, lighting, sorting, fans, pentagons, alpha replay, matrices, texture setup or ordering. Final GL color/UV restored to last vertex by original submit helper. Scope is not a general-purpose deferred renderer; do not extend across state/texture changes or other draw types without auditing. No claim of hardware correctness or speedup until test. CSV adds batch_draws and batched_triangles; array_draws now counts actual GL submissions (including batch draws); array_vertices still counts actual submitted vertices. Detailed array_submit_ms includes queue copy timing and physical submit timing, not gl_set_textures. Derive original logical polygon equivalents = array_draws - batch_draws + batched_triangles. Test matched scene with flag absent then present (both same NRO, quality 4, clocks, mode, same camera and same detailed timing setting). Compare vertices, logical polygons, physical draws, batch coverage, loop median/p95 and array time; inspect visual regressions, especially warehouse, Bio Lab boss and particles, UI, alpha. If any corruption, remove flag, restart and report. CI and hardware validation pending.


## Mesh batching revision 1 hardware capture — 2026-11-29

Maintainer reported mildly better subjective performance, not dramatic. Startup session 15:12:00 confirms opt-in requested, arrays rev5, triangle fans, stock visibility and effects, 1280x720; new CSV confirms actual batching on every regular row. 11,640 rows, quality 4 and detailed_draw=1 throughout; level 3 5,871 and level 4 5,769. Exclude loops >=100ms consistently with previous captures: frame 1 (403.033ms), frame 5871 (12,721.880ms, nested level transition); 11,638 regular rows. Prior detailed unbatched capture: 8,397 regular rows. No same-build flag-off capture, matched camera path or clock telemetry; cross-session comparison is observational, not controlled A/B. No visual regression explicitly reported, not exhaustive regression validation.

| Metric | Before L3 | After L3 | Before L4 | After L4 |
| --- | ---: | ---: | ---: | ---: |
| Mean loop ms | 24.456 | 17.637 | 25.226 | 17.538 |
| Median loop ms | 22.296 | 16.706 | 22.135 | 16.696 |
| p95 loop ms | 36.698 | 22.644 | 48.574 | 24.480 |
| Mean main CPU ms | 23.334 | 13.402 | 24.059 | 13.356 |
| Mean array submit ms | 12.951 | 2.980 | 14.060 | 3.422 |
| Mean character draw ms | 14.126 | 5.056 | 13.943 | 4.488 |
| Mean physical array draws | 2308 | 424 | 2492 | 480 |
| Mean logical array polygons | 2308 | 2382 | 2492 | 2403 |
| Mean array vertices | 7194 | 7346 | 7784 | 7421 |
| FPS incl regular logging intervals | 39.83 | 54.71 | 38.69 | 54.98 |
| FPS excl intervals with append | 40.87 | 56.68 | 39.63 | 57.01 |

Combined: mean loop 24.764 -> 17.588ms; mean main CPU 23.624 -> 13.379ms; median occupancy 98.01 -> 72.02%; mean array time 13.394 -> 3.199ms (-76.1%), character draw 14.053 -> 4.774ms, display 22.715 -> 12.117ms. Logical polygon equivalent = array_draws - batch_draws + batched_triangles. Mean logical 2392.237, physical 451.769, batch draws 48.817, batched triangles 1989.285. Sum-weighted coverage 83.16%, draw reduction 81.12%, 40.75 triangles/batch. 1454 regular GPU result rows, median 1.2034ms, p95 3.7042ms; zero depth reads. GPU span not busy percentage. Start-to-start intervals aligned to preceding regular frame, same level and contiguous ID, positive interval; 11,637 intervals over 212.192s vs 8,396 over 213.275s. FPS 39.37 -> 54.84 (+39.3%); omit intervals with recorded append 40.37 -> 56.84. Median loop 22.227 -> 16.701ms, p95 42.070 -> 23.436ms, p99 53.425 -> 28.291ms. Nonappend intervals <=17.5ms 11.60 -> 79.24%; >33.33ms 11.82 -> 0.13%. Pacing floor near 16.67ms suggests frame cap/pacing, not proof of exact mechanism. CSV append 96 times, median 77.125ms, total 7.461s; approximately every 2.2s, still intrusive. p99 interval incl append 62.232 -> 30.868ms, excl append 53.460 -> 28.295ms. 

Workload bin sanity check (logical polygons, not physical draws; camera/material mix still differs): L3 3000–3499 median loop 30.71 -> 20.02ms, submit 18.09 -> 6.32ms (561/564 samples); L4 2500–2999 median loop 26.45 -> 16.68ms, submit 15.39 -> 3.27ms (349/1209). L4 5000–5499 median loop 49.43 -> 28.23ms (61/94). Remaining slow loops >20ms: mean loop 23.181ms, main CPU 22.253ms, median occupancy 97.96%, array submit 7.362ms, environment draw 7.163ms, character draw 6.152ms, visibility 3.119ms, 1142 physical array draws, 1247 state updates. Nested phases not additive. Remaining CPU-heavy scenes suggest environment submission/state and visibility investigation; no proof all residual draws belong to environment. Prioritize profiler write mitigation before subjective benchmark, retain opt-in mesh batching pending regression tests, audit environment texture/state boundaries and instrument draw counts by phase before broadening batch scope. No need to change quality or clocks. Debugger 599 failed lookups, 11 emitter warnings, one AL_INVALID_OPERATION, one path graph correction, three oversized manual decal warnings (2352/2176/2064 vs 2048). No explicit Switch GL errors in supplied logs. key_config identical to prior. No raw logs committed. No engine code changes in this analysis session.
