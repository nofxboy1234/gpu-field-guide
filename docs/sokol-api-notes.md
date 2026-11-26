# sokol API notes (pinned to commit 09558a1, 21 Nov 2026)

These are the facts the guide is allowed to state. sokol is header-only C (also C++ clean).
Current API differs from pre-2025 tutorials: `sg_update_buffer`/`sg_append_buffer` are gone,
images/views/samplers are separate objects, and buffers are immutable unless created for writing.
Source: headers in `vendor/sokol/` (sokol_app.h 15k lines, sokol_gfx.h 31k lines).

## Build model
- One C file per app defines the implementations before including headers:
  `#define SOKOL_IMPL` then `#define SOKOL_GLCORE` (or SOKOL_D3D11 / SOKOL_METAL / SOKOL_VULKAN / SOKOL_WGPU / SOKOL_GLES3 / SOKOL_DUMMY_BACKEND), then include `sokol_app.h`, `sokol_gfx.h`, `sokol_glue.h`, `sokol_log.h`.
- Backend is selected at compile time; shaders are provided per backend by a sokol-shdc generated header.
- `sokol_main(int argc, char* argv[])` returns `sapp_desc`. sokol_app owns `main()`.
- Link on Linux: `-lX11 -lGL -lXcursor -lXi -lm -ldl -lpthread` (also `-D_POSIX_C_SOURCE=200809L` with `-std=c11`).

## sokol_app.h — window, input, frame loop
- `sapp_desc`: `.width`, `.height`, `.window_title`, `.sample_count`, `.depth_format`, `.srgb`, `.swap_interval`, `.high_dpi`, `.fullscreen`, `.init_cb`, `.frame_cb`, `.cleanup_cb`, `.event_cb`, `.logger.func = slog_func`, optional `.user_data` + `*_userdata_cb`.
- Callbacks: `init_cb` runs once after the 3D context exists; `frame_cb` once per frame (do not loop inside it); `cleanup_cb` before the context dies (call `sg_shutdown()` there).
- Sizes: `sapp_width()/sapp_height()` are drawable pixels; `sapp_dpi_scale()` for UI sizing; `sapp_frame_duration()` seconds (smoothed), `sapp_frame_count()`.
- Input: `event_cb(const sapp_event*)`. Fields include `.type`, `.key_code`, `.char_code`, `.modifiers`, `.mouse_x/.mouse_y`, `.mouse_dx/.mouse_dy`, `.scroll_y`, `.window_width/.window_height`, `.framebuffer_width/.framebuffer_height`.
- Event types: `SAPP_EVENTTYPE_KEY_DOWN/KEY_UP`, `MOUSE_MOVE`, `MOUSE_BUTTON_DOWN/UP`, `MOUSE_SCROLL`, `RESIZED`, `FOCUSED/UNFOCUSED`, `TOUCHES_BEGAN/MOVED/ENDED`, `CHAR`.
- Keys: `SAPP_KEYCODE_W/A/S/D`, `SAPP_KEYCODE_ESCAPE`, `SAPP_KEYCODE_LEFT_SHIFT`, arrows, F1..F12, etc. Mouse buttons: `SAPP_MOUSEBUTTON_LEFT/RIGHT/MIDDLE`.
- `sapp_lock_mouse(true)` + `sapp_mouse_locked()` for FPS-style look; `sapp_request_quit()`; `sapp_set_window_title()`.
- sokol_app only creates the window/context. It does not render. Pair it with sokol_gfx through `sglue_environment()` and `sglue_swapchain()`.

