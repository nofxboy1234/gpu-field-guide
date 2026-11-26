---
title: Antialiasing and Transparency
part: The Frame
order: 15
summary: Aliasing is undersampling and transparency is ordering; both are fixed with pipeline state, not clever shaders.
sources: RTR ch. 5, 12; LO Anti-Aliasing, Blending; sokol sample_count, resolve, blend
---

## The short version

A pixel is one sample, and one sample cannot describe an edge crossing it. Antialiasing is the business of taking more samples, or guessing the edge from the samples you have. Transparency has a separate problem: blended fragments depend on the order they arrive, and the z-buffer only remembers one surface.

## Aliasing is undersampling

A triangle edge is a step function. Its frequency content does not stop, so no finite sample rate satisfies the sampling theorem. The best you can do is sample more often, or filter what you have. Real-Time Rendering makes this point directly: a rendered scene is never band-limited, and point sampling can always miss a small object.

Edges stair-step into jaggies, which crawl when the camera moves. Thin highlights flicker as fireflies. Fine textures turn into moiré when minified. All are the same failure: information above Nyquist folded into a lower frequency.

Two families exist: take more samples and average, expensive but correct, or reconstruct edges from color, depth, or history, cheap but fallible.

## Each technique buys a different kind of sample

| Technique | What it adds | Relative cost | Good for |
|---|---|---|---|
| SSAA | Full shading at higher resolution, then downsample | Very high | Reference images, VR supersampling |
| MSAA | More coverage and depth samples, one shade per fragment | Memory and resolve bandwidth | Forward-rendered geometry edges |
| CSAA / EQAA | More coverage samples than stored colors | Lower memory than MSAA | Same, on hardware that supports it |
| FXAA | Color-only edge detection and blending | About 1-2 ms | Cheap coverage of all edges, including alpha test |
| SMAA | Better edge patterns, optional MSAA samples | Similar to FXAA | Text and thin features |
| TAA | One sample per frame, jittered, reprojected history | Low, plus memory | Everything, if you can control ghosting |
| DLSS / FSR | Reconstruction from a lower internal resolution | Depends on mode | Performance upscaling |

SSAA is the honest version: render at 2× or 4× and average. It fixes every source of aliasing, including shading and alpha test. It also multiplies fragment cost, so it survives as a reference and a brute-force option.

MSAA is the compromise that made antialiasing mainstream. Each pixel gets several sample positions, each with its own color and depth, but the fragment shader runs once per covered primitive and the result is written to the covered samples. Edges improve; shading aliasing, specular sparkle, and alpha-tested cutouts do not, because those happen in the shader.

