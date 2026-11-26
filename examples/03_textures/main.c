#define SOKOL_IMPL
#define SOKOL_GLCORE
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_log.h"
#include "rg_math.h"
#include "rg_gfx.h"
#include "shader.glsl.h"

static sg_pipeline pip;
static sg_bindings bind;
static rg_mesh mesh;
static rg_texture checker;
static vs_params_t vs_params;
static fs_params_t fs_params;

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });

    mesh = rg_make_cube_mesh(1.0f);
    checker = rg_make_checker_texture(256, 256, 8,
        (sg_color){ 0.85f, 0.35f, 0.25f, 1.0f },
        (sg_color){ 0.15f, 0.45f, 0.65f, 1.0f });

    sg_shader shd = sg_make_shader(textured_shader_desc(sg_query_backend()));
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });

    bind = (sg_bindings){
        .vertex_buffers[0] = mesh.vbuf,
        .index_buffer = mesh.ibuf,
        .views[VIEW_tex] = checker.view,
        .samplers[SMP_smp] = checker.sampler,
    };
    fs_params.tint[0] = 1.0f; fs_params.tint[1] = 1.0f;
    fs_params.tint[2] = 1.0f; fs_params.tint[3] = 1.0f;
}

static void frame(void) {
    float aspect = sapp_widthf() / sapp_heightf();
    float t = (float)sapp_frame_count() * 0.016f;
    m4 mvp = m4_mul(
        m4_perspective(50.0f * RG_DEG2RAD, aspect, 0.1f, 50.0f),
        m4_mul(m4_look_at(v3f(2.2f, 1.8f, 2.2f), v3f(0, 0, 0), v3f(0, 1, 0)),
               m4_model(v3f(0, 0, 0), v3f(0.2f, t * 0.5f, 0), v3f(1.4f, 1.4f, 1.4f))));
    memcpy(vs_params.mvp, mvp.m, sizeof(vs_params.mvp));

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.06f, 0.07f, 0.09f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(pip);
    sg_apply_bindings(&bind);
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(&mesh);
    sg_end_pass();
    sg_commit();
}

static void cleanup(void) { sg_shutdown(); }

sapp_desc sokol_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    return (sapp_desc){
        .init_cb = init, .frame_cb = frame, .cleanup_cb = cleanup,
        .width = 900, .height = 640,
        .window_title = "Sokol 03 - Textures",
        .logger.func = slog_func,
    };
}
