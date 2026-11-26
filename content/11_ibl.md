---
title: Image-Based Lighting
part: The Frame
order: 11
summary: The environment is a light: convolve it for diffuse, prefilter it for specular, and place probes.
sources: RTR ch. 10; LO Cubemaps, IBL Diffuse, IBL Specular; sokol cubemap views
---

## The short version

A punctual light has a direction. An environment has a shape, and that shape is what makes metal look like metal. Image-based lighting turns a captured environment into a few lookup tables, so the runtime cost is a handful of texture fetches instead of an integral. The cost moves to load time.

## An environment map is a light with a shape

Real surfaces receive radiance from every direction, not from a few deltas. On an overcast day the sky is the light source, and a scene lit only by a sun looks like the moon: black shadows, no detail on surfaces facing away. Real-Time Rendering opens Chapter 10 with that observation because it explains why ambient terms exist at all.

Treat the environment as a function of direction, `Li(l)`, and assume it is infinitely far away. That assumption means one map serves every object, and no object reflects itself. It breaks indoors.

For a mirror, the integral collapses to one lookup. Compute the reflected view vector:

```text
r = 2(n·v)n - v
Lo(v) = F(n, r) * Li(r)
```

For everything else you need to integrate. Two maps do the work: a specular map stores radiance indexed by the reflection vector, and a diffuse map stores irradiance indexed by the normal. Both need high dynamic range. A sky can be hundreds of times brighter than a wall, and an 8-bit environment map throws that away before you start.

## Diffuse: integrate once, store the result

Lambertian outgoing radiance is albedo divided by pi, times irradiance. Irradiance is the cosine-weighted integral of incoming radiance over the hemisphere around the normal. You cannot afford that per pixel, but you can afford it per texel, offline.

Convolve the environment with a clamped cosine lobe and store the result in a small map. Every texel answers one question: if a surface faced this direction, how much light would it collect? At runtime the shader samples with the normal and multiplies by albedo and the 1/pi factor.

The convolution has no lobe-clipping approximation, and the result is extremely smooth. A few dozen texels across each face is usually enough, and Real-Time Rendering notes that irradiance can often be generated from a 64×64 reflection map. The blur is the point: high frequencies are gone, so low resolution loses little.

::: theory Real-Time Rendering
Real-Time Rendering stresses that an irradiance map needs no lobe clipping and no view-dependent correction: the normal is the only input, so the map is well defined. It also shows the result can be represented with nine spherical harmonic coefficients to about 1% error, or four when the map only holds indirect light.
:::

Nine RGB coefficients are 27 floats per probe, and evaluation is a polynomial in the normal. That is the whole diffuse probe on some engines. The cost is ringing: a clamped cosine has a sharp cutoff, and a truncated basis wiggles around it, which can show up as a bright blob on the shadow side. Window the signal or accept it; for indirect light it is rarely visible.

## Specular: split the sum, then prefilter

The specular integral depends on roughness, the normal, and the view direction. Storing a map for every combination is hopeless. The split-sum approximation, derived independently by Karis, Lazarov, and Gotanda, factors it into two precomputable pieces:

```text
integral ≈ ( integral of D(r) * Li(l) * (n·l) dl )
         * ( integral of f_spec(l, v) * (n·l) dl )
```

The first factor is the environment convolved with a specular lobe and stored in a cubemap. The second is the BRDF integrated against a white environment, stored in a small 2D texture indexed by `N·V` and roughness. At runtime you multiply them and add Fresnel through the LUT's scale and bias.

The prefilter is where roughness becomes mip level. For each mip, convolve the environment with a wider lobe and store the result. Mip 0 is the mirror; the last mip is nearly uniform. Trilinear filtering then interpolates between two roughness levels for free.

