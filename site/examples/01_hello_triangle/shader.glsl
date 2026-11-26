@vs vs
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_color;
layout(binding=0, std140) uniform vs_params {
    mat4 mvp;
};
out vec3 v_color;
void main() {
    v_color = a_color;
    gl_Position = mvp * vec4(a_pos, 1.0);
}
@end

@fs fs
in vec3 v_color;
out vec4 frag_color;
void main() {
    frag_color = vec4(v_color, 1.0);
}
@end

@program triangle vs fs
