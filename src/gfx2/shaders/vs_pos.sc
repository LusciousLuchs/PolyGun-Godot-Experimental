$input a_position
$output v_pos
// Gunsmith3D - position only (the backdrop and the floor grid, scene.cpp); v_pos = the world point
#include <bgfx_shader.sh>
#include "common.sh"
uniform mat4 mvp;
uniform mat4 matModel;
void main()
{
    v_pos = mul(matModel, vec4(a_position, 1.0)).xyz;
    gl_Position = clipFix(mul(mvp, vec4(a_position, 1.0)));
}
