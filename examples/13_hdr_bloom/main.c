#define SOKOL_IMPL
#define SOKOL_GLCORE
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_log.h"
#include "rg_math.h"
#include "rg_gfx.h"
#include "shader.glsl.h"

typedef struct {
    sg_image img;
    sg_view rt;
    sg_view tex;
    int w, h;
} rt_target;

static sg_pipeline scene_pip, bright_pip, blur_pip, composite_pip;
static rg_mesh cube, plane;
static rt_target hdr, bloom_a, bloom_b;
static sg_image hdr_depth;
static sg_view hdr_depth_view;
static sg_sampler linear_smp, clamp_smp;
static scene_vs_params_t vs_params;
static scene_fs_params_t fs_params;
static bright_params_t bright_params;
static blur_params_t blur_params;
static composite_params_t comp_params;

static rt_target make_rt(int w, int h, sg_pixel_format fmt) {
    rt_target t = { .w = w, .h = h };
    t.img = sg_make_image(&(sg_image_desc){
        .width = w, .height = h, .pixel_format = fmt,
        .usage = { .color_attachment = true },
    });
    t.rt = sg_make_view(&(sg_view_desc){ .color_attachment = { .image = t.img } });
    t.tex = sg_make_view(&(sg_view_desc){ .texture = { .image = t.img } });
    return t;
}

static void destroy_rt(rt_target* t) {
    sg_destroy_view(t->rt);
    sg_destroy_view(t->tex);
    sg_destroy_image(t->img);
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    cube = rg_make_cube_mesh(1.0f);
    plane = rg_make_plane_mesh(20.0f, 1);

    int w = sapp_width(), h = sapp_height();
    hdr = make_rt(w, h, SG_PIXELFORMAT_RGBA16F);
    hdr_depth = sg_make_image(&(sg_image_desc){
        .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_DEPTH,
        .usage = { .depth_stencil_attachment = true },
    });
    hdr_depth_view = sg_make_view(&(sg_view_desc){ .depth_stencil_attachment = { .image = hdr_depth } });
    bloom_a = make_rt(w / 2, h / 2, SG_PIXELFORMAT_RGBA16F);
    bloom_b = make_rt(w / 2, h / 2, SG_PIXELFORMAT_RGBA16F);

    linear_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
    });
    clamp_smp = linear_smp;

    sg_shader scene_shd = sg_make_shader(scene_shader_desc(sg_query_backend()));
    scene_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = scene_shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH,
                   .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .colors[0] = { .pixel_format = SG_PIXELFORMAT_RGBA16F },
    });

    sg_shader bright_shd = sg_make_shader(bright_shader_desc(sg_query_backend()));
    bright_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = bright_shd,
        .depth = { .pixel_format = SG_PIXELFORMAT_NONE },
        .colors[0] = { .pixel_format = SG_PIXELFORMAT_RGBA16F },
    });

    sg_shader blur_shd = sg_make_shader(blur_shader_desc(sg_query_backend()));
    blur_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = blur_shd,
        .depth = { .pixel_format = SG_PIXELFORMAT_NONE },
        .colors[0] = { .pixel_format = SG_PIXELFORMAT_RGBA16F },
    });

    sg_shader comp_shd = sg_make_shader(composite_shader_desc(sg_query_backend()));
    composite_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = comp_shd,
        .colors[0] = { .pixel_format = SG_PIXELFORMAT_RGBA8 },
    });

    bright_params.params[0] = 1.0f;
    bright_params.params[1] = 0.5f;
    comp_params.params[0] = 1.0f;
    comp_params.params[1] = 0.35f;
}

