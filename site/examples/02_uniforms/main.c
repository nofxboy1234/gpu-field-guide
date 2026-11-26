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
static vs_params_t params;
static float elapsed;

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });

    mesh = rg_make_cube_mesh(1.0f);
    bind = (sg_bindings){ .vertex_buffers[0] = mesh.vbuf, .index_buffer = mesh.ibuf };

    sg_shader shd = sg_make_shader(cube_shader_desc(sg_query_backend()));
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
}

static void frame(void) {
    elapsed += (float)sapp_frame_duration();
    float aspect = sapp_widthf() / sapp_heightf();

    m4 model = m4_model(v3f(0, 0, 0), v3f(0, 0, 0), v3f(1, 1, 1));
    m4 view = m4_look_at(v3f(2.5f, 2.0f, 2.5f), v3f(0, 0, 0), v3f(0, 1, 0));
    m4 proj = m4_perspective(60.0f * RG_DEG2RAD, aspect, 0.1f, 100.0f);
    memcpy(params.model, model.m, sizeof(params.model));
    memcpy(params.view, view.m, sizeof(params.view));
    memcpy(params.proj, proj.m, sizeof(params.proj));

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.06f, 0.07f, 0.09f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(pip);
    sg_apply_bindings(&bind);
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &params, .size = sizeof(params) });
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
        .window_title = "Sokol 02 - Uniforms and Transforms",
        .logger.func = slog_func,
    };
}
