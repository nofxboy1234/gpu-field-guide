@vs vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;
layout(location=2) in vec2 a_uv;

layout(binding=0, std140) uniform vs_params {
    mat4 model;
    mat4 view;
    mat4 proj;
    mat4 normal_mat;
};

out vec3 v_world;
out vec3 v_normal;
out vec2 v_uv;

void main() {
    vec4 world = model * vec4(a_pos, 1.0);
    v_world = world.xyz;
    v_normal = mat3(normal_mat) * a_normal;
    v_uv = a_uv;
    gl_Position = proj * view * world;
}
@end

@fs fs
layout(binding=0) uniform texture2D diffuse_tex;
layout(binding=0) uniform sampler diffuse_smp;
layout(binding=1) uniform texture2D specular_tex;
layout(binding=1) uniform sampler specular_smp;

layout(binding=1, std140) uniform fs_params {
    vec4 light_pos;
    vec4 view_pos;
    vec4 light_color;
    vec4 params;      // x = shininess
};

in vec3 v_world;
in vec3 v_normal;
in vec2 v_uv;
out vec4 frag_color;

void main() {
    vec3 albedo = texture(sampler2D(diffuse_tex, diffuse_smp), v_uv).rgb;
    float spec_mask = texture(sampler2D(specular_tex, specular_smp), v_uv).r;

    vec3 n = normalize(v_normal);
    vec3 l = normalize(light_pos.xyz - v_world);
    vec3 v = normalize(view_pos.xyz - v_world);
    vec3 h = normalize(l + v);

    float dist = length(light_pos.xyz - v_world);
    float att = 1.0 / (1.0 + 0.07 * dist + 0.017 * dist * dist);

    vec3 ambient = albedo * vec3(0.10, 0.11, 0.13);
    vec3 diffuse = albedo * max(dot(n, l), 0.0);
    float spec = pow(max(dot(n, h), 0.0), params.x);
    vec3 specular = spec_mask * spec * vec3(1.0);

    frag_color = vec4(ambient + (diffuse + specular) * light_color.rgb * att, 1.0);
}
@end

@program maps vs fs
