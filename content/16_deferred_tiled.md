---
title: Deferred, Tiled, and Clustered Shading
part: Performance
order: 16
summary: Decouple visibility from lighting with a G-buffer, then cull lights per tile or cluster.
sources: RTR ch. 20; LO Deferred Shading; sokol multiple render targets
---

## The short version

Forward shading runs your material and every light once per covered fragment, including fragments that later get hidden. Deferred shading stores surface properties in a G-buffer first, then lights each visible pixel once. Tiled and clustered shading add per-region light lists so the lighting pass only sees lights that can matter. Pick by light count, overdraw, MSAA, and transparency.

## Forward shading pays for fragments it later throws away

In forward shading you bind a shader, draw an object, and the fragment stage computes the final color. If the object sits behind a wall, its fragments are rejected only after the vertex stage, triangle setup, and often the fragment shader have run. At depth complexity 4 you shade the same pixel four times to keep one result.

Lighting makes it worse. Either one shader loops over every light, or you draw the object once per light and blend. Neither scales to hundreds of lights, and the shader has to encode every material and light combination, so you compile variants and switch programs as you draw.

Forward shading keeps MSAA and blending cheap, because both fall out of the hardware, and it writes only the final color, so bandwidth is low.

## A G-buffer is a surface description in textures

Deferred shading splits the frame in two. The geometry pass rasterizes opaque objects and writes surface parameters instead of color: position or depth, normal, albedo, roughness, material IDs. Those targets are the G-buffer, short for geometric buffer. The lighting pass draws a fullscreen triangle and shades each pixel from those textures.

Real-Time Rendering, Chapter 20, reports three to five render targets as typical, with some systems using eight. Every extra target is written in the geometry pass and read in the lighting pass, so it costs memory and bandwidth.

| Target | Format | Contents | Bytes/pixel |
| --- | --- | --- | --- |
| 0 | RGBA16F | world normal, unused alpha | 8 |
| 1 | RGBA8 | albedo RGB, AO in alpha | 4 |
| 2 | RGBA8 | metallic, roughness, material ID | 4 |
| depth | D24S8 | depth, stencil | 4 |

At 1080p that is 20 bytes per pixel for the color targets: about 41.5 MB. Writing it once and reading it once moves 83 MB per frame, near 5 GB/s at 60 Hz, before any shading. Fat G-buffers are the usual reason deferred loses on a bandwidth-bound GPU.

