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
    sg_image color;
    sg_image depth;
    sg_view color_rt;
    sg_view color_tex;
    sg_view depth_view;
    int w, h;
} target;

static sg_pipeline scene_pip, post_pip;
static rg_mesh cube;
static target rt;
static vs_params_t vs_params;
static fs_params_t fs_params;
static post_params_t post_params;
static sg_sampler scene_smp;

static target make_target(int w, int h) {
    target t = { .w = w, .h = h };
    t.color = sg_make_image(&(sg_image_desc){
        .width = w, .height = h,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .usage = { .color_attachment = true },
    });
    t.depth = sg_make_image(&(sg_image_desc){
        .width = w, .height = h,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .usage = { .depth_stencil_attachment = true },
    });
    t.color_rt = sg_make_view(&(sg_view_desc){ .color_attachment = { .image = t.color } });
    t.color_tex = sg_make_view(&(sg_view_desc){ .texture = { .image = t.color } });
    t.depth_view = sg_make_view(&(sg_view_desc){ .depth_stencil_attachment = { .image = t.depth } });
    return t;
}

static void destroy_target(target* t) {
    sg_destroy_view(t->color_rt);
    sg_destroy_view(t->color_tex);
    sg_destroy_view(t->depth_view);
    sg_destroy_image(t->color);
    sg_destroy_image(t->depth);
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    cube = rg_make_cube_mesh(1.0f);
    rt = make_target(sapp_width(), sapp_height());

    sg_shader scene_shd = sg_make_shader(scene_shader_desc(sg_query_backend()));
    scene_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = scene_shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .colors[0] = { .pixel_format = SG_PIXELFORMAT_RGBA8 },
    });

    sg_shader post_shd = sg_make_shader(post_shader_desc(sg_query_backend()));
    post_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = post_shd,
        .colors[0] = { .pixel_format = SG_PIXELFORMAT_RGBA8 },
    });
    fs_params.light_dir[0] = -0.5f; fs_params.light_dir[1] = -1.0f;
    fs_params.light_dir[2] = -0.4f; fs_params.light_dir[3] = 0.0f;
    post_params.params[1] = 1.0f;
    scene_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
    });
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;
    float aspect = sapp_widthf() / sapp_heightf();
    if (sapp_width() != rt.w || sapp_height() != rt.h) {
        destroy_target(&rt);
        rt = make_target(sapp_width(), sapp_height());
    }

    m4 model = m4_model(v3f(0, 0, 0), v3f(t * 0.5f, t * 0.8f, 0), v3f(1, 1, 1));
    m4 mvp = m4_mul(m4_perspective(50.0f * RG_DEG2RAD, aspect, 0.1f, 50.0f),
                    m4_mul(m4_look_at(v3f(0, 0.8f, 4.5f), v3f(0, 0, 0), v3f(0, 1, 0)), model));
    memcpy(vs_params.mvp, mvp.m, sizeof(vs_params.mvp));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
    post_params.params[0] = t;

    // pass 1: scene into the offscreen target
    sg_begin_pass(&(sg_pass){
        .action = {
            .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.08f, 0.10f, 0.15f, 1.0f } },
            .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f },
        },
        .attachments = { .colors[0] = rt.color_rt, .depth_stencil = rt.depth_view },
    });
    sg_apply_pipeline(scene_pip);
    sg_apply_bindings(&(sg_bindings){ .vertex_buffers[0] = cube.vbuf, .index_buffer = cube.ibuf });
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(&cube);
    sg_end_pass();

    // pass 2: fullscreen effect into the swapchain
    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0,0,0,1 } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(post_pip);
    sg_apply_bindings(&(sg_bindings){
        .views[VIEW_scene_tex] = rt.color_tex,
        .samplers[SMP_scene_smp] = scene_smp,
    });
    sg_apply_uniforms(UB_post_params, &(sg_range){ .ptr = &post_params, .size = sizeof(post_params) });
    sg_draw(0, 3, 1);
    sg_end_pass();
    sg_commit();
}

static void event(const sapp_event* ev) {
    if (ev->type == SAPP_EVENTTYPE_KEY_DOWN && ev->key_code == SAPP_KEYCODE_ESCAPE) sapp_request_quit();
}

static void cleanup(void) {
    destroy_target(&rt);
    sg_shutdown();
}

sapp_desc sokol_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    return (sapp_desc){
        .init_cb = init, .frame_cb = frame, .event_cb = event, .cleanup_cb = cleanup,
        .width = 900, .height = 640,
        .window_title = "Sokol 08 - Offscreen Framebuffers",
        .logger.func = slog_func,
    };
}
