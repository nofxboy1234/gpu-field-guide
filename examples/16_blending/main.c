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

static sg_pipeline opaque_pip, glass_pip, cutout_pip;
static rg_mesh cube, plane, ground, quad;
static rg_camera cam;
static rg_texture glass_tex, leaf_tex;
static vs_params_t vs_params;
static fs_params_t fs_params;

static rg_texture make_texture(int size, bool cutout) {
    uint8_t* px = (uint8_t*)malloc((size_t)size * size * 4);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int cell = ((x / 16) + (y / 16)) & 1;
            uint8_t* p = px + ((size_t)y * size + (size_t)x) * 4;
            p[0] = 240; p[1] = 240; p[2] = 245;
            p[3] = cutout ? (cell ? 0 : 255) : 150;
        }
    }
    sg_image img = sg_make_image(&(sg_image_desc){
        .width = size, .height = size, .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { .ptr = px, .size = (size_t)size * size * 4 },
    });
    free(px);
    return (rg_texture){
        .image = img,
        .view = sg_make_view(&(sg_view_desc){ .texture = { .image = img } }),
        .sampler = sg_make_sampler(&(sg_sampler_desc){
            .min_filter = SG_FILTER_NEAREST, .mag_filter = SG_FILTER_NEAREST,
            .wrap_u = SG_WRAP_REPEAT, .wrap_v = SG_WRAP_REPEAT,
        }),
    };
}

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    cube = rg_make_cube_mesh(1.0f);
    ground = rg_make_plane_mesh(14.0f, 1);
    quad = rg_make_plane_mesh(1.0f, 1);
    glass_tex = make_texture(64, false);
    leaf_tex = make_texture(64, true);
    cam = rg_camera_make(v3f(0, 2.0f, 7.0f), 0.0f, -0.2f, 3.0f);

    sg_shader shd = sg_make_shader(blend_shader_desc(sg_query_backend()));
    opaque_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd, .layout = rg_vertex_layout(), .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK, .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
    glass_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd, .layout = rg_vertex_layout(), .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_NONE,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = false },
        .colors[0] = { .blend = {
            .enabled = true,
            .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
            .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .src_factor_alpha = SG_BLENDFACTOR_ONE,
            .dst_factor_alpha = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        }},
    });
    cutout_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd, .layout = rg_vertex_layout(), .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_NONE,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
}

static void draw(const rg_mesh* m, m4 model, rg_texture t, v3 color, float alpha, float cutoff) {
    m4 mvp = m4_mul(m4_mul(
        m4_perspective(50.0f * RG_DEG2RAD, sapp_widthf() / sapp_heightf(), 0.1f, 100.0f),
        rg_camera_view(&cam)), model);
    memcpy(vs_params.mvp, mvp.m, sizeof(vs_params.mvp));
    fs_params.color[0] = color.x; fs_params.color[1] = color.y;
    fs_params.color[2] = color.z; fs_params.color[3] = alpha;
    fs_params.params[0] = cutoff;
    sg_apply_bindings(&(sg_bindings){
        .vertex_buffers[0] = m->vbuf, .index_buffer = m->ibuf,
        .views[VIEW_tex] = t.view, .samplers[SMP_smp] = t.sampler,
    });
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    rg_draw_mesh(m);
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;
    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.05f, 0.06f, 0.08f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });

    // opaque first
    sg_apply_pipeline(opaque_pip);
    draw(&ground, m4_model(v3f(0, -1, 0), v3f(0,0,0), v3f(1,1,1)), glass_tex,
         v3f(0.35f, 0.35f, 0.38f), 1.0f, 0.0f);
    draw(&cube, m4_model(v3f(-2.0f, -0.2f, 0), v3f(0, t, 0), v3f(0.8f,0.8f,0.8f)), glass_tex,
         v3f(0.65f, 0.30f, 0.25f), 1.0f, 0.0f);
    draw(&cube, m4_model(v3f(2.0f, -0.2f, -0.5f), v3f(0, -t, 0), v3f(0.8f,0.8f,0.8f)), glass_tex,
         v3f(0.25f, 0.45f, 0.65f), 1.0f, 0.0f);

    // alpha-tested foliage: depth write on, discard holes
    sg_apply_pipeline(cutout_pip);
    draw(&quad, m4_model(v3f(0, 1.5f, -2.5f), v3f(-1.5708f, 0, 0), v3f(5,5,5)), leaf_tex,
         v3f(0.25f, 0.55f, 0.25f), 1.0f, 0.5f);

    // transparent panes: sorted back to front, depth write off
    sg_apply_pipeline(glass_pip);
    for (int i = 0; i < 4; i++) {
        float z = 0.6f + (float)i * 0.7f;   // back to front
        float x = -1.5f + (float)i * 1.0f;
        draw(&quad, m4_model(v3f(x, 1.4f, z), v3f(-1.5708f, 0.3f, 0), v3f(1.4f, 1.4f, 1.4f)),
             glass_tex, v3f(0.55f, 0.75f, 0.95f), 0.4f, 0.0f);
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
        .window_title = "Sokol 16 - Blending and Transparency",
        .logger.func = slog_func,
    };
}
