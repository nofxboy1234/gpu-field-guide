// rg_camera.h - a tiny fly camera, no sokol dependencies.
#ifndef RG_CAMERA_H
#define RG_CAMERA_H

#include "rg_math.h"

typedef struct {
    v3 pos;
    float yaw;      // radians, 0 looks down -Z
    float pitch;    // radians, clamped
    float speed;    // units per second
} rg_camera;

static inline rg_camera rg_camera_make(v3 pos, float yaw, float pitch, float speed) {
    return (rg_camera){ pos, yaw, pitch, speed };
}

static inline v3 rg_camera_forward(const rg_camera* c) {
    float cp = cosf(c->pitch);
    return v3f(sinf(c->yaw) * cp, sinf(c->pitch), -cosf(c->yaw) * cp);
}

static inline v3 rg_camera_right(const rg_camera* c) {
    return v3f(cosf(c->yaw), 0.0f, sinf(c->yaw));
}

static inline m4 rg_camera_view(const rg_camera* c) {
    v3 target = v3_add(c->pos, rg_camera_forward(c));
    return m4_look_at(c->pos, target, v3f(0, 1, 0));
}

// yaw/pitch in radians, pitch clamped to just under +/- 90 degrees.
static inline void rg_camera_look(rg_camera* c, float dyaw, float dpitch) {
    c->yaw += dyaw;
    c->pitch += dpitch;
    const float lim = 1.5533431f; // 89 degrees
    if (c->pitch > lim) c->pitch = lim;
    if (c->pitch < -lim) c->pitch = -lim;
}

static inline void rg_camera_move(rg_camera* c, float forward, float right, float up) {
    v3 f = rg_camera_forward(c);
    v3 r = rg_camera_right(c);
    c->pos = v3_add(c->pos, v3_scale(f, forward));
    c->pos = v3_add(c->pos, v3_scale(r, right));
    c->pos.y += up;
}

#endif // RG_CAMERA_H
