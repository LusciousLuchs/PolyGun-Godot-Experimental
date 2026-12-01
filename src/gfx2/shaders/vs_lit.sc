$input a_position, a_texcoord0, a_normal, a_color0
$output v_texcoord0, v_color0, v_normal, v_pos
// Gunsmith3D - the lit shader's vertex half (gfx.cpp VS)
#include <bgfx_shader.sh>
#include "common.sh"
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
void main()
{
    v_texcoord0 = a_texcoord0;
    v_color0 = a_color0;
    v_normal = normalize(mul(matNormal, vec4(a_normal, 0.0)).xyz);
    v_pos = mul(matModel, vec4(a_position, 1.0)).xyz;
    gl_Position = clipFix(mul(mvp, vec4(a_position, 1.0)));
}
