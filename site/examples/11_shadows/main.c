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

#define SHADOW_SIZE 2048

static sg_pipeline depth_pip, scene_pip;
static rg_mesh cube, plane;
static rg_camera cam;
static sg_image shadow_img;
static sg_view shadow_rt, shadow_tex;
static sg_sampler shadow_smp;
static depth_params_t depth_params;
static scene_vs_params_t vs_params;
static scene_fs_params_t fs_params;
static m4 light_view_proj;
static v3 light_pos;

static void draw(const rg_mesh* m, m4 model, v3 color) {
    memcpy(vs_params.model, model.m, sizeof(vs_params.model));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
    memcpy(vs_params.light_mvp, light_view_proj.m, sizeof(vs_params.light_mvp));
    fs_params.base_color[0] = color.x; fs_params.base_color[1] = color.y;
    fs_params.base_color[2] = color.z; fs_params.base_color[3] = 1.0f;
    sg_apply_bindings(&(sg_bindings){
        .vertex_buffers[0] = m->vbuf, .index_buffer = m->ibuf,
        .views[VIEW_shadow_tex] = shadow_tex,
        .samplers[SMP_shadow_smp] = shadow_smp,
    });
    sg_apply_uniforms(UB_scene_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_scene_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(m);
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    cube = rg_make_cube_mesh(1.0f);
    plane = rg_make_plane_mesh(16.0f, 1);
    cam = rg_camera_make(v3f(4.5f, 4.0f, 8.0f), -0.45f, -0.35f, 4.0f);

    shadow_img = sg_make_image(&(sg_image_desc){
        .width = SHADOW_SIZE, .height = SHADOW_SIZE,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .usage = { .depth_stencil_attachment = true },
    });
    shadow_rt = sg_make_view(&(sg_view_desc){ .depth_stencil_attachment = { .image = shadow_img } });
    shadow_tex = sg_make_view(&(sg_view_desc){ .texture = { .image = shadow_img } });
    shadow_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .compare = SG_COMPAREFUNC_LESS_EQUAL,
    });

    sg_shader depth_shd = sg_make_shader(depth_shader_desc(sg_query_backend()));
    depth_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = depth_shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_FRONT,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
        .colors[0] = { .pixel_format = SG_PIXELFORMAT_NONE },
    });

    sg_shader scene_shd = sg_make_shader(scene_shader_desc(sg_query_backend()));
    scene_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = scene_shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
}

static void frame(void) {
    float aspect = sapp_widthf() / sapp_heightf();
    light_pos = v3f(5.0f, 8.0f, 5.0f);
    m4 light_view = m4_look_at(light_pos, v3f(0, 0, 0), v3f(0, 1, 0));
    m4 light_proj = m4_ortho(-8, 8, -8, 8, 1.0f, 30.0f);
    light_view_proj = m4_mul(light_proj, light_view);

    memcpy(vs_params.view, rg_camera_view(&cam).m, sizeof(vs_params.view));
    memcpy(vs_params.proj, m4_perspective(50.0f * RG_DEG2RAD, aspect, 0.1f, 100.0f).m,
           sizeof(vs_params.proj));
    fs_params.light_pos[0] = light_pos.x; fs_params.light_pos[1] = light_pos.y;
    fs_params.light_pos[2] = light_pos.z; fs_params.light_pos[3] = 1.0f;
    fs_params.view_pos[0] = cam.pos.x; fs_params.view_pos[1] = cam.pos.y;
    fs_params.view_pos[2] = cam.pos.z; fs_params.view_pos[3] = 1.0f;

    // pass 1: depth from the light
    sg_begin_pass(&(sg_pass){
        .action = { .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f } },
        .attachments = { .depth_stencil = shadow_rt },
    });
    sg_apply_pipeline(depth_pip);
    memcpy(depth_params.light_mvp, light_view_proj.m, sizeof(depth_params.light_mvp));
    sg_apply_uniforms(UB_depth_params, &(sg_range){ .ptr = &depth_params, .size = sizeof(depth_params) });
    for (int i = 0; i < 6; i++) {
        float a = (float)i;
        m4 model = m4_model(v3f(cosf(a) * 3.0f, 0.5f + 0.35f * (i % 3), sinf(a) * 3.0f),
                            v3f(0, a, 0), v3f(1, 1, 1));
        memcpy(depth_params.light_mvp, m4_mul(light_view_proj, model).m,
               sizeof(depth_params.light_mvp));
        sg_apply_bindings(&(sg_bindings){ .vertex_buffers[0] = cube.vbuf, .index_buffer = cube.ibuf });
        sg_apply_uniforms(UB_depth_params, &(sg_range){ .ptr = &depth_params, .size = sizeof(depth_params) });
        rg_draw_mesh(&cube);
    }
    sg_end_pass();

    // pass 2: the scene, sampling the shadow map
    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.05f, 0.06f, 0.08f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(scene_pip);
    draw(&plane, m4_identity(), v3f(0.45f, 0.45f, 0.42f));
    for (int i = 0; i < 6; i++) {
        float a = (float)i;
        draw(&cube, m4_model(v3f(cosf(a) * 3.0f, 0.5f + 0.35f * (i % 3), sinf(a) * 3.0f),
                             v3f(0, a, 0), v3f(1, 1, 1)),
             v3f(0.65f, 0.35f, 0.25f + 0.05f * (float)i));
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
        .window_title = "Sokol 11 - Shadow Mapping",
        .logger.func = slog_func,
    };
}
