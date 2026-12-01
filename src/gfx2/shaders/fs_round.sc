$input v_texcoord0, v_color0
// Gunsmith3D - a scope's eyepiece: the picture cut to a circle, darker toward its rim (range.cpp)
#include <bgfx_shader.sh>
SAMPLER2D(texture0, 0);
uniform vec4 colDiffuse;
void main()
{
 vec2 d = v_texcoord0 - vec2(0.5, 0.5); float r = length(d); if (r > 0.5) discard;
 vec4 c = texture2D(texture0, v_texcoord0) * colDiffuse * v_color0; c.xyz *= 1.0 - smoothstep(0.38, 0.5, r) * 0.45; gl_FragColor = c;
}
