$input v_texcoord0, v_color0
// Gunsmith3D - shading in corners (ao.cpp SSAO_FS)
#include <bgfx_shader.sh>
SAMPLER2D(depthTex, 1);
uniform mat4 proj; uniform mat4 invProj; uniform vec4 size; uniform vec4 radius; uniform vec4 ortho;
vec3 viewPosAt(vec2 uv) { float z = texture2D(depthTex,uv).x; vec2 n = uv*2.0-1.0;
 if (ortho.x > 0.5) { vec4 a = mul(invProj, vec4(n,0.0,1.0)); return vec3(a.xy/a.w,-z); }
 vec4 a = mul(invProj, vec4(n,1.0,1.0)); vec3 r = a.xyz/a.w; return r*(z/max(-r.z,1e-6)); }
void main()
{
 vec2 uv = gl_FragCoord.xy/size.xy;
 if (texture2D(depthTex,uv).x <= 0.0) { gl_FragColor = vec4_splat(1.0); return; }
 vec3 P = viewPosAt(uv);
 vec2 px = 1.0/size.xy;
 vec3 Pr = viewPosAt(uv+vec2(px.x,0.0)); vec3 Pl = viewPosAt(uv-vec2(px.x,0.0)); vec3 Pu = viewPosAt(uv+vec2(0.0,px.y)); vec3 Pd = viewPosAt(uv-vec2(0.0,px.y));
 vec3 dx = abs(Pr.z-P.z) < abs(P.z-Pl.z) ? Pr-P : P-Pl;
 vec3 dy = abs(Pu.z-P.z) < abs(P.z-Pd.z) ? Pu-P : P-Pd;
 vec3 N = normalize(cross(dx,dy)); if (N.z < 0.0) N = -N;
 vec3 T = normalize(cross(N, abs(N.y) < 0.95 ? vec3(0.0,1.0,0.0) : vec3(1.0,0.0,0.0))); vec3 B = cross(N,T);
 // the 4x4 tile of turns (the Bayer order the OpenGL shader lists)
 vec2 ip = mod(floor(gl_FragCoord.xy), 4.0);
 float xy = mod(ip.x + ip.y, 2.0); float xy2 = mod(floor(ip.x/2.0) + floor(ip.y/2.0), 2.0);
 float ord = xy*8.0 + mod(ip.y,2.0)*4.0 + xy2*2.0 + floor(ip.y/2.0);
 float rot = (ord+0.5)/16.0*6.2831853;
 float occ = 0.0;
 for (int i = 0; i < 32; i++) {
  float t = (float(i)+0.5)/32.0; float r = sqrt(t); float ph = float(i)*2.3999632+rot;
  vec3 s = vec3(r*cos(ph),r*sin(ph),sqrt(1.0-t));
  float sc = radius.x*mix(0.12,1.0,t);
  vec3 Q = P+(T*s.x+B*s.y+N*s.z)*sc;
  vec4 c = mul(proj, vec4(Q,1.0)); vec2 q = c.xy/c.w*0.5+0.5;
  if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) continue;
  vec3 v = viewPosAt(q)-P; float L = length(v);
  if (L < 1e-5) continue;
  float fall = 1.0-smoothstep(0.5,1.0,L/radius.x);
  occ += max(0.0,dot(v/L,N)-0.12)*fall;
 }
 float facing = smoothstep(0.12,0.4,abs(dot(N,normalize(-P))));
 float ao = clamp(1.0-occ/32.0*3.0*facing,0.0,1.0);
 gl_FragColor = vec4(ao,ao,ao,1.0);
}
