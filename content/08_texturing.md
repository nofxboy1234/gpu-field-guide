---
title: Texturing
part: Shading
order: 8
summary: UVs, filtering, mipmaps, wrap modes, compression, and the image/view/sampler split.
sources: RTR ch. 6; LO Textures; sokol image, view, sampler
---

## The short version

A texture is a lookup table a shader reads with coordinates instead of indices. The hard parts are everything around the lookup: which texel lands on which pixel, what happens when many texels cover one pixel, and how the data is stored and decoded. Get those wrong and every material looks off.

## UVs are addresses, not colors

A vertex carries `u` and `v`, usually in [0, 1]. The rasterizer interpolates them, and the fragment shader fetches with the result. A texel is a texture element, as opposed to a screen pixel. The same texture can cover a wall at 4K or a coin at 200 pixels; the UVs do not change, only the mapping from UV to texel.

Real-Time Rendering describes texturing as a pipeline: object-space position, a projector that produces UVs, corresponder functions that transform them, the value lookup, then a value transform. Modeling tools bake the projector into per-vertex UVs, but the other stages still run. Wrap mode is a corresponder; the `[-1, 1]` decode of a normal map and the sRGB decode of a base color are value transforms.

## Filtering is a sampling problem

When a texture is magnified, one texel covers several pixels: nearest gives hard blocks, linear averages the four nearest. When it is minified, many texels cover one pixel, and point or bilinear sampling reads a handful and ignores the rest, which aliases into the classic shimmering floor.

Mipmaps prefilter: halve the texture repeatedly, averaging 2x2 texels, until a dimension reaches one. The chain costs a third extra memory, so a 4096x4096 RGBA8 texture at 64 MiB becomes about 85 MiB. The hardware estimates how many texels cover a pixel, samples the two nearest levels bilinearly, and blends them. That is trilinear filtering: `GL_LINEAR_MIPMAP_LINEAR` in OpenGL, `mipmap_filter = SG_FILTER_LINEAR` in sokol.

Mipmapping overblurs at grazing angles: it fetches a square footprint while the pixel covers a long thin rectangle. Anisotropic filtering samples along the longer axis; 4x to 16x costs a few fetches and removes most of the smear on roads and floors.

