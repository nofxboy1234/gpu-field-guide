---
title: Rasterization and the Merge
part: Foundations
order: 4
summary: See how triangles become fragments, how depth and blending decide the pixel, and why sokol bakes state into a pipeline.
sources: RTR ch. 2, 23; LO Hello Triangle, Depth Testing, Face Culling, Stencil Testing; sokol_gfx.h
---

## The short version

Rasterization turns a projected triangle into fragments, each with interpolated attributes, depth, and coverage. The merge stage tests depth and stencil, blends, and writes. Most beginner artifacts live here: wrong winding, depth writes off, or bad interpolation.

## A triangle becomes fragments by coverage

Triangle setup computes edge equations from the three screen-space vertices. Traversal walks the pixels or samples inside the triangle and generates a fragment for each covered one. The edge functions also give barycentric coordinates for free: the three signed areas, divided by the triangle's total area, sum to one and tell you how much each vertex contributes at that point. Real-Time Rendering derives both the edge equations and the barycentrics in Chapter 23.

Coverage is a rule, not a physical fact. The simplest rule tests the pixel center; a sample outside the triangle produces no fragment. Supersampling and multisampling add sample points, and conservative rasterization counts a pixel if any part overlaps. The top-left rule decides which triangle owns a shared edge, so no sample is shaded twice.

LearnOpenGL describes the same step as primitive assembly followed by rasterization, and calls the result a fragment: all the data needed to render one pixel.

::: theory Real-Time Rendering
Chapter 2 splits rasterization into triangle setup and triangle traversal. Setup computes differentials and edge equations in fixed-function hardware; traversal finds covered samples and interpolates depth and shading data. Chapter 23 adds that traversal shades pixels in 2 by 2 quads so derivatives are available, which is why tiny triangles waste lanes.
:::

## Interpolation is perspective-correct, and that costs a divide

Screen-space linear interpolation is wrong under perspective. The classic example makes the error obvious. Interpolate an attribute along an edge with values 4 and 6, and w values 1 and 3. The screen-space midpoint is halfway between the projected endpoints, but the correct attribute value there is 4.5, not 5.

The GPU gets the right answer by interpolating two quantities linearly: `a/w` and `1/w`. At the midpoint, `a/w` averages 4 and 2 to 3, and `1/w` averages 1 and 1/3 to 2/3. Dividing gives 4.5. Every interpolated varying therefore needs a reciprocal per fragment, or a per-pixel division. Real-Time Rendering presents this in Chapter 23 and notes that hardware pre-scales edge terms to make it cheaper.

Depth is interpolated in screen space, because the projection already made it linear in `1/w`. That is why depth does not need the full perspective correction, and why the depth value you read is not proportional to view-space distance.

::: practice LearnOpenGL
LearnOpenGL's Hello Triangle chapter introduces fragments but does not derive perspective correction. The practical takeaway: any value passed from vertex to fragment shader is interpolated, and the GPU applies the correction by default. You meet the raw math only when you write your own rasterizer.
:::

## Depth is a test, not a buffer

The depth buffer stores one value per pixel, usually 24 bits. The test compares the incoming fragment's depth against it. If it passes, the fragment may be shaded and written. Writing is separate: the test can pass while writes are off, giving a read-only depth buffer. LearnOpenGL makes this distinction with `glDepthFunc` and `glDepthMask`.

Depth values are nonlinear. After projection, view-space distance z maps near 0 close to the camera and races toward 1 as z grows. LearnOpenGL gives the normalized form:

```text
depth = (1/z - 1/near) / (1/far - 1/near)
```

Most of the depth buffer's precision sits near the near plane. Moving near from 0.1 to 1.0 can buy an order of magnitude of usable range, which is why pushing the near plane out is the first fix for z-fighting. Coplanar surfaces still fight, because their depths are equal.