{{figure:lo/deferred-overview.png|The geometry pass writes surface attributes into G-buffer targets; the lighting pass reads them and shades every pixel once. The same targets are what make deferred expensive in bandwidth.|Image: [Joey de Vries](https://learnopengl.com/Advanced-Lighting/Deferred-Shading), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

Shrink them instead. Reconstruct world position from depth. Store the normal as two octahedral-encoded 16-bit values and rebuild the third. Pack albedo and ambient occlusion together, and put specular or roughness in a spare channel.

::: theory Real-Time Rendering
Chapter 20 defines deferred shading as performing all visibility and surface evaluation before any lighting, and the G-buffer is what makes that decoupling possible. The book is blunt that the naive version, one fullscreen pass per light, can be slower than forward shading because of the extra writes and reads.
:::

::: sokol sokol_gfx
sokol example 14 (deferred shading) creates three color images plus a depth image, then makes attachment views for the geometry pass and texture views of the color images for the lighting pass. The geometry pipeline sets `.color_count = 3` with one `.colors[i].pixel_format` per target, and sokol validates that count and those formats against the pass attachments.
:::

## The lighting pass is a screen-space shader with many texture reads

The simplest lighting pass draws one fullscreen triangle, loops over all lights, samples the G-buffer once, and writes HDR color. Cost scales with pixels times lights, and every pixel pays even when the light is far away.

Light volumes fix most of that. Draw a sphere or cone around each light, or scissor a screen-space quad, and let the depth test against G-buffer depth reject hidden pixels. Additive blending accumulates the result, and the touched set drops sharply.

LearnOpenGL implements the minimal version: three attachments, `glDrawBuffers(3, attachments)`, and one screen quad looping over 32 lights. It packs albedo and specular into one RGBA texture, the first lesson in G-buffer budgeting.

::: practice LearnOpenGL
LearnOpenGL's lighting pass is deliberately plain: no per-light volumes, just one screen quad. That is the right first implementation because it isolates the G-buffer from the light-culling problem.
:::

## Two things deferred cannot do: MSAA and transparency

Basic deferred stores one surface per pixel, so it cannot blend and cannot cheaply antialias. MSAA would need N sets of surface parameters per pixel, multiplying memory and fill cost. Production answers are temporal antialiasing, edge detection plus forward shading for edge pixels, or a different renderer.

Transparency fails for the same reason: the lighting pass has one depth and one normal. The usual fix is a forward pass after deferred lighting, using the same light lists or a subset of lights.

LearnOpenGL shows the missing step: blit the G-buffer depth into the default framebuffer with `glBlitFramebuffer`, then forward-render the light cubes so they respect scene depth.

Sokol has no default framebuffer object to blit into. Keep the frame offscreen: render geometry into a color and depth image, light into a second color image, then begin another pass on those same color and depth attachments with a load action and draw transparent objects forward. A final pass samples the color image into the swapchain.

::: warn
If you skip the depth handoff, transparent objects and debug gizmos draw on top of everything. The symptom looks like a broken depth test, but the real cause is a missing pass.
:::

## Tiles and clusters cull lights, not surfaces

Tiled shading divides the screen into square tiles, typically 32 by 32 pixels, and builds a light list per tile. A tile has no depth, so a light behind the visible surface still lands in the list. Implementations add the tile's depth range: HalfZ splits it in two, and 2.5D culling splits it into cells and compares bitmasks.

Tiled deferred applies the whole list in one pass: each pixel reads the G-buffer once, loops over its tile's lights, and writes once. That is one read and one write per pixel instead of one per light, and every fragment in a tile runs the same loop, which keeps warps coherent.

Forward+ is the same classification with a different consumer. Draw a depth prepass, classify lights into tiles, then forward-shade with the per-tile list. You keep MSAA, blending, and material variety, and you pay for one extra geometry pass.

Clustered shading divides the view frustum into three-dimensional cells, sometimes called froxels, from frustum voxels. The usual grid is 64 by 64 pixel tiles with 16 or 32 depth slices, distributed exponentially in view space so distant cells stay roughly cubic. RTR notes Just Cause 3 uses 16 slices, Unreal 32. The list build ignores scene geometry, so it survives depth discontinuities and covers transparent and volumetric objects.

The cost is the list build, memory per cell, and shaders that loop over a variable-length list.

## Pick by lights, overdraw, and features you cannot lose

| | Forward | Deferred | Tiled/clustered deferred | Forward+ |
| --- | --- | --- | --- | --- |
| Geometry passes | 1 | 1 | 1 | 1-2 |
| Light pass | in material shader | one per light | one | one |
| Transparency | easy | forward fallback | forward fallback | easy |
| MSAA | built in | hard | hard | built in |
| Bandwidth | low | high | medium | low |
| Small triangles | slow | fast | fast | slow |
| Many lights | poor | good | best | best |

Use forward when lights are few, transparency and MSAA matter, and overdraw is low. Use deferred when lights are many, overdraw is high, and materials share one lighting model. Use forward+ when you want many lights and MSAA. On mobile tile GPUs, deferred can keep the G-buffer in tile memory, which changes the bandwidth math, but tile memory is small.

When material variety and overdraw dominate, look at deferred texturing. A visibility buffer stores a triangle ID and an instance ID per pixel, as little as 32 bits, and the shading pass fetches vertex data and computes barycentrics itself. It trades bandwidth for ALU work, the trade RTR recommends when compute outgrows bandwidth.

| Symptom | Likely cause | Fix |
| --- | --- | --- |
| Lighting pass dominates at 4K | G-buffer bandwidth | reconstruct position, pack normals, drop targets |
| Adding lights costs, adding triangles does not | every pixel loops over every light | tile or cluster light lists |
| Edges shimmer after switching to deferred | no MSAA | TAA, FXAA, or forward pass for edges |
| Glass draws over solid geometry | depth not handed to the forward pass | reuse the depth attachment, blend in order |
| Banding in dark gradients | 8-bit lighting target | RGBA16F target, tone map once at the end |

## How the three sources fit

RTR gives you the model: visibility first, shading second, then light lists per region. Chapter 20 is careful about the trade, not just the technique. The separation only pays when the savings beat the extra G-buffer traffic.

LearnOpenGL gives you the smallest working recipe: three attachments, `glDrawBuffers`, two values packed into one RGBA texture, one fullscreen lighting quad, and a depth blit before the forward pass.

sokol gives you the same pieces as immutable objects. An image is storage, a view is how you look at it, and the pipeline declares how many targets it writes. The change from GL is that there is no framebuffer object to bind and no `glDrawBuffers`. You hand the pass its attachment views, and `color_count` has to agree.

## If you remember one thing

Deferred shading buys you one lighting evaluation per visible pixel at the price of a large round trip through memory. Tile or cluster the lights before you blame the GPU, and keep a forward path for the pixels that need blending or MSAA.
