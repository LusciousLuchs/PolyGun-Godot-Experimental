$input v_texcoord0, v_color0
// Gunsmith3D - the shading's blur (ao.cpp BLUR_FS): neighbours count by how close they are to this point's plane
#include <bgfx_shader.sh>
SAMPLER2D(occTex, 2);
SAMPLER2D(depthTex, 1);
uniform mat4 invProj; uniform vec4 size; uniform vec4 radius; uniform vec4 ortho; uniform vec4 spread;
vec3 viewPosAt(vec2 uv) { float z = texture2D(depthTex,uv).x; vec2 n = uv*2.0-1.0;
 if (ortho.x > 0.5) { vec4 a = mul(invProj, vec4(n,0.0,1.0)); return vec3(a.xy/a.w,-z); }
 vec4 a = mul(invProj, vec4(n,1.0,1.0)); vec3 r = a.xyz/a.w; return r*(z/max(-r.z,1e-6)); }
void main()
{
 vec2 uv = gl_FragCoord.xy/size.xy; vec2 px = 1.0/size.xy;
 vec3 P = viewPosAt(uv);
 vec3 Pr = viewPosAt(uv+vec2(px.x,0.0)); vec3 Pl = viewPosAt(uv-vec2(px.x,0.0)); vec3 Pu = viewPosAt(uv+vec2(0.0,px.y)); vec3 Pd = viewPosAt(uv-vec2(0.0,px.y));
 vec3 dx = abs(Pr.z-P.z) < abs(P.z-Pl.z) ? Pr-P : P-Pl; vec3 dy = abs(Pu.z-P.z) < abs(P.z-Pd.z) ? Pu-P : P-Pd;
 vec3 N = normalize(cross(dx,dy));
 float sum = 0.0; float w = 0.0;
 for (int x = -2; x <= 1; x++) for (int y = -2; y <= 1; y++) {
  vec2 q = uv+(vec2(float(x),float(y))+0.5)*px*spread.x-0.5*px; float off = abs(dot(viewPosAt(q)-P,N));
  float k = exp(-off/(radius.x*0.2+1e-5));
  sum += texture2D(occTex,q).x*k; w += k; }
 float ao = sum/max(w,1e-4); gl_FragColor = vec4(ao,ao,ao,1.0);
}