{{figure:lo/depth-nonlinear.png|Normalized depth for near = 1 and far = 50. The curve compresses almost all precision into the first few units from the camera.|Image: [Joey de Vries](https://learnopengl.com/Advanced-OpenGL/Depth-testing), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

Depth test and depth write are the first things to check when geometry disappears. sokol defaults to `SG_COMPAREFUNC_ALWAYS` with write disabled, so an unconfigured 3D scene renders in submission order. LearnOpenGL enables `GL_DEPTH_TEST` explicitly; sokol uses a pipeline field.

::: warn sokol's depth default
A new `sg_pipeline_desc` has depth compare ALWAYS and depth write off. For 3D, set `.depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true }` or the depth buffer will not do anything.
:::

## Culling, stencil, and blending each remove or combine fragments

Winding is the order of a triangle's vertices as seen on screen. OpenGL treats counter-clockwise as front-facing and culls back faces with `glEnable(GL_CULL_FACE)` and `glCullFace(GL_BACK)`. LearnOpenGL's Face Culling page notes that a closed cube can hide at least half its faces, so culling saves fragment work before the depth test. sokol's default is the opposite: clockwise is front. When porting LearnOpenGL geometry, set `.face_winding = SG_FACEWINDING_CCW` and `.cull_mode = SG_CULLMODE_BACK` together, or the model turns inside out.

The stencil buffer is 8 extra bits per pixel that you can test and update. A typical use draws an object into it, then draws a scaled-up version where the stencil is not set, producing an outline. LearnOpenGL exposes `glStencilFunc` and `glStencilOp`; sokol folds the test function, reference value, read and write masks, and pass/fail operations into `sg_pipeline_desc.stencil`.

Blending combines the fragment color with the target's existing color. The common transparency mode is source-alpha over one-minus-source-alpha. It is order-dependent, so transparent geometry must be sorted back to front and drawn after opaque geometry. Premultiplied alpha simplifies the math and filters better; Chapter 5 covers that. sokol exposes factors and operations per color target in `.colors[0].blend`.

::: theory Real-Time Rendering
Chapter 2's merge stage resolves visibility with the z-buffer. It notes that the algorithm allows opaque primitives in any order, but stores only one depth per pixel, so it cannot handle partial transparency. Chapter 23 adds early-z: if the fragment is hidden, the GPU can kill it before the fragment shader, unless the shader writes depth or discards.
:::

## Early-z skips hidden fragments and MSAA fixes edges

Early-z runs the depth test before the fragment shader. A hidden fragment never pays for texture sampling or lighting. It is the main reason front-to-back ordering helps opaque geometry. It usually turns off when a shader writes depth or uses discard, because the final depth or coverage is unknown until the shader finishes. sokol does not expose a separate early-z switch; it follows from the pipeline's depth and shader behavior, and the backend decides.

MSAA takes multiple coverage samples per pixel but shades once per pixel, then resolves the samples at the end of the pass. It fixes geometric edges, not shader aliasing. SSAA shades every sample, which is more expensive and fixes more. sokol expresses MSAA with `.sample_count` on the pipeline and a multisampled image plus a resolve view; sokol resolves at pass end. Chapter 15 goes deeper.

## State becomes a pipeline

OpenGL spreads render state across dozens of global calls. sokol gathers it into one immutable `sg_pipeline`. This table is the translation you will use most often.

| OpenGL state | sokol pipeline field |
|---|---|
| `glEnable(GL_DEPTH_TEST)`, `glDepthFunc` | `.depth.compare` |
| `glDepthMask(GL_TRUE)` | `.depth.write_enabled` |
| `glPolygonOffset` | `.depth.bias`, `.depth.bias_slope_scale` |
| `glEnable(GL_CULL_FACE)`, `glCullFace` | `.cull_mode` |
| `glFrontFace(GL_CCW)` | `.face_winding = SG_FACEWINDING_CCW` |
| `glEnable(GL_STENCIL_TEST)`, `glStencilFunc`, `glStencilOp` | `.stencil` |
| `glEnable(GL_BLEND)`, `glBlendFunc` | `.colors[0].blend` |
| `glColorMask` | `.colors[0].write_mask` |
| `glDrawArrays` mode | `.primitive_type` |
| Vertex attribute pointers | `.layout.attrs` |
| Linked shader program | `.shader` |
| `glEnable(GL_MULTISAMPLE)` | `.sample_count` |

The win: a draw cannot inherit the wrong state. The cost: changing one setting means another pipeline. In practice you create a handful at init and switch between them.

::: sokol sokol_gfx.h
`sg_make_pipeline` takes the shader, vertex layout, primitive type, cull mode, face winding, depth state, stencil state, color target formats, blend state, and sample count. The pipeline must match the pass's attachment formats. Mismatches are validation errors, not silent corruption.
:::

Example 01 can leave depth at defaults because it draws one flat triangle. Example 04 is the first place the depth test matters: a camera moves through overlapping geometry, so depth compare and write must both be on. That is one pipeline change, not a sequence of `glEnable` calls.

## How the three sources fit

Real-Time Rendering supplies the stage model: setup, traversal, interpolation, and the merge stage with depth, stencil, and blend. It explains why perspective correction is needed and why early-z pays.

LearnOpenGL supplies the concrete state calls: `glEnable(GL_DEPTH_TEST)`, `glDepthFunc(GL_LESS)`, `glEnable(GL_CULL_FACE)`, `glFrontFace(GL_CCW)`, and the stencil functions. It also shows the defaults that sokol changes.

sokol supplies the object that replaces that state. A pipeline is the complete description of how a draw merges with the framebuffer. Because it is immutable, the state cannot leak between draws, and because it is explicit, the defaults are visible rather than inherited.

## If you remember one thing

Rasterization decides which samples a triangle covers, and the merge stage decides which of those samples survive. Depth write, winding, and blend state are not details; they are the difference between a correct image and a plausible-looking wrong one.
