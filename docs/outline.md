# Field guide outline and chapter briefs

Total: 24 pages. Parts:
I Foundations (01-05), II Shading (06-12), III The Frame (13-16), IV Performance (17-19), V Sokol (20-23).
Page 00 is "Start Here".

House voice, callouts, and accuracy rules: `docs/style-guide.md`.
Sokol facts: `docs/sokol-api-notes.md`. Ignore any other sokol tutorial; the API changed.
Source texts: Real-Time Rendering chapter extracts in `.cache/pdf/chNN.txt`; LearnOpenGL page text in
`.cache/learnopengl/<Page>.txt` (files listed per chapter). Page numbers are printed-page numbers in the book.

Compiled examples (all live in `examples/`, all built by `build.py`; do not paste their code):
01 hello_triangle, 02 uniforms, 03 textures, 04 camera, 05 lighting, 06 lighting_maps,
07 multiple_lights, 08 framebuffers, 09 skybox, 10 instancing, 11 shadows, 12 normal_mapping,
13 hdr_bloom, 14 deferred, 15 pbr, 16 blending.

Front matter for every content file:

```
---
title: ...
part: Foundations|Shading|The Frame|Performance|Sokol|Start
order: N
summary: One sentence, max 20 words.
sources: RTR ch. N; LO pages; sokol headers
---
```

---

## 00 - Start Here (write by lead)
Landing page: what this is, the mental model (vertex -> raster -> fragment -> merge), the three
sources and their roles, the 24-page map, how to use the book in 3 passes (skim, build, reference),
and what "compiled examples" means. No callouts needed. ~700 words.

## 01 - One Frame, End to End
Sources: RTR ch. 2; LO Getting-started_Hello-Triangle, Creating-a-window, OpenGL; sokol_app/gfx.
Must cover: application stage -> geometry processing -> rasterization -> pixel processing; the
double-buffered frame; what a draw call actually is; why the pipeline is a funnel (millions of
vertices -> thousands of triangles -> millions of fragments); CPU vs GPU responsibilities.
Relate: RTR's abstract pipeline, LO's `glDrawArrays` sequence, sokol's `sg_begin_pass` ... `sg_commit`.
Include a table mapping the conceptual stage to LO call and sokol call. ~1100 words.

## 02 - The GPU Is a Throughput Machine
Sources: RTR ch. 3 (sections 3.1-3.10), RTR ch. 18 (18.2-18.4), RTR ch. 23 (23.2-23.4, 23.9).
Optional LO: Advanced-OpenGL_Advanced-Data, Advanced-OpenGL_Advanced-GLSL.
Must cover: SIMD/SIMT, warps/waves, latency hiding via occupancy, why branches diverge, VRAM
bandwidth as the usual limit, arithmetic intensity, render target bandwidth math (e.g. 4K RGBA16F
write + read), early-z and overdraw, tile-based GPUs vs immediate mode, unified memory (desktop
integrated vs discrete). No API specifics beyond sokol limits/features.
Relate: RTR's model, why LO's naive code can still be fast, and how sokol exposes limits
(`sg_query_limits`, `sg_query_features`) instead of letting you query GL strings. ~1300 words.

## 03 - Spaces and Transforms
Sources: RTR ch. 4 (4.1-4.2, 4.4, 4.7); LO Transformations, Coordinate-Systems, Camera, Shaders.
Must cover: model -> world -> view -> clip -> NDC -> window; column-major convention; TRS order;
rotation matrices; homogeneous coordinates and why w exists; perspective vs orthographic; the
perspective divide; normal matrices (inverse transpose); look-at; quaternions only as "compact
rotation, slerp" (no derivation); the depth range difference between APIs. Include the exact
matrix conventions used by the examples (`common/rg_math.h`).
Relate: RTR's math, LO's `glm::` calls (note GLM is column-major), sokol's uniform blocks carrying
one `mat4 mvp`; sokol does not provide a math library. ~1400 words.

