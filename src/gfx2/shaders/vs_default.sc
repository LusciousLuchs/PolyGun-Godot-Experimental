$input a_position, a_texcoord0, a_color0
$output v_texcoord0, v_color0
// Gunsmith3D - raylib's default vertex shader (2D, text, lines, the panels, plain meshes)
#include <bgfx_shader.sh>
#include "common.sh"
uniform mat4 mvp;
void main()
{
    v_texcoord0 = a_texcoord0;
    v_color0 = a_color0;
    gl_Position = clipFix(mul(mvp, vec4(a_position, 1.0)));
}
