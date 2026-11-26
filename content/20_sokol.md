---
title: Sokol in One Sitting
part: Sokol
order: 20
summary: The complete sokol object model, from sapp_desc to sg_commit, with the 2026 API changes.
sources: sokol_app.h, sokol_gfx.h, sokol_glue.h, sokol-shdc docs; sokol commit 09558a1
---

## The short version

sokol is three small libraries pretending to be one: `sokol_app.h` owns the window and input, `sokol_gfx.h` owns the GPU, and `sokol_glue.h` connects them. There is no global GL state to manage. Resources are immutable objects, a pipeline captures the entire render state, and a frame is a pass with bindings and draws followed by `sg_commit()`.

The 2026 API is stricter than the tutorials you will find online. Images, views, and samplers are separate objects. `sg_update_buffer` and `sg_append_buffer` are gone. Buffers are immutable after creation unless you explicitly create them for writing. This chapter is the version that actually compiles with the headers in `vendor/sokol/`.

## One file, one backend, one context

sokol is header-only. Exactly one C file defines the implementations before including the headers:

```c
#define SOKOL_IMPL
#define SOKOL_GLCORE          // or SOKOL_D3D11 / SOKOL_METAL / SOKOL_VULKAN / SOKOL_WGPU
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_log.h"
```

The backend is chosen at compile time, not at runtime. That is why shaders ship as a header containing source or bytecode for several backends, and why `sg_query_backend()` exists: the generated shader desc function needs to know which one to return. On Linux the link line is `-lX11 -lGL -lXcursor -lXi -lm -ldl -lpthread`.

`sokol_main()` replaces `main()`. You return a `sapp_desc` describing the window and callbacks, and sokol_app runs the platform event loop:

```c
sapp_desc sokol_main(int argc, char* argv[]) {
    return (sapp_desc){
        .init_cb = init, .frame_cb = frame, .cleanup_cb = cleanup,
        .event_cb = event,
        .width = 1000, .height = 700,
        .window_title = "My renderer",
        .sample_count = 4,             // MSAA on the default framebuffer
        .logger.func = slog_func,      // without this, sokol is silent
    };
}
```

Three rules cover most of sokol_app:

- `init_cb` runs once, after the GPU context exists. Create every resource here.
- `frame_cb` runs once per frame. Draw one frame and return; never loop inside it.
- `cleanup_cb` runs before the context dies. Call `sg_shutdown()` there.

Everything else is input and windowing: `sapp_width()` and `sapp_height()` are drawable pixels, `sapp_dpi_scale()` is for UI sizing, `sapp_frame_duration()` is the smoothed frame time in seconds, `sapp_lock_mouse()` gives you FPS-style look, and `event_cb` receives key, mouse, touch, resize, and focus events. There is no polling API; you latch key state yourself in the event callback.

## The object graph

sokol_gfx has six resource types. Learn the graph once and the API stops surprising you.

| Object | Created with | What it is | Bound as |
|---|---|---|---|
| `sg_buffer` | `sg_make_buffer` | Vertex, index, storage, or staging memory | `sg_bindings.vertex_buffers[]`, `.index_buffer` |
| `sg_image` | `sg_make_image` | Raw pixels or depth storage; not sampled directly | Not bound directly |
| `sg_view` | `sg_make_view` | A typed window onto an image: texture, color target, depth target, storage | `sg_bindings.views[]` or pass attachments |
| `sg_sampler` | `sg_make_sampler` | Filtering and wrapping rules | `sg_bindings.samplers[]` |
| `sg_shader` | `sg_make_shader` | Compiled program plus its interface description | Pipeline |
| `sg_pipeline` | `sg_make_pipeline` | Shader + vertex layout + all fixed-function state | `sg_apply_pipeline` |

The image/view/sampler split is the biggest difference from OpenGL. In GL, `glBindTexture` bundles storage, format, filtering, and wrapping into one object. In sokol you compose them:

```c
sg_image img = sg_make_image(&(sg_image_desc){
    .width = 256, .height = 256,
    .pixel_format = SG_PIXELFORMAT_RGBA8,
    .data = SG_RANGE(pixels),
});
sg_view tex = sg_make_view(&(sg_view_desc){ .texture = { .image = img } });
sg_sampler smp = sg_make_sampler(&(sg_sampler_desc){
    .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR,
    .mipmap_filter = SG_FILTER_LINEAR,
    .wrap_u = SG_WRAP_REPEAT, .wrap_v = SG_WRAP_REPEAT,
});
```

One image can back several views: a texture view for sampling, a color-attachment view for rendering, and another texture view for a different mip range. That is how you render to a texture without a separate "framebuffer object".

Buffers are just data plus usage flags:

```c
sg_buffer vbuf = sg_make_buffer(&(sg_buffer_desc){ .data = SG_RANGE(vertices) });
sg_buffer ibuf = sg_make_buffer(&(sg_buffer_desc){
    .usage = { .index_buffer = true },
    .data = SG_RANGE(indices),
});
```

## The frame

A frame is a sequence of passes. Each pass has load/store actions, one or more color attachments (or a swapchain), and optional depth-stencil. Inside a pass you apply a pipeline, apply bindings, apply uniforms, and draw.

