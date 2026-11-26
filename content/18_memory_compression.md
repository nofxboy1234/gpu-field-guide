---
title: Memory, Textures, and Compression
part: Performance
order: 18
summary: Budget VRAM in bytes, respect row pitch, mip and compress textures, and stream what will not fit.
sources: RTR ch. 6, 16, 23; LO Textures; sokol row pitch and limits
---

## The short version

VRAM is a budget you can compute on paper, and most projects blow it on render targets and uncompressed textures. Row pitch and alignment decide whether an upload is one copy or a slow path. Mips add a third to every texture and save far more in bandwidth. Compression is the biggest single lever, if you pick the format by content.

## Budget VRAM in bytes, not in textures

Start with the frame targets, because they are non-negotiable and they scale with resolution. A 4K RGBA8 image is 3840 × 2160 × 4 bytes, about 33 MB. Switch to RGBA16F for HDR and it is 66 MB. A depth buffer at D24S8 is another 33 MB, and 4x MSAA multiplies all of it by four.

A deferred renderer at 4K with a normal target, albedo, roughness, depth, and an HDR lighting target lands near 230 MB before a single texture is loaded. Then count textures. A 2K BC7 texture is 4.2 MB, about 5.6 MB with mips, so a hundred is 560 MB. The same hundred uncompressed would be 16.8 MB each, over 1.6 GB.

On a discrete GPU, VRAM is separate and you copy over PCIe. RTR gives the numbers: PCIe 3.0 x16 moves about 15.75 GB/s in each direction, PCIe 4 about 31.5 GB/s, while a GTX 1080's own memory runs at 320 GB/s. Uploading a 100 MB texture pack over PCIe costs at least 6 ms of bus time, and you cannot hide all of it.

On a unified memory architecture, the CPU and GPU share physical memory, so there is no copy, but they also share bandwidth. Tagging a resource as GPU-only still helps, because cross-device access invalidates caches.

## Row pitch and alignment decide whether an upload is fast

A texture row is not always `width × bytes_per_pixel`. Drivers pad each row to an alignment, commonly 4 or 256 bytes, so that rows land on cache-line boundaries. The padded length is the row pitch, and the image is `row_pitch × height`, not `width × height × bpp`.

Take a 1000-pixel-wide RGBA8 texture: 4000 bytes per row. Aligned to 256 bytes, each row becomes 4096 bytes, so the image is 4.1 MB instead of 4.0 MB. That is only 2.4 percent, but if you compute the buffer size yourself and ignore pitch, the upload reads past the end of your data or shifts every row.

Compressed formats make this stranger. A row is a row of compression blocks, not pixels, so a BC1 texture 1000 pixels wide has 250 blocks per row. That is 2000 bytes, padded to 2048. RTR's hardware chapter makes the same point from the other side: tiled layouts exist to give the cache contiguous work, and a linear upload has to be converted into them.

sokol exposes the arithmetic rather than hiding it. `sg_query_row_pitch(fmt, width, row_align_bytes)` returns the byte pitch for a format and width, and `sg_query_surface_pitch` does the same for a whole image. For compressed formats, `sg_query_pixelformat(fmt).bytes_per_pixel` is zero, and the pitch functions are the only correct way to size the data.

::: sokol sokol_gfx
`sg_query_pixelformat()` also tells you what a format can do: `sample`, `filter`, `render`, `blend`, `msaa`, `compressed`. Check it before assuming a format works as a render target or with linear filtering, because support differs by backend.
:::

## Mipmaps cost a third extra and sampling costs bandwidth

Each mip level has a quarter of the pixels of the level below, so the full chain adds 1/3 to the base level: 1 + 1/4 + 1/16 + ... = 4/3. A 4K RGBA8 texture goes from 33 MB to 44 MB. That is the entire cost, and it is almost always worth paying.

The benefit is bandwidth and cache behavior. A distant surface covering 200 pixels does not need a 4K texture, and sampling one anyway touches many cache lines per pixel for no visible detail. Mips keep the sampling footprint proportional to the pixel footprint.

The same arithmetic predicts per-frame cost. One fullscreen pass that reads a 4K RGBA16F target and writes another moves 66 MB in and 66 MB out: about 133 MB, or 8 GB/s at 60 Hz. Two such passes move a quarter of a gigabyte before any shading.

::: practice LearnOpenGL
LearnOpenGL shows the fix: call `glGenerateMipmap` after upload and set the minification filter to `GL_LINEAR_MIPMAP_LINEAR`. It also warns that choosing a mipmap filter for magnification is an error.
:::

