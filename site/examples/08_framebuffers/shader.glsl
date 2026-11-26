@vs scene_vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;

layout(binding=0, std140) uniform vs_params {
    mat4 mvp;
    mat4 normal_mat;
};

out vec3 v_normal;
void main() {
    v_normal = mat3(normal_mat) * a_normal;
    gl_Position = mvp * vec4(a_pos, 1.0);
}
@end

@fs scene_fs
layout(binding=1, std140) uniform fs_params {
    vec4 light_dir;
};
in vec3 v_normal;
out vec4 frag_color;
void main() {
    vec3 n = normalize(v_normal);
    vec3 base = abs(n) * 0.7 + 0.15;
    float ndl = max(dot(n, normalize(-light_dir.xyz)), 0.0);
    frag_color = vec4(base * (0.25 + 0.75 * ndl), 1.0);
}
@end

@program scene scene_vs scene_fs

@vs post_vs
out vec2 v_uv;
void main() {
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    v_uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
@end

@fs post_fs
layout(binding=0) uniform texture2D scene_tex;
layout(binding=0) uniform sampler scene_smp;
layout(binding=1, std140) uniform post_params {
    vec4 params;    // x = time, y = effect mix
};
in vec2 v_uv;
out vec4 frag_color;
void main() {
    vec2 uv = v_uv;
    // a little chromatic offset: sample R and B at slightly different positions
    float off = 0.002 + 0.001 * sin(params.x * 2.0);
    float r = texture(sampler2D(scene_tex, scene_smp), uv + vec2(off, 0.0)).r;
    float g = texture(sampler2D(scene_tex, scene_smp), uv).g;
    float b = texture(sampler2D(scene_tex, scene_smp), uv - vec2(off, 0.0)).b;
    vec3 col = vec3(r, g, b);
    float gray = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(col, vec3(gray), 0.35 * params.y);
    // vignette
    vec2 d = uv - 0.5;
    col *= 1.0 - dot(d, d) * 1.1;
    // scanline
    col *= 0.92 + 0.08 * sin(uv.y * 900.0);
    frag_color = vec4(col, 1.0);
}
@end

@program post post_vs post_fs
