@vs vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;
layout(location=2) in vec2 a_uv;

layout(binding=0, std140) uniform vs_params {
    mat4 model;
    mat4 view;
    mat4 proj;
};

out vec3 v_normal;
out vec2 v_uv;

void main() {
    v_normal = mat3(model) * a_normal;
    v_uv = a_uv;
    gl_Position = proj * view * model * vec4(a_pos, 1.0);
}
@end

@fs fs
in vec3 v_normal;
in vec2 v_uv;
out vec4 frag_color;

void main() {
    // Color each face by its dominant axis, and add a UV grid for orientation.
    vec3 n = normalize(v_normal);
    vec3 base = abs(n);
    vec2 grid = smoothstep(0.02, 0.0, abs(fract(v_uv * 4.0) - 0.5));
    frag_color = vec4(base * (0.75 + 0.25 * grid.x * grid.y), 1.0);
}
@end

@program cube vs fs