## 04 - Rasterization and the Merge
Sources: RTR ch. 2 (2.4-2.5), RTR ch. 23 (23.1, 23.6-23.8); LO Hello-Triangle, Depth-testing,
Face-culling, Stencil-testing; sokol pipeline state.
Must cover: triangle setup, edge functions/barycentrics, coverage, perspective-correct
interpolation (why 1/w), top-left rule (mention only), depth buffer precision and why near plane
matters, depth test vs depth write, backface culling + winding, stencil in one paragraph, blending
in one paragraph, early-z, MSAA vs SSAA in one paragraph (full treatment in ch. 15).
Relate: RTR's merge stage, LO's `glEnable(GL_DEPTH_TEST)` etc., sokol's single `sg_pipeline_desc`
that bakes all of it into an immutable object. Table: GL state -> sokol pipeline field. ~1200 words.

## 05 - Color, Light, and Displays
Sources: RTR ch. 8 (8.1-8.2), RTR ch. 5 (5.6); LO Lighting_Colors, Advanced-Lighting_Gamma-Correction,
Getting-started_Textures (color space part).
Must cover: radiance vs irradiance vs luminance (plain language); light units are linear; sRGB
transfer function; why lighting in sRGB is wrong; gamma correction vs sRGB EOTF (they are not the
same); 8-bit precision and banding; HDR display basics; premultiplied alpha; color temperature
briefly. Formulas: sRGB <-> linear approximations.
Relate: RTR's physical quantities, LO's `glEnable(GL_FRAMEBUFFER_SRGB)` / `pow(color, 1/2.2)`,
sokol's `.srgb` swapchain flag, `SG_PIXELFORMAT_SRGB8A8` and shader-side linearization. ~1200 words.

## 06 - Shading Models and Lights
Sources: RTR ch. 5 (5.1-5.4), RTR ch. 9 (9.4-9.5); LO Basic-Lighting, Materials, Light-casters,
Multiple-lights, Lighting_Review.
Must cover: Lambert diffuse, Blinn-Phong specular, ambient as a hack; N·L, N·H, shininess;
attenuation; directional/point/spot in one table; per-vertex vs per-fragment; normalizing
interpolated normals; the light-cube debug trick; multiple lights as a loop with arrays; why
"physically based" replaced this. Give the three lighting formulas compactly.
Relate: RTR's reflectance model, LO's fragment shader structure, sokol uniform block arrays
(std140 rules: vec3 padded to 16 bytes) and example 07. ~1300 words.

## 07 - Physically Based Shading
Sources: RTR ch. 9 (9.3, 9.5-9.8); LO PBR_Theory, PBR_Lighting; sokol PBR example.
Must cover: BRDF definition and units; energy conservation; diffuse Lambert 1/pi; microfacets;
GGX/Trowbridge-Reitz D, Smith G, Schlick Fresnel; F0 and metals vs dielectrics; the Cook-Torrance
equation assembled; roughness -> alpha mapping; why metallic workflow; common mistakes (double
specular, wrong pi, sRGB albedo); a compact GLSL-style formula block.
Relate: RTR's microfacet theory, LO's exact variable names (`N`, `V`, `L`, `H`, `F0`, `NDF`, `G`,
`kS`, `kD`), sokol example 15 and the uniform block layout. ~1400 words.

## 08 - Texturing
Sources: RTR ch. 6 (6.1-6.2, 6.5-6.6); LO Textures, Advanced-OpenGL_Framebuffers (attachment part);
sokol image/view/sampler.
Must cover: UVs, texel vs pixel, nearest vs linear, mipmaps and why they exist, trilinear,
anisotropic filtering, wrap modes, texture atlas/padding, sRGB textures, compressed formats
(BC/ETC/ASTC in one table), texture units, array/cube/3D textures, sampling in shaders.
Relate: RTR's texturing pipeline (projector + texture + sampler), LO's `glGenTextures` /
`glTexParameteri`, sokol's separation of `sg_image` (storage), `sg_view` (how to look at it) and
`sg_sampler` (how to filter it); one binding needs both a view and a sampler. ~1300 words.

## 09 - Normals, Bump, and Parallax
Sources: RTR ch. 6 (6.7-6.8); LO Normal-Mapping, Parallax-Mapping.
Must cover: tangent space; TBN matrix; storing normals in RGB ([-1,1] -> [0,1]); normal map
strength; why tangents must be per-vertex and orthonormalized; derivative-based TBN
(`dFdx/dFdy`) as a fallback; parallax mapping, steep parallax, parallax occlusion mapping (POM)
in increasing cost; self-shadowing; when to use which.
Relate: RTR's taxonomy (bump/normal/parallax), LO's implementation details, sokol's vertex layout
with a `float4 tangent` and example 12. ~1000 words.

