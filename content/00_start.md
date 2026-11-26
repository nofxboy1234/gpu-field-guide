---
title: Start Here
part: Start
order: 0
summary: How this guide combines Real-Time Rendering, LearnOpenGL, and sokol, and how to read it fast.
sources: Real-Time Rendering 4th ed.; learnopengl.com; sokol headers
---

## What this is

This is one book assembled from three sources that usually live apart:

- **Real-Time Rendering, 4th edition (RTR)** explains the model: what the pipeline does, why the math looks the way it does, and which tradeoffs are fundamental.
- **LearnOpenGL (LO)** turns the model into working OpenGL 3.3 code, one feature at a time.
- **sokol** is a set of single-file C headers that gives you the same capabilities with a modern, stateless API. Its header comments are effectively a second textbook, written by someone who has shipped a lot of renderers.

The goal is less total reading than the three sources separately, not more. Every chapter states the idea, shows the canonical implementation, then shows how the same thing is expressed in sokol, including where sokol deliberately differs from OpenGL.

## The mental model: a frame is a funnel

Everything in this guide hangs off one picture.

{{diagram}}

Data shrinks and then explodes. A scene submits millions of vertices, they become hundreds of thousands of triangles, those cover millions of pixels, and the merge stage throws most of them away. Each stage has a different cost driver, which is why "make it faster" has no single answer.

If you remember the funnel, the rest of the guide is filling in the boxes: what each stage can and cannot do, how to feed it, and how to stop feeding it things it does not need.

## The three sources, and what each is good for

| | Real-Time Rendering | LearnOpenGL | sokol |
|---|---|---|---|
| **Role** | Theory and vocabulary | Concrete OpenGL recipe | Implementation and API |
| **Strengths** | Why techniques work, cost models, the full landscape | Exact steps, shader code, common gotchas | Clean object model, cross-platform, readable headers |
| **Weaknesses** | API-agnostic, no copy-paste code | Dated OpenGL, global state everywhere | Sparse prose; API changes between versions |
| **Best used for** | Deciding *what* to do | Learning *how* it was traditionally done | Shipping *something that runs* |
| **In this guide** | Theory boxes | Practice boxes | Sokol boxes + compiled examples |

The three fit together like this: RTR gives you the *map*, LO gives you a *worked route* through one particular city, and sokol gives you a *car with a different dashboard*. Same destination, different controls. The guide points out every place where a habit from the OpenGL route will steer you wrong in the sokol car.

## The map

Twenty-three chapters, grouped into five parts.

| # | Chapter | What you get |
|---|---|---|
| 01 | One Frame, End to End | The four pipeline stages and who owns each one. |
| 02 | The GPU Is a Throughput Machine | SIMT, occupancy, bandwidth, overdraw, tile vs immediate. |
| 03 | Spaces and Transforms | Model to screen, matrices, perspective, normals. |
| 04 | Rasterization and the Merge | Coverage, depth, culling, stencil, blending, pipeline state. |
| 05 | Color, Light, and Displays | Linear light, sRGB, HDR, premultiplied alpha. |
| 06 | Shading Models and Lights | Lambert, Blinn-Phong, light types, multiple lights. |
| 07 | Physically Based Shading | BRDFs, GGX, Fresnel, metals vs dielectrics. |
| 08 | Texturing | UVs, filtering, mips, formats, image/view/sampler. |
| 09 | Normals, Bump, and Parallax | Tangent space, normal maps, parallax occlusion. |
| 10 | Shadows | Shadow maps, bias, PCF, cascades, cube shadows. |
| 11 | Image-Based Lighting | Environment maps, convolution, split-sum. |
| 12 | Global Illumination and AO | Rendering equation, SSAO, probes, lightmaps. |
| 13 | HDR, Tone Mapping, and Bloom | Float targets, exposure, ACES, bloom. |
| 14 | Post-Processing | The fullscreen pass pattern and the usual effects. |
| 15 | Antialiasing and Transparency | MSAA to TAA, alpha blending, sorting, OIT. |
| 16 | Deferred, Tiled, Clustered | G-buffers, light culling, when each wins. |
| 17 | Batching, Instancing, Culling, LOD | Draw-call economics, visibility, simplification. |
| 18 | Memory, Textures, and Compression | VRAM arithmetic, formats, bandwidth. |
| 19 | Profiling and the Playbook | Find the bottleneck, then fix it in order. |
| 20 | Sokol in One Sitting | The complete sokol object model and API. |
| 21 | LearnOpenGL to Sokol, Line by Line | Every recurring pattern, translated. |
| 22 | The Examples, Explained | Sixteen compiled programs, with source. |
| 23 | Cheat Sheet and Glossary | Formulas, tables, artifacts, terms. |

## How to read it

**Pass 1, the model (about three hours).** Read 01, 02, 03, 04, 20. You will be able to describe a frame, say which stage is the bottleneck, and read any renderer's main loop.

**Pass 2, the look (about four hours).** Read 05 through 11 in order, running the matching example after each chapter. Change one number per example: roughness, bias, filter mode, light position. The code is small enough to break safely.

**Pass 3, the frame (reference).** Read 12 through 19 when a specific problem shows up: banding, shadow acne, too many draw calls, a frame that is GPU-bound. Chapter 23 is the index you keep open.

**Pass 4, the port (when you move code).** Read 21 for the OpenGL-to-sokol translation of each pattern, and 22 for the sixteen compiled programs. Neither needs to be read end to end: open the one you are porting alongside its chapter.

If you only have an hour: 01, 04, 20, then 23.

## The compiled examples

Every example block in this guide is a real program under `examples/`, built by `build.py` against the pinned sokol headers in `vendor/sokol/` and a generated shader header. The build is part of building the document: if an example stops compiling, the site does not build.

Sixteen programs cover the arc: triangle, uniforms, textures, camera, lighting, lighting maps, multiple lights, offscreen buffers, skybox, instancing, shadows, normal mapping, HDR bloom, deferred shading, PBR, and blending. Each is a single `main.c` plus one annotated `shader.glsl`, roughly 150-250 lines. They are meant to be read and hacked, not shipped.

```bash
python3 build.py          # compile all examples, then write site/
python3 build.py --serve  # same, then serve at localhost:8000
```

## Conventions

- Matrices are column-major, right-handed, clip space `z` in `[-1, 1]`. The shared math lives in `common/rg_math.h`.
- C is C11, no external dependencies beyond X11/GL on Linux. Shaders are compiled offline by `sokol-shdc`.
- "Fragment" and "pixel" are used interchangeably except where the distinction matters (coverage vs stored sample).
- Numbers labeled *typical* are ranges, not measurements from your GPU.
- API facts are pinned to sokol commit `09558a1` (21 Nov 2026). The API moved in 2025-2026; older tutorials will not match. The header comments in `vendor/sokol/` are the authority.
- Figures credited to LearnOpenGL reuse its images under CC BY 4.0. Figures marked "after RTR" are original diagrams drawn for this guide, not artwork from the book.
