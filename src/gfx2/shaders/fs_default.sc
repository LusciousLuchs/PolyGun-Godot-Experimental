$input v_texcoord0, v_color0
// Gunsmith3D - raylib's default fragment shader: the texture x the colour x the vertex colour
#include <bgfx_shader.sh>
SAMPLER2D(texture0, 0);
uniform vec4 colDiffuse;
void main()
{
    gl_FragColor = texture2D(texture0, v_texcoord0) * colDiffuse * v_color0;
}
