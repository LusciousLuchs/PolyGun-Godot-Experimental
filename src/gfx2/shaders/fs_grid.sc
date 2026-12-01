$input v_pos
// Gunsmith3D - the floor grid (scene.cpp GRID_FS): anti-aliased lines from screen-space derivatives
#include <bgfx_shader.sh>
uniform vec4 plane; uniform vec4 viewPos;
uniform vec4 cBase; uniform vec4 cFine; uniform vec4 cMinor; uniform vec4 cMajor;
uniform vec4 steps; uniform vec4 centre; uniform vec4 radius;
float gridLine(vec2 p, float s, float w) {
 vec2 c = p/s; vec2 fw = max(fwidth(c),vec2_splat(1e-6));
 vec2 g = abs(fract(c-0.5)-0.5)/fw;
 float a = 1.0-clamp(min(g.x,g.y)-(w-1.0)*0.5,0.0,1.0);
 float px = 1.0/max(fw.x,fw.y);
 return a*smoothstep(4.0,12.0,px);
}
vec4 over(vec4 top, vec4 under) {
 float a = top.w+under.w*(1.0-top.w);
 if (a < 1e-5) return vec4_splat(0.0);
 return vec4((top.xyz*top.w+under.xyz*under.w*(1.0-top.w))/a, a);
}
void main()
{
 vec2 p = plane.x < 0.5 ? v_pos.xy : v_pos.xz;
 vec3 nrm = plane.x < 0.5 ? vec3(0.0,0.0,1.0) : vec3(0.0,1.0,0.0);
 float facing = dot(normalize(viewPos.xyz-v_pos),nrm);
 vec4 c = cBase;
 c = over(vec4(cFine.xyz, cFine.w*gridLine(p,steps.x,1.0)), c);
 c = over(vec4(cMinor.xyz, cMinor.w*gridLine(p,steps.y,1.0)), c);
 c = over(vec4(cMajor.xyz, cMajor.w*gridLine(p,steps.z,1.4)), c);
 float r = length(p-centre.xy);
 c.w *= (1.0-smoothstep(radius.x*0.45,radius.x,r))*smoothstep(0.0,0.2,facing);
 gl_FragColor = c;
}