## 10 - Shadows
Sources: RTR ch. 7 (7.1, 7.3-7.6); LO Shadow-Mapping, Point-Shadows; sokol example 11.
Must cover: shadow map = depth from the light; light-space matrix; orthographic vs perspective
lights; bias and peter-panning; slope-scaled bias; PCF theory and 3x3 kernel; cascaded shadow
maps; point-light cubemap shadows; screen-space contact shadows in one paragraph; shadow map
resolution vs area; common artifacts table.
Relate: RTR's shadow-map chapter, LO's two-pass render + `sampler2DShadow`, sokol's offscreen depth
pass, `sg_apply_viewport`, comparison sampler and `SG_COMPAREFUNC_LESS_EQUAL`; sokol-shdc's depth
texture sample type. ~1300 words.

## 11 - Image-Based Lighting
Sources: RTR ch. 10 (10.2-10.6); LO Cubemaps, PBR_IBL_Diffuse-irradiance, PBR_IBL_Specular-IBL.
Must cover: environment map as a light source; irradiance convolution; why low-res works; the
split-sum approximation (prefiltered specular + BRDF LUT); cubemap vs equirect; importance
sampling; roughness -> mip; SH for diffuse (brief, 1 paragraph); reflection probe placement.
Relate: RTR's environment lighting math, LO's `stbi` + `glGenerateMipmap` + convolution shaders,
sokol: cubemap image + view, six-face upload, skybox example 09, PBR example 15. ~1200 words.

## 12 - Global Illumination and Ambient Occlusion
Sources: RTR ch. 11 (11.1-11.5); LO SSAO; optional LO Bloom (for blur reuse).
Must cover: rendering equation in words; direct vs indirect; why real-time GI is approximated;
ambient occlusion definition; SSAO algorithm (hemisphere samples, depth reconstruction,
random kernel, noise texture, blur); HBAO/GTAO mentions; baked lightmaps vs dynamic probes;
irradiance volumes; screen-space GI/RTAO in one paragraph; common artifacts.
Relate: RTR's taxonomy, LO's SSAO G-buffer + noise + blur, sokol example 14 (deferred) as the
natural home for SSAO; how a post-process pass in sokol is just another pipeline + fullscreen
triangle. ~1300 words.

## 13 - HDR, Tone Mapping, and Bloom
Sources: RTR ch. 8 (8.2), RTR ch. 12 (12.1, 12.3); LO HDR, Bloom.
Must cover: why LDR clips; float render targets (RGBA16F); exposure; tone mapping operators
(Reinhard, ACES, filmic) and what they do to highlights; color grading; bloom = bright pass +
downsample + blur + add; why physically correct bloom needs multiple mips; threshold vs
soft knee; performance cost.
Relate: RTR's display encoding + image effects, LO's two-pass Gaussian blur with ping-pong FBOs,
sokol example 13 with offscreen float images, views, and fullscreen passes. ~1200 words.

## 14 - Post-Processing
Sources: RTR ch. 12 (12.1-12.5); LO Framebuffers, Bloom, Deferred-Shading (lighting pass), SSAO.
Must cover: the post-process pattern: render scene to texture, draw fullscreen triangle, sample;
why a fullscreen triangle beats a quad; ping-pong buffers; separable blur; render at half res;
depth of field (CoC), motion blur (reprojection), lens flare, vignette, chromatic aberration,
film grain; ordering; banding/dithering; UI compositing.
Relate: RTR's image-space effects, LO's FBO setup, sokol's attachment views and the fact that
sokol has no default framebuffer object to bind: you either use `sglue_swapchain()` or explicit
attachment views. Example 08. ~1100 words.

## 15 - Antialiasing and Transparency
Sources: RTR ch. 5 (5.4-5.5), RTR ch. 12 (12.1); LO Anti-Aliasing, Blending.
Must cover: aliasing = undersampling; SSAA, MSAA (coverage only), CSAA, FXAA, SMAA, TAA (history,
jitter, ghosting), DLSS/FSR as upscalers; when each is appropriate; alpha blending math
(src/dst factors), premultiplied alpha, order dependence, alpha test vs discard, OIT (weighted
blended, depth peeling) in one paragraph; sorting transparent objects.
Relate: RTR's signal-processing view, LO's `glEnable(GL_MULTISAMPLE)` + `glBlendFunc`, sokol's
pipeline sample_count + blend state + `.alpha_to_coverage_enabled`; MSAA in sokol needs a
resolve attachment. Example 16. ~1300 words.

