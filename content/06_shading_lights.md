---
title: Shading Models and Lights
part: Shading
order: 6
summary: Lambert, Blinn-Phong, and three light types, built once and looped over.
sources: RTR ch. 5, 9; LO Basic Lighting, Materials, Light Casters; sokol-shdc uniform blocks
---

## The short version

A shading model turns a surface normal, a light direction, and a view direction into a color. The classic real-time model is Lambert diffuse plus Blinn-Phong specular plus a constant ambient term. It is wrong in ways that matter, but cheap, and every later chapter assumes you can read it.

## Diffuse is a cosine, and the cosine is geometry

Light hitting a surface at an angle spreads over more area than light hitting it head on. The density of rays on the surface is proportional to the cosine of the angle between the surface normal `N` and the direction to the light `L`. For unit vectors that cosine is just `N·L`. Real-Time Rendering derives this from ray spacing in Section 5.2, and the important detail is that `L` points *toward* the light, not in the direction the light travels. That convention saves a negation in every shader you will write.

```text
diffuse = albedo * c_light * max(N·L, 0)
```

The clamp matters: a negative dot product means the light is behind the surface, and there is no negative light. Lambert published this in 1760.

`albedo` is the fraction of light the surface reflects. In a physically based shader it lives in [0, 1]; in Blinn-Phong it is whatever color an artist picked.

## Specular is a lobe, and there are two ways to aim it

Phong's model reflects `L` about `N` and raises the dot product with the view vector `V` to a power. Blinn's variant replaces the reflection vector with the halfway vector `H = normalize(L + V)`, then uses `N·H`. Same idea, cheaper math, and the highlight behaves better at grazing angles. The exponent is the shininess: low values give a broad dull lobe, high values a tight bright one.

```text
H        = normalize(L + V)
specular = c_light * pow(max(N·H, 0), shininess)
```

LearnOpenGL's basic lighting page uses the reflection-vector form, `pow(max(dot(viewDir, reflectDir), 0), material.shininess)`, so the shader you port from it is Phong, not Blinn-Phong. Swap in `H` if you want the cheaper form; the two differ most at grazing angles.

Neither version conserves energy. Raising the exponent narrows the highlight without dimming it, so a shiny surface reflects more total light than a rough one with the same color. That flaw is why PBR replaced it; Chapter 7 keeps the structure and replaces the terms.

::: theory Real-Time Rendering
Chapter 5 writes the general form as an unlit term plus a sum over lights: `c_shaded = f_unlit(n, v) + Σ (l_i·n)+ c_light_i f_lit(l_i, n, v)`. The cosine belongs to the geometry of the light, outside the lit function. Chapter 9 then shows that the physically based version puts a `1/π` inside the diffuse BRDF, and folds a matching `π` into the light sum.
:::

## Ambient is a confession

The unlit term is where you admit that you did not simulate bounced light. LearnOpenGL multiplies the light color by a small `ambientStrength` and the object color and adds it. Real-Time Rendering notes that `f_unlit` can be anything: black, a stylized cool color, or a cheap sky term.

Ambient is not a light: no direction, no shadow, no change when the object moves. It is fine for a first pass and increasingly wrong as a scene gets detailed. The honest replacement is image-based lighting from an environment map (Chapter 11).

## Three light types differ only in `L` and `c_light`

Every light in this chapter is punctual: infinitely small, so it lights a surface point from exactly one direction. What changes is how you compute the direction and the intensity at the shaded point.

| Light | Direction `L` | Intensity `c_light` |
| --- | --- | --- |
| Directional | constant, negated light direction | constant everywhere |
| Point | `normalize(lightPos - p)` | falls off with distance `d` |
| Spot | same as point | point falloff times a cone falloff |

{{figure:light-types.svg|The three punctual lights differ only in how `L` and `c_light` are computed. Directional rays are parallel, point rays spread from a position, and a spot is a point light clipped to a cone.|Original diagram, after RTR ch. 5 and LearnOpenGL Light casters.}}

