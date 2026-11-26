---
title: Shadows
part: Shading
order: 10
summary: Shadow maps are depth from the light, plus bias, filtering, and cascades to make them usable.
sources: RTR ch. 7; LO Shadow Mapping, Point Shadows; sokol example 11
---

## The short version

A shadow map is a depth buffer rendered from the light's point of view. For every visible fragment you ask whether the light saw something closer.

## A shadow map is depth from the light

Render the scene twice. The first pass uses a camera at the light and writes only depth. The second uses the real camera, projects each fragment into the light's space, and compares depths. If the fragment is farther than the stored value, something occluded it.

Real-Time Rendering credits Williams 1978: whatever the light sees is lit, everything else is in shadow. The first pass needs no lighting, texturing, or color writes. The second needs the light-space transform, called `T` in the book and `lightSpaceMatrix` in LearnOpenGL.

```text
lightSpaceMatrix = lightProjection * lightView
shadowCoord      = lightSpaceMatrix * worldPos
shadowCoord.xyz /= shadowCoord.w
```

A directional light uses an orthographic projection sized to the scene. A spotlight uses a perspective projection matching its cone; a point light needs six views or a cube map.

{{figure:shadow-map.svg|The depth pass records what the light can see. The camera pass projects each fragment back into light space; a fragment deeper than the stored depth is behind an occluder, so it is shadowed.|Original diagram, after RTR section 7.4 and LearnOpenGL Shadow Mapping.}}

LearnOpenGL builds the directional case with `glm::ortho(-10, 10, -10, 10, near, far)` and `glm::lookAt(lightPos, target, up)`, renders a depth-only framebuffer at 1024x1024, and changes the viewport. Forget the viewport and shadows are subtly wrong.

## Bias is the price of point sampling

The stored depth is one sample per texel but represents an area, the receiver is sampled at a different position, and precision differs between passes. All three make a surface compare as farther than itself, so it shadows itself in stripes: shadow acne.

The fix is a bias subtracted from the receiver's depth. A constant bias fails at grazing angles, where the depth error grows, so slope-scaled bias grows with the tangent of the surface-light angle. Real-Time Rendering notes that a surface facing the light gets no slope-scaled bias at all, so a small constant bias is still needed.

```text
bias  = max(maxBias * (1 - N·L), minBias)
shadow = (receiverDepth - bias > closestDepth) ? 0 : 1
```

Too much bias causes peter-panning: contact shadows vanish and the object floats. Alternatives are normal-offset bias, which moves the receiver along its normal with the light angle, and rendering back faces so the stored depth is the far side. Back faces work for closed meshes, not thin or two-sided geometry.

::: theory Real-Time Rendering
Section 7.4 lists the two aliasing sources: perspective aliasing, where one shadow texel covers many screen pixels in the foreground, and projective aliasing, where a surface nearly edge-on to the light stretches each texel. Bias trades acne against peter-panning; it does not fix either alias. Filtering and resolution changes address those.
:::

## PCF filters the test, not the depth

A single comparison gives a hard edge. Percentage-closer filtering averages several comparisons around the sample, producing a penumbra. The name is literal: the percentage of nearby samples that pass.

```text
float shadow = 0.0;
for (int x = -1; x <= 1; ++x)
  for (int y = -1; y <= 1; ++y)
    shadow += (compare(uv + vec2(x,y) * texelSize) ? 1.0 : 0.0);
shadow /= 9.0;
```

A 3x3 kernel costs nine taps. Wider kernels soften more but band, so rotate the kernel per pixel or use a Poisson disk. Comparison samplers do a 2x2 bilinear comparison in one instruction, cheaper and smoother than four manual taps.

PCF is not physical: penumbra width is constant, so a box on the floor has the same soft edge as one on a table. Percentage-closer soft shadows estimate blocker distance and shrink the kernel near contact, at the cost of a search pass.

## Spend resolution where the eye is

Shadow quality is a ratio: texel world size is the light's covered area divided by map resolution. A 2048x2048 map over 10 meters gives about 5 mm per texel; over 100 meters it gives 5 cm and the edge looks chunky. Raising resolution forever costs memory and depth-pass time.

