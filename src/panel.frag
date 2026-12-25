#version 450
// PANELKA fragment shader. Legacy vertex light OR a separate lightmap; adds the
// flashlight and the fog. Output is premultiplied: blend ONE, ONE_MINUS_SRC_ALPHA.
// The normal picks the kind of surface (see world.h):
//   (0, 0,0) raw: HUD and hands, no fog, no flashlight
//   (0,-2,0) observer: a silhouette that the fog barely touches
//   (0, 3,0) decal, dust, smoke: texture alpha is opacity
//   (0, 5,0) light: added to the picture
//   unit     world: texture alpha 0 means the texel shines by itself
// host_main.c repeats this arithmetic: change both.
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 2) in vec3 v_normal;
layout(location = 3) in vec3 v_world;
layout(location = 4) in vec2 v_light_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texture;
layout(set = 0, binding = 1) uniform sampler2D u_lightmap;
layout(push_constant) uniform Push { mat4 mvp; vec4 fog; vec4 eye; vec4 flashDir; } pc;

// PS1-inspired fixed RGB555 profile. Do not quantize HUD/hands or alpha.
vec3 retro_color(vec3 c)
{
    vec2 cell = floor(gl_FragCoord.xy);
    vec2 p = cell - floor(cell * 0.25) * 4.0;
    float d;
    if (p.y < 1.0) d = p.x < 1.0 ? -4.0 : p.x < 2.0 ? 0.0 : p.x < 3.0 ? -3.0 : 1.0;
    else if (p.y < 2.0) d = p.x < 1.0 ? 2.0 : p.x < 2.0 ? -2.0 : p.x < 3.0 ? 3.0 : -1.0;
    else if (p.y < 3.0) d = p.x < 1.0 ? -3.0 : p.x < 2.0 ? 1.0 : p.x < 3.0 ? -4.0 : 0.0;
    else d = p.x < 1.0 ? 3.0 : p.x < 2.0 ? -1.0 : p.x < 3.0 ? 2.0 : -2.0;
    return floor(clamp(c * 255.0 + vec3(d), vec3(0.0), vec3(255.0)) / 8.0) / 31.0;
}

void main()
{
    vec4 tex = texture(u_texture, v_uv);
    vec3 col = tex.rgb * v_color.rgb;
    float alpha = tex.a * v_color.a;
    vec3 ray = v_world - pc.eye.xyz;
    float dist = max(length(ray), 0.001);
    ray /= dist;
    float air = exp(-dist * pc.fog.w);
    // Fog is lighter overhead and dark in the depths; the sky is the same fog.
    vec3 fog = pc.fog.rgb * (1.0 + ray.y * (ray.y > 0.0 ? 0.16 : 0.62));

    if (v_normal.y > 4.0) {
        o_color = vec4(col * (alpha * (0.2 + 0.8 * air)), 0.0);
    } else if (v_normal.y < -1.5) {
        o_color = vec4(mix(fog, col, 0.72 + 0.28 * air), 1.0);
    } else if (dot(v_normal, v_normal) < 0.01) {
        o_color = vec4(col * alpha, alpha);
    } else {
        if (v_light_uv.x > 0.0 && v_light_uv.y > 0.0)
            col *= texture(u_lightmap, v_light_uv).rgb * 2.0;
        float decal = v_normal.y > 2.0 ? 1.0 : 0.0;
        float shine = (1.0 - tex.a) * (1.0 - decal);
        // Flashlight on the bare paint, whatever light is baked in.
        float top = max(max(v_color.r, v_color.g), max(v_color.b, 0.2));
        float facing = mix(clamp(0.25 - 0.75 * dot(v_normal, ray), 0.0, 1.0), 0.18, decal);
        float cone = dot(ray, pc.flashDir.xyz);
        float spot = clamp((cone - 0.80) * 6.5, 0.0, 1.0);
        spot = spot * spot * 0.85 + clamp(cone, 0.0, 1.0) * 0.12;
        float beam = pc.flashDir.w * spot * facing * min(0.9 + 0.36 * dist, 2.7) / (1.0 + dist * (0.05 + 0.006 * dist));
        col += tex.rgb * v_color.rgb / top * vec3(1.0, 0.93, 0.78) * beam;
        col = mix(col, tex.rgb * 1.12, shine);
        col = mix(fog, col, mix(air, 1.0, shine * 0.35));
        if (decal < 0.5) col = retro_color(col);
        alpha = mix(1.0, alpha, decal);
        o_color = vec4(col * alpha, alpha);
    }
}