```c
sg_begin_pass(&(sg_pass){
    .action = {
        .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                       .clear_value = { 0.05f, 0.06f, 0.08f, 1.0f } },
        .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f },
    },
    .swapchain = sglue_swapchain(),
});
sg_apply_pipeline(pip);
sg_apply_bindings(&(sg_bindings){
    .vertex_buffers[0] = vbuf,
    .index_buffer = ibuf,
    .views[0] = tex,
    .samplers[0] = smp,
});
sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &params, .size = sizeof(params) });
sg_draw(0, num_indices, 1);
sg_end_pass();
sg_commit();
```

Four details cause most beginner bugs:

- **Bindings do not survive a pipeline change.** `sg_apply_pipeline` invalidates bindings, even if the new pipeline has the same layout. Apply bindings after every pipeline.
- **`sg_apply_uniforms` takes an exact size.** The range size must equal the uniform block size declared in the shader desc. The generated header gives you a struct with exactly that size; use it.
- **`sg_draw(base, count, instances)` is the only draw call.** Indexed vs non-indexed comes from the pipeline's `index_type`. Instanced rendering is the third argument.
- **`sg_commit` ends the frame.** It is not optional and not per pass. Forgetting it produces a frame that looks one frame stale or never presents.

For an offscreen pass, replace `.swapchain` with explicit attachment views:

```c
sg_begin_pass(&(sg_pass){
    .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                               .clear_value = { 0, 0, 0, 1 } } },
    .attachments = { .colors[0] = color_view, .depth_stencil = depth_view },
});
```

The images behind those views must have been created with the matching usage flags: `.usage.color_attachment` or `.usage.depth_stencil_attachment`. sokol validates this and panics if you get it wrong, which is a feature.

## Pipelines are the whole state

A pipeline bakes together everything OpenGL would have set with twenty calls:

```c
pip = sg_make_pipeline(&(sg_pipeline_desc){
    .shader = shd,
    .layout = {
        .buffers[0].stride = sizeof(vertex_t),
        .attrs = {
            [ATTR_prog_a_pos]    = { .offset = offsetof(vertex_t, pos),
                                     .format = SG_VERTEXFORMAT_FLOAT3 },
            [ATTR_prog_a_normal] = { .offset = offsetof(vertex_t, normal),
                                     .format = SG_VERTEXFORMAT_FLOAT3 },
        },
    },
    .index_type = SG_INDEXTYPE_UINT16,
    .cull_mode = SG_CULLMODE_BACK,
    .face_winding = SG_FACEWINDING_CCW,
    .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    .colors[0] = { .blend = {
        .enabled = true,
        .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
        .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
    }},
});
```

Two defaults bite people coming from GL. Face winding defaults to **clockwise**, while LearnOpenGL and most modeling tools use counter-clockwise. Depth compare defaults to **always** with writes **off**. Set both explicitly.

## Shaders: write one file, get a header

sokol does not compile GLSL at runtime on every backend. The supported path is `sokol-shdc`, a shader compiler and code generator. You write annotated Vulkan-style GLSL:

```glsl
@vs vs
layout(location=0) in vec3 a_pos;
layout(binding=0, std140) uniform vs_params { mat4 mvp; };
void main() { gl_Position = mvp * vec4(a_pos, 1.0); }
@end

@fs fs
out vec4 frag_color;
void main() { frag_color = vec4(1.0); }
@end

@program triangle vs fs
```

Then:

```bash
tools/sokol-shdc -i shader.glsl -o shader.glsl.h \
    -l glsl430:hlsl5:metal_macos:wgsl -f sokol
```

The generated header contains the per-backend shader sources, a `sg_shader_desc` for each backend, the CPU-side uniform structs, and the binding constants:

- `ATTR_<prog>_<attr>` for vertex attribute locations,
- `UB_<block>` for uniform block slots,
- `VIEW_<uniform>` and `SMP_<uniform>` for texture and sampler bindings,
- `<prog>_shader_desc(sg_query_backend())` to create the shader,
- `struct <block>_t` with exactly the std140 layout.

Use those constants instead of hard-coded numbers. `sg_apply_uniforms(UB_vs_params, ...)` cannot drift out of sync with the shader because both come from the same file.

The Vulkan-style rules matter: separate `texture2D` and `sampler` uniforms, explicit `layout(binding=N, std140)` on uniform blocks, and no combined `sampler2D` declarations. In exchange, the same shader source produces GLSL, HLSL, Metal, and WGSL.

## Immutability and uploads

The 2026 API made resources immutable by default, which maps better to modern APIs and avoids hidden synchronization.

- Pass data at creation (`sg_make_buffer`, `sg_make_image`). That data never changes.
- For data you build once but in pieces, create with `.usage.write_unsealed = true`, call `sg_write_buffer_unsealed()` as needed, then `sg_seal_buffer()`.
- For per-frame data, create with `.usage.write_transient = true` and call `sg_write_buffer_transient()`. The data is expected to be consumed in the same frame and does not survive to the next.
- Copies use `sg_copy_buffer_to_buffer`, `sg_copy_buffer_to_image`, and `sg_copy_image_to_image`; staging buffers opt in with `.usage.staging_buffer`.

