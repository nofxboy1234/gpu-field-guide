---
title: Cheat Sheet, Glossary, What Next
part: Sokol
order: 23
summary: Formulas, formats, pipeline checklist, artifact diagnosis, sokol API map, and 50 terms.
sources: Real-Time Rendering; LearnOpenGL; sokol headers
---

## The short version

This is the page to keep open while working. Formulas in the form you actually type, numbers worth memorizing, a pipeline checklist, a symptom-to-cause table, the sokol API in one screen, and a glossary for when a paper uses a word you have not met.

## Formulas

```text
Lambert diffuse          L_d = albedo / pi * NdotL * light_color
Blinn-Phong specular     L_s = spec_color * pow(max(NdotH, 0), shininess)
Attenuation (PBR)        att = 1 / (distance^2 + 1)
Fresnel (Schlick)        F = F0 + (1 - F0) * (1 - VdotH)^5
GGX / Trowbridge-Reitz   D = a^2 / (pi * ((NdotH^2 * (a^2 - 1) + 1)^2))
Smith k (direct)         k = (roughness + 1)^2 / 8
Smith G                  G = G1(V) * G1(L), G1(x) = x / (x * (1 - k) + k)
Cook-Torrance            f = D * G * F / (4 * NdotV * NdotL)
Diffuse energy split     kD = (1 - F) * (1 - metallic)
Roughness to alpha       a = roughness^2        (perceptual roughness)
Schlick Fresnel for IBL  F = F0 + (max(1 - roughness, F0) - F0) * (1 - NdotV)^5
sRGB to linear           c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055)^2.4
Linear to sRGB           c <= 0.0031308 ? 12.92c : 1.055 * c^(1/2.4) - 0.055
ACES (Narkowicz approx)  (x(2.51x + 0.03)) / (x(2.43x + 0.59) + 0.14)
Reinhard                 c / (1 + c)
Perspective (GL)         f = 1/tan(fovy/2); m00 = f/aspect; m11 = f;
                         m22 = (far+near)/(near-far); m23 = -1; m32 = 2*far*near/(near-far)
```

Units and values worth remembering:

| Quantity | Value |
|---|---|
| RGBA8 pixel | 4 bytes |
| RGBA16F pixel | 8 bytes |
| 1920x1080 RGBA8 | ~8.3 MB |
| 3840x2160 RGBA8 | ~33.2 MB |
| 3840x2160 RGBA16F | ~66.4 MB |
| Mip chain overhead | +33% (4/3 total) |
| 4K frame, one full-screen RGBA16F read+write | ~133 MB of traffic per pass |
| 60 fps frame budget | 16.67 ms |
| 120 fps frame budget | 8.33 ms |
| 90 Hz VR budget | 11.1 ms total, both eyes |

## Formats

| Format | Use | Notes |
|---|---|---|
| `RGBA8` / `SRGB8A8` | Albedo, UI, post-process | 4 bytes; sRGB variant stores linear->sRGB automatically. |
| `RGBA16F` | HDR scene color, G-buffers | 8 bytes; required for values > 1. |
| `R11G11B10F` | HDR color without alpha | 4 bytes; no alpha, limited precision. |
| `DEPTH` | Depth-only targets | 32-bit float on most GPUs. |
| `DEPTH_STENCIL` | Depth + stencil | Default window format in sokol. |
| `BC1` / `BC3` / `BC7` | Desktop compressed color | 4/8/16 bytes per 4x4 block; BC7 for high quality. |
| `BC5` | Two-channel normals | Reconstruct Z in the shader. |
| `ETC2` / `ASTC` | Mobile / cross-platform | ASTC 4x4 to 12x12 blocks, quality vs size. |

## Pipeline checklist

Before any draw, answer these. Every one maps to a field in `sg_pipeline_desc` or `sg_bindings`.

1. Which shader program, and does its vertex layout match the buffer?
2. Vertex buffer stride and per-attribute offsets and formats.
3. Index type: none, `UINT16`, or `UINT32`.
4. Primitive type and face winding (CW or CCW).
5. Cull mode (none, front, back).
6. Depth test compare and depth write.
7. Depth format, and does it match the pass attachment?
8. Stencil enable, masks, and ops if used.
9. Color formats and color count, matching every attachment.
10. Blend enable and factors, per color attachment.
11. Sample count, and does it match the pass?
12. Bindings: every vertex buffer, index buffer, view, and sampler the shader declares.
13. Uniform blocks: exact sizes, applied after the pipeline.

## Symptom to cause

