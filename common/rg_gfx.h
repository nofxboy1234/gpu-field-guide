// rg_gfx.h - small sokol_gfx helpers shared by the examples.
#ifndef RG_GFX_H
#define RG_GFX_H

#include "rg_geometry.h"
// NOTE: include sokol_gfx.h exactly once before this header.

typedef struct {
    sg_buffer vbuf;
    sg_buffer ibuf;
    int num_indices;
} rg_mesh;

typedef struct {
    sg_image image;
    sg_view view;
    sg_sampler sampler;
} rg_texture;

static inline sg_vertex_layout_state rg_vertex_layout(void) {
    return (sg_vertex_layout_state){
        .buffers = { [0] = { .stride = sizeof(rg_vertex) } },
        .attrs = {
            [0] = { .offset = offsetof(rg_vertex, pos),     .format = SG_VERTEXFORMAT_FLOAT3 },
            [1] = { .offset = offsetof(rg_vertex, normal),  .format = SG_VERTEXFORMAT_FLOAT3 },
            [2] = { .offset = offsetof(rg_vertex, u),       .format = SG_VERTEXFORMAT_FLOAT2 },
            [3] = { .offset = offsetof(rg_vertex, tangent), .format = SG_VERTEXFORMAT_FLOAT4 },
        },
    };
}

static inline rg_mesh rg_make_mesh(const rg_mesh_data* data) {
    rg_mesh m;
    m.vbuf = sg_make_buffer(&(sg_buffer_desc){ .data = { .ptr = data->verts,
        .size = sizeof(rg_vertex) * (size_t)data->num_verts } });
    m.ibuf = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .index_buffer = true },
        .data = { .ptr = data->indices, .size = sizeof(uint16_t) * (size_t)data->num_indices },
    });
    m.num_indices = data->num_indices;
    return m;
}

static inline rg_mesh rg_make_cube_mesh(float size) {
    rg_mesh_data d = rg_make_cube(size);
    rg_mesh m = rg_make_mesh(&d);
    free(d.verts); free(d.indices);
    return m;
}

static inline rg_mesh rg_make_plane_mesh(float size, int tiles) {
    rg_mesh_data d = rg_make_plane(size, tiles);
    rg_mesh m = rg_make_mesh(&d);
    free(d.verts); free(d.indices);
    return m;
}

static inline rg_mesh rg_make_sphere_mesh(float radius, int slices, int stacks) {
    rg_mesh_data d = rg_make_sphere(radius, slices, stacks);
    rg_mesh m = rg_make_mesh(&d);
    free(d.verts); free(d.indices);
    return m;
}

static inline void rg_draw_mesh(const rg_mesh* m) {
    sg_draw(0, m->num_indices, 1);
}

// Small procedural checker texture, RGBA8, with a colored border so tiling is visible.
static inline rg_texture rg_make_checker_texture(int w, int h, int cells,
                                                 sg_color a, sg_color b) {
    uint32_t* pixels = (uint32_t*)malloc((size_t)w * (size_t)h * 4);
    int cw = w / cells, ch = h / cells;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int cx = x / (cw > 0 ? cw : 1), cy = y / (ch > 0 ? ch : 1);
            sg_color c = ((cx + cy) & 1) ? a : b;
            uint8_t* p = (uint8_t*)&pixels[y * w + x];
            p[0] = (uint8_t)(c.r * 255.0f);
            p[1] = (uint8_t)(c.g * 255.0f);
            p[2] = (uint8_t)(c.b * 255.0f);
            p[3] = 255;
        }
    }
    sg_image img = sg_make_image(&(sg_image_desc){
        .width = w, .height = h,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { .ptr = pixels, .size = (size_t)w * (size_t)h * 4 },
    });
    free(pixels);
    return (rg_texture){
        .image = img,
        .view = sg_make_view(&(sg_view_desc){ .texture = { .image = img } }),
        .sampler = sg_make_sampler(&(sg_sampler_desc){
            .min_filter = SG_FILTER_LINEAR,
            .mag_filter = SG_FILTER_LINEAR,
            .mipmap_filter = SG_FILTER_LINEAR,
            .wrap_u = SG_WRAP_REPEAT,
            .wrap_v = SG_WRAP_REPEAT,
        }),
    };
}

// Fills a float image with a deterministic pattern. Used for the PBR/lighting demos.
static inline rg_texture rg_make_noise_texture(int w, int h, unsigned seed) {
    uint32_t* pixels = (uint32_t*)malloc((size_t)w * (size_t)h * 4);
    unsigned s = seed;
    for (int i = 0; i < w * h; i++) {
        s = s * 1664525u + 1013904223u;
        uint8_t v = (uint8_t)(s >> 24);
        uint8_t* p = (uint8_t*)&pixels[i];
        p[0] = v; p[1] = (uint8_t)(v / 2 + 64); p[2] = (uint8_t)(255 - v); p[3] = 255;
    }
    sg_image img = sg_make_image(&(sg_image_desc){
        .width = w, .height = h,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { .ptr = pixels, .size = (size_t)w * (size_t)h * 4 },
    });
    free(pixels);
    return (rg_texture){
        .image = img,
        .view = sg_make_view(&(sg_view_desc){ .texture = { .image = img } }),
        .sampler = sg_make_sampler(&(sg_sampler_desc){
            .min_filter = SG_FILTER_LINEAR, .mag_filter = SG_FILTER_LINEAR,
            .wrap_u = SG_WRAP_REPEAT, .wrap_v = SG_WRAP_REPEAT,
        }),
    };
}

#endif // RG_GFX_H