If you are porting a tutorial that calls `sg_update_buffer`, that function no longer exists. The replacement is a transient write plus a buffer created for that purpose.

## The util shelf

The core headers are deliberately small; the optional utilities live in `util/` in the sokol repo:

| Header | Use it for |
|---|---|
| `sokol_glue.h` | `sglue_environment()` and `sglue_swapchain()`, the app-to-gfx bridge. |
| `sokol_log.h` | `slog_func`, the logger that makes sokol report errors. |
| `sokol_time.h` | `stm_now`, `stm_laptime`, `stm_sec` for frame timing. |
| `sokol_gl.h` | Immediate-mode drawing with a matrix stack; great for debug geometry. |
| `sokol_debugtext.h` | Retro bitmap text overlay (`sdtx_printf`). |
| `sokol_imgui.h` | Dear ImGui backend, including input forwarding. |
| `sokol_gfx_imgui.h` | Live inspector for sokol resources and captures. |
| `sokol_shape.h` | Generate plane/box/sphere/cylinder/torus meshes and layouts. |
| `sokol_fetch.h` | Async file loading on a worker thread. |
| `sokol_audio.h` | Push-model audio. |
| `sokol_args.h` | Command-line and URL argument parsing. |
| `sokol_framebuffer.h` | Lazy offscreen target management. |
| `sokol_letterbox.h` | Letterboxed viewport computation. |

The examples in this guide use only `sokol_app`, `sokol_gfx`, `sokol_glue`, and `sokol_log`, plus a small `common/` math and mesh layer that stands in for the helper classes LearnOpenGL writes.

## Debugging

sokol has no `glGetError` culture. Instead:

- Always set `.logger.func = slog_func`. Without a logger, failures are silent.
- The validation layer checks resource usage, binding completeness, attachment formats, and uniform sizes, then panics with a specific message. Read the message; it names the rule.
- `sg_push_debug_group("Shadow pass")` and `sg_pop_debug_group()` label command ranges for captures.
- `sokol_gfx_imgui.h` gives you a live inspector: every buffer, image, view, pipeline, pass, and draw with its state.
- `sg_query_features()` and `sg_query_limits()` tell you what the current backend supports, instead of guessing from a GL version string.

## How to read a sokol header

Each header is laid out the same way, and the first two thirds are documentation:

1. **The overview block** at the top explains what the header does, what it deliberately does not do, the step-by-step API flow, and the compile-time options. Read this once per header; it is the tutorial.
2. **The "how to use" comments** before each struct and enum give defaults, units, and validation rules. Defaults matter: depth compare starts at `ALWAYS`, face winding at `CW`, and bindings do not survive a pipeline change.
3. **The API declarations** are grouped by resource, then by pass and draw calls. The ordering is the intended lifecycle.
4. **The implementation** sits behind `SOKOL_IMPL` at the bottom. You rarely need to read it, but when a validation message names a rule, the check is a `_SG_VALIDATE` near the call, and the comment above it explains the intent.

The headers are also a design document. `sokol_gfx.h` argues for immutable resources, explicit passes, and one pipeline per state; `sokol_app.h` argues for callbacks instead of a main loop you own. Reading those arguments is more useful than memorizing function names, because the same reasoning transfers to Vulkan, Metal, and WebGPU.

## OpenGL habit to sokol equivalent

| OpenGL habit | sokol equivalent |
|---|---|
| `glGenBuffers` / `glBindBuffer` | `sg_make_buffer` once; bind through `sg_bindings`. |
| `glVertexAttribPointer` | Pipeline `.layout.attrs[]` with offset and format. |
| `glGenVertexArrays` | Pipeline layout; there is no VAO. |
| `glCompileShader` at runtime | `sokol-shdc` offline; `sg_make_shader(prog_shader_desc(...))`. |
| `glUniform*` per variable | One `sg_apply_uniforms` per block, exact struct size. |
| `glActiveTexture` + `glBindTexture` | `sg_bindings.views[]` + `.samplers[]`. |
| `glGenFramebuffers` | `sg_make_view` for each attachment; pass takes views. |
| `glEnable` / `glBlendFunc` / `glDepthFunc` | Fields in `sg_pipeline_desc`. |
| `glDrawElements` | `sg_draw(base, count, instances)`. |
| `glGetError` | Logger + validation panic + `sokol_gfx_imgui`. |

## How the three sources fit

Real-Time Rendering describes the pipeline as stages and state, without naming an API. LearnOpenGL shows that state as global switches you flip per draw. sokol's contribution is to make the state an object: the pipeline *is* the state, so the renderer's intent is visible in one struct and cannot leak between draws. The cost is that you must know the full state up front. The benefit is that a draw call's behavior is reproducible from its pipeline object alone.

## If you remember one thing

sokol is not "OpenGL with different names". It is an object graph plus immutable state: create images, look at them through views, filter them with samplers, bake render state into pipelines, and submit passes. Once that clicks, the API is about a dozen calls.
