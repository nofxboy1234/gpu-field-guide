@vs scene_vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;
layout(binding=0, std140) uniform scene_vs_params {
    mat4 mvp;
    mat4 normal_mat;
};
out vec3 v_normal;
out vec3 v_world;
void main() {
    v_normal = mat3(normal_mat) * a_normal;
    v_world = a_pos;
    gl_Position = mvp * vec4(a_pos, 1.0);
}
@end

@fs scene_fs
layout(binding=1, std140) uniform scene_fs_params {
    vec4 emissive;      // rgb = emissive color, a = emissive strength
    vec4 base_color;
};
in vec3 v_normal;
in vec3 v_world;
out vec4 frag_color;
void main() {
    vec3 n = normalize(v_normal);
    float ndl = max(dot(n, normalize(vec3(0.4, 0.8, 0.5))), 0.0);
    vec3 lit = base_color.rgb * (0.18 + 0.82 * ndl);
    frag_color = vec4(lit + emissive.rgb * emissive.a, 1.0);
}
@end

@program scene scene_vs scene_fs

@vs fullscreen_vs
out vec2 v_uv;
void main() {
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    v_uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
@end

@fs bright_fs
layout(binding=0) uniform texture2D hdr_tex;
layout(binding=0) uniform sampler hdr_smp;
layout(binding=1, std140) uniform bright_params {
    vec4 params;        // x = threshold, y = knee
};
in vec2 v_uv;
out vec4 frag_color;
void main() {
    vec3 c = texture(sampler2D(hdr_tex, hdr_smp), v_uv).rgb;
    float brightness = max(c.r, max(c.g, c.b));
    float knee = params.x * params.y;
    float soft = clamp(brightness - params.x + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 0.0001);
    float contribution = max(soft, brightness - params.x) / max(brightness, 0.0001);
    frag_color = vec4(c * contribution, 1.0);
}
@end

@program bright fullscreen_vs bright_fs

@fs blur_fs
layout(binding=0) uniform texture2D blur_tex;
layout(binding=0) uniform sampler blur_smp;
layout(binding=1, std140) uniform blur_params {
    vec4 params;        // xy = direction in texels, zw = texel size
};
in vec2 v_uv;
out vec4 frag_color;
void main() {
    vec2 dir = params.xy * params.zw;
    vec3 sum = texture(sampler2D(blur_tex, blur_smp), v_uv).rgb * 0.227027;
    sum += texture(sampler2D(blur_tex, blur_smp), v_uv + dir * 1.384615).rgb * 0.316216;
    sum += texture(sampler2D(blur_tex, blur_smp), v_uv - dir * 1.384615).rgb * 0.316216;
    sum += texture(sampler2D(blur_tex, blur_smp), v_uv + dir * 3.230769).rgb * 0.070270;
    sum += texture(sampler2D(blur_tex, blur_smp), v_uv - dir * 3.230769).rgb * 0.070270;
    frag_color = vec4(sum, 1.0);
}
@end

@program blur fullscreen_vs blur_fs

@fs composite_fs
layout(binding=0) uniform texture2D hdr_tex;
layout(binding=0) uniform sampler hdr_smp;
layout(binding=1) uniform texture2D bloom_tex;
layout(binding=1) uniform sampler bloom_smp;
layout(binding=2, std140) uniform composite_params {
    vec4 params;        // x = exposure, y = bloom strength, z = time
};
in vec2 v_uv;
out vec4 frag_color;

vec3 aces(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(sampler2D(hdr_tex, hdr_smp), v_uv).rgb;
    vec3 bloom = texture(sampler2D(bloom_tex, bloom_smp), v_uv).rgb;
    vec3 c = hdr + bloom * params.y;
    c = aces(c * params.x);
    c = pow(c, vec3(1.0 / 2.2));
    frag_color = vec4(c, 1.0);
}
@end

@program composite fullscreen_vs composite_fs