## sokol_gfx.h — the core object model
Setup:
```c
sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
...
sg_shutdown();
```
Per frame:
```c
sg_begin_pass(&(sg_pass){ .action = {...}, .swapchain = sglue_swapchain() });
sg_apply_pipeline(pip);
sg_apply_bindings(&bnd);
sg_apply_uniforms(ub_slot, &(sg_range){ .ptr = &params, .size = sizeof(params) });
sg_draw(base_element, num_elements, num_instances);
sg_end_pass();
sg_commit();
```
Objects (all created once, usually in init):
- `sg_buffer` via `sg_make_buffer(&(sg_buffer_desc){ .data = SG_RANGE(data) })`. Usage flags in `.usage`: `.vertex_buffer` (default true), `.index_buffer`, `.storage_buffer`, `.indirect_buffer`, `.copy_src`, `.copy_dst`, and write modes.
- `sg_image` via `sg_make_image`: `.width`, `.height`, `.num_slices`, `.num_mipmaps`, `.pixel_format`, `.sample_count`, `.data`, `.usage` flags (`.color_attachment`, `.depth_stencil_attachment`, `.resolve_attachment`, `.storage_image`, ...). Images are not sampled directly.
- `sg_view` via `sg_make_view`: `.texture = { .image, .mip_levels = {base,count}, .slices = {base,count} }` for sampling; `.color_attachment = {.image,...}`, `.depth_stencil_attachment`, `.resolve_attachment`. Bind texture views in `sg_bindings.views[]`.
- `sg_sampler` via `sg_make_sampler`: `.min_filter`, `.mag_filter`, `.mipmap_filter`, `.wrap_u/.wrap_v/.wrap_w`, `.compare` (for shadow samplers), `.max_anisotropy`, `.min_lod/.max_lod`. Bind in `sg_bindings.samplers[]`.
- `sg_shader` via `sg_make_shader(desc)` — use the sokol-shdc generated `*_shader_desc(sg_query_backend())`.
- `sg_pipeline` via `sg_make_pipeline`: `.shader`, `.layout` (`.buffers[]`, `.attrs[]` with formats/offsets), `.primitive_type`, `.index_type`, `.cull_mode`, `.face_winding` (default CW), `.depth` (`.compare`, `.write_enabled`), `.stencil`, `.colors[]` (`.pixel_format`, `.blend`), `.sample_count`.
- `sg_apply_bindings`: `.vertex_buffers[]`, `.vertex_buffer_offsets[]`, `.index_buffer`, `.index_buffer_offset`, `.views[]`, `.samplers[]`.
- `sg_apply_uniforms(ub_slot, &range)`: slot is the index in the generated shader desc; `range.size` must equal the uniform block size exactly.
- Draw: `sg_draw(base, count, instances)`; `sg_draw_ex` adds base vertex/instance; `sg_draw_indirect(buf, offset)` where supported.
- Compute: `sg_begin_pass(&(sg_pass){.compute=true})`, `sg_dispatch(x,y,z)`; not supported on the GL backend.
- Debug: `sg_push_debug_group("Shadow pass")`, `sg_pop_debug_group()`, `sokol_gfx_imgui.h` capture UI.
- Queries: `sg_query_backend()`, `sg_query_features()`, `sg_query_limits()`, `sg_query_pixelformat()`.

Immutability and uploads (2026 API):
- Data passed in `sg_make_buffer`/`sg_make_image` is immutable afterwards.
- Create with `.usage.write_unsealed = true`, call `sg_write_buffer_unsealed()` / `sg_write_image_unsealed()`, then `sg_seal_buffer()` / `sg_seal_image()`.
- Per-frame data: `.usage.write_transient = true` + `sg_write_buffer_transient()` / `sg_write_image_transient()`; data is consumed in the same frame.
- Copies: `sg_copy_buffer_to_buffer`, `sg_copy_buffer_to_image`, `sg_copy_image_to_image`; staging buffers use `.usage.staging_buffer`.
- Old `sg_update_buffer`/`sg_append_buffer` no longer exist.

## Offscreen passes
```c
sg_begin_pass(&(sg_pass){
  .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                             .clear_value = {0,0,0,1} } },
  .attachments = { .colors[0] = color_view, .depth_stencil = depth_view },
});
```
Attachment images must have been created with the matching usage flag. MSAA uses `sample_count > 1` plus a resolve view; sokol resolves at pass end.

