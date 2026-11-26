@vs vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_normal;
layout(location=2) in vec2 a_uv;
layout(binding=0, std140) uniform vs_params {
    mat4 mvp;
};
out vec2 v_uv;
out vec3 v_normal;
void main() {
    v_uv = a_uv;
    v_normal = a_normal;
    gl_Position = mvp * vec4(a_pos, 1.0);
}
@end

@fs fs
layout(binding=0) uniform texture2D tex;
layout(binding=0) uniform sampler smp;
layout(binding=1, std140) uniform fs_params {
    vec4 color;
    vec4 params;    // x = alpha cutoff (0 = blend, no discard)
};
in vec2 v_uv;
in vec3 v_normal;
out vec4 frag_color;
void main() {
    vec4 texel = texture(sampler2D(tex, smp), v_uv);
    float alpha = texel.a * color.a;
    if (params.x > 0.0 && alpha < params.x) {
        discard;
    }
    vec3 n = normalize(v_normal);
    float ndl = max(dot(n, normalize(vec3(0.4, 0.8, 0.5))), 0.0);
    frag_color = vec4(color.rgb * texel.rgb * (0.4 + 0.6 * ndl), alpha);
}
@end

@program blend vs fs
