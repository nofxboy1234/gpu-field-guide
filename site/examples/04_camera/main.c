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
static rg_mesh cube, plane;
static rg_camera cam;
static vs_params_t vs_params;
static fs_params_t fs_params;
static bool key_w, key_a, key_s, key_d, key_space, key_shift;

static void draw_object(const rg_mesh* m, v3 pos, v3 euler, v3 scale, v3 color) {
    m4 model = m4_model(pos, euler, scale);
    memcpy(vs_params.model, model.m, sizeof(vs_params.model));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
    fs_params.base_color[0] = color.x; fs_params.base_color[1] = color.y;
    fs_params.base_color[2] = color.z; fs_params.base_color[3] = 1.0f;
    sg_apply_bindings(&(sg_bindings){ .vertex_buffers[0] = m->vbuf, .index_buffer = m->ibuf });
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(m);
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    cube = rg_make_cube_mesh(1.0f);
    plane = rg_make_plane_mesh(30.0f, 1);
    cam = rg_camera_make(v3f(0, 1.7f, 6), 0.0f, -0.1f, 5.0f);

    sg_shader shd = sg_make_shader(scene_shader_desc(sg_query_backend()));
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
    fs_params.light_dir[0] = -0.4f; fs_params.light_dir[1] = -1.0f;
    fs_params.light_dir[2] = -0.3f; fs_params.light_dir[3] = 0.0f;
}

static void frame(void) {
    float dt = (float)sapp_frame_duration();
    float move = cam.speed * dt * (key_shift ? 3.0f : 1.0f);
    if (key_w) rg_camera_move(&cam, move, 0, 0);
    if (key_s) rg_camera_move(&cam, -move, 0, 0);
    if (key_a) rg_camera_move(&cam, 0, -move, 0);
    if (key_d) rg_camera_move(&cam, 0, move, 0);
    if (key_space) rg_camera_move(&cam, 0, 0, move);

    float aspect = sapp_widthf() / sapp_heightf();
    memcpy(vs_params.view, rg_camera_view(&cam).m, sizeof(vs_params.view));
    memcpy(vs_params.proj, m4_perspective(60.0f * RG_DEG2RAD, aspect, 0.1f, 200.0f).m,
           sizeof(vs_params.proj));

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.55f, 0.68f, 0.82f, 1.0f } },
                    .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(pip);

    draw_object(&plane, v3f(0, 0, 0), v3f(0, 0, 0), v3f(1, 1, 1), v3f(0.30f, 0.32f, 0.30f));
    for (int i = 0; i < 9; i++) {
        float a = (float)i * 0.7f;
        float r = 3.0f + (float)(i % 3) * 1.5f;
        v3 p = v3f(cosf(a) * r, 0.5f, sinf(a) * r);
        v3 c = v3f(0.55f + 0.04f * (float)i, 0.35f, 0.65f - 0.05f * (float)i);
        draw_object(&cube, p, v3f(0, a, 0), v3f(1, 1, 1), c);
    }
    sg_end_pass();
    sg_commit();
}

static void event(const sapp_event* ev) {
    switch (ev->type) {
    case SAPP_EVENTTYPE_KEY_DOWN:
        switch (ev->key_code) {
        case SAPP_KEYCODE_W: key_w = true; break;
        case SAPP_KEYCODE_A: key_a = true; break;
        case SAPP_KEYCODE_S: key_s = true; break;
        case SAPP_KEYCODE_D: key_d = true; break;
        case SAPP_KEYCODE_SPACE: key_space = true; break;
        case SAPP_KEYCODE_LEFT_SHIFT: key_shift = true; break;
        case SAPP_KEYCODE_ESCAPE: sapp_request_quit(); break;
        default: break;
        }
        break;
    case SAPP_EVENTTYPE_KEY_UP:
        switch (ev->key_code) {
        case SAPP_KEYCODE_W: key_w = false; break;
        case SAPP_KEYCODE_A: key_a = false; break;
        case SAPP_KEYCODE_S: key_s = false; break;
        case SAPP_KEYCODE_D: key_d = false; break;
        case SAPP_KEYCODE_SPACE: key_space = false; break;
        case SAPP_KEYCODE_LEFT_SHIFT: key_shift = false; break;
        default: break;
        }
        break;
    case SAPP_EVENTTYPE_MOUSE_MOVE:
        if (sapp_mouse_locked()) {
            rg_camera_look(&cam, (float)ev->mouse_dx * 0.0025f,
                           -(float)ev->mouse_dy * 0.0025f);
        }
        break;
    case SAPP_EVENTTYPE_MOUSE_DOWN:
        sapp_lock_mouse(true);
        break;
    default:
        break;
    }
}

static void cleanup(void) { sg_shutdown(); }

sapp_desc sokol_main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    return (sapp_desc){
        .init_cb = init, .frame_cb = frame, .event_cb = event, .cleanup_cb = cleanup,
        .width = 1000, .height = 700,
        .window_title = "Sokol 04 - Camera",
        .logger.func = slog_func,
    };
}
