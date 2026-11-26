---
title: Profiling and the Optimization Playbook
part: Performance
order: 19
summary: Measure in milliseconds, find the bound stage, capture a frame, then fix the biggest cost first.
sources: RTR ch. 18-19; LO In-Practice Debugging; sokol_gfx_imgui and sapp timing
---

## The short version

Optimization starts with a measurement, not an idea. Decide whether the CPU or the GPU is limiting the frame, capture a frame to see which pass costs what, and fix the largest cost first. Then keep the measurement so the next change does not silently undo the last one.

## Measure in milliseconds, not frames per second

FPS is a reciprocal, so averaging it lies. RTR's example: frame rates of 50, 50, and 20 average to 40 FPS, but the frame times are 20, 20, and 50 ms, which average to 30 ms, or 33.3 FPS. Convert to milliseconds as soon as you record anything.

Measure the whole frame with vsync off, or the display refresh becomes your measurement floor. Keep the window size fixed, because a resized window changes both fill cost and the scene's LOD choices. Run long enough to see a steady state, and report a percentile, not a single best frame, because hitches matter more than the mean.

`sokol_time` gives you `stm_laptime` around a CPU section. For the frame, `sapp_frame_duration()` returns a smoothed duration in seconds, and `sapp_frame_duration_unfiltered()` gives the raw value when you want the jitter. Print both as milliseconds and you have a permanent, cheap instrument.

## Find out which processor is waiting

The fastest test is to remove work and see what happens. Halve the resolution: if frame time drops a lot, you are pixel-bound. Double the vertex count with no visual change: if frame time rises, you are geometry-bound. Simplify the fragment shader to a constant color: if time drops, you were shader-bound. RTR lays out this family of tests per pipeline stage, and the logic is always the same: change one stage's workload and watch the total.

For the CPU, run with a null driver if the API has one, or simply comment out draws. If the frame does not get faster, the CPU is already the limit. For the GPU, lower the clock if you can, or scale internal resolution. A useful signal is a large gap between CPU frame time and GPU frame time: one processor is waiting on the other.

Watch for synchronization that looks like slowness. Reading back a buffer or query result stalls the pipeline, and one readback can cost more than the pass it measures. RTR notes that CPU framebuffer access flushes the pipeline; the same is true of `glFinish` and of mapping a buffer the GPU still writes.

::: theory Real-Time Rendering
Chapter 18's method is controlled subtraction: change the workload of one stage, keep the others fixed, and see whether total time moves. Chapter 19 adds that there is always a bottleneck, and it moves during a frame, so a single number is a summary, not the truth.
:::

## Capture a frame before you change a line

A frame capture shows every draw, its state, its resources, and its duration. RTR lists the usual suspects: RenderDoc for Vulkan, D3D, and OpenGL; NVIDIA Nsight; Microsoft PIX for D3D12; AMD's Radeon GPU Profiler; Intel GPA; Xcode Instruments with Metal System Trace on Apple platforms.

The workflow is the same everywhere. Capture one frame at a known camera position, sort the event list by duration, and look at the top three passes, not the top thirty. Inspect the pipeline state of the worst draw: blend mode, target format, shader, textures. Then change one thing and capture again.

Label your passes. sokol's `sg_push_debug_group("Shadow pass")` and `sg_pop_debug_group()` bracket a section so the capture shows names instead of anonymous draws where the backend supports it, and `sokol_gfx_imgui.h` gives you a capture UI over the same `sg_*` call stream if you want something in-app.

When the problem is correctness rather than speed, the same tools apply.

::: practice LearnOpenGL
LearnOpenGL's `glCheckError` macro loops `glGetError` until `GL_NO_ERROR` and prints file and line, turning a silent black screen into a location. Its debug-output callback adds source, type, and severity.
:::

::: sokol sokol_gfx
sokol has no `glGetError`. Every resource and pipeline desc goes through a validation layer, and violations are logged through your `slog_func` instead of being stored in a global error flag. The practical change is that you fix the call site rather than polling after it, and an immutable pipeline catches most illegal state combinations at creation time.
:::