| Symptom | Likely cause | Fix |
|---|---|---|
| Black screen, no errors | bindings applied before pipeline | apply pipeline, then bindings |
| Black screen, validation panic | missing view or sampler | bind every declared texture + sampler |
| Object invisible | backface culling with wrong winding | set `SG_FACEWINDING_CCW` or flip indices |
| Object invisible | depth compare left at `ALWAYS`, writes off | set `LESS_EQUAL` and `write_enabled` |
| Z-fighting | near plane too close, depth range too wide | raise near plane, reverse-Z, or use a depth prepass |
| Shadow acne | bias too small | slope-scaled bias, normal offset, front-face cull in depth pass |
| Peter-panning | bias too large | reduce constant bias, use normal offset |
| Shadow in the wrong place | depth pass using view-proj without model | multiply `light_view_proj * model` per object |
| Banding in gradients | 8-bit target, lighting in sRGB | dither, use 16F, keep lighting linear |
| Aliased edges | no MSAA or post AA | MSAA for geometry, FXAA/SMAA/TAA for edges |
| Textures look washed out | albedo sampled as linear | use sRGB texture format or decode in shader |
| Textures too dark | sRGB texture sampled as linear twice | pick one decode path |
| Transparent objects flicker | wrong sort order, depth writes on | sort back to front, disable depth write |
| Normal map looks inverted | green channel convention, flipped tangent | flip Y or the bitangent sign |
| Cubemap seams | face orientation mismatch | follow +X,-X,+Y,-Y,+Z,-Z with the standard basis |
| Bloom does nothing | threshold above all pixel values | lower threshold or render emissive values > 1 |
| Deferred pass black | G-buffer format or attachment count mismatch | match `color_count` and each `.colors[i].pixel_format` |
| Uniform block ignored | size mismatch or slot wrong | use generated `UB_*` and struct size |
| Frame is one frame stale | missing `sg_commit` | commit once at the end of the frame |

## sokol API, one screen

```c
// lifecycle
sapp_desc sokol_main(int argc, char** argv);
sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
sg_shutdown();

// resources (create in init)
sg_make_buffer(&(sg_buffer_desc){ .data = SG_RANGE(data) });
sg_make_image(&(sg_image_desc){ .width, .height, .pixel_format, .data });
sg_make_view(&(sg_view_desc){ .texture = { .image = img } });
sg_make_sampler(&(sg_sampler_desc){ .min_filter, .mag_filter, .wrap_u, .wrap_v });
sg_make_shader(prog_shader_desc(sg_query_backend()));
sg_make_pipeline(&(sg_pipeline_desc){ .shader, .layout, .depth, .colors });

// pass
sg_begin_pass(&(sg_pass){ .action = {...}, .swapchain = sglue_swapchain() });
sg_apply_pipeline(pip);
sg_apply_bindings(&(sg_bindings){ .vertex_buffers, .index_buffer, .views, .samplers });
sg_apply_uniforms(UB_params, &(sg_range){ .ptr = &params, .size = sizeof(params) });
sg_draw(base_element, num_elements, num_instances);
sg_apply_viewport(0, 0, w, h, true);        // optional
sg_push_debug_group("Shadow pass");         // optional
sg_end_pass();
sg_commit();

// offscreen pass
sg_begin_pass(&(sg_pass){ .action = {...},
    .attachments = { .colors = { color_view }, .depth_stencil = depth_view } });
```

`sokol_app` gives you `sapp_width()`, `sapp_height()`, `sapp_dpi_scale()`, `sapp_frame_duration()`, `sapp_lock_mouse()`, `sapp_request_quit()`, and `sapp_set_window_title()`. Everything else arrives through `event_cb`.

## Glossary

**Aliasing** - Representing a signal with too few samples; here, jagged edges and shimmering textures.

**Alpha test** - Discarding fragments below an alpha threshold. Binary coverage, not blending.

**Ambient occlusion (AO)** - How much of the hemisphere above a point is blocked. A cheap stand-in for indirect light.

**Anisotropic filtering** - Sampling along the projected footprint of a texel, improving sharpness at grazing angles.

**Barycentric coordinates** - Weights `(u, v, w)` that interpolate vertex attributes across a triangle.

**Bilinear filtering** - Blend of the four nearest texels.

**Bloom** - Light bleeding around bright areas, from scattering in the lens/sensor or a deliberate post effect.

**BRDF** - Bidirectional reflectance distribution function: how much light arriving from one direction leaves in another.

**Cascaded shadow maps (CSM)** - Several shadow maps at different distances, chosen per fragment by view depth.

**Clustered shading** - Partition view space into a 3D grid of froxels and assign lights per cluster.

**Cook-Torrance** - The microfacet BRDF combining a distribution, a geometry term, and Fresnel.

**Coverage** - Which samples inside a pixel a primitive covers. MSAA shades once per pixel, stores per-sample coverage.

**Deferred shading** - Store surface attributes in a G-buffer, then shade all pixels in a later fullscreen pass.

**Depth prepass** - Render depth only, then render color with equal-depth testing. Cuts overdraw.

**Dielectric** - Non-metal. F0 around 0.04; glass, plastic, skin.

**Early-Z** - Depth test before the fragment shader when the shader cannot discard or write depth.

