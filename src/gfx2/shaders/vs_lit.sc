$input a_position, a_normal, a_color0
$output v_normal, v_pos, v_color
// Gunsmith3D - the lit shader's vertex half (the new engine): world position, normal and vertex colour
#include <bgfx_shader.sh>
void main()
{
    vec4 wp = mul(u_model[0], vec4(a_position, 1.0));
    v_pos = wp.xyz;
    v_normal = normalize(mul(u_model[0], vec4(a_normal, 0.0)).xyz);
    v_color = a_color0;
    gl_Position = mul(u_viewProj, wp);
}