{{figure:lo/texture-mipmaps.png|A mip chain halves each level. Magnification uses the base level; minification picks the level whose texels are about pixel-sized and blends two neighbors.|Image: [Joey de Vries](https://learnopengl.com/Getting-started/Textures), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

| Filter | Cost per sample | Use |
| --- | --- | --- |
| Nearest | 1 texel | pixel art, UI, exact data |
| Linear | 4 texels | magnification, smooth images |
| Trilinear | 8 texels | general 3D, minification |
| Anisotropic 8x | up to 8 trilinear taps | floors, roads, terrain |

::: theory Real-Time Rendering
Section 6.2.2 frames minification as a signal-processing problem: you want at most one texel per pixel to satisfy Nyquist, so the texture's frequency content must be reduced. Mipmapping approximates the pixel's footprint by a square and picks the level whose texels are about pixel-sized. The level of detail is derived from the screen-space derivatives of the UVs, which is why texture reads inside divergent branches need explicit gradients.
:::

## Wrap modes decide what is outside [0, 1]

Repeat drops the integer part of the coordinate, mirror flips on alternate tiles, clamp to edge stretches the border, clamp to border returns a set color. Each axis is independent. Both OpenGL and sokol default to repeat, which is rarely what a UI or decal wants.

Tiling more than about three times makes the repetition obvious. Real-Time Rendering suggests a second, differently scaled texture or edge-matched Wang tiles; the cheap version is a large-scale noise texture multiplied over the tiled one.

## Atlases, arrays, and other shapes

An atlas packs many images into one texture so a level draws with one binding. The catch is bleeding: bilinear taps near an edge pull in the neighbor, and mips average unrelated tiles. Pad each subtexture, or generate mips per subtexture before packing.

An array avoids the bleeding: every slice has the same size and format, and the shader indexes it with a third coordinate. Real-Time Rendering notes arrays can be several times faster than rebinding textures, which is why they replaced atlases for material sets. Cube maps are six faces addressed by a direction, used for environment lighting and point-light shadows. 3D textures are addressed by `(u, v, w)` and cost real memory.

Texture units were the old limit: only so many bindings per draw, and each change cost state. Sokol makes the limit explicit in `sg_query_limits()`.

## Color space and compression are storage decisions

Albedo is usually authored in sRGB. Decode it to linear before lighting, and generate mips in linear or midtones darken with distance; an sRGB pixel format does the decode on sample. Normal, roughness, and mask maps are data, so they stay linear UNORM.

Textures are most of your VRAM and bandwidth, so compression matters. Block formats decode in hardware at a fixed rate.

| Family | Bits per texel | Typical use |
| --- | --- | --- |
| BC1 (DXT1) | 4 | albedo, optional 1-bit alpha |
| BC3 (DXT5) | 8 | albedo with smooth alpha |
| BC4 | 4 | single channel: height, roughness, mask |
| BC5 | 8 | two-channel normal maps, reconstruct z |
| BC6H | 8 | HDR environment and lightmaps |
| BC7 | 8 | high-quality albedo, RGBA |
| ETC2 | 4 or 8 | GLES fallback |
| ASTC | 0.89 to 8 | mobile, flexible block sizes |

BC1 through BC5 store each channel as an interpolation between two endpoints per 4x4 block, so a block containing red, green, and blue at once looks bad. BC7 allows more endpoint lines and is the quality choice for albedo. Normal maps use BC5 and reconstruct `z = sqrt(1 - x² - y²)`.

::: practice LearnOpenGL
The textures page is the canonical recipe: `glGenTextures`, `glBindTexture`, `glTexParameteri` for wrap and filter, `glTexImage2D` with an internal format, `glGenerateMipmap`, and `stbi_load` for pixels. It sets `GL_LINEAR_MIPMAP_LINEAR` for minification, and binds with `glActiveTexture(GL_TEXTURE0)` plus `glUniform1i`.
:::

## Sokol splits one texture into three objects

OpenGL's texture object carries storage, filtering, and wrap state together. Sokol separates them, and the separation is the API's main texturing lesson.

- `sg_image` is storage: dimensions, format, mip count, slices, and the pixels.
- `sg_view` says how to look at it: which mip range and which slices. It is what you bind for sampling.
- `sg_sampler` says how to filter and wrap: min/mag/mip filters, wrap modes per axis, LOD range, anisotropy, and the comparison function for shadow maps.

Binding a texture for sampling therefore needs both a view and a sampler, at matching slots in `sg_bindings.views[]` and `sg_bindings.samplers[]`. The shader then samples with one call, `texture(diffuse_tex, uv)`, and the bound sampler supplies the filtering. There is no `glBindTexture` and no texture parameters attached to the image.

Two defaults catch people. Sokol's sampler defaults are nearest for min, mag, and mipmap, with repeat wrapping, so a texture looks aliased until you ask for linear. And image data passed to `sg_make_image` is immutable; there is no `glTexSubImage2D`. For streaming, create the image with `.usage.write_unsealed`, call `sg_write_image_unsealed`, then `sg_seal_image`; for per-frame data use `.usage.write_transient`.

::: sokol Separate objects, one binding
A view can cover a mip range, which is how you preview a specific level or implement a manual LOD. A sampler with `.max_anisotropy = 8` requires all three filters to be `SG_FILTER_LINEAR`, so set them together. See example 03 (textures) for the image, view, and sampler trio.
:::

## How the three sources fit

Real-Time Rendering supplies the model: the texturing pipeline, the sampling and filtering theory, the atlas versus array tradeoff, and the compression families. LearnOpenGL supplies the OpenGL recipe with `glGenTextures`, `glTexParameteri`, `glGenerateMipmap`, and texture units. Sokol explodes the single texture object into storage, view, and sampler, which makes explicit what OpenGL hid: sampling is a combination of a memory range and a filtering policy.

The practical consequence is that porting a LearnOpenGL texture means writing three descriptors instead of one sequence of calls, and that changing filtering never touches the image. It also means you can create one image, several views over different mip ranges, and several samplers, without duplicating pixels.

## If you remember one thing

A texture is data plus a sampling rule. The data has a format and a color space; the rule has a filter, a wrap mode, and a LOD. Most texture bugs are a mismatch between the two, not a bad image.