**F0** - Reflectance at normal incidence. 0.04 for dielectrics, the albedo color for metals.

**Forward shading** - Shade each object as it is drawn, with all lights available in the shader.

**Fresnel** - Reflectance rises at grazing angles.

**Froxel** - A frustum-aligned voxel; the cell of a clustered light grid.

**G-buffer** - The set of render targets holding position, normal, albedo, and material for deferred shading.

**Gamma** - The nonlinear encoding of luminance. sRGB is the modern standard curve, not exactly 2.2.

**GGX** - A microfacet normal distribution with long tails; the default specular model.

**HDR** - High dynamic range: values beyond 1.0, stored in float formats before tone mapping.

**IBL** - Image-based lighting: using an environment map as the light source.

**Instancing** - One draw call for many copies of a mesh, with per-instance attributes.

**Irradiance** - Light power arriving per unit area; the cosine-weighted integral of radiance.

**Latency hiding** - Switching to other warps while one waits on memory, which is what occupancy buys.

**Lightmap** - Precomputed indirect light baked into a texture.

**LOD** - Level of detail: a cheaper mesh or texture at distance.

**Luminance** - Perceived brightness weighted by the eye's response; radiance weighted by a luminance function.

**Mipmap** - A pyramid of progressively smaller filtered copies of a texture.

**MSAA** - Multisample antialiasing: more coverage samples, one shaded color per pixel (unless sample shading).

**Normal matrix** - `transpose(inverse(model))`, used to transform normals correctly under non-uniform scale.

**Occupancy** - Active warps per scheduler relative to the maximum. Higher occupancy hides more latency.

**Overdraw** - Shading the same pixel more than once.

**PBR** - Physically based rendering: energy-conserving BRDFs, linear light, calibrated materials.

**PCF** - Percentage-closer filtering: multiple shadow-map taps averaged for soft edges.

**Perspective-correct interpolation** - Interpolating `attribute / w` and `1 / w`, then dividing per fragment.

**Pipeline state object (PSO)** - The immutable bundle of shader and fixed-function state in modern APIs.

**Radiance** - Light power per unit area per unit solid angle; what a pixel roughly measures.

**Rasterization** - Converting triangles to covered fragments.

**Render pass** - A set of attachments rendered together; load/store actions define the boundaries.

**Roughness** - Perceptual microfacet spread; maps to `alpha = roughness^2`.

**sRGB** - The standard display encoding; decode to linear before lighting, encode at output.

**SSAO** - Screen-space ambient occlusion, computed from depth and normals.

**Split-sum** - Approximating IBL specular as a prefiltered env map times a BRDF lookup table.

**Swapchain** - The queue of images presented to the display.

**Tangent space** - The coordinate frame of a surface used by normal maps.

**TBN** - Tangent, bitangent, normal matrix.

**TAA** - Temporal antialiasing: accumulate jittered frames, reject history when it disoccludes.

**Tone mapping** - Compressing HDR values into displayable range.

**UMA** - Unified memory architecture: CPU and GPU share physical memory (mobile, integrated).

**View** - In sokol, a typed interpretation of an image (texture, attachment, storage).

**Warp / wave** - A group of GPU threads executing the same instruction together.

## What next

- Read the sokol headers end to end once. They are long but they are the API's documentation, and the comments explain the reasoning, not just the fields.
- Port one LearnOpenGL lesson that is not in this guide: point shadows, SSAO, or geometry shaders. Use chapter 21 as the checklist.
- Add a GPU timer and a frame capture to example 14. Optimize something until the number moves.
- Read the RTR chapters that were compressed here: 14 (volumetrics), 17 (curves), 21 (VR), 22 (intersections). The guide gave you the vocabulary; the book gives you the depth.

## Deliberately out of scope

This guide distills the core frame: geometry, shading, shadows, image effects, performance, and the sokol API. The following RTR chapters were compressed or left out on purpose, because they are specializations rather than core loop:

| RTR chapter | Topic | Where to go next |
|---|---|---|
| 13 | Beyond polygons: sprites, skyboxes, particles, voxels | RTR ch. 13; the skybox in example 09 |
| 14 | Volumetrics, translucency, hair | RTR ch. 14 |
| 15 | Non-photorealistic rendering and text | RTR ch. 15 |
| 16 | Polygonal techniques, simplification, compression | RTR ch. 16; chapter 18 here |
| 17 | Curves and curved surfaces | RTR ch. 17 |
| 21 | Virtual and augmented reality | RTR ch. 21 |
| 22 | Intersection tests | RTR ch. 22 |
| 24 | The future | RTR ch. 24 |

They matter when your project needs them. None of them changes the funnel model or the sokol object model.

## If you remember one thing

The pipeline is a funnel, the frame is a sequence of passes, and every appearance is a BRDF plus a light integral approximated until it fits the budget. Everything else is bookkeeping.
