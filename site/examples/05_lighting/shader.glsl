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
    vec4 light_pos;
    vec4 view_pos;
    vec4 light_color;
    vec4 params;        // x = shininess, y = emissive flag
};

in vec3 v_world;
in vec3 v_normal;
out vec4 frag_color;

void main() {
    if (params.y > 0.5) {
        frag_color = vec4(base_color.rgb, 1.0);
        return;
    }
    vec3 n = normalize(v_normal);
    vec3 l = normalize(light_pos.xyz - v_world);
    vec3 v = normalize(view_pos.xyz - v_world);
    vec3 h = normalize(l + v);

    float ndl = max(dot(n, l), 0.0);
    float ndh = max(dot(n, h), 0.0);
    float spec = pow(ndh, params.x);

    // distance attenuation (1 / (1 + d*d)) keeps the units simple
    float dist = length(light_pos.xyz - v_world);
    float att = 1.0 / (1.0 + 0.09 * dist + 0.032 * dist * dist);

    vec3 ambient = vec3(0.12, 0.13, 0.15) * base_color.rgb;
    vec3 diffuse = base_color.rgb * ndl;
    vec3 specular = vec3(0.5) * spec;
    frag_color = vec4(ambient + (diffuse + specular) * light_color.rgb * att, 1.0);
}
@end

@program lighting vs fs
