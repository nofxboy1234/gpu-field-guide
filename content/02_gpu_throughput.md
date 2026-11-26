---
title: The GPU Is a Throughput Machine
part: Foundations
order: 2
summary: Understand warps, occupancy, divergence, and bandwidth so you can tell which limit your frame is hitting.
sources: RTR ch. 3, 18, 23; LO Advanced Data, Advanced GLSL; sokol_gfx.h
---

## The short version

A GPU is not a fast CPU. It is a machine built to keep thousands of simple threads in flight and to move bytes at high rates. Latency is hidden by switching warps, not by making any single thread fast. Most frames that are not draw-call bound are bandwidth bound, and the arithmetic is easy enough to do on paper before you profile.

## A GPU trades latency for throughput

Real-Time Rendering's Chapter 3 draws the contrast sharply. A CPU spends area on caches, branch predictors, and out-of-order machinery because it must run unpredictable scalar code quickly. A GPU spends area on many shader cores and register files because its work is a stream of similar, independent invocations.

The GPU's bet is that independence hides latency. A texture fetch can take hundreds or thousands of cycles; rather than stall, the scheduler swaps in another group of threads, with enough per-thread state that the swap costs nothing. Throughput is high and per-thread latency is poor. That trade explains most performance rules that follow.

::: theory Real-Time Rendering
Chapter 3 calls the GPU a stream processor optimized for throughput, the maximum rate at which data can be processed. It notes that using less area for caches and control means each shader core has higher latency than a CPU core, and that warp switching is the major mechanism that hides it.
:::

## Warps hide latency until they diverge

Threads that run the same shader are grouped into warps, 32 threads on NVIDIA, or wavefronts, commonly 64 on AMD. A warp executes one instruction across all lanes in lockstep. That is SIMT: single instruction, multiple threads. When the warp hits a memory access, every lane issues its own address and the whole warp waits, so the scheduler switches to another warp.

Divergence is the tax. If an `if` splits a warp, the hardware executes both paths and masks off the lanes that did not take each one. A uniform branch is free; a split branch doubles instruction issue for that region. The same applies to loops with per-thread trip counts. Coherent branches matter more than branch count.

Occupancy is active warps divided by the maximum a multiprocessor supports, limited by registers, shared memory, and fixed-function resources. More active warps mean more chances to swap when one stalls, which is how latency is hidden. Real-Time Rendering works an example: with a 256 KB register file, a 32-wide SIMD, and 27 registers per thread, about 76 warps fit, so occupancy is capped at 1. At 150 registers, about 14 fit, roughly 0.43. The long shader may still win, but it can hide fewer stalls.

High occupancy is not a goal by itself. A texture-streaming shader may thrash the cache at maximum occupancy, while long independent instruction chains can hide latency at lower occupancy. The question is whether enough warps are ready when an expensive instruction issues.

::: note Quads and small triangles
Fragment shaders run on 2 by 2 pixel quads so that derivatives can be computed. A triangle smaller than a quad still shades up to four pixels, and some lanes are masked off. Many tiny triangles waste both rasterizer setup and fragment lanes. Real-Time Rendering treats this as quad overshading.
:::

## Bandwidth is usually the wall

Moving bytes is expensive. Every target you write and every texture you sample costs bandwidth. Do the arithmetic before you add a pass.

A 4K target is 3840 by 2160, or 8,294,400 pixels. RGBA16F is 8 bytes per pixel, so one full write is 66,355,200 bytes, about 66 MB. If a blur or composite reads the target and writes it back, that is about 133 MB per frame, or 7.96 GB/s at 60 frames per second, before depth, texture sampling, or the next pass.

Add a 32-bit depth buffer: another 4 bytes per pixel, about 33 MB per write. A depth read plus write adds about 66 MB, pushing the frame past 199 MB and nearly 12 GB/s. Multiply by a G-buffer, a shadow pass, or 4x MSAA. A discrete card may have hundreds of gigabytes per second, but every pass competes for that budget.

Arithmetic intensity is the ratio of operations to bytes moved. A shader that samples one texture and does a few multiplies is a memory stream with math attached, while a compute shader that reuses a tile in shared memory has high intensity. On a bandwidth-limited machine, moving fewer bytes beats executing fewer instructions.