Two details matter. First, filter in linear space, or mips of an sRGB texture darken as they shrink; RTR recommends building the chain from linear data, then storing the result as sRGB. Second, anisotropic filtering improves grazing angles but costs up to 16 samples per pixel, which is real bandwidth on a bandwidth-bound GPU.

In sokol you set `.num_mipmaps` when you create the image and supply every level; the default is 1. There is no `glGenerateMipmap` to lean on: the chain is explicit, and you can generate it offline with the filter you want.

## Compression: choose the family by content

| Family | Bits/texel | Block | Best for | Watch out |
| --- | --- | --- | --- | --- |
| BC1 | 4 | 4×4 | albedo, no alpha | banding on gradients |
| BC3 | 8 | 4×4 | albedo with alpha | alpha is interpolated |
| BC4 | 4 | 4×4 | single channel, height | one channel only |
| BC5 | 8 | 4×4 | two-channel normals | reconstruct z |
| BC6H | 8 | 4×4 | HDR environment maps | no alpha, LDR tools choke |
| BC7 | 8 | 4×4 | high-quality albedo | 8-bit LDR only |
| ETC2/EAC | 4 or 8 | 4×4 | mobile fallback | quality below BC7 |
| ASTC | 0.89 to 8 | 4×4 to 12×12 | mobile, flexible sizes | block size must be chosen per texture |

::: theory Real-Time Rendering
RTR's table is the reference here: BC1 stores two RGB565 colors plus 2-bit indices for a 6:1 ratio against 24-bit RGB, BC7 targets high-quality 8-bit color, and BC6H is the HDR variant. ASTC packs an n×m block into 128 bits, which is why its rate depends on block size.
:::

Normal maps need special handling. A tangent-space normal is unit length and usually has a positive z, so store only x and y and rebuild z:

```text
nz = sqrt(1 - nx*nx - ny*ny)
```

BC5 is the natural fit, two BC4 channels, and RTR notes each 4×4 block then defines an 8×8 grid of possible normals in the xy plane. Where BC5 is unavailable, the classic fallback is BC3 with the two components in green and alpha, the channels with the most precision.

## Atlas, array, or stream

An atlas packs many small textures into one large one, so one binding covers a whole level. The costs are real: wrapping applies to the atlas as a whole, mips bleed between neighbors, and you need padding. RTR recommends generating each subtexture's mip chain separately before packing.

A texture array avoids all of that. Every slice has the same dimensions, format, and mip count, and the shader indexes a slice. RTR cites arrays as up to 5x faster than binding each subtexture separately, and sokol models the same idea with `.num_slices` on the image and a slice range on the view.

For content that will not fit, stream it. Virtual texturing divides a huge virtual image into tiles, commonly around 64 kB, and keeps only resident tiles in physical memory. RTR's example is a 128k × 128k virtual texture that would need 64 GB if fully resident. A feedback pass records which tiles were sampled, and a page table or indirection texture translates virtual coordinates to physical ones.

sokol does not expose sparse residency in its API notes, so streaming means your own tile cache: a fixed array image plus transient writes for tiles that became resident this frame.

| Symptom | Likely cause | Fix |
| --- | --- | --- |
| Uploads shift rows or read past the buffer | row pitch ignored | size with `sg_query_row_pitch` |
| Distant textures shimmer and crawl | no mips, or nearest minification | full chain, trilinear |
| VRAM exhausted by albedo | uncompressed RGBA8 | BC7 or ASTC, mips generated once |
| Normal maps look faceted | RGB compression of xyz | BC5 plus z reconstruction |
| Texture bindings dominate the frame | one texture per draw | array or atlas, fewer bindings |

## How the three sources fit

RTR gives you the accounting. Chapter 6 covers mipmapping, compression, atlases, and arrays; Chapter 16 covers vertex and index compression; Chapter 23 covers buses and caches. Its consistent message is that memory and bandwidth are the same problem viewed twice.

LearnOpenGL gives you the GL calls: `glTexImage2D` with an internal format, `glGenerateMipmap`, filter and wrap parameters, and the warning that a mipmap filter on magnification is an error.

sokol separates storage from interpretation and makes the layout explicit. An image carries format, dimensions, slices, and mip count; a view selects a mip and slice range; a sampler carries filtering and wrap. The change from GL is that you cannot create an image and let the driver infer a mip chain, and you cannot query a global "max texture size" string. `sg_query_limits()` gives you `max_image_size_2d`, `max_image_size_array`, and `max_image_array_layers`; `sg_query_pixelformat()` tells you what the format supports.

## If you remember one thing

Compute the bytes before you author the content, then spend them on mips and compression first. A texture that fits and samples from a small working set beats a sharper one that thrashes memory every frame.
