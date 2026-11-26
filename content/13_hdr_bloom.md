---
title: HDR, Tone Mapping, and Bloom
part: The Frame
order: 13
summary: Render in float, expose like a camera, then bend the highlights through a curve and a bloom chain.
sources: RTR ch. 8, 12; LO HDR, Bloom; sokol RGBA16F passes, example 13
---

## The short version

An 8-bit buffer clips every value above one, so a bright window and a white wall become the same flat white. Render into a float target instead, scale by an exposure, and pass the result through a curve that trades highlight detail for contrast. Bloom then spreads the brightest pixels into their neighbors, which is how a monitor imitates glare it cannot produce.

## Eight bits is the problem

A normalized framebuffer clamps on write. If three lights sum to 4.0 at a pixel, the stored value is 1.0, and every such pixel is identical. You lose the shape of the highlight, the color of the light, and any chance of recovering it later.

The fix is a floating-point color target. `RGBA16F` stores values well outside `[0,1]` with a 10-bit mantissa, roughly three decimal digits, plenty for display. `RGBA32F` doubles the bandwidth for precision you will not see after tone mapping.

Bandwidth is the real bill. A 4K `RGBA16F` target is 3840 × 2160 × 8 bytes, about 63 MB. Writing it, reading it for bloom, and reading it again for tone mapping is several hundred MB of traffic per frame. That is why bloom runs on downsized copies.

::: theory Real-Time Rendering
Real-Time Rendering separates scene-referred radiance from display-referred values. Tone mapping is the transform between them, and its goal is image reproduction: produce the same perceptual impression as the scene, not preserve the numbers. Physical operations are only valid on the scene-referred side.
:::

## Exposure is a camera setting, not a light

Exposure is a linear scale applied before the tone curve. Doubling it is one stop. It is not a brightness slider: the curve is nonlinear, so scaling after it gives a different result.

Manual exposure is normal: a value per environment or time of day. Automatic exposure estimates scene luminance and adapts toward it. The estimate is usually a log-average or a histogram median, computed from the previous frame to avoid a readback stall. A histogram is preferred because one bright specular pixel should not darken the whole image.

The reference point is 18% gray. A photographic exposure is set so a mid-gray card maps to roughly 0.1 in display-referred units, and most filmic curves assume that; with an arbitrary exposure the contrast you get is accidental.

