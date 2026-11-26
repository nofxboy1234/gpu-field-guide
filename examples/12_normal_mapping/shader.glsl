@vs vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;
layout(location=2) in vec2 a_uv;
layout(location=3) in vec4 a_tangent;

layout(binding=0, std140) uniform vs_params {
    mat4 model;
    mat4 view;
    mat4 proj;
    mat4 normal_mat;
};

out vec3 v_world;
out vec3 v_normal;
out vec3 v_tangent;
out vec3 v_bitangent;
out vec2 v_uv;

void main() {
    vec4 world = model * vec4(a_pos, 1.0);
    v_world = world.xyz;
    mat3 nm = mat3(normal_mat);
    v_normal = normalize(nm * a_normal);
    v_tangent = normalize(nm * a_tangent.xyz);
    v_bitangent = cross(v_normal, v_tangent) * a_tangent.w;
    v_uv = a_uv * 2.0;
    gl_Position = proj * view * world;
}
@end

@fs fs
layout(binding=0) uniform texture2D normal_tex;
layout(binding=0) uniform sampler normal_smp;

layout(binding=1, std140) uniform fs_params {
    vec4 light_pos;
    vec4 view_pos;
    vec4 base_color;
    vec4 params;      // x = normal strength
};

in vec3 v_world;
in vec3 v_normal;
in vec3 v_tangent;
in vec3 v_bitangent;
in vec2 v_uv;
out vec4 frag_color;

void main() {
    vec3 tex_n = texture(sampler2D(normal_tex, normal_smp), v_uv).xyz * 2.0 - 1.0;
    tex_n.xy *= params.x;
    mat3 tbn = mat3(normalize(v_tangent), normalize(v_bitangent), normalize(v_normal));
    vec3 n = normalize(tbn * tex_n);
    vec3 l = normalize(light_pos.xyz - v_world);
    vec3 v = normalize(view_pos.xyz - v_world);
    vec3 h = normalize(l + v);
    float ndl = max(dot(n, l), 0.0);
    float spec = pow(max(dot(n, h), 0.0), 64.0);
    vec3 ambient = base_color.rgb * 0.15;
    frag_color = vec4(ambient + base_color.rgb * ndl + vec3(spec) * 0.4, 1.0);
}
@end

@program bump vs fs
