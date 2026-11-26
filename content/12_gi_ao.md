---
title: Global Illumination and Ambient Occlusion
part: The Frame
order: 12
summary: Global illumination is mostly occlusion plus bounce; screen-space AO buys believable contact shadows cheaply.
sources: RTR ch. 11; LO SSAO; sokol deferred pass, example 14
---

## The short version

Direct light is a light and a surface. Indirect light is everything else, and it is most of what makes a room look like a room. A real-time renderer approximates it in two layers: occlusion for local darkening, and baked or probe-based transport for light from elsewhere.

## The rendering equation is one sentence about borrowed light

Outgoing radiance from a point equals what the point emits plus what it reflects. The reflected part integrates incoming radiance over the hemisphere, weighted by the BRDF and by `n·l`. The only new idea compared with the reflectance equation is where incoming radiance comes from: it is outgoing radiance from another point, found by casting a ray.

That makes the equation recursive. Light leaving one surface is light arriving at the next, and the chain continues until photons are absorbed or leave the scene. Real-Time Rendering summarizes the full sum as paths from a light to the eye, written `L(D|S)*E`: any number of diffuse or specular bounces. A basic z-buffer renders only `L(D|S)E`.

A local shading model pretends the recursion stops after one bounce. It is what GPUs do well, because each primitive is processed and discarded without knowledge of its neighbors. Shadows, reflections, and transparency are global effects precisely because they break that isolation.

The practical split is by solid angle. Direct light arrives in small, bright cones. Indirect light fills the rest of the hemisphere with moderate radiance. You handle the cones analytically and approximate the rest.

## Ambient occlusion is a visibility integral

Assume a constant environment with radiance `LA`. A Lambertian surface then receives irradiance `pi * LA`, independent of normal and position, which looks flat. Add a visibility function that is zero when a ray is blocked and one when it is not:

```text
E(p,n) = LA * integral over hemisphere of v(p,l) * (n·l)+ dl
kA(p)  = (1/pi) * integral of v(p,l) * (n·l)+ dl
```

`kA` is ambient occlusion: the cosine-weighted fraction of the hemisphere a point can see. It runs from zero for a fully enclosed point to one for an open one. Convex objects do not occlude themselves, so a sphere alone has `kA = 1` everywhere. Creases and corners drop below one.

The cosine weight matters. A point with half its hemisphere blocked but the open half centered on the normal is brighter than a point with the same solid angle open off to one side.

::: theory Real-Time Rendering
Real-Time Rendering distinguishes occlusion from obscurance. Occlusion uses a binary visibility test with infinite rays, so a closed room has `kA = 0` on every surface. Obscurance replaces the test with a distance falloff and a maximum distance, which is cheaper, avoids black interiors, and is not physically correct.
:::

The book also notes that occlusion ignores interreflections, so it over-darkens. A cheap correction brightens the factor using surface albedo, `kA' = kA / (1 - albedo * (1 - kA))`, which fakes one bounce of fill light.

Two practical rules follow. AO modulates ambient or indirect light only; multiplying direct light by it is wrong and looks dirty. Because it depends on geometry alone, a baked AO map survives a lighting change, unlike a baked lightmap.

## SSAO: five steps and a blur

Screen-space ambient occlusion computes `kA` from the depth buffer instead of the scene. Crytek's version tested points in a sphere against the z-buffer, which darkens flat surfaces because half the samples sit behind them. LearnOpenGL uses a hemisphere oriented along the normal, which removes that gray look.

The steps are usually the same:

1. Get view-space position and normal per pixel. A deferred G-buffer already has both. A forward renderer can reconstruct position from depth and the inverse projection, which saves a full-precision position target.
2. Build a sample kernel once. Draw points in a unit hemisphere with `z` in `[0,1]`, normalize, then scale each by a random length. Push samples toward the origin, for example with `lerp(0.1, 1.0, t*t)` where `t` is the sample index over the count, so nearby geometry dominates.
3. Orient the kernel. Build a TBN from the normal and a per-pixel random rotation vector. A small tiled noise texture supplies the rotation cheaply.
4. Test. Project each sample to screen space, read the stored position or depth, and count the sample as occluded when it is closer than the scene surface. Reject samples outside the depth range or off screen.
5. Blur. Random rotation turns banding into noise; a depth-aware blur removes the noise without smearing across silhouettes. Half resolution is common because AO is low frequency.

