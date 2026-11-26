---
title: Physically Based Shading
part: Shading
order: 7
summary: A BRDF with units, energy conservation, and three microfacet terms that compose into Cook-Torrance.
sources: RTR ch. 9; LO PBR Theory, PBR Lighting; sokol example 15
---

## The short version

A physically based shader is a Blinn-Phong shader whose diffuse and specular terms respect units and energy. A material authored once then looks right under any light, instead of needing a hand-tuned constant per scene.

## A BRDF is a ratio with units

The bidirectional reflectance distribution function, `f(l, v)`, answers one question: for light arriving from `l`, how much radiance leaves toward `v`? The BRDF divides outgoing radiance by incoming irradiance, so its units are inverse steradians. That unit is why you cannot clamp a BRDF to 1: a mirror concentrates light into a narrow cone and exceeds 1 there.

The reflectance equation integrates it over the hemisphere of incoming directions:

```text
L_o(v) = ∫ f(l, v) * L_i(l) * (N·l) dl
```

Real-Time Rendering defines the BRDF in Section 9.3 and imposes two constraints. Helmholtz reciprocity says `f(l, v) = f(v, l)`. Energy conservation says the directional-hemispherical reflectance, the fraction of incoming energy that leaves in any direction, stays in [0, 1]. A BRDF that violates this makes surfaces too bright, and tone mapping cannot fix it.

## Diffuse: the 1/π is not decoration

A perfect diffuse surface scatters equally in all directions, so its BRDF is constant. Energy conservation fixes it:

```text
f_diffuse = albedo / π
```

The `π` comes from integrating the cosine over the hemisphere. Leave it out and the surface reflects π times too much energy. Real-Time Rendering notes that `(N·L)` belongs to the reflectance equation, not the Lambert BRDF.

Two conventions are common. Real-Time Rendering folds `π` into the light sum, writing outgoing radiance as `π * f * c_light * (N·L)`, so the `π`s cancel and a Lambert surface under a white light of intensity 1 returns exactly `albedo`. LearnOpenGL keeps the `1/π` in the shader and writes `kD * albedo / PI`. Both are correct. Doing both is a 3.14x darkening bug.

## Microfacets: a distribution, a shadow, and a mirror

Real surfaces are rough below pixel scale. Microfacet theory models them as a heightfield of tiny perfect mirrors and describes the aggregate statistically. Three functions do the work.

`D` is the normal distribution function, the fraction of microfacets whose normal points along the halfway vector `H`. GGX, or Trowbridge-Reitz, is the default in film and games; its long tails produce the hazy glow that measured materials show.

```text
α = roughness²
D = α² / (π * ((N·H)² * (α² - 1) + 1)²)
```

`G` is the geometry term, for facets that shadow the light or are masked from the eye. Smith's form is the one that satisfies the theory; Real-Time Rendering recommends the height-correlated version, barely more expensive than the separable one.

`F` is Fresnel, the fraction of light reflected at a facet. Schlick's approximation needs only `F0`, the reflectance at normal incidence:

```text
F(v, h) = F0 + (1 - F0) * (1 - v·h)^5
```

`F0` splits materials into two families. Dielectrics reflect about 4 percent at normal incidence (water 0.02, plastic and glass 0.04 to 0.05), their `F0` is nearly colorless, and their diffuse term carries the color. Metals reflect 50 to 100 percent with a tinted `F0` (iron 0.56, aluminum 0.91, gold about 1.0, 0.78, 0.34 linear). Metals have no diffuse term: light that enters is absorbed by the electron gas instead of scattering back out.

{{figure:microfacet.svg|Microfacet theory replaces the surface with a field of tiny mirrors. Only facets whose normal `m` matches the halfway vector `H` reflect `L` toward `V`, which reduces the BRDF to `D · G · F` over the cosine terms.|Original diagram, after RTR section 9.7.}}

Roughness enters through `α`, and the perceptually even mapping is `α = roughness²`, what Disney popularized and what LearnOpenGL's `DistributionGGX` computes.

::: theory Real-Time Rendering
Section 9.7 derives the specular BRDF from an integral over microfacets: only facets whose normal equals `H` reflect `l` into `v`, which collapses the integral into `F * G * D / (4 * (N·l) * (N·v))`. Section 9.8.2 adds the caveat that single-scatter microfacet models lose energy at high roughness because interreflection between facets is missing, so very rough metals render too dark.
:::

