---
title: The Examples, Explained
part: Sokol
order: 22
summary: Sixteen compiled sokol programs, what each teaches, and the source for every one.
sources: examples/*; ports of LearnOpenGL lessons; sokol_gfx.h, sokol-shdc
---

## The short version

Sixteen programs, each a port of a LearnOpenGL lesson to sokol and C. They are deliberately small: one `main.c`, one annotated `shader.glsl`, and a shared math/mesh layer. Read the code, run it, break it. The build is part of this document's build, so none of it is pseudocode.

## Build and run

Requirements: a C11 compiler, X11 and OpenGL development headers, and the `sokol-shdc` binary already in `tools/`. On Debian/Ubuntu:

```bash
sudo apt install build-essential libx11-dev libgl1-mesa-dev libxcursor-dev libxi-dev
python3 build.py          # compiles all examples, then writes site/
./build/11_shadows        # run one; Esc quits
```

Each example is standalone. To build one by hand:

```bash
tools/sokol-shdc -i examples/11_shadows/shader.glsl \
    -o examples/11_shadows/shader.glsl.h \
    -l glsl430:hlsl5:metal_macos:wgsl -f sokol
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -O2 \
    -Ivendor/sokol -Icommon -Iexamples/11_shadows \
    examples/11_shadows/main.c -o /tmp/shadows \
    -lX11 -lGL -lXcursor -lXi -lm -ldl -lpthread
```

## The tour

| # | Program | Ports | New in sokol |
|---|---|---|---|
| 01 | Hello Triangle | Hello Triangle | buffer, shader desc, pipeline, pass |
| 02 | Uniforms | Transformations | std140 block, depth, CCW |
| 03 | Textures | Textures | image + view + sampler |
| 04 | Camera | Camera | event-driven input, per-mesh bindings |
| 05 | Lighting | Basic Lighting | multiple pipelines' worth of state, emissive flag |
| 06 | Lighting Maps | Materials / Lighting maps | two view/sampler pairs |
| 07 | Multiple Lights | Multiple Lights | uniform arrays |
| 08 | Framebuffers | Framebuffers | attachment views, fullscreen triangle |
| 09 | Skybox | Cubemaps | cube image, six slices, depth trick |
| 10 | Instancing | Instancing | per-instance step function |
| 11 | Shadows | Shadow Mapping | depth-only pass, comparison sampler |
| 12 | Normal Mapping | Normal Mapping | tangent attribute, TBN in shader |
| 13 | HDR and Bloom | HDR / Bloom | RGBA16F targets, ping-pong blur |
| 14 | Deferred | Deferred Shading | MRT, G-buffer lighting pass |
| 15 | PBR | PBR Theory / Lighting | GGX, Smith, Schlick |
| 16 | Blending | Blending | sorted alpha, alpha-tested cutout |

## 01, 02, 03: the minimum viable renderer

The first three programs are the vocabulary. Everything after them is more state, more textures, or more passes.

### 01 - Hello Triangle

One triangle, three vertices, a vertex color, and an identity MVP. The program shows the irreducible sequence: `sg_make_buffer`, `sg_make_shader`, `sg_make_pipeline`, `sg_begin_pass`, `sg_apply_pipeline`, `sg_apply_bindings`, `sg_draw`, `sg_end_pass`, `sg_commit`. There is no depth attachment and no culling, because a triangle needs neither.

{{example:01_hello_triangle}}

### 02 - Uniforms and Transforms

A rotating cube with model, view, and projection matrices in one std140 block. Depth testing and counter-clockwise winding are enabled explicitly, which is the first real difference from the sokol defaults. The fragment shader colors each face by its normal and draws a UV grid, so you can see orientation and interpolation.

{{example:02_uniforms}}

### 03 - Textures

A procedural checkerboard, bound as an image plus a view plus a sampler. The fragment shader samples it and multiplies by a simple directional term. Note the two separate uniform blocks: `vs_params` on binding 0 and `fs_params` on binding 1. Two blocks in different stages cannot share a binding number.

{{example:03_textures}}

## 04, 05, 06, 07: a scene that looks like something

### 04 - Camera

A free-fly camera with mouse look and WASD movement, derived from the LearnOpenGL camera lesson. The scene is a ground plane and nine cubes, each with its own model matrix. Bindings are reapplied per mesh because vertex and index buffers differ; the pipeline stays put. Input state is latched in `event_cb` because sokol has no key polling.

{{example:04_camera}}

### 05 - Basic Lighting

A sphere and a plane lit by a moving point light, with Blinn-Phong specular and inverse-square-ish attenuation. The light itself is a small cube drawn with the same shader and an emissive flag. The important detail is the normal matrix: `transpose(inverse(model))`, computed on the CPU and passed as a `mat4`.

{{example:05_lighting}}

### 06 - Lighting Maps

Two textures: a diffuse checker and a procedural specular mask. The fragment shader samples both and scales only the specular term by the mask. This is the sokol version of LearnOpenGL's material maps, minus the model loader. Two views and two samplers are bound in one `sg_bindings`; the shader desc ties them to the right uniforms.

{{example:06_lighting_maps}}

### 07 - Multiple Lights

Four colored point lights on a circular path plus a dim directional fill. The light arrays live in one uniform block and are indexed in a loop. std140 rules apply: an array of `vec3` is padded like `vec4`, so declare `vec4 light_pos[4]` and ignore the `w`. The light markers use the same shaded pipeline; a separate emissive pipeline would be cleaner.

{{example:07_multiple_lights}}

## 08, 09, 10: passes and scale

### 08 - Offscreen Framebuffers

The scene renders into an RGBA8 color image and a depth image, then a fullscreen triangle samples that color image and adds chromatic offset, desaturation, vignette, and scanlines. The offscreen target is recreated on resize. This is the template for post-processing: one pass to a texture, one pass to the swapchain.

{{example:08_framebuffers}}

### 09 - Skybox and IBL

A procedural cubemap generated face by face in C, used twice: as a skybox (front-face culling, depth writes off, `xyww` trick) and as a reflection source for a sphere. The cubemap is one image with six slices; the texture view covers all faces. This is the simplest honest demonstration of environment lighting: no convolution, just a mirror.

{{example:09_skybox}}

### 10 - Instancing

2,048 cubes in a golden-angle spiral, one draw call. Per-instance position/scale and color live in a second vertex buffer with `SG_VERTEXSTEP_PER_INSTANCE`. The vertex shader reads them from fixed attribute locations 4 and 5, which the pipeline layout declares against buffer index 1.

{{example:10_instancing}}

## 11, 12: shadows and surface detail

### 11 - Shadow Mapping

Two passes. First, depth from the light into a 2048x2048 depth image, using an orthographic light projection and front-face culling to reduce acne. Second, the scene samples that depth through a comparison sampler with a 3x3 PCF loop. The light matrix is the same for every object except that the model matrix is folded in for the depth pass.

{{example:11_shadows}}

### 12 - Normal Mapping

A procedural bump normal map and a TBN basis built from per-vertex tangent, bitangent, and normal. The normal map is encoded in `[0,1]`, decoded to `[-1,1]`, scaled by a strength uniform, and transformed into world space. The mesh supplies tangents; the shader never calls `dFdx` for the basis.

{{example:12_normal_mapping}}

## 13, 14: the frame as a pipeline of images

### 13 - HDR and Bloom

The scene renders to RGBA16F with emissive cubes (values above 1), then a bright pass with a soft knee produces a half-resolution bloom source. Two ping-pong blur passes (horizontal then vertical, twice) widen it, and a composite pass adds bloom, applies ACES, and gamma-encodes to the swapchain. The float target is the point: LDR clipping destroys the highlights bloom needs.

{{example:13_hdr_bloom}}

### 14 - Deferred Shading

The geometry pass writes world position, world normal, and albedo into three RGBA16F targets with one depth buffer. The lighting pass is a fullscreen triangle that reads those three textures, loops over three point lights, and writes the final image. The pipeline declares `.color_count = 3`; the pass supplies three attachment views. No geometry is submitted in the lighting pass.

{{example:14_deferred}}

## 15, 16: materials and transparency

### 15 - PBR

Four spheres with increasing metallic and different roughness, lit by four colored point lights. The shader implements GGX distribution, Smith height-correlated geometry, and Schlick Fresnel, assembled into the Cook-Torrance BRDF. A cheap sky-colored ambient term keeps metals from going black when no environment map is bound. This is direct lighting only; see chapter 11 for the IBL half.

{{example:15_pbr}}

### 16 - Blending and Transparency

Three pipelines share one shader: opaque, alpha-tested cutout, and transparent. Opaque and cutout write depth; the transparent pipeline does not and uses src-alpha/one-minus-src-alpha blending. Four glass panes are drawn back to front by hand. The checkered foliage uses `discard` with a cutoff, which is alpha testing, not blending.

{{example:16_blending}}

## How the three sources fit

Each example is a triple. The RTR chapter explains the stage or effect; the LearnOpenGL lesson supplies the canonical algorithm and often the exact constants; the sokol code shows the smallest correct expression of it with explicit state. When the three disagree, the disagreement is usually informative: LearnOpenGL enables state globally and never resets it, RTR describes the ideal behavior, and sokol makes you declare the state per pipeline, which exposes assumptions the GL version hid.

## If you remember one thing

The examples are a ladder, not a library. Start at 01, change one thing per step, and by 16 you have implemented the entire standard real-time pipeline: geometry, lighting, shadows, post-processing, deferred shading, PBR, and transparency, each in a few hundred lines of C.
