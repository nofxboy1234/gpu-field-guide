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
static rg_mesh sphere;
static rg_texture diffuse_tex, specular_tex;
static rg_camera cam;
static vs_params_t vs_params;
static fs_params_t fs_params;

static rg_texture make_spec_mask(void) {
    enum { W = 128, H = 128 };
    uint32_t* px = (uint32_t*)malloc(sizeof(uint32_t) * W * H);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            // bright metal spots in a grid, dark elsewhere
            int gx = (x / 16) % 2, gy = (y / 16) % 2;
            uint8_t v = (gx == gy) ? 230 : 30;
            uint8_t* p = (uint8_t*)&px[y * W + x];
            p[0] = v; p[1] = v; p[2] = v; p[3] = 255;
        }
    }
    sg_image img = sg_make_image(&(sg_image_desc){
        .width = W, .height = H, .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { .ptr = px, .size = sizeof(uint32_t) * W * H },
    });
    free(px);
    return (rg_texture){
        .image = img,
        .view = sg_make_view(&(sg_view_desc){ .texture = { .image = img } }),
        .sampler = sg_make_sampler(&(sg_sampler_desc){
            .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR,
            .wrap_u = SG_WRAP_REPEAT, .wrap_v = SG_WRAP_REPEAT,
        }),
    };
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    sphere = rg_make_sphere_mesh(1.0f, 48, 32);
    diffuse_tex = rg_make_checker_texture(256, 256, 8,
        (sg_color){ 0.80f, 0.45f, 0.25f, 1.0f }, (sg_color){ 0.20f, 0.30f, 0.50f, 1.0f });
    specular_tex = make_spec_mask();
    cam = rg_camera_make(v3f(0, 0, 4.0f), 0.0f, 0.0f, 3.0f);

    sg_shader shd = sg_make_shader(maps_shader_desc(sg_query_backend()));
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = rg_vertex_layout(),
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
    fs_params.light_color[0] = 1.0f; fs_params.light_color[1] = 0.98f;
    fs_params.light_color[2] = 0.92f; fs_params.light_color[3] = 1.0f;
    fs_params.params[0] = 48.0f;
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;
    float aspect = sapp_widthf() / sapp_heightf();
    v3 light = v3f(2.2f + sinf(t) * 0.8f, 2.0f, 3.0f);

    m4 model = m4_model(v3f(0, 0, 0), v3f(0, t * 0.4f, 0), v3f(1, 1, 1));
    memcpy(vs_params.model, model.m, sizeof(vs_params.model));
    memcpy(vs_params.normal_mat, m4_normal_matrix(model).m, sizeof(vs_params.normal_mat));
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
    sg_apply_bindings(&(sg_bindings){
        .vertex_buffers[0] = sphere.vbuf, .index_buffer = sphere.ibuf,
        .views[VIEW_diffuse_tex] = diffuse_tex.view,
        .views[VIEW_specular_tex] = specular_tex.view,
        .samplers[SMP_diffuse_smp] = diffuse_tex.sampler,
        .samplers[SMP_specular_smp] = specular_tex.sampler,
    });
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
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
        .window_title = "Sokol 06 - Lighting Maps",
        .logger.func = slog_func,
    };
}