static void draw_scene(const rg_mesh* m, m4 model, v3 base, v3 emissive, float strength) {
    memcpy(vs_params.mvp, m4_mul(
        m4_mul(m4_perspective(50.0f * RG_DEG2RAD, sapp_widthf() / sapp_heightf(), 0.1f, 100.0f),
               m4_look_at(v3f(0, 2.0f, 6.5f), v3f(0, 1.0f, 0), v3f(0, 1, 0))),
        model).m, sizeof(vs_params.mvp));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
    fs_params.base_color[0] = base.x; fs_params.base_color[1] = base.y;
    fs_params.base_color[2] = base.z; fs_params.base_color[3] = 1.0f;
    fs_params.emissive[0] = emissive.x; fs_params.emissive[1] = emissive.y;
    fs_params.emissive[2] = emissive.z; fs_params.emissive[3] = strength;
    sg_apply_bindings(&(sg_bindings){ .vertex_buffers[0] = m->vbuf, .index_buffer = m->ibuf });
    sg_apply_uniforms(UB_scene_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_scene_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(m);
}

static void fullscreen_pass(sg_pipeline pip, sg_view tex, sg_sampler smp, int ub_slot,
                            const void* params, size_t size, sg_view rt) {
    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0,0,0,1} } },
        .attachments = { .colors[0] = rt },
    });
    sg_apply_pipeline(pip);
    sg_apply_bindings(&(sg_bindings){ .views[0] = tex, .samplers[0] = smp });
    if (params) sg_apply_uniforms(ub_slot, &(sg_range){ .ptr = params, .size = size });
    sg_draw(0, 3, 1);
    sg_end_pass();
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;

    // 1. HDR scene
    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0,0,0,1} },
                    .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f } },
        .attachments = { .colors[0] = hdr.rt, .depth_stencil = hdr_depth_view },
    });
    sg_apply_pipeline(scene_pip);
    draw_scene(&plane, m4_scale(v3f(1,1,1)), v3f(0.12f, 0.12f, 0.14f), v3f(0,0,0), 0.0f);
    draw_scene(&cube, m4_model(v3f(-1.6f, 0.6f, 0.0f), v3f(0, t, 0), v3f(0.6f,0.6f,0.6f)),
               v3f(0.2f, 0.2f, 0.2f), v3f(4.0f, 1.2f, 0.3f), 1.0f);
    draw_scene(&cube, m4_model(v3f(0.0f, 0.6f, 0.4f), v3f(0, t * 1.3f, 0), v3f(0.6f,0.6f,0.6f)),
               v3f(0.2f, 0.2f, 0.2f), v3f(0.4f, 1.5f, 4.0f), 1.0f);
    draw_scene(&cube, m4_model(v3f(1.6f, 0.6f, -0.2f), v3f(0, t * 0.7f, 0), v3f(0.6f,0.6f,0.6f)),
               v3f(0.2f, 0.2f, 0.2f), v3f(1.2f, 3.0f, 0.4f), 1.0f);
    sg_end_pass();

    // 2. bright pass at half resolution
    fullscreen_pass(bright_pip, hdr.tex, clamp_smp, UB_bright_params,
                    &bright_params, sizeof(bright_params), bloom_a.rt);

    // 3. separable blur, twice per direction
    for (int i = 0; i < 2; i++) {
        blur_params.params[0] = 1.0f; blur_params.params[1] = 0.0f;
        blur_params.params[2] = 1.0f / (float)bloom_a.w;
        blur_params.params[3] = 1.0f / (float)bloom_a.h;
        fullscreen_pass(blur_pip, bloom_a.tex, clamp_smp, UB_blur_params,
                        &blur_params, sizeof(blur_params), bloom_b.rt);
        blur_params.params[0] = 0.0f; blur_params.params[1] = 1.0f;
        fullscreen_pass(blur_pip, bloom_b.tex, clamp_smp, UB_blur_params,
                        &blur_params, sizeof(blur_params), bloom_a.rt);
    }

    // 4. composite to the swapchain
    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0,0,0,1} } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(composite_pip);
    sg_apply_bindings(&(sg_bindings){
        .views = { [VIEW_hdr_tex] = hdr.tex, [VIEW_bloom_tex] = bloom_a.tex },
        .samplers = { [SMP_hdr_smp] = linear_smp, [SMP_bloom_smp] = linear_smp },
    });
    sg_apply_uniforms(UB_composite_params, &(sg_range){ .ptr = &comp_params, .size = sizeof(comp_params) });
    sg_draw(0, 3, 1);
    sg_end_pass();
    sg_commit();
}

static void event(const sapp_event* ev) {
    if (ev->type == SAPP_EVENTTYPE_KEY_DOWN && ev->key_code == SAPP_KEYCODE_ESCAPE) sapp_request_quit();
}

static void cleanup(void) {
    destroy_rt(&hdr); destroy_rt(&bloom_a); destroy_rt(&bloom_b);
    sg_shutdown();
}

sapp_desc sokol_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    return (sapp_desc){
        .init_cb = init, .frame_cb = frame, .event_cb = event, .cleanup_cb = cleanup,
        .width = 1000, .height = 700,
        .window_title = "Sokol 13 - HDR and Bloom",
        .logger.func = slog_func,
    };
}
