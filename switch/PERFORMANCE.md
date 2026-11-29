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