{{figure:lo/msaa-rasterization.png|MSAA coverage for one triangle: four sample positions per pixel, with the fragment shader run once per covered primitive and the result written only to covered samples.|Image: [Joey de Vries](https://learnopengl.com/Advanced-OpenGL/Anti-Aliasing), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

::: theory Real-Time Rendering
The book separates the sampling pattern from the reconstruction filter. MSAA's default resolve is a box filter, and a wider tent or cubic filter reduces aliasing further at the cost of sharpness. It also notes that morphological methods can beat sample-based ones at low sample counts, because an estimated edge has more positions than four covered or not-covered samples.
:::

Morphological methods work on the finished image. FXAA finds high-contrast pixels, estimates the edge direction from neighboring luminance, and blends along it. SMAA does the same with better edge detection and a neighborhood that can include MSAA samples. Both are cheap, soften text, and can miss low-contrast edges.

TAA takes one sample per frame but jitters it by a subpixel offset, then blends with reprojected history. Over several frames the samples accumulate, so a static camera gets supersampled quality. Moving objects need a velocity buffer to reproject correctly, and disoccluded pixels need the history rejected, or they smear. The fix is neighborhood clamping: clamp history to the range of the pixel's neighbors.

DLSS and FSR sit on top of this idea. Render at a lower internal resolution, reconstruct to display resolution using motion vectors, depth, and history. DLSS uses a trained model on dedicated hardware; FSR is a hand-written algorithm that runs anywhere.

## MSAA in practice, and where it stops

MSAA needs a multisampled target and a resolve, which averages the samples into a normal texture the rest of the frame can sample. In sokol the multisampled image and the resolve image are separate resources: one with `.sample_count = 4` and color-attachment usage, one with `.sample_count = 1` and resolve-attachment usage. The pass names both, and sokol resolves at the end of the pass.

There are three traps. First, the pipeline's `.sample_count` must match the pass, or the draw is invalid. Second, if you render HDR, tone map before the resolve or bright samples average into clipped ones, which costs quality. Third, deferred shading and MSAA do not mix, because the G-buffer would need per-sample storage; deferred engines lean on TAA.

Alpha-tested foliage is the standard MSAA failure. The shader discards fragments, so the samples that survive are binary, and the edge stays jagged. `alpha_to_coverage` converts the fragment's alpha into a coverage mask, so a leaf with alpha 0.4 covers two of four samples. It needs MSAA and a shader that writes alpha.

::: sokol MSAA is pipeline state
MSAA is declared in two places: `sg_pipeline_desc.sample_count` and the render target it draws into. A multisampled pass sets `.attachments.colors[0]` to the MSAA view and `.attachments.resolves[0]` to the resolve view; there is no separate resolve call. For cutouts, set `.alpha_to_coverage_enabled = true` on the pipeline.
:::

## Alpha blending is a weighted sum with an order

The blend stage computes `result = src * srcFactor + dst * dstFactor`. The usual transparency mode, called over, is:

```text
co = alpha_s * c_s + (1 - alpha_s) * c_d
srcFactor = SRC_ALPHA, dstFactor = ONE_MINUS_SRC_ALPHA
```

Additive uses `ONE, ONE` and brightens without occluding. Multiply uses `DST_COLOR, ZERO` and darkens. Premultiplied alpha uses `ONE, ONE_MINUS_SRC_ALPHA`, because the multiplication by alpha already happened, which also makes filtering correct at the edges.

Premultiplication matters more than it looks. An image with unmultiplied alpha, filtered bilinearly, blends transparent texels' colors into opaque ones and produces dark or bright fringes. Premultiplied data filters correctly because transparent texels carry zero color.

::: practice LearnOpenGL
LearnOpenGL introduces blending with `glEnable(GL_BLEND)` and `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)`, and lists the standard factor enums. It also shows the cheaper alternative for cutouts: sample the texture, `discard` below an alpha threshold, and skip blending entirely. Setting `GL_CLAMP_TO_EDGE` avoids sampling wrapped transparent borders.
:::

Over is not commutative. Red over blue is not blue over red. A z-buffer stores one surface per pixel, so overlapping transparent surfaces cannot be resolved by depth alone. The practical answer is to draw opaque geometry first with depth writes on, then transparent geometry back to front with depth writes off and tests on. Sorting by object centroid is approximate and fails for interpenetrating or concave meshes.

Real-Time Rendering describes the alternatives. The under operator blends front to back and needs a destination alpha. Depth peeling renders one transparent layer per pass using two depth buffers, which is correct but costs a full scene pass per layer. Weighted blended OIT accumulates color and alpha with a depth-based weight and resolves at the end; it is fast and order-independent but approximate, and it handles many thin particles better than a few nearly opaque surfaces.

For most scenes, sorted over is enough. For foliage, particles, and glass in the same frame, weighted blended OIT is the usual upgrade.

## How the three sources fit

Real-Time Rendering supplies the signal-processing view: Nyquist, reconstruction filters, the sampling-pattern tradeoffs, TAA with reprojection and velocity buffers, and the transparency taxonomy from over and under through depth peeling and weighted averages. LearnOpenGL supplies the two concrete recipes: `glfwWindowHint(GLFW_SAMPLES, 4)` plus `glEnable(GL_MULTISAMPLE)` for MSAA, and `glBlendFunc` plus `discard` for transparency. sokol folds both into pipeline state.

::: sokol Blend state lives on the color target
Blend state is per color target: `.colors[0].blend = { .enabled = true, .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA, .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, .src_factor_alpha = SG_BLENDFACTOR_ONE, .dst_factor_alpha = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA }`. There is no `glEnable(GL_BLEND)` to forget, and no global state that leaks into the next draw.
:::

That is the theme of the port. In GL, MSAA is a window hint, a global enable, and a framebuffer property that can disagree. In sokol it is a number on the pipeline and a resolve view on the pass, checked at draw time. Example 16 is the transparency example; the same blend state, with depth writes off and a back-to-front sort, is the whole trick.

## If you remember one thing

More samples fix aliasing but cost shading; reconstruction fixes it cheaply but can lie. Transparency is not a shader problem at all: it is the order you draw in and the blend factors you set.