::: practice LearnOpenGL
LearnOpenGL's Advanced Data page is about feeding the machine efficiently: `glBufferSubData` for partial updates, `glMapBuffer` for direct writes, and batching attributes into one buffer instead of many small ones. Its Advanced GLSL page covers the shader-side view of the same hardware, including how uniform data and built-ins behave. Neither page can make a bandwidth-bound pass faster; they reduce CPU overhead and improve locality.
:::

## Overdraw and early-z decide what a fragment costs

Overdraw is the number of fragments shaded per pixel. If a wall, a floor, and a character overlap, those pixels are shaded three times unless the hidden fragments are rejected.

Early-z is that rejection. The GPU tests depth before running the fragment shader and kills fragments that are behind. This is why drawing opaque geometry roughly front to back helps, and why a depth prepass can pay off when shaders are expensive. Early-z generally turns off when a shader writes depth or uses discard, because the final depth is unknown until the shader runs.

Transparency defeats the optimization. Blended fragments must run the shader and read the destination. Overdraw from particles, foliage, and glass is often the real fill-rate cost, not opaque geometry.

## Tiles and unified memory move the bandwidth around

Desktop GPUs historically use immediate-mode rendering. Geometry is transformed and rasterized in submission order, and fragments read and write a framebuffer that lives in video memory. Bandwidth to that memory is the constraint.

Tile-based GPUs, common in mobile, sort triangles into screen tiles after geometry processing. Each tile's framebuffer stays on chip while the tile is shaded, so color and depth traffic happens in fast local memory and the tile is written out once. Real-Time Rendering calls this sort-middle and uses Mali as its example. Some tile GPUs also run a per-tile depth prepass.

Tiled rendering saves bandwidth and power but buffers geometry per tile and can flush on state changes. Immediate rendering handles arbitrary blending order, but pays for every framebuffer access in VRAM.

| | Immediate | Tile-based |
|---|---|---|
| Framebuffer | In VRAM | On chip, per tile |
| Geometry order | Submission order | Sorted into tiles |
| Strength | Arbitrary blend order | Bandwidth and power |
| Weak spot | Framebuffer bandwidth | Per-tile buffering, flushes |

{{figure:tile-vs-immediate.svg|Immediate-mode GPUs shade every triangle as it arrives; tile-based GPUs bin geometry into screen tiles first, then shade each tile once with an on-chip framebuffer.|Original diagram, after RTR ch. 3 and 23.}}

Memory architecture matters too. Discrete GPUs have their own VRAM and talk to the CPU over PCIe; Real-Time Rendering gives 15.75 GB/s for 16-lane PCIe 3 and 31.51 GB/s for PCIe 4, against 320 GB/s for the GTX 1080's VRAM. Integrated GPUs and consoles use unified memory, where CPU and GPU share DRAM. That removes the PCIe copy but makes both compete for bandwidth.

::: sokol sokol_gfx.h
Query the device instead of guessing. `sg_query_limits()` reports values such as `max_image_size_2d`, `max_image_size_cube`, `max_vertex_attrs`, `max_color_attachments`, and `max_texture_bindings_per_stage`. `sg_query_features()` reports capabilities such as `compute`, `origin_top_left`, `msaa_texture_bindings`, and `draw_indirect_base_instance`. There is no `glGetString` culture here, and no extension string parsing.
:::

The limits are runtime values, not compile-time constants. A pipeline that needs eight color attachments may work on one backend and fail on another. If you want portable behavior, set `.enforce_portable_limits` in `sg_desc` and design within those bounds. Check `sg_query_features().compute` before shipping a compute pass; the GL backend does not support compute.

## How the three sources fit

Real-Time Rendering supplies the architecture: SIMD lanes, warps, occupancy, divergence, memory hierarchies, and the tile versus immediate distinction. It also supplies the bottleneck method: change one stage's workload and see whether frame time moves.

LearnOpenGL supplies the practical buffer and shader habits that keep the CPU from wasting the GPU's time. Its advanced pages are about feeding data efficiently, not about the hardware model itself.

sokol supplies the queries and the explicit state model. Instead of assuming a texture size or a binding slot count, you ask `sg_query_limits()`. Instead of relying on a driver to hide a state change, you build a pipeline once and bind it. The machine is the same; the API just makes its limits visible.

## If you remember one thing

A GPU hides latency with parallelism and runs out of throughput at its memory system. Count the bytes your frame moves before you count the instructions.
