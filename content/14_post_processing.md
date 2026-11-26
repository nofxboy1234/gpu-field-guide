---
title: Post-Processing
part: The Frame
order: 14
summary: Everything after the scene is one fullscreen pass after another; order, resolution, and precision decide the look.
sources: RTR ch. 12; LO Framebuffers, Bloom; sokol attachment views, example 08
---

## The short version

Post-processing is the pattern of rendering the scene to a texture, then drawing a screen-filling primitive that samples it. Once you have that, every lens effect, blur, and color operation is the same pass with a different shader. The craft is in the order, the resolution, and the precision, not in the geometry.

## The pattern is always the same

Render the scene into an offscreen color target. Then start a new pass that writes to the swapchain, bind the scene texture, draw a screen-filling primitive, and sample it. The pixel shader runs once per output pixel, which is exactly what an image filter needs.

Real-Time Rendering describes this as the core of image processing on the GPU, and notes that a frame can contain dozens of such passes. Each pass reads one or more textures and writes one target. Depth is usually not needed, so the pass has no depth attachment and no depth test.

Two details keep it clean. First, clamp the sampler at the edges, or the blur kernel reads garbage outside the image. Second, be explicit about color space: effects that model light belong in linear, encoding belongs at the very end.

## A triangle beats a quad

A fullscreen quad is two triangles with a diagonal seam. The seam is usually invisible, but it can show up in shaders that use screen-space derivatives near the diagonal. A single oversized triangle avoids it entirely.

Put the vertices at `(-1,-1)`, `(3,-1)`, and `(-1,3)` in clip space. The triangle covers the screen and extends beyond it; the rasterizer clips the excess. Texture coordinates run from 0 to 2, and the parts outside `[0,1]` are clipped away. No vertex buffer is needed if the shader derives the position from the vertex index.

Real-Time Rendering cites a roughly 10% speedup for a single triangle over a quad on AMD GCN, attributed to better cache coherence. The exact number is hardware-specific, but the shape is right: one primitive, no diagonal, better cache behavior.

::: theory Real-Time Rendering
The book treats these passes as reconstructions from one view, not simulations. A single frame lacks the samples a real lens would collect, so depth of field and motion blur are inferred from depth and motion vectors. That is why they break at silhouettes and disocclusions.
:::

## Separable filters and half resolution pay off

A blur needs two passes. A horizontal pass reads the source and writes a temporary, then a vertical pass reads the temporary and writes the destination. You cannot read and write the same texture in one pass, so you alternate between two targets. That is ping-pong.

Separable filtering changes the cost from `d²` samples to `2d`. A 9×9 Gaussian is 81 samples as a 2D kernel and 18 as two 1D passes. Real-Time Rendering gives the general rule and notes that a wider kernel benefits even more.

Half resolution is the other big lever. Blurring a quarter of the pixels and upscaling with bilinear filtering is four times cheaper and effectively widens the kernel. For bloom, depth of field, and SSAO this is standard, because those effects are low frequency. For a sharp effect like chromatic aberration or grain, stay at full resolution.

Downsampling also filters. If you halve with a box filter, you are already averaging 2×2, which removes some high frequencies before the blur. Skipping that step and point-sampling every other texel produces flicker on thin bright features.

## Order the effects by what they need

Depth of field needs the circle of confusion: a signed radius computed from the distance between the pixel's depth and the focus distance. Positive means far field, negative means near field. Gather the neighborhood with a disk or hexagonal kernel, scaled by that radius. Near-field content needs its own layer, or foreground objects will be blurry with razor-sharp silhouettes, because the pixels just behind them are in focus.

Motion blur needs a velocity per pixel. Reproject the pixel's world position through the previous and current view-projection matrices, subtract the two screen positions, and blur along that vector for a shutter fraction of the frame. Camera-only blur is much cheaper and covers most of the effect. Per-object blur needs a velocity buffer and careful handling of disocclusion.

Lens flare is a bright-pass plus a radial blur, or a set of screen-space sprites reflected through the screen center. Vignette is a radial multiply. Chromatic aberration offsets the red and blue channels slightly along the radial direction. Film grain adds animated noise, ideally stronger in the midtones than in pure black or white.

```text
scene (HDR, depth)
  -> depth of field
  -> motion blur
  -> bloom
  -> tone map
  -> grade (LUT)
  -> flare, vignette, chromatic aberration, grain
  -> dither
  -> UI
```

The order is not arbitrary. Depth-dependent effects come first, while depth is still available and the image is still linear. Bloom must come before tone mapping, because it adds light. Grading comes after tone mapping if it is display-referred, before if it is scene-referred. Lens artifacts come after, because they are properties of the camera and the display, not of the scene.

::: practice LearnOpenGL
LearnOpenGL's framebuffer chapter is the minimal version: create an FBO, attach a color texture, render the scene into it, then bind framebuffer 0 and draw a fullscreen quad that samples the texture. The bloom chapter adds the blur structure: two ping-pong FBOs, a horizontal and a vertical Gaussian pass with five weights, and an additive composite.
:::

## Dither the bands, then draw the UI

An 8-bit gradient has 256 levels. A slow ramp across the screen shows those levels as bands, and tone mapping makes it worse by compressing the top end into fewer codes. Dithering adds a tiny noise signal before quantization so the bands break into a pattern the eye integrates away.

The amplitude is about one code value, half up and half down. Triangular noise is better than uniform because it avoids the flat noise floor. A blue-noise pattern is better than white noise because it is less visible at the same amplitude. Apply dither after tone mapping and grading, immediately before the value is quantized, and do not dither the UI.

UI compositing is a separate problem. Draw the UI after every scene effect, in display-referred space, at native resolution. If the UI is drawn into the HDR scene, tone mapping will change its colors, and bloom will make text glow. Render UI textures as sRGB and blend them with premultiplied alpha, or the edges will show dark fringes.

## How the three sources fit

Real-Time Rendering supplies the theory of image processing: the fullscreen pass, separable filters, downsampling, bilateral filtering, depth of field via gather, motion blur via reprojection, and lens effects as post-processes. LearnOpenGL supplies the GL scaffolding: an FBO with a texture attachment, `glBindFramebuffer(GL_FRAMEBUFFER, 0)` to return to the screen, a quad, and ping-pong FBOs for blur. sokol removes the default framebuffer object entirely.

In sokol there is nothing to bind at index zero. A pass renders either to the swapchain or to attachment views. The same image can back two views: one color attachment used for writing, one texture view used for reading later.

::: sokol Passes, views, and no default framebuffer
To render the scene offscreen, begin a pass with `.attachments.colors[0]` set to a color-attachment view. To composite, begin a pass with `.swapchain = sglue_swapchain()` and bind the scene's texture view plus a clamp sampler. `sg_begin_pass` resets viewport and scissor to the full framebuffer, so a half-resolution target needs no viewport call at all.
:::

Example 08 is the minimal framebuffer example and the template for everything else: an offscreen pass, a sampled view, and one fullscreen draw. Example 13 stacks several of these for bloom, and example 14 does the same for deferred lighting.

The GL habit that disappears is texture unit management. In sokol a binding is a view index and a sampler index declared by the shader, and bindings do not persist across pipeline switches. Two passes means two `sg_apply_bindings` calls, which is clearer than remembering which unit still holds what.

## If you remember one thing

A post-process is a shader that reads a texture and writes a pixel, with no geometry in between. Get the pass structure right once, and every effect after that is a few lines of math in the right color space.
