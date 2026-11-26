@vs geo_vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;
layout(binding=0, std140) uniform geo_vs_params {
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

@fs geo_fs
layout(binding=1, std140) uniform geo_fs_params {
    vec4 albedo;
};
in vec3 v_world;
in vec3 v_normal;
layout(location=0) out vec4 g_pos;
layout(location=1) out vec4 g_normal;
layout(location=2) out vec4 g_albedo;
void main() {
    g_pos = vec4(v_world, 1.0);
    g_normal = vec4(normalize(v_normal), 1.0);
    g_albedo = vec4(albedo.rgb, 1.0);
}
@end

@program geo geo_vs geo_fs

@vs light_vs
out vec2 v_uv;
void main() {
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    v_uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
@end

@fs light_fs
layout(binding=0) uniform texture2D g_pos;
layout(binding=0) uniform sampler g_pos_smp;
layout(binding=1) uniform texture2D g_normal;
layout(binding=1) uniform sampler g_normal_smp;
layout(binding=2) uniform texture2D g_albedo;
layout(binding=2) uniform sampler g_albedo_smp;
layout(binding=3, std140) uniform light_params {
    vec4 cam_pos;
    vec4 light_pos[3];
    vec4 light_color[3];
};
in vec2 v_uv;
out vec4 frag_color;
void main() {
    vec3 world = texture(sampler2D(g_pos, g_pos_smp), v_uv).xyz;
    vec3 n = normalize(texture(sampler2D(g_normal, g_normal_smp), v_uv).xyz);
    vec3 albedo = texture(sampler2D(g_albedo, g_albedo_smp), v_uv).rgb;
    vec3 v = normalize(cam_pos.xyz - world);
    vec3 color = albedo * vec3(0.05, 0.06, 0.08);
    for (int i = 0; i < 3; i++) {
        vec3 l = normalize(light_pos[i].xyz - world);
        float dist = length(light_pos[i].xyz - world);
        float att = 1.0 / (1.0 + 0.15 * dist + 0.05 * dist * dist);
        float ndl = max(dot(n, l), 0.0);
        vec3 h = normalize(l + v);
        float spec = pow(max(dot(n, h), 0.0), 32.0);
        color += (albedo * ndl + vec3(spec) * 0.4) * light_color[i].rgb * att;
    }
    color = color / (color + vec3(1.0));
    color = pow(color, vec3(1.0 / 2.2));
    frag_color = vec4(color, 1.0);
}
@end

@program light light_vs light_fs
