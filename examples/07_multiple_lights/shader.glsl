@vs vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;

layout(binding=0, std140) uniform vs_params {
    mat4 model;
    mat4 view;
    mat4 proj;
    mat4 normal_mat;
};

out vec3 v_world;
out vec3 v_normal;

void main() {
    vec4 world = model * vec4(a_pos, 1.0);
    v_world = world.xyz;
    v_normal = mat3(normal_mat) * a_normal;
    gl_Position = proj * view * world;
}
@end

@fs fs
layout(binding=1, std140) uniform fs_params {
    vec4 view_pos;
    vec4 light_pos[4];
    vec4 light_color[4];
    vec4 light_params[4];   // x = intensity, y = radius
    vec4 dir_dir;           // xyz = direction toward the light, w = intensity
};

in vec3 v_world;
in vec3 v_normal;
out vec4 frag_color;

void main() {
    vec3 n = normalize(v_normal);
    vec3 v = normalize(view_pos.xyz - v_world);
    vec3 albedo = vec3(0.62, 0.60, 0.58);
    vec3 color = albedo * vec3(0.04, 0.045, 0.06);

    // directional fill
    vec3 dl = normalize(dir_dir.xyz);
    float dnl = max(dot(n, dl), 0.0);
    color += albedo * dnl * dir_dir.w;

    for (int i = 0; i < 4; i++) {
        vec3 to_light = light_pos[i].xyz - v_world;
        float dist = length(to_light);
        vec3 l = to_light / max(dist, 0.0001);
        float att = clamp(1.0 - dist / light_params[i].y, 0.0, 1.0);
        att *= att;
        float ndl = max(dot(n, l), 0.0);
        vec3 h = normalize(l + v);
        float spec = pow(max(dot(n, h), 0.0), 48.0) * 0.5;
        color += (albedo * ndl + vec3(spec)) * light_color[i].rgb
               * light_params[i].x * att;
    }
    frag_color = vec4(color, 1.0);
}
@end

@program many vs fs
