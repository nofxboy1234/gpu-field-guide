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

#define NUM_INSTANCES 2048
#define NUM_TRANSFORMS 2

static sg_pipeline pip;
static rg_mesh cube;
static rg_camera cam;
static sg_buffer instance_buf;
static vs_params_t vs_params;
static fs_params_t fs_params;

typedef struct { float pos_scale[4]; float color[4]; } instance_t;

static void init(void) {
    sg_setup(&(sg_desc){ .environment = sglue_environment(), .logger.func = slog_func });
    cube = rg_make_cube_mesh(1.0f);
    cam = rg_camera_make(v3f(0, 6, 14), 0.0f, -0.35f, 5.0f);

    instance_t* inst = (instance_t*)malloc(sizeof(instance_t) * NUM_INSTANCES);
    for (int i = 0; i < NUM_INSTANCES; i++) {
        float a = (float)i * 2.399963f;            // golden angle spiral
        float r = 0.6f * sqrtf((float)i);
        float h = 0.4f + 0.6f * fabsf(sinf((float)i * 0.37f));
        inst[i].pos_scale[0] = cosf(a) * r;
        inst[i].pos_scale[1] = 0.5f * h;
        inst[i].pos_scale[2] = sinf(a) * r;
        inst[i].pos_scale[3] = 0.25f + 0.2f * h;
        inst[i].color[0] = 0.35f + 0.55f * fabsf(sinf(a * 3.1f));
        inst[i].color[1] = 0.30f + 0.50f * fabsf(cosf(a * 2.3f));
        inst[i].color[2] = 0.40f + 0.45f * fabsf(sinf(a * 1.7f + 1.0f));
        inst[i].color[3] = 1.0f;
    }
    instance_buf = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .vertex_buffer = true },
        .data = { .ptr = inst, .size = sizeof(instance_t) * NUM_INSTANCES },
    });
    free(inst);

    sg_shader shd = sg_make_shader(instanced_shader_desc(sg_query_backend()));
    sg_vertex_layout_state layout = rg_vertex_layout();
    layout.buffers[1] = (sg_vertex_buffer_layout_state){
        .stride = sizeof(instance_t),
        .step_func = SG_VERTEXSTEP_PER_INSTANCE,
    };
    layout.attrs[4] = (sg_vertex_attr_state){
        .buffer_index = 1, .offset = offsetof(instance_t, pos_scale),
        .format = SG_VERTEXFORMAT_FLOAT4,
    };
    layout.attrs[5] = (sg_vertex_attr_state){
        .buffer_index = 1, .offset = offsetof(instance_t, color),
        .format = SG_VERTEXFORMAT_FLOAT4,
    };
    pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .layout = layout,
        .index_type = SG_INDEXTYPE_UINT16,
        .cull_mode = SG_CULLMODE_BACK,
        .face_winding = SG_FACEWINDING_CCW,
        .depth = { .compare = SG_COMPAREFUNC_LESS_EQUAL, .write_enabled = true },
    });
    fs_params.light_dir[0] = -0.4f; fs_params.light_dir[1] = -1.0f;
    fs_params.light_dir[2] = -0.3f; fs_params.light_dir[3] = 0.0f;
}

static void frame(void) {
    float t = (float)sapp_frame_count() * 0.016f;
    float aspect = sapp_widthf() / sapp_heightf();
    m4 view = m4_look_at(v3f(sinf(t * 0.15f) * 14.0f, 7.0f, cosf(t * 0.15f) * 14.0f),
                        v3f(0, 1, 0), v3f(0, 1, 0));
    memcpy(vs_params.view, view.m, sizeof(vs_params.view));
    memcpy(vs_params.proj, m4_perspective(55.0f * RG_DEG2RAD, aspect, 0.1f, 300.0f).m,
           sizeof(vs_params.proj));

    sg_begin_pass(&(sg_pass){
        .action = { .colors[0] = { .load_action = SG_LOADACTION_CLEAR,
                                   .clear_value = { 0.05f, 0.06f, 0.08f, 1.0f } } },
        .swapchain = sglue_swapchain(),
    });
    sg_apply_pipeline(pip);
    sg_apply_bindings(&(sg_bindings){
        .vertex_buffers = { [0] = cube.vbuf, [1] = instance_buf },
        .index_buffer = cube.ibuf,
    });
    sg_apply_uniforms(UB_vs_params, &(sg_range){ .ptr = &vs_params, .size = sizeof(vs_params) });
    sg_apply_uniforms(UB_fs_params, &(sg_range){ .ptr = &fs_params, .size = sizeof(fs_params) });
    sg_draw(0, cube.num_indices, NUM_INSTANCES);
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
        .window_title = "Sokol 10 - Instancing",
        .logger.func = slog_func,
    };
}
