---
title: Spaces and Transforms
part: Foundations
order: 3
summary: Track a vertex from model space to clip space, and know which matrix does what and why.
sources: RTR ch. 4; LO Transformations, Coordinate Systems, Camera, Shaders; sokol_gfx.h
---

## The short version

A vertex is only meaningful inside a coordinate space. Rendering moves it through a chain of spaces, one 4 by 4 matrix per move. Get the order and the convention right and the math disappears into one multiply per vertex. Get them wrong and everything looks almost right, which is worse.

## A vertex visits five spaces

Real-Time Rendering names the spaces and the transforms between them. A model starts in model space, is placed into world space by the model transform, is re-expressed relative to the camera by the view transform, and is projected into clip space. After clipping, perspective division produces normalized device coordinates, and the viewport maps those to window coordinates.

LearnOpenGL uses the same five names, and its vertex shader is the chain in one line: `gl_Position = projection * view * model * vec4(aPos, 1.0)`.

| Space | What a position means | Transform to next space | Who applies it |
|---|---|---|---|
| Model / local | Relative to the mesh origin | Model matrix | Your code, per object |
| World | Relative to the scene origin | View matrix | Your code, per camera |
| View / eye | Camera at origin, looking down -z | Projection matrix | Your code, per camera |
| Clip | Homogeneous, before divide | Perspective divide | GPU, fixed function |
| NDC | Visible range after divide | Viewport transform | GPU, fixed function |
| Window | Pixels plus depth | Display scanout | GPU and display |

