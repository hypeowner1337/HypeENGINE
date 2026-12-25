#version 450
// PANELKA vertex shader, used for everything: world, hands and HUD differ only
// in the matrix. Attribute locations follow xsdk's convention (samples/cube).
// NOTE: xsc encodes location 3 as a TEXCOORD1 vertex fetch (0=POSITION,
// 1=COLOR, 2=TEXCOORD0, 3+=TEXCOORD(idx-2)), so the vertex layout in
// main_xsdk.c must supply TEXCOORD index 1 at the normal's offset --
// XSDK_USAGE_NORMAL would not match and the shader would not load on a console.
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec3 a_normal;
layout(location = 4) in vec2 a_light_uv; // TEXCOORD2, separate from texture UV
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;
layout(location = 2) out vec3 v_normal;
layout(location = 3) out vec3 v_world;
layout(location = 4) out vec2 v_light_uv;
// Must match panel.frag and main_xsdk.c exactly.
// fog: rgb at the horizon, w density. eye.xyz: camera. flashDir.xyz: where the
// flashlight points, w: 1 when it is on.
layout(push_constant) uniform Push { mat4 mvp; vec4 fog; vec4 eye; vec4 flashDir; } pc;

void main()
{
    v_world = a_position;
    v_uv = a_uv;
    v_color = a_color;
    v_normal = a_normal;
    v_light_uv = a_light_uv;
    gl_Position = pc.mvp * vec4(a_position, 1.0);
}
