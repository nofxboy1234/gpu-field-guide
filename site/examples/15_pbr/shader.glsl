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
    vec4 cam_pos;
    vec4 albedo;        // rgb + alpha unused
    vec4 material;      // x = metallic, y = roughness, z = ambient occlusion
    vec4 light_pos[4];
    vec4 light_color[4];
};
in vec3 v_world;
in vec3 v_normal;
out vec4 frag_color;

const float PI = 3.14159265359;

float distribution_ggx(vec3 n, vec3 h, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float ndh = max(dot(n, h), 0.0);
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d + 0.0001);
}

float geometry_schlick_ggx(float ndv, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return ndv / (ndv * (1.0 - k) + k);
}

float geometry_smith(vec3 n, vec3 v, vec3 l, float roughness) {
    return geometry_schlick_ggx(max(dot(n, v), 0.0), roughness)
         * geometry_schlick_ggx(max(dot(n, l), 0.0), roughness);
}

vec3 fresnel_schlick(float cos_theta, vec3 f0) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cos_theta, 0.0, 1.0), 5.0);
}

void main() {
    vec3 n = normalize(v_normal);
    vec3 v = normalize(cam_pos.xyz - v_world);
    vec3 albedo_rgb = albedo.rgb;
    float metallic = material.x;
    float roughness = clamp(material.y, 0.04, 1.0);
    float ao = material.z;

    vec3 f0 = mix(vec3(0.04), albedo_rgb, metallic);
    vec3 lo = vec3(0.0);

    for (int i = 0; i < 4; i++) {
        vec3 to_light = light_pos[i].xyz - v_world;
        float dist = length(to_light);
        vec3 l = to_light / max(dist, 0.0001);
        vec3 h = normalize(v + l);

        float attenuation = 1.0 / (dist * dist + 1.0);
        vec3 radiance = light_color[i].rgb * light_color[i].a * attenuation;

        float ndf = distribution_ggx(n, h, roughness);
        float g = geometry_smith(n, v, l, roughness);
        vec3 f = fresnel_schlick(max(dot(h, v), 0.0), f0);

        vec3 numerator = ndf * g * f;
        float denominator = 4.0 * max(dot(n, v), 0.0) * max(dot(n, l), 0.0) + 0.0001;
        vec3 specular = numerator / denominator;
        vec3 kd = (vec3(1.0) - f) * (1.0 - metallic);

        float ndl = max(dot(n, l), 0.0);
        lo += (kd * albedo_rgb / PI + specular) * radiance * ndl;
    }

    // cheap ambient: a constant sky color with AO applied
    vec3 sky = mix(vec3(0.10, 0.12, 0.18), vec3(0.35, 0.42, 0.55), clamp(n.y * 0.5 + 0.5, 0.0, 1.0));
    vec3 ambient = (albedo_rgb * (1.0 - metallic) * 0.35 + f0 * 0.65) * sky * ao;
    vec3 color = ambient + lo;
    color = color / (color + vec3(1.0));
    color = pow(color, vec3(1.0 / 2.2));
    frag_color = vec4(color, 1.0);
}
@end

@program pbr vs fs