{{figure:lo/ssao-overview.png|The SSAO pass consumes view-space position and normal, samples a hemisphere around each pixel, and writes an occlusion term. The depth-aware blur is what makes the result usable.|Image: [Joey de Vries](https://learnopengl.com/Advanced-Lighting/SSAO), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

::: practice LearnOpenGL
LearnOpenGL implements SSAO on top of its deferred renderer. The position buffer is `GL_RGBA16F` with nearest filtering and clamp-to-edge, the kernel holds 64 samples, and the shader samples the position texture with offsets rotated by a noise vector. It notes that position can be reconstructed from depth to save G-buffer memory.
:::

Artifacts are predictable. Too few samples give banding. A sphere kernel gives flat gray walls. Geometry outside the view contributes no occlusion, so contact shadows fade at screen edges and when the camera moves close. Thin objects such as railings occlude as if solid because the depth buffer stores one surface. And the effect is noisy at low sample counts, which is why production SSAO is usually temporal.

## Horizons and rays beat random samples

Horizon-based ambient occlusion (HBAO) treats the depth buffer as a heightfield. For each direction around the pixel it finds the highest angle above the tangent plane, then integrates the unoccluded angle analytically. That produces smoother, more stable gradients than a handful of point samples.

Ground-truth ambient occlusion (GTAO) uses the same horizon angles but includes the cosine term and formulates the integral around the view vector. Under the heightfield assumption it matches the reference definition, which is why it needs fewer samples for the same quality. Both remain screen-space methods with the same blind spot.

Screen-space GI reuses the same depth and normal data to gather one bounce of color. It is noisy, needs a denoiser, and changes when the camera reframes a bright wall. Ray-traced AO replaces the heightfield guess with actual scene traversal, so offscreen occluders count. The cost is a BVH and a denoiser, not a full path tracer.

## Bake what stands still, probe what moves

Baked lightmaps store irradiance in a texture over static geometry. They are cheap at runtime and can include multiple bounces, but they need unique UVs and cannot react to change. A diffuse light probe stores a directional irradiance function at a point, usually in spherical harmonics, and dynamic objects sample the nearest probes. An irradiance volume extends that to a 3D grid, so a moving character picks up light from the room it walks through.

Real-Time Rendering groups these as precomputed transport and notes the trade: bake more and you lose dynamism, bake less and you pay at runtime. Light propagation volumes inject light into a grid and propagate it, with leaking through walls as the usual complaint.

## How the three sources fit

Real-Time Rendering gives the derivation and the map: occlusion, obscurance, bent normals, precomputed and dynamic methods, screen-space methods, and the diffuse GI families. LearnOpenGL gives one concrete SSAO: a deferred G-buffer, a 64-sample hemisphere kernel, a rotation noise, and a blur. sokol gives the pass structure that makes it a post-process.

Example 14 is deferred, so it already renders position and normal into color attachment views. SSAO is one more pipeline and one fullscreen triangle that binds those views and a depth view. In sokol there is no default framebuffer to bind; you either begin a pass with `sglue_swapchain()` or with explicit attachment views. That is the same choice deferred shading already forced on you.

::: sokol An AO pass is a fullscreen triangle
An SSAO pass is `sg_begin_pass` with a color attachment view for the AO target, then `sg_apply_pipeline`, `sg_apply_bindings` with the depth and normal views plus samplers, and `sg_draw(0, 3, 1)` for the fullscreen triangle. The depth image was created with `.usage.depth_stencil_attachment`; sampling it needs a texture view, because an attachment view is not a sampled view.
:::

The GL habit of binding a framebuffer and then calling `glActiveTexture` for each input disappears. Bindings are explicit, and they do not survive a pipeline switch, so re-apply them for the blur pass.

## If you remember one thing

Ambient occlusion is a cosine-weighted visibility fraction, not a shadow. It belongs on indirect light, it is noisy by construction, and the blur matters as much as the sampling.
