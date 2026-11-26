#define SOKOL_IMPL
#define SOKOL_GLCORE
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_log.h"
#include "rg_math.h"
#include "rg_gfx.h"
#include "shader.glsl.h"

#define GBUF_COUNT 3

static sg_pipeline geo_pip, light_pip;
static rg_mesh cube, sphere, plane;
static sg_image gimg[GBUF_COUNT], depth_img;
static sg_view grt[GBUF_COUNT], gtex[GBUF_COUNT], depth_view;
static sg_sampler samp;
static geo_vs_params_t vs_params;
static geo_fs_params_t fs_params;
static light_params_t light_params;

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    cube = rg_make_cube_mesh(1.0f);
    sphere = rg_make_sphere_mesh(1.0f, 40, 28);
    plane = rg_make_plane_mesh(24.0f, 1);

    int w = sapp_width(), h = sapp_height();
    for (int i = 0; i < GBUF_COUNT; i++) {
        gimg[i] = sg_make_image(&(sg_image_desc){
            .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_RGBA16F,
            .usage = { .color_attachment = true },
        });
        grt[i] = sg_make_view(&(sg_view_desc){ .color_attachment = { .image = gimg[i] } });
        gtex[i] = sg_make_view(&(sg_view_desc){ .texture = { .image = gimg[i] } });
    }
    depth_img = sg_make_image(&(sg_image_desc){
        .width = w, .height = h, .pixel_format = SG_PIXELFORMAT_DEPTH,
        .usage = { .depth_stencil_attachment = true },
    });
    depth_view = sg_make_view(&(sg_view_desc){ .depth_stencil_attachment = { .image = depth_img } });
    samp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_NEAREST, .mag_filter = SG_FILTER_NEAREST,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE, .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
    });

    sg_shader geo_shd = sg_make_shader(geo_shader_desc(sg_query_backend()));
    geo_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = geo_shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .color_count = GBUF_COUNT,
        .colors = {
            [0] = { .pixel_format = SG_PIXELFORMAT_RGBA16F },
            [1] = { .pixel_format = SG_PIXELFORMAT_RGBA16F },
            [2] = { .pixel_format = SG_PIXELFORMAT_RGBA16F },
        },
        .depth = { .pixel_format = SG_PIXELFORMAT_DEPTH,
                   .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });

    sg_shader light_shd = sg_make_shader(light_shader_desc(sg_query_backend()));
    light_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = light_shd,
        .colors[0] = { .pixel_format = SG_PIXELFORMAT_RGBA8 },
    });
}

static void draw_geo(const rg_mesh* m, m4 model, v3 albedo) {
    memcpy(vs_params.model, model.m, sizeof(vs_params.model));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
    fs_params.albedo[0] = albedo.x; fs_params.albedo[1] = albedo.y;
    fs_params.albedo[2] = albedo.z; fs_params.albedo[3] = 1.0f;
    sg_apply_bindings(&(sg_bindings){ .vertex_buffers[0] = m->vbuf, .index_buffer = m->ibuf });
    sg_apply_uniforms(UB_geo_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_geo_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(m);
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;
    float aspect = sapp_widthf() / sapp_heightf();
    m4 view = m4_look_at(v3f(sinf(t * 0.2f) * 7.0f, 4.0f, cosf(t * 0.2f) * 7.0f), v3f(0, 0, 0), v3f(0, 1, 0));
    memcpy(vs_params.view, view.m, sizeof(vs_params.view));
    memcpy(vs_params.proj, m4_perspective(50.0f * RG_DEG2RAD, aspect, 0.1f, 100.0f).m,
           sizeof(vs_params.proj));
    light_params.cam_pos[0] = sinf(t * 0.2f) * 7.0f;
    light_params.cam_pos[1] = 4.0f;
    light_params.cam_pos[2] = cosf(t * 0.2f) * 7.0f;
    light_params.cam_pos[3] = 1.0f;
    for (int i = 0; i < 3; i++) {
        float a = t * 0.8f + (float)i * 2.094f;
        light_params.light_pos[i][0] = cosf(a) * 3.5f;
        light_params.light_pos[i][1] = 1.5f + sinf(a * 1.3f);
        light_params.light_pos[i][2] = sinf(a) * 3.5f;
        light_params.light_pos[i][3] = 1.0f;
        light_params.light_color[i][0] = (i == 0) ? 1.0f : 0.25f;
        light_params.light_color[i][1] = (i == 1) ? 1.0f : 0.35f;
        light_params.light_color[i][2] = (i == 2) ? 1.0f : 0.30f;
        light_params.light_color[i][3] = 1.0f;
    }

    // geometry pass into the G-buffer
    sg_begin_pass(&(sg_pass){
        .action = {
            .colors = {
                [0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0,0,0,1} },
                [1] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0.5,0.5,1,1} },
                [2] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0,0,0,1} },
            },
            .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f },
        },
        .attachments = {
            .colors = { [0] = grt[0], [1] = grt[1], [2] = grt[2] },
            .depth_stencil = depth_view,
        },
    });
    sg_apply_pipeline(geo_pip);
    draw_geo(&plane, m4_identity(), v3f(0.40f, 0.40f, 0.42f));
    draw_geo(&cube, m4_model(v3f(-2.5f, 0.7f, 0), v3f(0.4f, t, 0.2f), v3f(1,1,1)), v3f(0.7f, 0.25f, 0.2f));
    draw_geo(&sphere, m4_model(v3f(2.2f, 1.2f, 0.5f), v3f(0,0,0), v3f(1.2f,1.2f,1.2f)), v3f(0.2f, 0.45f, 0.65f));
    draw_geo(&cube, m4_model(v3f(0.0f, 0.5f, -2.0f), v3f(t * 0.7f, 0, 0), v3f(1,1,1)), v3f(0.55f, 0.55f, 0.2f));
    sg_end_pass();

    // lighting pass: one fullscreen triangle, no geometry
    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = {0,0,0,1} } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(light_pip);
    sg_apply_bindings(&(sg_bindings){
        .views = {
            [VIEW_g_pos] = gtex[0], [VIEW_g_normal] = gtex[1], [VIEW_g_albedo] = gtex[2],
        },
        .samplers = {
            [SMP_g_pos_smp] = samp, [SMP_g_normal_smp] = samp, [SMP_g_albedo_smp] = samp,
        },
    });
    sg_apply_uniforms(UB_light_params, &(sg_range){ .ptr = &light_params, .size = sizeof(light_params) });
    sg_draw(0, 3, 1);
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
        .window_title = "Sokol 14 - Deferred Shading",
        .logger.func = slog_func,
    };
}
