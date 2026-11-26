@vs sky_vs
layout(location=0) in vec3 a_pos;
layout(binding=0, std140) uniform sky_params {
    mat4 view;
    mat4 proj;
};
out vec3 v_dir;
void main() {
    v_dir = a_pos;
    vec4 clip = proj * mat4(mat3(view)) * vec4(a_pos, 1.0);
    gl_Position = clip.xyww;
}
@end

@fs sky_fs
layout(binding=0) uniform textureCube env_tex;
layout(binding=0) uniform sampler env_smp;
in vec3 v_dir;
out vec4 frag_color;
void main() {
    frag_color = vec4(texture(samplerCube(env_tex, env_smp), normalize(v_dir)).rgb, 1.0);
}
@end

@program sky sky_vs sky_fs

@vs obj_vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;
layout(binding=0, std140) uniform obj_vs_params {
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

@fs obj_fs
layout(binding=1) uniform textureCube env_cube;
layout(binding=1) uniform sampler env_cube_smp;
layout(binding=1, std140) uniform obj_fs_params {
    vec4 view_pos;
    vec4 base_color;
};
in vec3 v_world;
in vec3 v_normal;
out vec4 frag_color;
void main() {
    vec3 n = normalize(v_normal);
    vec3 v = normalize(view_pos.xyz - v_world);
    vec3 r = reflect(-v, n);
    vec3 env = texture(samplerCube(env_cube, env_cube_smp), r).rgb;
    float fresnel = pow(1.0 - max(dot(n, v), 0.0), 4.0);
    vec3 col = mix(base_color.rgb, env, clamp(0.25 + 0.75 * fresnel, 0.0, 1.0));
    frag_color = vec4(col, 1.0);
}
@end

@program object obj_vs obj_fs