{{figure:lo/ibl-prefilter.png|A prefiltered environment map over five roughness levels. Each mip convolves the original environment with a wider specular lobe, so a mip index is a roughness setting.|Image: [Joey de Vries](https://learnopengl.com/PBR/IBL/Specular-IBL), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

::: theory Real-Time Rendering
The book is precise about why this is called split-sum but is not two disjoint integrals: the lobe and the cosine term appear on both sides. It is exact for a constant environment and holds up well for low-frequency ones. The main error comes from forcing the lobe to be radially symmetric about the reflection vector, which loses grazing-angle and horizon clipping.
:::

Prefiltering by brute force wastes samples, because most directions have almost no lobe weight. Importance sampling fixes that: draw half vectors from the GGX distribution, reflect them about the normal to get light directions, and weight each sample by `N·L`. Directions cluster where the lobe is large, so a few hundred samples converge.

::: practice LearnOpenGL
LearnOpenGL builds exactly this pipeline: load an HDR equirectangular map with `stbi_loadf`, upload it as `GL_RGB16F`, render it into a 512×512 cubemap through six 90-degree views, then convolve a 128×128 prefiltered map with five mip levels. It sets `N = R = V` during prefiltering and stores the BRDF result in a 2D LUT of scale and bias.
:::

The `N = R = V` shortcut is the compromise that makes it tractable, and why grazing reflections look wrong. The prefilter no longer knows the view direction, so it cannot sharpen the lobe at glancing angles or clip it at the horizon. Lagarde's trick, biasing the lookup direction from the reflection vector toward the normal as roughness rises, hides part of the error.

Roughness to mip is not a linear mapping in general. Use the mip count you actually generated, and compute the level from perceptual roughness with the same curve you used to prefilter, or reflections will look sharper or blurrier than the material says.

## Projection and probe placement decide what you see

An equirectangular map is one image: longitude and latitude, sampled with `atan` and `asin`. It is easy to capture and easy to store, but it oversamples the poles and costs transcendental functions per lookup. A cubemap is six square faces sampled by a direction vector, with roughly uniform texel density and hardware filtering across face edges. Convert once at load, then sample the cubemap.

Real-Time Rendering lands on cube maps as the practical default: six textures, no wasted space, direct vector indexing. The one thing to remember is that a cubemap lookup does not need a normalized vector. The hardware picks the face from the largest component.

A single environment map lies about position. A reflection probe fixes that by capturing at a point, then using that probe for objects nearby. With several probes you blend by distance or by a bounding volume, and you accept parallax error because the map has no depth. Box-projected probes reduce the error on flat walls; screen-space reflections fix it where the depth buffer has the answer.

## How the three sources fit

Real-Time Rendering supplies the model: radiance versus irradiance, why the cosine convolution is exact, why the split integral works and where it fails, and how spherical harmonics compress diffuse light. LearnOpenGL supplies the recipe: HDR loading, the six-view capture, the importance-sampled prefilter, the mip chain, and the BRDF LUT. sokol supplies the object model that replaces GL's global texture targets.

In sokol there is no `GL_TEXTURE_CUBE_MAP` to bind and no `glFramebufferTexture2D` to attach one face. A cubemap is one image:

```c
sg_image env = sg_make_image(&(sg_image_desc){
    .type = SG_IMAGETYPE_CUBE,
    .width = 512, .height = 512,
    .num_slices = 6,
    .num_mipmaps = 8,              // 1 for a plain skybox, more for a prefiltered probe
    .pixel_format = SG_PIXELFORMAT_RGBA16F,
    .data = SG_RANGE(face_data),   // tightly packed, faces in +X -X +Y -Y +Z -Z order
});
```

Face order is fixed: +X, -X, +Y, -Y, +Z, -Z. A prefilter target sets `.num_mipmaps` to the roughness levels, enables color-attachment usage, and passes no data, because you render each face and mip. Sampling needs a mip-spanning view plus a sampler that owns wrapping and filtering. Rendering into a face needs a different view, with one `mip_level` and `slice`, as a color attachment.

::: sokol Cubemaps are one image
Faces are slices, not separate images, but a sampling view covers all six: `.texture = { .image = env, .mip_levels = {0, env_mips}, .slices = {0, 1} }`. Slice count stays one: the cube is not an array. An attachment view instead picks a face with `.color_attachment = { .image = env, .mip_level = m, .slice = face }`, so prefiltering is six passes per mip level.
:::

Example 09 uses a cubemap for the skybox and strips translation from the view matrix so the environment stays at infinity. It also reflects that map on a sphere, which is the cheapest form of IBL: one cube sample, no convolution. A full split-sum implementation adds the prefiltered mip chain and the BRDF LUT described above.

## If you remember one thing

Diffuse IBL is one wide convolution sampled by the normal; specular IBL is a roughness-indexed mip chain sampled by the reflection vector, multiplied by a BRDF lookup. Everything else is bookkeeping about where the probe is.