{{figure:lo/spaces-coordinate-systems.png|The five spaces and the transforms between them. Model and world placement, then the camera's view, then projection and the viewport.|Image: [Joey de Vries](https://learnopengl.com/Getting-started/Coordinate-Systems), [LearnOpenGL](https://learnopengl.com), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).}}

Each space exists because some operation is simpler there: modeling in model space, placement in world space, clipping in a canonical cube, rasterization in window coordinates.

::: theory Real-Time Rendering
Chapter 4 treats a transform as an operation on points, vectors, or colors, and stresses that concatenation is order-dependent but associative. The model-view-projection chain carries one consistent coordinate system through the pipeline.
:::

## Column-major, and why TRS is TRS

The examples use column vectors: a point is a column, and a matrix multiplies it on the left. With that convention the composite is `C = T * R * S`, and the rightmost matrix applies first. A point is scaled, then rotated, then translated. Read left to right, the letters spell composition order; read right to left, application order.

Column-major is also a storage statement. The sixteen floats hold columns consecutively, so translation sits at indices 12, 13, and 14, not 3, 7, and 11. Real-Time Rendering notes that row-major notation, used by DirectX, reverses the reading order but describes the same transform. The confusion is notational, but the layout matters when you upload to a uniform block.

Matrix multiplication does not commute. Rotating then translating is not translating then rotating. Real-Time Rendering's scale-and-rotate example makes the difference visible. This is why a scene graph composes parent transforms before child transforms, and why a camera's inverse is not its transpose unless it is a pure rotation.

::: practice LearnOpenGL
LearnOpenGL builds the model matrix with GLM by starting from `glm::mat4(1.0f)` and multiplying in `glm::translate`, `glm::rotate`, and `glm::scale`. GLM stores column-major matrices, so its `model * vec4(position, 1.0)` matches the shader's expectation directly. The Camera page derives the basis and then calls `glm::lookAt` with the position, target, and up vector, and the Coordinate Systems page shows `glm::perspective` and `glm::ortho` producing clip-space transforms.
:::

## Why w exists

Homogeneous coordinates add a fourth component so translation becomes a matrix multiply and perspective becomes linear in four dimensions. A point is `(x, y, z, 1)`; a direction is `(x, y, z, 0)`. Translation leaves the direction unchanged because its w is zero, which is why normals and light directions must not be translated.

A perspective projection writes something proportional to view-space depth into w. The vertex shader outputs clip coordinates, and the hardware divides x, y, and z by w after clipping. That division is what makes distant objects smaller. Clipping happens before the divide, in clip space, against the volume `-w <= x, y, z <= w`, because dividing first would lose the information needed to clip a primitive that crosses the near plane.

Perspective division is also why interpolated attributes need correction. A varying divided by w interpolates linearly in screen space, and dividing interpolated `a/w` by interpolated `1/w` recovers the perspective-correct value. The next chapter does the arithmetic; the reason lives here: w is not a spare component.

## Projection decides what w and depth mean

An orthographic matrix maps an axis-aligned box to the canonical cube and leaves w at 1; parallel lines stay parallel. A perspective matrix maps a frustum to the same cube and sets w from depth; parallel lines converge. Real-Time Rendering derives both from six planes.

The depth convention differs by API. OpenGL maps near to -1 and far to +1 in NDC. DirectX and Metal map near to 0 and far to +1. sokol-shdc's GLSL 430 target follows the GL convention, and sokol's notes say to use the projection helpers in `common/rg_math.h`. Your projection matrix is yours; sokol does not repair a matrix built for the wrong clip range.

A practical consequence: the near plane controls depth precision far more than the far plane. Pushing near from 0.1 to 1.0 gives roughly ten times the precision at a given distance. That is covered in the next chapter, but it is a transform decision, made here.

::: warn Row-major uploads
If you build matrices row-major and upload them to a shader that expects column-major, the result is a transposed matrix. Translation lands in the wrong place, and the object may disappear or shear. Check the layout at the upload boundary, not after the image looks wrong.
:::

## Not everything transforms like a position

A normal is perpendicular to a surface, not a position. Under nonuniform scaling, transforming it by the model matrix tilts it away from the surface. The correct transform is the inverse transpose of the upper-left 3 by 3, then normalize. For rotation or uniform scale, the model matrix itself works, because the inverse transpose reduces to a rotation plus a scale. Tangents follow the surface, so they use the model matrix directly. Real-Time Rendering makes this distinction explicitly.

A look-at matrix builds a camera basis. Given eye position `c`, target `l`, and an up hint, compute the backward vector `v = normalize(c - l)`, the right vector `r = normalize(cross(up, v))`, and the corrected up `u = cross(v, r)`. The view matrix puts `r`, `u`, and `v` in the rows of the rotation block and translates by the negated dot products. LearnOpenGL derives the same basis in its Camera page and then hands the three vectors to `glm::lookAt`.

A quaternion is four numbers representing a rotation. It composes rotations without gimbal lock and interpolates cleanly with slerp, which is why animation systems use it. You do not need the derivation: convert to a matrix before upload and slerp between keys. Real-Time Rendering covers the algebra in Section 4.3.

## Sokol has no math library

sokol_gfx has no vectors, no matrices, and no camera. It uploads bytes. The compiled examples carry a small math header, `common/rg_math.h`, with a column-major `mat4`, right-handed spaces, and projection helpers that produce GL-style clip depth. The CPU composes model, view, and projection into one matrix and sends it to the shader.

```glsl
layout(binding=0, std140) uniform vs_params {
    mat4 mvp;
};
```

The matching CPU struct is one `float mvp[16]`, applied with `sg_apply_uniforms(UB_vs_params, ...)`. Example 01 does this with an identity matrix; example 04 does it with a camera. One matrix per draw is enough for static geometry. When lighting needs the model matrix separately, add a second block and keep the same convention on both sides.

::: sokol sokol_gfx.h
Uniform block layout comes from the generated shader header, including the generated `UB_` slot indices and the CPU-side std140 struct. `sg_apply_uniforms` requires the range size to equal the block size exactly. Matrices follow std140's column layout, so a column-major `mat4` uploads without repacking.
:::

## How the three sources fit

Real-Time Rendering supplies the mathematics: why transforms are matrices, why order matters, why w exists, and what the inverse transpose does for normals.

LearnOpenGL supplies the working recipe in GLM: build a model matrix from translate, rotate, and scale, a view matrix with look-at, and a projection with perspective or ortho, then multiply projection, view, model. It names the five spaces and shows them in one vertex-shader line.

sokol supplies the boundary. It does not own the math, so the examples use a local `mat4` header and upload a finished matrix. What changes from OpenGL is where the matrix lives: not a global location set by `glUniformMatrix4fv`, but a std140 block applied to a pipeline, with the slot index generated by sokol-shdc.

## If you remember one thing

A vertex travels model, world, view, clip, NDC, window, and every step is a matrix plus one divide by w. Keep the convention column-major and the composition order right, and the rest is bookkeeping.
