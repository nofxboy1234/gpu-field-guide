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
static const v3 light_colors[4] = {
    { 1.0f, 0.25f, 0.20f }, { 0.25f, 1.0f, 0.35f },
    { 0.25f, 0.45f, 1.0f }, { 1.0f, 0.85f, 0.25f },
};

static void draw(const rg_mesh* m, m4 model, bool emissive, v3 ec) {
    memcpy(vs_params.model, model.m, sizeof(vs_params.model));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
    if (emissive) {
        fs_params.dir_dir[3] = 1.0f; // unused, keep block stable
    }
    sg_apply_bindings(&(sg_bindings){ .vertex_buffers[0] = m->vbuf, .index_buffer = m->ibuf });
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    if (emissive) {
        // light markers use the same shader; a second tiny pipeline would be cleaner
        (void)ec;
    }
    rg_draw_mesh(m);
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    sphere = rg_make_sphere_mesh(1.2f, 48, 32);
    plane = rg_make_plane_mesh(18.0f, 1);
    cube = rg_make_cube_mesh(0.18f);
    cam = rg_camera_make(v3f(0, 2.2f, 6.5f), 0.0f, -0.2f, 4.0f);

    sg_shader shd = sg_make_shader(many_shader_desc(sg_query_backend()));
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
    for (int i = 0; i < 4; i++) {
        fs_params.light_color[i][0] = light_colors[i].x;
        fs_params.light_color[i][1] = light_colors[i].y;
        fs_params.light_color[i][2] = light_colors[i].z;
        fs_params.light_color[i][3] = 1.0f;
        fs_params.light_params[i][0] = 1.6f;
        fs_params.light_params[i][1] = 7.0f;
    }
    fs_params.dir_dir[0] = 0.3f; fs_params.dir_dir[1] = 1.0f;
    fs_params.dir_dir[2] = 0.2f; fs_params.dir_dir[3] = 0.12f;
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;
    float aspect = sapp_widthf() / sapp_heightf();

    memcpy(vs_params.view, rg_camera_view(&cam).m, sizeof(vs_params.view));
    memcpy(vs_params.proj, m4_perspective(55.0f * RG_DEG2RAD, aspect, 0.1f, 100.0f).m,
           sizeof(vs_params.proj));
    fs_params.view_pos[0] = cam.pos.x; fs_params.view_pos[1] = cam.pos.y;
    fs_params.view_pos[2] = cam.pos.z; fs_params.view_pos[3] = 1.0f;
    for (int i = 0; i < 4; i++) {
        float a = t * 0.7f + (float)i * (RG_PI * 0.5f);
        fs_params.light_pos[i][0] = cosf(a) * 3.6f;
        fs_params.light_pos[i][1] = 1.2f + sinf(t * 1.7f + (float)i) * 0.8f;
        fs_params.light_pos[i][2] = sinf(a) * 3.6f;
        fs_params.light_pos[i][3] = 1.0f;
    }

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.02f, 0.025f, 0.04f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(pip);
    draw(&plane, m4_model(v3f(0, -1.2f, 0), v3f(0, 0, 0), v3f(1, 1, 1)), false, v3f(0,0,0));
    draw(&sphere, m4_model(v3f(0, 0, 0), v3f(0, 0, 0), v3f(1, 1, 1)), false, v3f(0,0,0));
    for (int i = 0; i < 4; i++) {
        v3 p = v3f(fs_params.light_pos[i][0], fs_params.light_pos[i][1], fs_params.light_pos[i][2]);
        draw(&cube, m4_model(p, v3f(0, 0, 0), v3f(1, 1, 1)), true, light_colors[i]);
    }
    sg_end_pass();
    sg_commit();
}

static void event(const sapp_event* ev) {
    if (ev->type == SAPP_EVENTTYPE_KEY_DOWN && ev->key_code == SAPP_KEYCODE_ESCAPE) sapp_request_quit();
}

static void cleanup(void) { sg_shutdown(); }

sapp_desc sokol_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    return (sapp_desc){
        .init_cb = init, .frame_cb = frame, .event_cb = event, .cleanup_cb = cleanup,
        .width = 1000, .height = 700,
        .window_title = "Sokol 07 - Multiple Lights",
        .logger.func = slog_func,
    };
}
