---
title: Normals, Bump, and Parallax
part: Shading
order: 9
summary: Tangent space, normal map encoding, and the cost ladder from offset to ray-marched parallax.
sources: RTR ch. 6; LO Normal Mapping, Parallax Mapping; sokol example 12
---

## The short version

A normal map replaces the interpolated normal with a per-texel direction, so flat geometry shades like detailed geometry. It stores that direction in tangent space, which is why you need tangents and a TBN matrix. Parallax mapping shifts the lookup instead, and parallax occlusion mapping ray-marches a heightfield to get real occlusion at the cost of many dependent fetches.

## Tangent space is the frame the map was painted in

A normal map is a color image where RGB encodes a unit vector. The encoding maps `[-1, 1]` to `[0, 1]`, so a flat surface is `(0.5, 0.5, 1.0)`, the light blue you see in every normal map's flat regions. The shader decodes with `normalize(sample * 2.0 - 1.0)`.

Storing the direction in world space would tie the texture to one orientation. Instead, the map is authored in tangent space: `z` along the normal, `x` and `y` along `u` and `v`. The same map then works on any surface with a sensible UV layout, and `z` is almost always positive, which enables two-channel compression.

You need three vectors: normal `N`, tangent `T` along `+u`, bitangent `B` along `+v`. Per vertex, `T` comes from the triangle's positions and UVs, and `B` is `cross(N, T)` scaled by a handedness sign. LearnOpenGL solves the two edge equations

```text
E1 = ΔU1 * T + ΔV1 * B
E2 = ΔU2 * T + ΔV2 * B
```

and stores `w = ±1` so mirrored UV islands flip the bitangent. Skip the sign and half a mirrored model is lit inside out.