## GPU timers, occupancy, and overdraw

GPU timestamp queries tell you how long a pass took on the GPU. They are not free: the results arrive later, and a naive readback every frame serializes CPU and GPU. Query a few passes, not every draw, and read the results a frame or two behind.

Occupancy is how many threads the GPU can keep in flight. Register pressure is the usual limiter: a shader that uses many registers allows fewer resident threads, and latency hiding gets worse. Small triangles make it worse again, because a 2×2 quad may be mostly outside the triangle while all four fragments run the shader.

Overdraw is the other silent cost. Render the scene with depth testing off and additive blending using a color of 1/255, then read the result: each surface increments the pixel by one level, so the image shows depth complexity, capped at 255. RTR describes exactly this trick. Bright areas are where you are shading fragments that get thrown away.

Also check the format of your targets. A post-process chain that reads and writes RGBA16F at 4K moves about 133 MB per pass, near 8 GB/s at 60 Hz. Two such passes are already a bandwidth budget.

## The fix ladder

Work down this list, because the top items usually pay back the most:

1. Cut draw calls and state changes: batch by state, instance repeats, merge static meshes.
2. Cut submitted geometry: frustum and occlusion culling, then LOD and impostors.
3. Cut fill: sort opaque front to back, avoid overdraw, shrink render targets.
4. Cut shader cost: fewer textures, fewer instructions, lower precision where it is safe.
5. Cut synchronization: no per-frame readbacks, no `glFinish`, async queries.
6. Cut resolution: render at 80 percent and upscale, or run expensive effects at half rate.

Half-rate effects are the standard lever for SSAO, bloom, and particles. The cost is quality at edges, which a bilateral upsample or a composite pass hides well.

| Symptom | Likely cause | Fix |
| --- | --- | --- |
| CPU time high, GPU idle | draw calls and state changes | batch, instance, fewer passes |
| Frame time scales with resolution | fill rate or shader cost | half-res effects, cheaper shaders, less overdraw |
| Frame time scales with lights | per-pixel light loop | tiled or clustered light lists |
| GPU busy but timers show gaps | synchronization or readback | remove stalls, defer query reads |
| Stutter with a good average | allocations, shader compile, GC | preallocate, warm up pipelines, pool |
| Lower FPS only when close to geometry | overdraw, no LOD | front-to-back sort, LOD, occlusion |
| Shader change barely helps | bound elsewhere | re-measure before rewriting |

## Regression testing is part of the feature

A performance fix without a test is a temporary fix. Keep a fixed scene, a fixed camera path, and a recorded input sequence. Record frame time in milliseconds, per pass if you can, and compare against a stored baseline with a tolerance instead of an exact number.

Run the benchmark in a release build with the validation layer off, because sokol's validation and a GL debug context both cost time. Warm up for a few hundred frames so shader compilation and allocation settle. Capture on the same GPU and driver, and note the clock behavior, since boost and power management make the same code run at different speeds on different days.

Tools help here too. RenderDoc can replay a capture deterministically, and vendor counters can be recorded as a series. The point is not a perfect number. It is to notice the day a change costs 2 ms.

## How the three sources fit

RTR gives you the method: isolate the bottleneck by controlled subtraction, measure in milliseconds, and treat the frame as a pipeline whose bottleneck moves. It also warns that clocks and counters are noisy, so one machine's benchmark is not a law.

LearnOpenGL gives you the debugging habits: poll every error flag, wrap the check so it names a file and line, and use debug output when the driver can explain the call. A debug context is slower, so it does not belong in a benchmark.

sokol replaces the error-flag culture with validation at creation and logging through `slog_func`. There is no global state to poll and no code to forget. You get an API that rejects an illegal pipeline when you build it, a capture UI for the call stream, and timing from `sapp_frame_duration()` and `sokol_time`. Keep LearnOpenGL's discipline of checking early; only the mechanism changes.

## If you remember one thing

Measure first, fix the largest cost, and measure again. Every optimization you do not verify is a rumor, and every pass you add is a new bill someone has to pay.
