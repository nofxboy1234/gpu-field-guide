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
    vec4 base_color;
    vec4 light_dir;
};

in vec3 v_world;
in vec3 v_normal;
out vec4 frag_color;

void main() {
    vec3 n = normalize(v_normal);
    vec3 l = normalize(-light_dir.xyz);
    float ndl = max(dot(n, l), 0.0);
    float sky = 0.5 + 0.5 * n.y;
    vec3 ambient = vec3(0.10, 0.12, 0.16) * sky;
    vec3 color = base_color.rgb * (ambient + ndl * vec3(1.0, 0.95, 0.85));
    // simple distance fade so the ground plane does not end abruptly
    frag_color = vec4(color, 1.0);
}
@end

@program scene vs fs
