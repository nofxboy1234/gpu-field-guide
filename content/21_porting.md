---
title: LearnOpenGL to Sokol, Line by Line
part: Sokol
order: 21
summary: Every recurring LearnOpenGL pattern, translated to sokol C, including the traps that break naive ports.
sources: LearnOpenGL chapters; sokol_app.h, sokol_gfx.h, sokol-shdc
---

## The short version

Porting LearnOpenGL to sokol is mostly deleting ceremony: no VAOs, no `glBind*`, no string-based uniform lookup, no FBO completeness checks. What replaces it is a smaller set of explicit objects and one rule: describe the complete state before the draw. This chapter is the translation table, with the places where a literal port produces a black screen.

## The porting mindset

LearnOpenGL teaches OpenGL as a state machine. You bind a buffer, set an attribute pointer, bind a texture, enable depth, set a blend function, and draw. The state is implicit and sticky. sokol makes the state explicit and immutable: a pipeline contains the shader, vertex layout, primitive, culling, depth, stencil, color formats, and blend. Bindings are per-draw data.

So the mechanical translation is:

1. Move every "create" call into `init()`.
2. Replace every "bind + configure" sequence with one pipeline object plus one `sg_bindings` value.
3. Replace every "set uniform" with a struct and one `sg_apply_uniforms`.
4. Replace every draw with `sg_draw`.

If a port renders nothing, the cause is almost always one of four things: bindings applied before the pipeline, missing sampler/view bindings, depth compare left at `ALWAYS`, or clockwise face winding.

## Window and loop

| LearnOpenGL | sokol |
|---|---|
| GLFW init + window hints + `glfwCreateWindow` | `sapp_desc` returned from `sokol_main` |
| `gladLoadGLLoader` | not needed; sokol loads what it uses |
| `while (!glfwWindowShouldClose)` | `frame_cb` called once per frame |
| `glfwPollEvents` | sokol_app does it for you |
| `glfwSwapBuffers` | `sg_commit()` after the pass |
| `glfwGetFramebufferSize` | `sapp_width()`, `sapp_height()` |
| `glfwSetFramebufferSizeCallback` | `SAPP_EVENTTYPE_RESIZED` |
| `glfwSetCursorPosCallback` | `SAPP_EVENTTYPE_MOUSE_MOVE` (`ev->mouse_dx/dy`) |
| `glfwSetScrollCallback` | `SAPP_EVENTTYPE_MOUSE_SCROLL` (`ev->scroll_y`) |
| `glfwSetKeyCallback` | `SAPP_EVENTTYPE_KEY_DOWN/UP` with `SAPP_KEYCODE_*` |
| `glfwTerminate` | `cleanup_cb` calls `sg_shutdown()` |

Window creation options map directly: `width`, `height`, `window_title`, `sample_count`, `depth_format`, `srgb`, `fullscreen`. The callbacks are `init_cb`, `frame_cb`, `event_cb`, `cleanup_cb`.

One structural difference: LearnOpenGL's loop is a `while` you control. sokol calls `frame_cb` and expects it to return. Any per-frame state must be file-scope or passed through `user_data`.

## Buffers and vertex layout

LearnOpenGL, for a textured cube:

```c
unsigned int VBO, VAO;
glGenVertexArrays(1, &VAO);
glGenBuffers(1, &VBO);
glBindVertexArray(VAO);
glBindBuffer(GL_ARRAY_BUFFER, VBO);
glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
glEnableVertexAttribArray(0);
glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
glEnableVertexAttribArray(1);
```

sokol:

```c
sg_buffer vbuf = sg_make_buffer(&(sg_buffer_desc){ .data = SG_RANGE(vertices) });
sg_pipeline pip = sg_make_pipeline(&(sg_pipeline_desc){
    .shader = shd,
    .layout = {
        .buffers[0].stride = sizeof(vertex_t),
        .attrs = {
            [ATTR_cube_a_pos] = { .offset = offsetof(vertex_t, pos),
                                  .format = SG_VERTEXFORMAT_FLOAT3 },
            [ATTR_cube_a_uv]  = { .offset = offsetof(vertex_t, uv),
                                  .format = SG_VERTEXFORMAT_FLOAT2 },
        },
    },
    .index_type = SG_INDEXTYPE_UINT16,
});
```

The VAO disappears because the pipeline owns the layout. The VBO survives, but it only holds data; how to read it lives in the pipeline. The attribute locations come from the generated header, not from `layout(location=...)` guesses.