For a point light, the physically correct falloff is inverse square: intensity at distance `d` is `c0 * (r0/d)²`. Real-Time Rendering points out two practical problems. It explodes as `d` goes to zero, fixed by adding a small epsilon or clamping to a minimum radius, and it never reaches zero, which wastes time shading distant surfaces. Engines multiply by a windowing function that hits zero at a chosen radius with zero slope.

LearnOpenGL uses the older game-engine form with three authored constants:

```text
attenuation = 1 / (kc + kl*d + kq*d²)
```

The constant keeps the denominator at least 1, the linear term dominates nearby, and the quadratic term takes over far away. It is not inverse square, but it fades to nothing and gives an artist three knobs.

A spotlight multiplies the point result by a cone falloff: compare the cosine to the spot axis against an inner and an outer cone cosine, then smoothstep between them. Real-Time Rendering writes the same idea with umbra and penumbra angles.

::: practice LearnOpenGL
The light-casters page builds directional, point, and spot in that order, reusing one fragment shader skeleton. Its material struct carries `ambient`, `diffuse`, `specular`, and `shininess`; its light structs carry matching intensity colors. Attenuation scales all three components, which is a choice, not a law.
:::

## Evaluate per fragment, and normalize what you interpolate

You can evaluate per vertex and interpolate the color (Gouraud) or per fragment (Phong); LearnOpenGL's review page defines the terms that way. Per-vertex is cheaper and visibly wrong on large triangles, because highlights are the least linear part of the equation and smear or vanish. Real-Time Rendering's Figure 5.9 shows it on a two-triangle plane.

Normals are the other trap. Linear interpolation shortens a normal whenever the endpoint normals differ, so renormalize in the fragment shader. Real-Time Rendering also warns that very different normal lengths skew interpolation toward the longer one, which is why you normalize before interpolation too, and why nonuniform scaling needs the inverse-transpose normal matrix.

Do not normalize light or view vectors before interpolating them. Interpolate the surface position, then compute `L` and `V` per fragment with a subtraction.

## A light cube and a loop pay for themselves

Two habits make lighting debuggable. Draw a small unlit cube at each light position; LearnOpenGL reuses the container's vertex data with a separate lamp shader, so you can see when a light is inside geometry. Then write the evaluation as a function and loop over an array, as LearnOpenGL does with `NR_POINT_LIGHTS` and `CalcPointLight`.

The loop is where Blinn-Phong stops scaling: every fragment evaluates every light, whether or not it reaches it. Ten is fine, a thousand is not. That is the problem deferred and clustered shading solve in Chapter 16.

::: sokol A std140 array is not an array of tightly packed vec3s
In a std140 uniform block every `vec3` starts on a 16-byte boundary, so `vec3 position; vec3 color;` occupies 32 bytes and the second vector starts at offset 16. Pack a scalar next to each vector (`vec3 position; float radius;`) or use `vec4`, and let sokol-shdc's generated `_t` struct define the layout instead of hand-counting. `sg_apply_uniforms` takes the generated block slot and requires an exact size match, and examples 05 to 07 grow the same shader from one light to mapped materials to an array.
:::

## How the three sources fit

Real-Time Rendering gives you the model and the reasons: the cosine as ray density, the unlit-plus-lit decomposition, the three light types, and the falloff math with its numerical problems. LearnOpenGL gives you the canonical OpenGL recipe: one fragment shader with a material struct, light structs, a `NR_POINT_LIGHTS` array, attenuation constants, and a debug lamp drawn with its own shader. Sokol removes the global state: the light array is a std140 uniform block with a generated C struct and a slot constant, the lamp is a second pipeline over the same vertex buffer, and there is no `glUniform3fv` per light, only one `sg_apply_uniforms` call with a block you filled on the CPU.

Porting traps: sokol defaults to clockwise winding, depth testing is off, and uniform-block `vec3`s are not packed like C.

## If you remember one thing

Lambert plus Blinn-Phong is a lighting-shaped approximation with no energy budget: `N·L` decides how much light arrives, `N·H` how shiny it looks, and ambient hides what you did not simulate. Chapter 7 keeps the structure and replaces the terms.