{{figure:lo/normal-tbn.png|Tangent space places `T` along +u, `B` along +v, and `N` along the surface normal. The blue normal map stores a direction in that frame, so the same texture works on any surface with a compatible UV layout.|Image: [Joey de Vries](https://learnopengl.com/Advanced-Lighting/Normal-Mapping), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

## Applying the map without breaking the frame

You can transform the sampled normal into world space, or transform the light and view vectors into tangent space. LearnOpenGL takes the second route: its vertex shader builds `mat3 TBN = transpose(mat3(T, B, N))` and outputs tangent-space light position, view position, and fragment position. The transpose is the inverse for an orthonormal basis, and doing it per vertex keeps the fragment shader cheap.

Either way, orthonormalize the basis first. Interpolated tangents and normals drift apart: Gram-Schmidt the tangent against the normal, rebuild the bitangent, normalize all three. Interpolation also shortens vectors, so normalize the sampled normal.

Normal map strength is a scale on the `x` and `y` components before the final normalize:

```text
vec3 n = tex.rgb * 2.0 - 1.0;
n.xy *= strength;
n = normalize(n);
```

Scaling only `xy` tilts the normal without changing its `z` sign, so the surface keeps facing outward. Strength 1 is the authored map, 0.5 flattens it, and above 1 exaggerates until the vector points into the surface.

::: theory Real-Time Rendering
Section 6.7 classifies bump mapping into height-field methods (Blinn's original offset of the shading normal), normal mapping (the same result stored directly), and parallax methods that move the lookup. It also notes a filtering problem specific to normals: averaging normals and then shading is correct for an unclamped dot product, but the clamp in `max(N·L, 0)` makes it approximate, and specular highlights can sparkle under minification.
:::

## When there are no tangents

Not every mesh has tangents, and decals, terrain, and procedural geometry make a tangent attribute expensive. The fallback derives a tangent frame in the fragment shader from screen-space derivatives.

```text
dpdx = dFdx(worldPos);  dpdy = dFdy(worldPos);
duvdx = dFdx(uv);       duvdy = dFdy(uv);
```

Solve the same 2x2 system, then orthogonalize. The result follows the UV mapping exactly, distortion included, for four derivatives and a few multiplies. Derivatives are constant within a 2x2 pixel quad, so the frame shows as blockiness under heavy magnification. Use it when the alternative is no normal map at all.

Object-space normal maps need no tangents but cannot be reused across differently oriented copies of a mesh. Real-Time Rendering mentions them mainly to explain why tangent space won.

::: practice LearnOpenGL
The normal mapping page computes per-vertex tangents and bitangents from triangle edges, packs `tangent.w` as handedness, and builds the TBN transpose in the vertex shader. Its fragment shader decodes with `normalize(normal * 2.0 - 1.0)` and lights in tangent space. It does not orthonormalize the basis, which is fine for a demo plane and not for a skinned character.
:::

## Parallax: from an offset to a ray march

Normal mapping changes shading but not position: the bumps never shift as you move, never occlude each other, never self-shadow. Parallax mapping attacks the first problem by shifting the UVs used for all later samples.

Sample the height at the current UV, then offset along the view direction. In tangent space, with the view vector `V` and a height scale:

```text
p_adj = p + (V.xy / V.z) * (h * scale)
```

The division by `V.z` makes the offset grow at grazing angles, and it is what breaks: as `V.z` approaches zero, one texel of height becomes a jump into unrelated texture. Offset limiting removes the division with `p + V.xy * h * scale`, cheaper and stable but weaker at shallow angles.

LearnOpenGL implements the divided form with a `height_scale` uniform, samples a depth map, and subtracts from the UV. It discards fragments whose shifted UV leaves `[0, 1]`, cleaning up the stretched border.

Steep parallax and POM replace the single guess with a march: step along the view ray in tangent space, sample height, and stop when the ray goes below the surface. Steep parallax uses fixed layers and takes the first crossing. POM adds a refinement between the last two samples, a binary search or one secant step, then shades at the refined UV. The result is real self-occlusion: bricks hide the mortar behind them.

Self-shadowing reuses the march: from the intersection, step toward the light and compare heights, shadowing the point if anything is higher. That is a second loop, so it is usually a quality option.

| Technique | Fetches per fragment | What it buys |
| --- | --- | --- |
| Normal map | 1 | shading detail only |
| Offset-limited parallax | 2 | small shift, stable |
| Parallax with divide | 2 | stronger shift, edge artifacts |
| Steep parallax | 8-32 | layered occlusion, banding |
| POM plus refine | 16-64 | smooth occlusion, correct silhouettes |
| POM plus self-shadow | 2x the above | contact shadows in the heightfield |

The cost is not just fetches. Each step depends on the previous one, so the texture unit cannot overlap them the way it overlaps independent samples. Real-Time Rendering notes that brute-force regular sampling often performs well in practice.

The illusion still breaks at silhouettes, because the mesh is still flat; no fragment shader can make the outline bumpy. If silhouettes matter, use displacement or a shell mesh. That is a geometry decision.

::: sokol Tangents are just another attribute
Example 12 (normal mapping) puts `float4 tangent` in the vertex layout beside position, normal, and UV. In sokol the attribute location comes from the generated `ATTR_..._tangent` constant and the format is `SG_VERTEXFORMAT_FLOAT4`; there is no `glVertexAttribPointer` to configure, only `.layout.attrs[]` in the pipeline. The handedness sign rides in `w`, and the shader reads it as `a_tangent.w`.
:::

## How the three sources fit

Real-Time Rendering gives the taxonomy and the math: tangent-space encoding, the height-field derivation, offset limiting, ray-marched relief, and the silhouette limit. LearnOpenGL gives the implementation: per-vertex TBN from UV derivatives, the transpose trick, `height_scale`, the depth-map inversion, and the UV-border discard. Sokol gives the plumbing: tangents are a vertex attribute with a generated location and a `float4` format, because handedness needs a fourth component.

The gap worth noticing is scope. LearnOpenGL stops at basic parallax with offset limiting mentioned as a variant, while Real-Time Rendering carries the idea through steep parallax, POM, self-shadowing, and cone-step acceleration. That is the right split: implement the cheap version first, then add layers only where the art direction needs them.

## If you remember one thing

A normal map is a direction in the surface's own frame, so it is only as good as your tangent basis. Parallax mapping buys depth by moving the lookup, and every step up that ladder trades dependent texture fetches for occlusion you cannot get from a normal alone.