## sokol-shdc — shader compiler / code generator
- Input is annotated Vulkan-style GLSL:
```
@vs vs
layout(location=0) in vec3 a_pos;
layout(binding=0, std140) uniform vs_params { mat4 mvp; };
...
@end

@fs fs
...
@end

@program triangle vs fs
```
- Separate `texture2D` + `sampler` uniforms (Vulkan style), with `layout(binding=N)`; combined `sampler2D` is not used.
- Command used in this project:
  `tools/sokol-shdc -i shader.glsl -o shader.glsl.h -l glsl430:hlsl5:metal_macos:wgsl -f sokol`
- Output header must be included after `sokol_gfx.h`. It defines:
  - `ATTR_<prog>_<attr>` vertex attribute locations,
  - `UB_<prog>_<block>` uniform block slot indices,
  - `VIEW_<prog>_<name>` / `SMP_<prog>_<name>` binding slots,
  - `struct <block>_t` CPU-side std140 structs,
  - `const sg_shader_desc* <prog>_shader_desc(sg_backend)`.
- Use `shader_desc(sg_query_backend())` at init.

## util headers (brief)
- `sokol_glue.h`: `sglue_environment()`, `sglue_swapchain()` bridge sapp -> sg.
- `sokol_log.h`: `slog_func` logger callback.
- `sokol_time.h`: `stm_setup()`, `stm_now()`, `stm_laptime()`, `stm_sec()/ms()/us()/ns()`.
- `sokol_gl.h` (util/): immediate-mode OpenGL-1.x-style drawing on top of sokol_gfx: `sgl_setup`, `sgl_defaults`, `sgl_begin_triangles/quads/lines`, `sgl_vertex3f`, `sgl_texcoord2f`, `sgl_end`, `sgl_draw`, matrix stack (`sgl_matrix_mode_modelview`, `sgl_push_matrix`, `sgl_translate`, `sgl_perspective`). Useful for debug drawing.
- `sokol_debugtext.h` (util/): 8-bit style text overlay (`sdtx_printf`, `sdtx_draw`).
- `sokol_imgui.h` (util/): Dear ImGui backend (`simgui_setup`, `simgui_new_frame`, `simgui_handle_event`, `simgui_draw`).
- `sokol_shape.h` (util/): generate plane/box/sphere/cylinder/torus vertex+index buffers and matching layouts.
- `sokol_fetch.h`: async file loading with a worker thread; `sfetch_send`, `sfetch_dowork`, callbacks.
- `sokol_audio.h`: push-model audio (`saudio_setup`, `saudio_push`).
- `sokol_args.h`: command-line/URL argument parsing (`sargs_setup`, `sargs_exists`, `sargs_get`).
- `sokol_framebuffer.h` (util/): lazy offscreen render-target helper (`sfb_make_framebuffer`, `sfb_render`).
- `sokol_letterbox.h` (util/): `slbx_letterbox()` computes a letterboxed viewport.
- `sokol_cmdbuf.h` (util/): record and replay sokol_gfx command buffers.
- `sokol_color.h`: color helpers/palettes.

## Gotchas worth teaching
- sokol_gfx holds no global GL state you manage; a pipeline object is the entire render state.
- Bindings are not sticky across `sg_apply_pipeline`; re-apply bindings after every pipeline switch.
- Vertex attribute locations come from the generated `ATTR_*` constants; the `.layout.attrs[]` array is indexed by those constants.
- sokol's NDC/window conventions: use the projection helpers in `common/rg_math.h`; GL clip space is -1..1 in z, sokol-shdc's GLSL430 target matches that. (D3D/Metal differ; sokol-shdc handles shader-side, but your projection matrix is yours.)
- Default face winding in sokol_gfx is CW; LearnOpenGL uses CCW. Set `.face_winding = SG_FACEWINDING_CCW` when porting.
- Default depth compare is ALWAYS and depth write is off; set `.depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true }`.
- Texture sampling needs both a view and a sampler; there is no `glBindTexture`.
- The GL backend has no compute; check `sg_query_features().compute`.
