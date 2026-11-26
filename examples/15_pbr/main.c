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
static rg_mesh sphere, plane;
static rg_camera cam;
static vs_params_t vs_params;
static fs_params_t fs_params;

static void draw(const rg_mesh* m, m4 model, v3 albedo, float metallic, float roughness) {
    memcpy(vs_params.model, model.m, sizeof(vs_params.model));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
    fs_params.albedo[0] = albedo.x; fs_params.albedo[1] = albedo.y;
    fs_params.albedo[2] = albedo.z; fs_params.albedo[3] = 1.0f;
    fs_params.material[0] = metallic; fs_params.material[1] = roughness;
    fs_params.material[2] = 1.0f; fs_params.material[3] = 0.0f;
    sg_apply_bindings(&(sg_bindings){ .vertex_buffers[0] = m->vbuf, .index_buffer = m->ibuf });
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(m);
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    sphere = rg_make_sphere_mesh(1.0f, 64, 40);
    plane = rg_make_plane_mesh(24.0f, 1);
    cam = rg_camera_make(v3f(0, 2.2f, 8.0f), 0.0f, -0.18f, 3.0f);

    sg_shader shd = sg_make_shader(pbr_shader_desc(sg_query_backend()));
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });

    v3 colors[4] = { {1.0f, 0.15f, 0.10f}, {0.15f, 1.0f, 0.25f}, {0.20f, 0.35f, 1.0f}, {1.0f, 0.85f, 0.20f} };
    v3 positions[4] = { {-4.0f, 3.0f, -2.0f}, {4.0f, 3.0f, -2.0f}, {-4.0f, 3.0f, 4.0f}, {4.0f, 3.0f, 4.0f} };
    for (int i = 0; i < 4; i++) {
        fs_params.light_pos[i][0] = positions[i].x; fs_params.light_pos[i][1] = positions[i].y;
        fs_params.light_pos[i][2] = positions[i].z; fs_params.light_pos[i][3] = 1.0f;
        fs_params.light_color[i][0] = colors[i].x; fs_params.light_color[i][1] = colors[i].y;
        fs_params.light_color[i][2] = colors[i].z; fs_params.light_color[i][3] = 12.0f;
    }
}

static void frame(void) {
    float aspect = sapp_widthf() / sapp_heightf();
    memcpy(vs_params.view, rg_camera_view(&cam).m, sizeof(vs_params.view));
    memcpy(vs_params.proj, m4_perspective(50.0f * RG_DEG2RAD, aspect, 0.1f, 100.0f).m,
           sizeof(vs_params.proj));
    fs_params.cam_pos[0] = cam.pos.x; fs_params.cam_pos[1] = cam.pos.y;
    fs_params.cam_pos[2] = cam.pos.z; fs_params.cam_pos[3] = 1.0f;

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.02f, 0.025f, 0.035f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(pip);

    draw(&plane, m4_model(v3f(0, -1.0f, 0), v3f(0,0,0), v3f(1,1,1)), v3f(0.30f, 0.30f, 0.30f), 0.0f, 0.9f);
    float metallics[4] = { 0.0f, 0.5f, 1.0f, 1.0f };
    float roughs[4] = { 0.15f, 0.35f, 0.25f, 0.7f };
    v3 base[4] = { {0.9f, 0.9f, 0.9f}, {0.9f, 0.8f, 0.4f}, {0.9f, 0.6f, 0.4f}, {0.4f, 0.7f, 0.9f} };
    for (int i = 0; i < 4; i++) {
        draw(&sphere, m4_model(v3f(-3.0f + 2.0f * (float)i, 0.0f, 0.0f), v3f(0,0,0), v3f(0.85f,0.85f,0.85f)),
             base[i], metallics[i], roughs[i]);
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
        .width = 1100, .height = 700,
        .window_title = "Sokol 15 - PBR",
        .logger.func = slog_func,
    };
}
