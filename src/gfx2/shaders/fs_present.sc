$input v_texcoord0, v_color0
// Gunsmith3D - the finished picture onto the window
#include <bgfx_shader.sh>
SAMPLER2D(texture0, 0);
void main() { gl_FragColor = vec4(texture2D(texture0, v_texcoord0).xyz, 1.0); }