If all attributes are tightly packed and in declaration order, you can omit `.offset` and `.stride`; sokol computes them. The moment you have padding or a tangent, write them explicitly with `offsetof`. A wrong offset reads positions as normals and produces plausible but wrong shading, which is worse than a crash.

## Shaders and uniforms

LearnOpenGL compiles GLSL at runtime, links a program, and looks up uniform locations by string:

```c
unsigned int program = glCreateProgram();
glAttachShader(program, vs); glAttachShader(program, fs);
glLinkProgram(program);
glUseProgram(program);
glUniformMatrix4fv(glGetUniformLocation(program, "model"), 1, GL_FALSE, glm::value_ptr(model));
```

sokol splits this in two. Offline, `sokol-shdc` compiles the annotated GLSL and generates a header. At runtime you create the shader and apply a whole block:

```c
sg_shader shd = sg_make_shader(cube_shader_desc(sg_query_backend()));
...
sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &params, .size = sizeof(params) });
```

The generated struct `vs_params_t` is the contract. If the shader block contains `mat4 model; mat4 view; mat4 proj;`, the struct has three `float[16]` members in that order. `sizeof(params)` is exactly the block size, which sokol validates. Do not add fields to the struct; add them to the GLSL block and regenerate.

GLSL differences to watch for:

- Uniform blocks need `layout(binding=N, std140)`.
- Textures and samplers are separate uniforms: `texture2D tex; sampler smp;`, sampled with `texture(sampler2D(tex, smp), uv)`.
- `gl_VertexID` is `gl_VertexIndex` in shdc input.
- No `sampler2D` declarations, no `uniform` variables outside blocks (for cross-backend use).
- Shader stage entry points are wired by `@program`, not by `main` semantics.

## Textures

LearnOpenGL:

```c
glGenTextures(1, &tex);
glBindTexture(GL_TEXTURE_2D, tex);
glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
glGenerateMipmap(GL_TEXTURE_2D);
```

sokol:

```c
sg_image img = sg_make_image(&(sg_image_desc){
    .width = w, .height = h,
    .pixel_format = SG_PIXELFORMAT_RGBA8,
    .num_mipmaps = 1,
    .data = { .ptr = data, .size = (size_t)w * h * 4 },
});
sg_view view = sg_make_view(&(sg_view_desc){ .texture = { .image = img } });
sg_sampler smp = sg_make_sampler(&(sg_sampler_desc){
    .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR,
    .mipmap_filter = SG_FILTER_LINEAR,
    .wrap_u = SG_WRAP_REPEAT, .wrap_v = SG_WRAP_REPEAT,
});
```

The big gotcha: **sokol has no runtime `glGenerateMipmap`**. Mip levels must be supplied at creation, generated offline, or built into an asset pipeline. If you create `num_mipmaps = 1` and ask for `SG_FILTER_LINEAR_MIPMAP_LINEAR`, you get no mip filtering. For procedural textures, either generate the chain yourself or leave mip filtering at nearest.

Uploading six cubemap faces is one image with `.num_slices = 6` and concatenated face data, plus `.type = SG_IMAGETYPE_CUBE`. Sampling uses `textureCube` and `samplerCube` in shdc.

## Render targets

LearnOpenGL creates an FBO, attaches a texture, attaches a depth renderbuffer, and checks completeness. sokol creates images and views, then passes the views:

```c
sg_image color = sg_make_image(&(sg_image_desc){
    .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_RGBA8,
    .usage = { .color_attachment = true },
});
sg_image depth = sg_make_image(&(sg_image_desc){
    .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_DEPTH,
    .usage = { .depth_stencil_attachment = true },
});
sg_view color_rt  = sg_make_view(&(sg_view_desc){ .color_attachment = { .image = color } });
sg_view color_tex = sg_make_view(&(sg_view_desc){ .texture = { .image = color } });
sg_view depth_rt  = sg_make_view(&(sg_view_desc){ .depth_stencil_attachment = { .image = depth } });
```

The pipeline for that pass must declare matching formats (`.colors[0].pixel_format`, `.depth.pixel_format`). This is where ports fail with validation errors: an RGBA8 pipeline writing to an RGBA16F target, or a pipeline with default depth format in a pass with no depth attachment. Offscreen passes without depth need `.depth.pixel_format = SG_PIXELFORMAT_NONE`.

## Instancing

LearnOpenGL creates a second VBO for per-instance data and calls `glVertexAttribDivisor(location, 1)`, then `glDrawArraysInstanced`.

sokol expresses the divisor as `step_func` and puts the instance buffer in the same layout:

```c
layout.buffers[1] = (sg_vertex_buffer_layout_state){
    .stride = sizeof(instance_t),
    .step_func = SG_VERTEXSTEP_PER_INSTANCE,
};
layout.attrs[4] = (sg_vertex_attr_state){
    .buffer_index = 1, .offset = offsetof(instance_t, pos_scale),
    .format = SG_VERTEXFORMAT_FLOAT4,
};
...
sg_draw(0, mesh.num_indices, NUM_INSTANCES);
```

The instance data lives in a second buffer in `sg_bindings.vertex_buffers[1]`. No divisor calls, no per-draw attribute setup.

## State translation

| LearnOpenGL | sokol pipeline field |
|---|---|
| `glEnable(GL_DEPTH_TEST)` | `.depth.compare = SG_COMPAREFUNC_LESS_EQUAL` |
| `glDepthMask(GL_TRUE)` | `.depth.write_enabled = true` |
| `glDepthFunc(GL_LEQUAL)` | `.depth.compare = SG_COMPAREFUNC_LESS_EQUAL` |
| `glEnable(GL_CULL_FACE)` | `.cull_mode = SG_CULLMODE_BACK` |
| `glFrontFace(GL_CCW)` | `.face_winding = SG_FACEWINDING_CCW` |
| `glEnable(GL_BLEND)` | `.colors[0].blend.enabled = true` |
| `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)` | `.colors[0].blend.src_factor_rgb/dst_factor_rgb` |
| `glEnable(GL_STENCIL_TEST)` | `.stencil.enabled = true` plus front/back ops |
| `glEnable(GL_MULTISAMPLE)` | `.sample_count = N` (and a matching pass) |
| `glPolygonMode(GL_LINE)` | not core; draw line primitives instead |
| `glEnable(GL_FRAMEBUFFER_SRGB)` | `.srgb = true` on the window, sRGB pixel formats |

Remember the two sokol defaults: culling is off, and depth compare is `ALWAYS` with writes off. LearnOpenGL enables depth on its first 3D lesson and never turns it off; a sokol port must enable it per pipeline.

## Shadows

LearnOpenGL: a depth-only FBO, `glCullFace(GL_FRONT)`, `glm::ortho` light matrix, then sample `sampler2DShadow` with `textureProj` or `texture(shadowMap, vec3(proj.xy, depth))`.

sokol is the same two passes, with three changes:

- The depth target is an image with `.usage.depth_stencil_attachment`; there is no color attachment, so the depth pipeline sets `.colors[0].pixel_format = SG_PIXELFORMAT_NONE`.
- The comparison sampler is created with `.compare = SG_COMPAREFUNC_LESS_EQUAL`; the shader uses `sampler2DShadow(tex, smp)`.
- Each object needs `light_view_proj * model` in the depth pass. Forgetting the model matrix puts every object at the origin in light space and produces shadows in the wrong place.

PCF is still a 3x3 loop in the fragment shader. With a linear comparison sampler, each tap already averages four texels, so a 3x3 loop is effectively a wider filter than it looks.

## Ten traps

1. **Pipeline state is not sticky.** Apply bindings *after* `sg_apply_pipeline`.
2. **Clockwise vs counter-clockwise.** sokol defaults to CW; set CCW for LearnOpenGL meshes.
3. **Depth is off by default.** No depth test means later draws paint over earlier ones.
4. **Views and samplers are separate.** A texture binding with a missing sampler is a validation error, not a default-filtered texture.
5. **Uniform size must match exactly.** `sizeof(struct)` from the generated header, nothing more.
6. **No runtime mip generation.** Supply mips or do not request mip filtering.
7. **sRGB is explicit.** Set `.srgb = true` on the window or use sRGB pixel formats, then keep lighting in linear space.
8. **Framebuffer formats must match the pipeline.** Color and depth formats, sample counts, and attachment counts are validated.
9. **`gl_VertexID` becomes `gl_VertexIndex`** in shdc input, and `gl_FragCoord` conventions differ per backend.
10. **No compute on the GL backend.** Check `sg_query_features().compute` before porting a compute lesson.

## How the three sources fit

LearnOpenGL is the best explanation of *what the OpenGL calls are for*; sokol is what those calls become when state is an object. RTR explains why the state exists at all: depth test is the merge stage, face culling is a rasterization optimization, blend factors are the compositing equation, and the framebuffer is just memory. If you understand the RTR stage, the sokol field name is obvious; if you only memorized the GL call, the sokol field name looks arbitrary.

## If you remember one thing

Port the *state*, not the calls. Ask "what does this draw need?" once, express the answer as a pipeline plus bindings plus uniform blocks, and the OpenGL call sequence collapses into data.