## 16 - Deferred, Tiled, and Clustered Shading
Sources: RTR ch. 20 (20.1, 20.3-20.5); LO Deferred-Shading.
Must cover: forward vs deferred; G-buffer layout and bandwidth; the lighting pass; MSAA problem;
transparency problem; tiled/clustered light culling (froxels); forward+; deferred texturing;
when deferred wins (many lights, lots of overdraw) and when it loses (mobile/tile GPUs,
transparency, MSAA).
Relate: RTR's efficient-shading chapter, LO's two-pass G-buffer implementation with `glDrawBuffers`,
sokol example 14: multiple color attachment views, matching pipeline `color_count`, and reading
those views as textures in the lighting pass. ~1200 words.

## 17 - Batching, Instancing, Culling, and LOD
Sources: RTR ch. 18 (18.4), RTR ch. 19 (19.2-19.9); LO Instancing, Face-culling, Advanced-Data.
Must cover: draw call cost; state changes; batching static geometry; instancing (per-instance
attributes, step rate, instance ID); GPU-driven rendering (indirect draws, compute culling) as the
frontier; frustum culling math (planes, AABB test); occlusion culling (hardware queries, HZB);
backface culling; LOD and meshoptimizer-style simplification; imposter/billboard; sorting for
state or depth.
Relate: RTR's acceleration chapter, LO's `glDrawArraysInstanced` + divisor, sokol's
`sg_draw(base, count, instances)` with `.step_func = SG_VERTEXSTEP_PER_INSTANCE` and
`sg_draw_indirect` where available. Example 10. ~1300 words.

## 18 - Memory, Textures, and Compression
Sources: RTR ch. 6 (6.2.2), RTR ch. 16 (16.6), RTR ch. 23 (23.4-23.8); LO Textures, Advanced-Data.
Must cover: VRAM budget arithmetic; alignment/row pitch; mip overhead (4/3); texture compression
families and quality; normal map compression (two-channel + reconstruct z); ASTC/BC7; atlas vs
array; streaming; buffer sizes; UMA vs discrete; bandwidth per frame example.
Relate: RTR's hardware chapter, LO's `glTexImage2D` internal formats, sokol's `sg_query_row_pitch`,
pixel format support queries, and `sg_limits` for texture size/bind slots. ~1100 words.

## 19 - Profiling and the Optimization Playbook
Sources: RTR ch. 18 (18.1-18.4), RTR ch. 19 (19.10); LO In-Practice_Debugging; sokol_gfx_imgui.
Must cover: measure first; CPU vs GPU bound; frame capture tools (RenderDoc, Xcode, PIX, Nsight);
GPU timers; occupancy; overdraw visualization; common bottlenecks in order (draw calls, bandwidth,
fill rate, shader ALU, sync/stalls); batching, instancing, occlusion, LOD, resolution scaling,
half-rate effects; a decision table symptom -> likely cause -> fix; regression testing.
Relate: RTR's pipeline optimization, LO's debugging page (glGetError, RenderDoc), sokol's
`sokol_gfx_imgui.h` capture + `sg_query_*` + `sapp_frame_duration()`; no `glGetError` culture. ~1200 words.

---

## 20 - Sokol in One Sitting (lead)
The whole object model: app/context, gfx setup, resources, pipeline, pass, bindings, uniforms,
commit; views/samplers; shdc; util headers; platform notes; a table of "old GL habit -> sokol way".
~1800 words.

## 21 - LearnOpenGL -> Sokol, Line by Line (lead)
Mapping tables for every recurring LO pattern (buffer setup, VAO/VBO, shaders, uniforms, textures,
FBOs, cubemaps, instancing, MSAA, shadows), with the sokol equivalent and the trap. ~1800 words.

## 22 - The Examples, Explained (lead)
Walkthroughs of examples 01-16, each with what it teaches, the sokol-specific trick, and the
learnopengl page it ports. Build/run instructions. ~2500 words + inlined code.

## 23 - Cheat Sheet, Glossary, What Next (lead)
One-page formulas, units, format tables, pipeline checklist, artifact -> cause table, glossary of
60 terms, reading path. ~1800 words.
