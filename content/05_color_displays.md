---
title: Color, Light, and Displays
part: Foundations
order: 5
summary: Keep lighting in linear light, encode only at the end, and know what sRGB, HDR, and premultiplied alpha actually mean.
sources: RTR ch. 5, 8; LO Colors, Gamma Correction, Textures; sokol_app.h, sokol_gfx.h
---

## The short version

Light adds linearly; displays do not. Your shader should compute in linear radiance and encode to sRGB only when writing the final image. Mixing the two spaces produces the classic too-bright, muddy, or banded render. sRGB is a specific piecewise curve, not exactly gamma 2.2, and the difference matters at the dark end.

## Light is measured in watts, not in bytes

Real-Time Rendering's Chapter 8 separates the quantities. Radiant flux is power, measured in watts. Irradiance is power arriving per unit area, watts per square meter. Radiance is power per unit area per unit direction, watts per square meter per steradian. Radiance is what a camera or an eye measures along a ray, and it is the quantity a shading equation computes.

Radiance has a useful property: ignoring fog, it does not fall off with distance. A distant surface covers fewer pixels, but each pixel's radiance is unchanged. Irradiance does fall off, which is why a point light is divided by distance squared.

Luminance is the photometric cousin of radiance, weighted by the eye and measured in candelas per square meter, or nits. A typical HDR television peaks between 500 and 1000 nits; a clear sky is far brighter. Those numbers only make sense because the units are linear.

Color temperature describes the spectral balance of white light. D65, the sRGB white point, is roughly 6500 K and reads as neutral daylight. Lower values read warm, higher values cool. You rarely need the spectrum, but "white" is a choice.

::: theory Real-Time Rendering
Chapter 8 defines radiant flux, irradiance, radiant intensity, and radiance, then notes that radiance is what sensors measure and what shading evaluates. It also states the limitation plainly: RGB triples are perceptual, not physical, so RGB rendering is an approximation that works well when spectra are smooth.
:::

## Two curves that are not the same

A display takes a digital value and emits radiance through a transfer function. For years that function was modeled as a power law: output proportional to input raised to about 2.2. To cancel it, you raise the linear value to 1/2.2 before storing. That is gamma correction in the narrow sense.

sRGB is a standard with a piecewise curve. Encoding a linear value x gives:

```text
if x <= 0.0031308: y = 12.92 * x
else:              y = 1.055 * x^(1/2.4) - 0.055
```

Decoding reverses it, with the break at 0.04045. The linear segment near black keeps the curve invertible in fixed-point hardware. Above the break, it is close to a 2.2 power but not identical. Using `pow(x, 1.0/2.2)` is a fine approximation for a sketch and a bad habit for a color pipeline, especially in shadows.

| | Gamma 2.2 | sRGB |
|---|---|---|
| Shape | Pure power | Linear toe plus power segment |
| Encode | `x^(1/2.2)` | `1.055*x^(1/2.4) - 0.055` above 0.0031308 |
| Dark end | Power all the way | Multiply by 12.92 |
| Use | Quick approximation | Actual display standard |

Use sRGB when the hardware offers it, and the exact piecewise formula when you must do it by hand.

