#define SOKOL_IMPL
#define SOKOL_GLCORE
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_log.h"
#include "rg_math.h"
#include "rg_gfx.h"
#include "rg_camera.h"
#include "shader.glsl.h"

static sg_pipeline pip;
static rg_mesh sphere, plane, cube;
static rg_camera cam;
static vs_params_t vs_params;
static fs_params_t fs_params;

static void draw(const rg_mesh* m, m4 model, v3 base, bool emissive) {
    memcpy(vs_params.model, model.m, sizeof(vs_params.model));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
    fs_params.base_color[0] = base.x; fs_params.base_color[1] = base.y;
    fs_params.base_color[2] = base.z; fs_params.base_color[3] = 1.0f;
    fs_params.params[0] = 64.0f;
    fs_params.params[1] = emissive ? 1.0f : 0.0f;
    sg_apply_bindings(&(sg_bindings){ .vertex_buffers[0] = m->vbuf, .index_buffer = m->ibuf });
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(m);
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    sphere = rg_make_sphere_mesh(1.0f, 48, 32);
    plane = rg_make_plane_mesh(14.0f, 1);
    cube = rg_make_cube_mesh(0.25f);
    cam = rg_camera_make(v3f(0, 1.6f, 5.5f), 0.0f, -0.15f, 4.0f);

    sg_shader shd = sg_make_shader(lighting_shader_desc(sg_query_backend()));
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
    fs_params.light_color[0] = 1.0f; fs_params.light_color[1] = 0.95f;
    fs_params.light_color[2] = 0.85f; fs_params.light_color[3] = 1.0f;
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;
    float aspect = sapp_widthf() / sapp_heightf();
    v3 light = v3f(2.5f + sinf(t) * 1.5f, 2.5f, 3.0f + cosf(t) * 1.0f);

    memcpy(vs_params.view, rg_camera_view(&cam).m, sizeof(vs_params.view));
    memcpy(vs_params.proj, m4_perspective(55.0f * RG_DEG2RAD, aspect, 0.1f, 100.0f).m,
           sizeof(vs_params.proj));
    fs_params.light_pos[0] = light.x; fs_params.light_pos[1] = light.y;
    fs_params.light_pos[2] = light.z; fs_params.light_pos[3] = 1.0f;
    fs_params.view_pos[0] = cam.pos.x; fs_params.view_pos[1] = cam.pos.y;
    fs_params.view_pos[2] = cam.pos.z; fs_params.view_pos[3] = 1.0f;

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.04f, 0.05f, 0.07f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(pip);

    draw(&plane, m4_model(v3f(0, -1, 0), v3f(0, 0, 0), v3f(1, 1, 1)), v3f(0.35f, 0.35f, 0.38f), false);
    draw(&sphere, m4_model(v3f(0, 0, 0), v3f(0, 0, 0), v3f(1, 1, 1)), v3f(0.75f, 0.30f, 0.22f), false);
    draw(&cube, m4_model(light, v3f(0, 0, 0), v3f(1, 1, 1)), v3f(1.0f, 0.95f, 0.8f), true);

    sg_end_pass();
    sg_commit();
}

static void event(const sapp_event* ev) {
    if (ev->type == SAPP_EVENTTYPE_KEY_DOWN) {
        if (ev->key_code == SAPP_KEYCODE_ESCAPE) sapp_request_quit();
        if (ev->key_code == SAPP_KEYCODE_W) rg_camera_move(&cam, 0.4f, 0, 0);
        if (ev->key_code == SAPP_KEYCODE_S) rg_camera_move(&cam, -0.4f, 0, 0);
        if (ev->key_code == SAPP_KEYCODE_A) rg_camera_move(&cam, 0, -0.4f, 0);
        if (ev->key_code == SAPP_KEYCODE_D) rg_camera_move(&cam, 0, 0.4f, 0);
    }
}

static void cleanup(void) { sg_shutdown(); }

sapp_desc sokol_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    return (sapp_desc){
        .init_cb = init, .frame_cb = frame, .event_cb = event, .cleanup_cb = cleanup,
        .width = 1000, .height = 700,
        .window_title = "Sokol 05 - Basic Lighting",
        .logger.func = slog_func,
    };
}
