#define SOKOL_IMPL
#define SOKOL_GLCORE
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_log.h"
#include "shader.glsl.h"

static sg_pipeline pip;
static sg_bindings bind;
static struct { float mvp[16]; } params;

static const float vertices[] = {
    // positions        // colors
    -0.5f, -0.5f, 0.0f,  1.0f, 0.0f, 0.0f,
     0.5f, -0.5f, 0.0f,  0.0f, 1.0f, 0.0f,
     0.0f,  0.5f, 0.0f,  0.0f, 0.0f, 1.0f,
};

static void init(void) {
    sg_setup(&(sg_desc){
        .environment = sglue_environment(),
        .logger.func = slog_func,
    });
    sg_buffer vbuf = sg_make_buffer(&(sg_buffer_desc){ .data = SG_RANGE(vertices) });
    sg_shader shd = sg_make_shader(triangle_shader_desc(sg_query_backend()));
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = {
            .attrs = {
                [ATTR_triangle_a_pos].format = SG_VERTEXFORMAT_FLOAT3,
                [ATTR_triangle_a_color].format = SG_VERTEXFORMAT_FLOAT3,
            },
        },
    });
    bind = (sg_bindings){ .vertex_buffers[0] = vbuf };
    for (int i = 0; i < 16; i++) params.mvp[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

static void frame(void) {
    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.1f, 0.1f, 0.12f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(pip);
    sg_apply_bindings(&bind);
    sg_apply_uniforms(0, &(sg_range){ .ptr = &params, .size = sizeof(params) });
    sg_draw(0, 3, 1);
    sg_end_pass();
    sg_commit();
}

static void cleanup(void) {
    sg_shutdown();
}

sapp_desc sokol_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    return (sapp_desc){
        .init_cb = init,
        .frame_cb = frame,
        .cleanup_cb = cleanup,
        .width = 800, .height = 600,
        .window_title = "Sokol 01 - Hello Triangle",
        .logger.func = slog_func,
    };
}
