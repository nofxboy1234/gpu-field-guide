@vs vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;
layout(location=4) in vec4 i_pos_scale;
layout(location=5) in vec4 i_color;

layout(binding=0, std140) uniform vs_params {
    mat4 view;
    mat4 proj;
};

out vec3 v_normal;
out vec3 v_world;
out vec3 v_color;

void main() {
    vec3 world = a_pos * i_pos_scale.w + i_pos_scale.xyz;
    v_world = world;
    v_normal = a_normal;
    v_color = i_color.rgb;
    gl_Position = proj * view * vec4(world, 1.0);
}
@end

@fs fs
layout(binding=1, std140) uniform fs_params {
    vec4 light_dir;
};
in vec3 v_normal;
in vec3 v_world;
in vec3 v_color;
out vec4 frag_color;
void main() {
    vec3 n = normalize(v_normal);
    float ndl = max(dot(n, normalize(-light_dir.xyz)), 0.0);
    // checkerboard the ground by world position to make the repetition visible
    frag_color = vec4(v_color * (0.25 + 0.75 * ndl), 1.0);
}
@end

@program instanced vs fs
