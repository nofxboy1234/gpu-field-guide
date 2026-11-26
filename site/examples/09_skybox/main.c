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

static sg_pipeline sky_pip, obj_pip;
static rg_mesh cube, sphere;
static rg_camera cam;
static sg_image env_img;
static sg_view env_view;
static sg_sampler env_smp;
static sg_sampler cmp_smp;
static sky_params_t sky_params;
static obj_vs_params_t obj_vs_params;
static obj_fs_params_t obj_fs_params;

static void make_env_map(int size) {
    uint8_t* faces = (uint8_t*)malloc((size_t)size * size * 4 * 6);
    const v3 fwd[6] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    const v3 up[6]  = {{0,-1,0},{0,-1,0},{0,0,1},{0,0,-1},{0,-1,0},{0,-1,0}};
    const v3 rgt[6] = {{0,0,-1},{0,0,1},{1,0,0},{1,0,0},{1,0,0},{-1,0,0}};
    v3 sun = v3_norm(v3f(0.45f, 0.55f, -0.70f));
    for (int f = 0; f < 6; f++) {
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                float u = (2.0f * ((float)x + 0.5f) / (float)size) - 1.0f;
                float v = (2.0f * ((float)y + 0.5f) / (float)size) - 1.0f;
                v3 d = v3_norm(v3_add(fwd[f], v3_add(v3_scale(rgt[f], u), v3_scale(up[f], v))));
                float horizon = powf(1.0f - fabsf(d.y), 3.0f);
                v3 sky = v3f(0.10f + 0.20f * (1.0f - fabsf(d.y)),
                             0.16f + 0.22f * (1.0f - fabsf(d.y)),
                             0.30f + 0.35f * (1.0f - fabsf(d.y)));
                sky = v3_add(sky, v3_scale(v3f(0.95f, 0.55f, 0.25f), horizon * 0.35f));
                float sun_dot = v3_dot(d, sun);
                float glow = powf(fmaxf(sun_dot, 0.0f), 64.0f) * 1.5f;
                float disc = sun_dot > 0.995f ? 1.0f : 0.0f;
                v3 col = v3_add(sky, v3_scale(v3f(1.0f, 0.85f, 0.65f), glow + disc));
                uint8_t* p = faces + (((size_t)f * size + (size_t)y) * size + (size_t)x) * 4;
                p[0] = (uint8_t)(255.0f * fminf(col.x, 1.0f));
                p[1] = (uint8_t)(255.0f * fminf(col.y, 1.0f));
                p[2] = (uint8_t)(255.0f * fminf(col.z, 1.0f));
                p[3] = 255;
            }
        }
    }
    env_img = sg_make_image(&(sg_image_desc){
        .type = SG_IMAGETYPE_CUBE,
        .width = size, .height = size, .num_slices = 6,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { .ptr = faces, .size = (size_t)size * size * 4 * 6 },
    });
    free(faces);
    env_view = sg_make_view(&(sg_view_desc){ .texture = { .image = env_img } });
    env_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
    });
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    cube = rg_make_cube_mesh(1.0f);
    sphere = rg_make_sphere_mesh(1.0f, 64, 40);
    cam = rg_camera_make(v3f(0, 0.3f, 4.2f), 0.0f, 0.0f, 3.0f);
    make_env_map(256);

    sg_shader sky_shd = sg_make_shader(sky_shader_desc(sg_query_backend()));
    sky_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sky_shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_FRONT,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = false },
    });

    sg_shader obj_shd = sg_make_shader(object_shader_desc(sg_query_backend()));
    obj_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = obj_shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
    obj_fs_params.base_color[0] = 0.35f; obj_fs_params.base_color[1] = 0.30f;
    obj_fs_params.base_color[2] = 0.28f; obj_fs_params.base_color[3] = 1.0f;
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;
    float aspect = sapp_widthf() / sapp_heightf();
    m4 view = rg_camera_view(&cam);
    m4 proj = m4_perspective(55.0f * RG_DEG2RAD, aspect, 0.1f, 200.0f);
    memcpy(sky_params.view, view.m, sizeof(sky_params.view));
    memcpy(sky_params.proj, proj.m, sizeof(sky_params.proj));

    m4 model = m4_model(v3f(0, 0, 0), v3f(0, t * 0.3f, 0), v3f(1, 1, 1));
    memcpy(obj_vs_params.model, model.m, sizeof(obj_vs_params.model));
    memcpy(obj_vs_params.view, view.m, sizeof(obj_vs_params.view));
    memcpy(obj_vs_params.proj, proj.m, sizeof(obj_vs_params.proj));
    memcpy(obj_vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(obj_vs_params.normal_mat));
    obj_fs_params.view_pos[0] = cam.pos.x; obj_fs_params.view_pos[1] = cam.pos.y;
    obj_fs_params.view_pos[2] = cam.pos.z; obj_fs_params.view_pos[3] = 1.0f;

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.02f, 0.03f, 0.05f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    // skybox
    sg_apply_pipeline(sky_pip);
    sg_apply_bindings(&(sg_bindings){
        .vertex_buffers[0] = cube.vbuf, .index_buffer = cube.ibuf,
        .views[VIEW_env_tex] = env_view, .samplers[SMP_env_smp] = env_smp,
    });
    sg_apply_uniforms(UB_sky_params, &(sg_range){ .ptr = &sky_params, .size = sizeof(sky_params) });
    rg_draw_mesh(&cube);

    // reflective sphere
    sg_apply_pipeline(obj_pip);
    sg_apply_bindings(&(sg_bindings){
        .vertex_buffers[0] = sphere.vbuf, .index_buffer = sphere.ibuf,
        .views[VIEW_env_cube] = env_view, .samplers[SMP_env_cube_smp] = env_smp,
    });
    sg_apply_uniforms(UB_obj_vs_params, &(sg_range){ .ptr = &obj_vs_params, .size = sizeof(obj_vs_params) });
    sg_apply_uniforms(UB_obj_fs_params, &(sg_range){ .ptr = &obj_fs_params, .size = sizeof(obj_fs_params) });
    rg_draw_mesh(&sphere);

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
        .window_title = "Sokol 09 - Skybox and IBL",
        .logger.func = slog_func,
    };
}