{{figure:lo/hdr-exposure.png|One HDR frame at three exposures. Detail moves between the highlights and the shadows as the exposure changes; a single LDR capture would have clipped one end or the other.|Image: [Joey de Vries](https://learnopengl.com/Advanced-Lighting/HDR), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

## The curve decides what highlights become

Tone mapping operators all compress the top end and leave the bottom mostly alone, but they differ in shape and color behavior.

Reinhard is the one-liner: `x / (1 + x)`. It maps 1.0 to 0.5, never clips, and compresses everything smoothly, so bright values keep separating slowly and the image looks flat. It also desaturates darker values, a known weakness.

The exponential variant, `1 - exp(-x * exposure)`, has a similar feel with an explicit exposure control and a harder approach to white.

Filmic curves, including Duiker's and Hable's Uncharted 2 curve, add a toe and a shoulder around a linear mid-section. Blacks compress slightly, highlights roll off, and midtones gain contrast. That contrast counteracts the flattening of a bright scene on a dim display.

ACES is a system, not a single curve: a reference rendering transform plus an output transform per display. Games use fitted approximations because the full transform is expensive. It gives a film-like shoulder and keeps hue shifts smaller than per-channel Reinhard.

::: practice LearnOpenGL
LearnOpenGL renders the scene into an `RGBA16F` framebuffer, then draws a fullscreen quad that samples it. It shows Reinhard as `hdrColor / (hdrColor + 1.0)` and an exposure version as `1.0 - exp(-hdrColor * exposure)`, followed by `pow(mapped, 1/2.2)`. It also points out that tone mapping at the end of the lighting shader works, but float intermediates are needed once bloom or other passes enter.
:::

Applying the curve per channel is cheap and keeps output in gamut, but it shifts hue: a very bright orange goes yellow, then white. Applying it to luminance preserves hue and saturation but can push channels out of gamut, so you clamp or desaturate afterward. Pick one and be consistent; the difference shows on sunsets and fire.

## Grading is a separate step

Color grading is creative, not physical. A 3D lookup table maps input RGB to output RGB, and a 16×16×16 or 32×32×32 table is enough for smooth transforms. You author it by editing an identity ramp in an image editor and loading the result as a volume texture.

Grade before tone mapping, on scene-referred values, if you want the curve to react to the graded image. That requires remapping the HDR range into `[0,1]` before the LUT lookup, often with a log or square-root curve. Grade after tone mapping if you want direct control over the final pixels. Real-Time Rendering notes the scene-referred approach gives higher fidelity, and that the tone curve can be baked into the LUT to save a pass.

## Bloom is a blurred copy of the highlights

Bloom imitates light scattering in the lens and the eye; it is not the same thing as HDR. The recipe:

1. Bright pass. Keep pixels above a threshold, scaled by a soft knee so the transition is not a hard edge.
2. Downsample. Halve the resolution a few times. This is both cheaper and a wider blur.
3. Blur. A separable Gaussian per level, or a small tent filter during upsample.
4. Add. Composite the blurred levels back onto the HDR image, then tone map.

A single full-resolution blur gives a uniform halo and costs a lot. A mip chain gives a wider falloff, because each level blurs a larger area, and the sum looks like real glare. The standard is five or six levels, blurred and added into the next coarser one on the way up.

{{figure:lo/bloom-steps.png|The bloom pipeline: extract the bright regions, blur them at several scales, then add the result back before tone mapping.|Image: [Joey de Vries](https://learnopengl.com/Advanced-Lighting/Bloom), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

```text
bright = max(color - threshold, 0) with soft knee
bloom  = sum of blurred mips, weighted
final  = tonemap(color + bloom * intensity)
```

The threshold belongs in HDR space, above 1.0, so only actual highlights bloom. In an LDR pipeline you have to set it below 1.0, and then white walls and snow glow too.

::: warn Watch the order
Bloom must be added to the scene-referred image before tone mapping, then the sum is tone mapped once. Tone mapping first and blooming the display-referred result gives a hazy image with clipped highlights and a halo around everything white. Tone mapping twice is worse.
:::

Two artifacts are common. Fireflies: a subpixel light source flickers because it lands on different texels each frame, so clamp very bright pixels or average a 2×2 block before the bright pass. Flicker on camera cuts: the exposure and bloom adapt over time, so snap them on a cut rather than easing from the previous shot.

Cost is bandwidth, not arithmetic. At 1440p a five-level bloom chain is typically a few tenths of a millisecond to a couple of milliseconds depending on format and width. Half-resolution starts and a small kernel are the usual budget choices.

## How the three sources fit

Real-Time Rendering supplies the framing: scene-referred versus display-referred, exposure as a scale before the curve, why a sigmoid, why local tone mapping is rare, and how bloom is a bright-pass filter plus blur plus composite. LearnOpenGL supplies the concrete GL: an `RGBA16F` FBO, a fullscreen quad, Reinhard and exposure formulas, gamma at the end, and a bloom pass that writes a second bright color buffer through MRT before a two-pass Gaussian blur with ping-pong FBOs. sokol supplies the pass and resource plumbing.

Example 13 is the whole chain. Color targets are `sg_image` objects created with `.usage.color_attachment`, sampled through separate views, and bound with samplers. Each bloom level is its own pass with its own attachment view.

::: sokol Float targets and the swapchain
A float target needs `.pixel_format = SG_PIXELFORMAT_RGBA16F` and `.usage.color_attachment = true`; its sampled view is a different `sg_view`, because an attachment view cannot be bound as a texture. There is no `glEnable(GL_FRAMEBUFFER_SRGB)`: request an sRGB swapchain with `.srgb = true` in `sapp_desc`, or apply the encode in the shader and keep the swapchain linear.
:::

That choice bites when porting. If the swapchain is sRGB, the hardware encodes on write, so the tone-mapping shader outputs linear values. If it is not, the shader must do the `pow(1/2.2)` itself. Doing both washes the image out.

## If you remember one thing

Store light in float, expose it linearly, and compress it once with a curve that has a shoulder. Bloom is just the part of the image above the threshold, blurred and added back before that curve.
