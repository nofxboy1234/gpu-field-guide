// rg_geometry.h - procedural meshes for the examples (positions, normals, UVs, tangents).
// Everything is CCW when viewed from outside. Free the returned pointer with free().
#ifndef RG_GEOMETRY_H
#define RG_GEOMETRY_H

#include <stdlib.h>
#include <stdint.h>
#include "rg_math.h"

typedef struct {
    v3 pos;
    v3 normal;
    float u, v;
    float tangent[4];   // xyz = tangent, w = bitangent sign
} rg_vertex;

typedef struct {
    rg_vertex* verts;
    uint16_t* indices;
    int num_verts;
    int num_indices;
} rg_mesh_data;

static inline rg_vertex rg__vertex(v3 p, v3 n, float u, float v, v3 t, float tw) {
    rg_vertex r;
    r.pos = p; r.normal = n; r.u = u; r.v = v;
    r.tangent[0] = t.x; r.tangent[1] = t.y; r.tangent[2] = t.z; r.tangent[3] = tw;
    return r;
}

// Unit-ish cube centered at the origin. size = edge length.
static inline rg_mesh_data rg_make_cube(float size) {
    // normal, tangent: bitangent = cross(normal, tangent)
    const v3 ns[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
    const v3 ts[6] = { {0,0,-1}, {0,0,1}, {1,0,0}, {1,0,0}, {1,0,0}, {-1,0,0} };
    rg_mesh_data m;
    m.num_verts = 24;
    m.num_indices = 36;
    m.verts = (rg_vertex*)malloc(sizeof(rg_vertex) * 24);
    m.indices = (uint16_t*)malloc(sizeof(uint16_t) * 36);
    float h = size * 0.5f;
    int vi = 0, ii = 0;
    for (int f = 0; f < 6; f++) {
        v3 n = ns[f], t = ts[f];
        v3 b = v3_cross(n, t);
        v3 c = v3_scale(n, h);
        v3 corners[4] = {
            v3_add(c, v3_add(v3_scale(t, -h), v3_scale(b, -h))),
            v3_add(c, v3_add(v3_scale(t,  h), v3_scale(b, -h))),
            v3_add(c, v3_add(v3_scale(t,  h), v3_scale(b,  h))),
            v3_add(c, v3_add(v3_scale(t, -h), v3_scale(b,  h))),
        };
        float uvs[4][2] = { {0,0}, {1,0}, {1,1}, {0,1} };
        for (int k = 0; k < 4; k++) {
            m.verts[vi++] = rg__vertex(corners[k], n, uvs[k][0], uvs[k][1], t, 1.0f);
        }
        int base = f * 4;
        m.indices[ii++] = (uint16_t)(base + 0);
        m.indices[ii++] = (uint16_t)(base + 1);
        m.indices[ii++] = (uint16_t)(base + 2);
        m.indices[ii++] = (uint16_t)(base + 0);
        m.indices[ii++] = (uint16_t)(base + 2);
        m.indices[ii++] = (uint16_t)(base + 3);
    }
    return m;
}

// XZ plane centered at the origin, facing +Y, with tiles x tiles quads.
static inline rg_mesh_data rg_make_plane(float size, int tiles) {
    if (tiles < 1) tiles = 1;
    int nv = (tiles + 1) * (tiles + 1);
    int ni = tiles * tiles * 6;
    rg_mesh_data m;
    m.num_verts = nv;
    m.num_indices = ni;
    m.verts = (rg_vertex*)malloc(sizeof(rg_vertex) * (size_t)nv);
    m.indices = (uint16_t*)malloc(sizeof(uint16_t) * (size_t)ni);
    float h = size * 0.5f;
    int vi = 0;
    for (int z = 0; z <= tiles; z++) {
        for (int x = 0; x <= tiles; x++) {
            float fx = (float)x / (float)tiles;
            float fz = (float)z / (float)tiles;
            v3 p = v3f(-h + fx * size, 0.0f, h - fz * size);
            m.verts[vi++] = rg__vertex(p, v3f(0,1,0), fx, fz, v3f(1,0,0), 1.0f);
        }
    }
    int ii = 0;
    for (int z = 0; z < tiles; z++) {
        for (int x = 0; x < tiles; x++) {
            uint16_t i0 = (uint16_t)(z * (tiles + 1) + x);
            uint16_t i1 = (uint16_t)(i0 + 1);
            uint16_t i2 = (uint16_t)(i0 + (tiles + 1));
            uint16_t i3 = (uint16_t)(i2 + 1);
            // CCW seen from +Y
            m.indices[ii++] = i0; m.indices[ii++] = i1; m.indices[ii++] = i2;
            m.indices[ii++] = i2; m.indices[ii++] = i1; m.indices[ii++] = i3;
        }
    }
    return m;
}

static inline rg_mesh_data rg_make_sphere(float radius, int slices, int stacks) {
    if (slices < 3) slices = 3;
    if (stacks < 2) stacks = 2;
    int nv = (slices + 1) * (stacks + 1);
    int ni = slices * stacks * 6;
    rg_mesh_data m;
    m.num_verts = nv;
    m.num_indices = ni;
    m.verts = (rg_vertex*)malloc(sizeof(rg_vertex) * (size_t)nv);
    m.indices = (uint16_t*)malloc(sizeof(uint16_t) * (size_t)ni);
    int vi = 0;
    for (int y = 0; y <= stacks; y++) {
        float v = (float)y / (float)stacks;
        float phi = v * RG_PI;
        for (int x = 0; x <= slices; x++) {
            float u = (float)x / (float)slices;
            float theta = u * 2.0f * RG_PI;
            v3 n = v3f(sinf(phi) * cosf(theta), cosf(phi), sinf(phi) * sinf(theta));
            v3 t = v3f(-sinf(theta), 0.0f, cosf(theta));
            m.verts[vi++] = rg__vertex(v3_scale(n, radius), n, u, 1.0f - v, t, 1.0f);
        }
    }
    int ii = 0;
    for (int y = 0; y < stacks; y++) {
        for (int x = 0; x < slices; x++) {
            uint16_t i0 = (uint16_t)(y * (slices + 1) + x);
            uint16_t i1 = (uint16_t)(i0 + 1);
            uint16_t i2 = (uint16_t)(i0 + (slices + 1));
            uint16_t i3 = (uint16_t)(i2 + 1);
            m.indices[ii++] = i0; m.indices[ii++] = i1; m.indices[ii++] = i2;
            m.indices[ii++] = i1; m.indices[ii++] = i3; m.indices[ii++] = i2;
        }
    }
    return m;
}

#endif // RG_GEOMETRY_H
