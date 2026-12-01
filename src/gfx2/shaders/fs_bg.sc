$input v_pos
// Gunsmith3D - the designer's backdrop (scene.cpp BG_FS)
#include <bgfx_shader.sh>
uniform vec4 rect; uniform vec4 cInner; uniform vec4 cOuter; uniform vec4 radial; uniform vec4 grain;
void main()
{
 vec2 uv = (gl_FragCoord.xy-rect.xy)/rect.zw;
 float asp = rect.z/rect.w;
 vec2 d = (uv-vec2(0.5,0.56))*vec2(asp,1.0);
 float r = length(d)/length(vec2(asp,1.0)*0.5);
 float t = mix(1.0-uv.y, smoothstep(0.05,1.05,r), radial.x);
 vec3 c = mix(cInner.xyz,cOuter.xyz,t);
 float n = fract(sin(dot(floor(gl_FragCoord.xy),vec2(12.9898,78.233)))*43758.5453);
 c += vec3_splat((n-0.5)*grain.x);
 gl_FragColor = vec4(c,1.0);
}
