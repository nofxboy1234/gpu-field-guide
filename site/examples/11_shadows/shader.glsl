@vs depth_vs
layout(location=0) in vec3 a_pos;
layout(binding=0, std140) uniform depth_params {
    mat4 light_mvp;
};
void main() {
    gl_Position = light_mvp * vec4(a_pos, 1.0);
}
@end

@fs depth_fs
void main() {}
@end

@program depth depth_vs depth_fs

@vs scene_vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;

layout(binding=0, std140) uniform scene_vs_params {
    mat4 model;
    mat4 view;
    mat4 proj;
    mat4 normal_mat;
    mat4 light_mvp;
};

out vec3 v_world;
out vec3 v_normal;
out vec4 v_light_pos;

void main() {
    vec4 world = model * vec4(a_pos, 1.0);
    v_world = world.xyz;
    v_normal = mat3(normal_mat) * a_normal;
    v_light_pos = light_mvp * world;
    gl_Position = proj * view * world;
}
@end

@fs scene_fs
layout(binding=0) uniform texture2D shadow_tex;
layout(binding=0) uniform sampler shadow_smp;

layout(binding=1, std140) uniform scene_fs_params {
    vec4 light_pos;
    vec4 view_pos;
    vec4 base_color;
};

in vec3 v_world;
in vec3 v_normal;
in vec4 v_light_pos;
out vec4 frag_color;

float shadow_factor(vec3 proj) {
    vec3 uvz = proj * 0.5 + 0.5;
    if (uvz.x < 0.0 || uvz.x > 1.0 || uvz.y < 0.0 || uvz.y > 1.0 || uvz.z > 1.0) {
        return 1.0;
    }
    float bias = 0.0015;
    float sum = 0.0;
    vec2 texel = vec2(1.0 / 2048.0);
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 off = vec2(float(x), float(y)) * texel;
            sum += texture(sampler2DShadow(shadow_tex, shadow_smp),
                           vec3(uvz.xy + off, uvz.z - bias));
        }
    }
    return sum / 9.0;
}

void main() {
    vec3 n = normalize(v_normal);
    vec3 l = normalize(light_pos.xyz - v_world);
    float ndl = max(dot(n, l), 0.0);
    float sh = shadow_factor(v_light_pos.xyz / v_light_pos.w);
    vec3 ambient = base_color.rgb * vec3(0.12, 0.13, 0.16);
    vec3 diffuse = base_color.rgb * ndl * vec3(1.0, 0.95, 0.85);
    frag_color = vec4(ambient + diffuse * sh, 1.0);
}
@end

@program scene scene_vs scene_fs