## Assembling Cook-Torrance

The specular lobe is the product of the three terms over a normalization factor. The full surface response adds the diffuse lobe, weighted by the energy that specular did not take.

```text
f_spec = (D * G * F) / (4 * (N·L) * (N·V))
kS     = F
kD     = (1 - kS) * (1 - metallic)
f      = kD * albedo / π + f_spec
L_o   += f * c_light * (N·L)
```

The `kD` line is the whole metallic workflow. A dielectric (`metallic = 0`) keeps a diffuse lobe and a `0.04` specular. A metal (`metallic = 1`) loses diffuse and its `F0` becomes the base color.

`F0` is authored as `mix(vec3(0.04), albedo, metallic)`, as LearnOpenGL does. The consequence is that a metal's albedo is its specular color, not its diffuse color.

## The metallic workflow, and what it hides

One base color, one metallic value, one roughness value: that is the entire material, packed into two textures. Base color is sRGB; metallic and roughness share channels; ambient occlusion often takes the third.

This is a compromise, not physics. Real materials have a complex refractive index and a layered structure; the workflow collapses that into a binary choice plus a tint. It works because most game surfaces are obviously metal or obviously not, and a measured BRDF is too expensive to author.

The roughness mapping is the other compromise. `α = roughness²` makes the slider feel linear: 0.5 becomes a visibly medium surface instead of a near mirror. Skip the square and everything looks too glossy in the middle of the slider.

::: practice LearnOpenGL
The PBR lighting shader names its terms exactly: `N`, `V`, `L`, `H`, `F0`, `NDF` for `D`, `G`, and `kS`/`kD`. It computes `H = normalize(V + L)`, `F = fresnelSchlick(max(dot(H, V), 0), F0)`, `NDF = DistributionGGX(N, H, roughness)`, `G = GeometrySmith(N, V, L, roughness)`, then `specular = NDF * G * F / (4 * max(dot(N,V),0) * max(dot(N,L),0) + 0.0001)`. Its geometry function uses Schlick-GGX with `k = (roughness + 1)² / 8`, a cheap approximation of Smith for direct lighting.
:::

## Common mistakes

- **Two speculars.** Adding an "extra shine" term on top of the BRDF double counts reflection and breaks energy conservation.
- **Wrong π.** Dividing by π and also folding π into the light loop makes diffuse 3.14x too dark. Pick a convention.
- **sRGB albedo fed to math.** Decode base color textures to linear first, or the material is too bright and desaturated (Chapter 5).
- **Roughness used as α.** Without the square, mid roughness looks too glossy and highlights are too sharp.
- **Unclamped dot products.** `N·V` in the denominator can reach zero at grazing angles. Clamp and add an epsilon.
- **Diffuse on metals.** Any diffuse contribution with `metallic = 1` is energy created from nothing.
- **A single fixed `F0 = 0.04` for metals.** It makes gold look like gray plastic.

::: sokol Uniform blocks want scalars beside vectors
Example 15 (PBR) puts the material factors in one small std140 block and the light in another, so a frame costs two `sg_apply_uniforms` calls rather than one per value. Remember the layout: `float roughness; float metallic;` pack into 8 bytes, but `vec3 albedo; float roughness;` is 16, and a `vec3` followed by another `vec3` wastes 8 bytes of padding. Let sokol-shdc generate the `_t` struct and fill that.
:::

## How the three sources fit

Real-Time Rendering supplies the derivation and the constraints: BRDF units, reciprocity, the reflectance integral, the `1/π`, the microfacet integral, and why Smith plus GGX is the default. LearnOpenGL supplies the shader: exact function names, the Schlick-GGX approximation, the `F0` mix, and the `kS`/`kD` split that makes the metallic workflow legible. Sokol supplies the plumbing: one pipeline, one uniform block with a generated layout, textures bound as view plus sampler pairs, and no per-value API calls. Example 15 is the whole thing in a page of C and one shader file.

The interesting disagreement is `π`: LearnOpenGL keeps it in the shader, Real-Time Rendering cancels it against the light sum, and knowing which convention a shader uses separates a correct material from a mysteriously dark one.

## If you remember one thing

A PBR shader is three functions and a budget: `D` counts facets pointing the right way, `G` counts the visible ones, `F` says how much each reflects, and `kD = (1 - F)(1 - metallic)` keeps diffuse plus specular from adding up to more light than arrived.