{{figure:lo/gamma-curves.png|The display applies a gamma of about 2.2; encoding with roughly 1/2.2 cancels it. sRGB's piecewise curve replaces the pure power law near black.|Image: [Joey de Vries](https://learnopengl.com/Advanced-Lighting/Gamma-Correction), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

## Why shading in sRGB is wrong

If you treat an sRGB value as linear, you are shading with a compressed signal. A stored 0.5 is about 0.218 in linear light, so a light set to half intensity emits less than a quarter. Doubling it in linear space does not double it on screen; LearnOpenGL's Gamma Correction page works through this example.

The errors compound. Adding two lights in encoded space differs from adding their radiances. Multisample coverage blends encoded values, so antialiased edges darken. Distance attenuation stops matching physical falloff, which is why the inverse-square curve looked too harsh before gamma correction and looks right after it.

LearnOpenGL offers two fixes: enable `GL_FRAMEBUFFER_SRGB` and let the hardware encode on write, or apply `pow(color, vec3(1.0/2.2))` at the end of every fragment shader. The first is preferable because it is one state change and it also handles blending correctly. The second is easy to apply twice or in the wrong place.

::: practice LearnOpenGL
LearnOpenGL's Gamma Correction page introduces `glEnable(GL_FRAMEBUFFER_SRGB)`, the manual `pow` fallback, and the `GL_SRGB` / `GL_SRGB_ALPHA` texture formats that decode on sample. It warns that only albedo and color textures are sRGB; normal, roughness, and specular maps stay linear. Its Textures page shows the upload path where that internal format is chosen.
:::

## Eight bits band, so HDR keeps floats

Eight bits per channel gives 256 steps. If those steps are evenly spaced in linear light, the dark end gets too few steps and smooth gradients band. sRGB's curve is roughly perceptually uniform, so the same 256 codes are distributed where the eye can see differences. That is the real reason display encoding exists: it is compression tuned to vision.

Banding still appears in large smooth gradients, especially after tone mapping or in fog. Dithering, tiny noise added before quantization, breaks bands into imperceptible grain and is cheaper than 10-bit targets.

HDR rendering keeps values above 1 in a floating-point target, usually RGBA16F, and defers the display mapping. A bright highlight can be 20.0; a tone mapping operator compresses the range into what the display can show. HDR10 encodes 10-bit values with the PQ curve and a nominal peak of 10,000 nits, though consumer displays are far below that and tone map internally. Example 13 is the place to see the full chain: float targets, exposure, tone mapping, and bloom.

## Alpha is a color, so premultiply it

Straight alpha stores `(r, g, b, a)` and expects you to multiply by a before compositing. Premultiplied alpha stores `(r*a, g*a, b*a, a)`. The over operator becomes:

```text
out = src_premultiplied + (1 - src_alpha) * dst
```

That saves a multiply and, more importantly, makes filtering correct. Interpolating straight RGBA between a transparent pixel and an opaque one pulls in whatever color the transparent pixel happens to store, which is how black fringes appear around sprites. Premultiplied data interpolates to a plausible color because the transparent pixel contributes zero.

Real-Time Rendering recommends premultiplied alpha whenever filtering or blending is involved. PNG stores unassociated alpha, OpenEXR stores associated alpha, and TIFF can store either. If your source is PNG, premultiply after decode, or accept the fringes.

## Sokol: request sRGB, tag textures, or linearize

sokol_app can request an sRGB swapchain with `.srgb = true` in `sapp_desc`. When the backend provides an sRGB format, the hardware encodes linear shader output on write, and blending happens in linear space. That is `GL_FRAMEBUFFER_SRGB` as a setup flag instead of per-frame global state.

For textures and offscreen images, the format carries the meaning. `SG_PIXELFORMAT_SRGB8A8` marks a texture or target as sRGB; sampling decodes automatically and writing encodes. A pipeline's color target format must match the pass attachment. Rendering to an sRGB view and then sampling it gives one decode, not two.

If the swapchain is not sRGB, encode yourself. The common approximation is `pow(color.rgb, vec3(1.0/2.2))` at the end of the final fragment shader. For untagged textures, linearize on sample with `pow(tex.rgb, vec3(2.2))`. Do one or the other, never both.

::: sokol sokol_app.h, sokol_gfx.h
`sapp_desc.srgb` requests an sRGB framebuffer; `sg_swapchain.color_format` tells you what you actually got. Use `SG_PIXELFORMAT_SRGB8A8` for color textures and color attachments that hold sRGB data. The pipeline's `.colors[0].pixel_format` must match the attachment, and a mismatch is a validation error rather than a silent conversion.
:::

::: warn Double encoding
The most common color bug is decoding twice or encoding twice. If a texture is tagged sRGB and you also call `pow(tex.rgb, 2.2)`, the image gets too dark. If the swapchain is sRGB and you also apply the 1/2.2 power, it gets too bright. Tag once, encode once, at the end.
:::

Example 13 renders into RGBA16F images, applies exposure and tone mapping, and writes the result to the swapchain. Whether the final encode is hardware or shader-side depends on the swapchain format, which is exactly the decision this chapter is about.

## How the three sources fit

Real-Time Rendering supplies the physical quantities and the display-encoding model: radiance versus irradiance, why radiance is the shading target, and why nonlinear encoding is a perceptual compression applied at the end.

LearnOpenGL supplies the OpenGL mechanics: `GL_FRAMEBUFFER_SRGB`, the `pow` fallback, sRGB texture formats, and the warning to tag only color textures. It also shows the visual difference on the same scene.

sokol supplies the setup flags and formats. `.srgb` is a window request rather than a global enable, `SG_PIXELFORMAT_SRGB8A8` is a format rather than a texture parameter, and the pipeline must agree with the attachment. The concepts are identical; the ownership moved from global state to objects.

## If you remember one thing

Compute light in linear space, encode to sRGB once at the display boundary, and never trust an 8-bit value to behave like a physical quantity.