Cascaded shadow maps slice the view frustum along the view direction and give each slice a tight light frustum at the same resolution. The near slice covers a small area at high density; the far slice covers a large area at low density, matching how perspective compresses distant detail. Real-Time Rendering describes logarithmic partitioning, where each slice has the same far-to-near ratio:

```text
r = (far / near)^(1 / numCascades)
```

CSM's other half is stability. If the light frustum follows the camera, edges shimmer as texels slide across the world. Snap it to whole texel increments in light space, and blend adjacent cascades over a band.

::: practice LearnOpenGL
The shadow mapping page does both passes explicitly: bind the depth framebuffer, clear depth, render with a `simpleDepthShader` that only multiplies by `lightSpaceMatrix`, then bind the default framebuffer and render with the test. Its fragment shader compares `currentDepth` against `texture(depthMap, projCoords.xy).r`, applies a bias scaled by `1 - dot(normal, lightDir)`, and returns 0 or 1. The point-shadows page repeats it with a cube map and a geometry shader that writes `gl_Layer` for all six faces at once.
:::

## Point lights, contact, and the choices left

A point light shadow is six 90-degree perspective views. LearnOpenGL renders all six cube faces in one pass with a geometry shader, which is one draw and six depth images of bandwidth. The problems are face seams, and cube maps usually want nearest filtering, so PCF needs manual taps. Real-Time Rendering describes packing the faces into an atlas.

Contact shadows patch the place shadow maps fail worst: the dark line where an object meets the floor. March a short ray in the depth buffer toward the light and test for occlusion.

Only casters need to be in the light frustum; only camera-visible receivers bound how tight it can be. Tight near and far planes improve depth precision as much as any bias tweak. Static lights can render once and reuse the map; only moving casters need a refresh.

| Artifact | Cause | Fix |
| --- | --- | --- |
| Acne, stripes | depth precision and area sampling | slope-scaled bias, normal offset |
| Peter-panning | bias too large | smaller bias, normal offset |
| Blocky edges | low texel density | higher resolution, CSM, PCF |
| Shimmering edges | frustum moves with camera | texel snapping, stable splits |
| Cascade seam | abrupt split or resolution change | blend band between cascades |
| Cube seam | face edges and filtering | clamp wrap, atlas with padding |
| Missing thin shadows | back-face or culling choice | render both faces, or front faces |
| Light leak | bias pushes past a thin occluder | reduce bias, use back faces |

::: sokol A shadow pass is just a pass with one attachment
Example 11 (shadow mapping) creates a depth image, makes one view as the pass's depth-stencil attachment and another as a sampled texture, then runs a pipeline with no color attachments and `.depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true }`. `sg_apply_viewport(0, 0, shadowSize, shadowSize, true)` sets the map resolution before the pass's draw. For the lookup, create an `sg_sampler` with `.compare = SG_COMPAREFUNC_LESS_EQUAL` and declare the texture as a shadow sampler, `sampler2DShadow`, sampled with `vec3(uv, referenceDepth)`; the comparison happens in the sampler, so the shader receives filtered visibility instead of raw depth.
:::

## How the three sources fit

Real-Time Rendering supplies the model and failure analysis: the two-pass definition, perspective and projective aliasing, slope-scaled and normal-offset bias, PCF as an area approximation, cascade partitioning, and the artifacts. LearnOpenGL supplies the recipe: a depth-only framebuffer, `lightSpaceMatrix`, the shader comparison, the bias formula, and the cube-map variant. Sokol supplies the object model: a pass with a depth attachment view, a pipeline with baked depth state, an explicit viewport, and a sampler whose compare mode replaces the manual test.

The last difference is the one to internalize. LearnOpenGL compares depths in shader code; sokol hands the comparison to the texture unit, which bilinearly filters the result for free. The rest is identical, down to the bias.

## If you remember one thing

A shadow map answers "did the light see this point?" with one depth sample per texel, and every artifact comes from treating that sample as if it covered no area. Bias, PCF, and cascades are three ways of paying for that lie.
