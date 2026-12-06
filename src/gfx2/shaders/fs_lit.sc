$input v_texcoord0, v_color0, v_normal, v_pos
// Gunsmith3D - the lit shader (gfx.cpp FS, physically based): the same lighting as the OpenGL one, line for line.
// Every float and int uniform is a vec4 here (the new engine's uniforms are vec4s): read .x.
#include <bgfx_shader.sh>
SAMPLER2D(texture0, 0);
SAMPLER2D(heightMap, 3);
SAMPLER2D(aoMap, 6);
SAMPLER2D(shadowMap, 7);
uniform vec4 colDiffuse; uniform vec4 viewPos; uniform vec4 metal; uniform vec4 rough;
uniform vec4 lightDir; uniform vec4 lightCol; uniform vec4 fillDir; uniform vec4 fillCol;
uniform vec4 ambSky; uniform vec4 ambGround; uniform vec4 fogColor; uniform vec4 fogParam;
uniform vec4 nLamps; uniform vec4 lampPos[16]; uniform vec4 lampCol[16]; uniform vec4 lampDir[16];
uniform vec4 shadowOn; uniform mat4 lightVP; uniform vec4 shadowTexel;
uniform vec4 exposure;
uniform vec4 depthOnly;
uniform vec4 aoOn; uniform vec4 aoRect;
uniform vec4 camFwd;
uniform vec4 bumpK;   // (0.10.9) relief from the finish picture: x its depth as a share of one picture's width, y how much rougher its hollows are
uniform vec4 glowPt; uniform vec4 glowCol;   // heat (0.9.27): a glow from glowPt.xyz fading out over glowPt.w; glowCol.w how hot
#define PI 3.14159265
vec3 lin(vec3 c) { return pow(max(c, vec3_splat(0.0)), vec3_splat(2.2)); }
float D_GGX(float NoH, float a) { float a2 = a*a; float d = NoH*NoH*(a2-1.0)+1.0; return a2/(PI*d*d); }
float Vis(float NoV, float NoL, float a) { float k = a*0.5+0.0001; return 0.25/((NoV*(1.0-k)+k)*(NoL*(1.0-k)+k)); }
vec3 F_S(vec3 f0, float c) { return f0+(vec3_splat(1.0)-f0)*pow(1.0-c, 5.0); }
vec3 envBRDF(vec3 f0, float r, float NoV) { vec4 c0 = vec4(-1.0,-0.0275,-0.572,0.022); vec4 c1 = vec4(1.0,0.0425,1.04,-0.04);
 vec4 q = r*c0+c1; float a004 = min(q.x*q.x, exp2(-9.28*NoV))*q.x+q.y; vec2 AB = vec2(-1.04,1.04)*a004+q.zw; return f0*AB.x+vec3_splat(AB.y); }
vec3 aces(vec3 x) { return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14), 0.0, 1.0); }
vec3 lightOne(vec3 L, vec3 n, vec3 V, vec3 rad, vec3 dif, vec3 f0, float a) {
 float NoL = max(dot(n,L),0.0); if (NoL <= 0.0) return vec3_splat(0.0); vec3 H = normalize(L+V);
 float NoV = max(dot(n,V),0.001); float NoH = max(dot(n,H),0.0); float VoH = max(dot(V,H),0.0);
 vec3 F = F_S(f0,VoH); vec3 spec = D_GGX(NoH,a)*Vis(NoV,NoL,a)*F;
 return ((vec3_splat(1.0)-F)*dif/PI+spec)*rad*NoL; }
void main()
{
 if (depthOnly.x > 0.5) { gl_FragColor = vec4(max(dot(v_pos-viewPos.xyz, camFwd.xyz), 1e-4), 0.0, 0.0, 1.0); return; }
 vec2 uv = v_texcoord0; vec3 n = normalize(v_normal);
 vec3 V = normalize(viewPos.xyz-v_pos);
 if (dot(n,V) < 0.0) n = -n;
 float hR = 0.0;
 vec2 dux = dFdx(v_texcoord0); vec2 duy = dFdy(v_texcoord0);
 if (bumpK.x > 0.0 && bumpK.w > 0.0) {
  vec3 dpx = dFdx(v_pos); vec3 dpy = dFdy(v_pos);
  vec3 r1 = cross(dpy,n); vec3 r2 = cross(n,dpx); float det = dot(dpx,r1);
  if (abs(det) > 1e-24) {
   vec3 gu = (r1*dux.x+r2*duy.x)/det; vec3 gv = (r1*dux.y+r2*duy.y)/det;
   float tile = inversesqrt(max(0.5*(dot(gu,gu)+dot(gv,gv)),1e-24));
   float dw = bumpK.x*tile;
   float NoV0 = max(dot(n,V),0.0);
   vec2 dir = -vec2(dot(V,gu),dot(V,gv))*dw/max(NoV0,0.3);
   float pxs = max(length(dux),length(duy)); float dl = length(dir);
   if (bumpK.z > 0.0 && dl > 0.5*pxs) {
    float steps = floor(mix(24.0,8.0,NoV0)); float st = 1.0/steps;
    vec2 cuv = uv; vec2 puv = uv; float cur = 0.0; float prevL = 0.0;
    float dAt = 1.0-texture2DGrad(heightMap,cuv,dux,duy).x; float prevD = dAt;
    for (int i = 0; i < 24; i++) { if (cur >= dAt || float(i) >= steps) break; puv = cuv; prevD = dAt; prevL = cur; cuv += dir*st; cur += st; dAt = 1.0-texture2DGrad(heightMap,cuv,dux,duy).x; }
    float aft = dAt-cur; float bef = prevD-prevL; float wgt = (aft-bef) < -1e-6 ? aft/(aft-bef) : 0.0;
    uv = mix(uv,mix(cuv,puv,wgt),smoothstep(0.5*pxs,1.5*pxs,dl)); }
   float e = bumpK.w;
   float hc = texture2DGrad(heightMap,uv,dux,duy).x;
   float dhu = (texture2DGrad(heightMap,uv+vec2(e,0.0),dux,duy).x-texture2DGrad(heightMap,uv-vec2(e,0.0),dux,duy).x)/(2.0*e);
   float dhv = (texture2DGrad(heightMap,uv+vec2(0.0,e),dux,duy).x-texture2DGrad(heightMap,uv-vec2(0.0,e),dux,duy).x)/(2.0*e);
   n = normalize(n-dw*(dhu*gu+dhv*gv));
   if (dot(n,V) < 0.02) n = normalize(n+V*(0.02-dot(n,V)));
   hR = (0.5-hc)*bumpK.y; } }
 vec4 tex = texture2DGrad(texture0, uv, dux, duy);
 if (bumpK.x > 0.0 && bumpK.w <= 0.0) {
  float h = dot(tex.xyz, vec3(0.299,0.587,0.114));
  vec3 dpx = dFdx(v_pos); vec3 dpy = dFdy(v_pos);
  float tile = sqrt((dot(dpx,dpx)+dot(dpy,dpy))/max(dot(dux,dux)+dot(duy,duy),1e-14));
  vec3 r1 = cross(dpy,n); vec3 r2 = cross(n,dpx); float det = dot(dpx,r1);
  vec3 g = (dFdx(h)*r1+dFdy(h)*r2)*bumpK.x*tile;
  if (abs(det) > 1e-14) n = normalize(abs(det)*n-sign(det)*g);
  if (dot(n,V) < 0.02) n = normalize(n+V*(0.02-dot(n,V)));
  hR = (0.5-h)*bumpK.y; }
 float ao = 1.0;
 if (aoOn.x > 0.5) { vec2 auv = (gl_FragCoord.xy-aoRect.xy)/aoRect.zw; if (auv.x >= 0.0 && auv.x <= 1.0 && auv.y >= 0.0 && auv.y <= 1.0) ao = texture2D(aoMap, auv).x; }
 vec3 L = normalize(lightDir.xyz); vec3 Fd = normalize(fillDir.xyz);
 float sh = 1.0;
 float dsun = dot(n,L);
 if (shadowOn.x > 0.5 && dsun > 0.0) { vec4 lp = mul(lightVP, vec4(v_pos+n*0.03, 1.0)); vec3 pc = lp.xyz/lp.w*0.5+0.5;
  if (pc.x > 0.0 && pc.x < 1.0 && pc.y > 0.0 && pc.y < 1.0 && pc.z < 1.0) { float bias = 0.00004+0.0001*(1.0-dsun); float sum = 0.0;
   for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) { float dd = texture2D(shadowMap, pc.xy+vec2(float(x),float(y))*shadowTexel.x).x; sum += (pc.z-bias > dd) ? 0.0 : 1.0; }
   sh = sum/9.0; } }
 vec3 base = lin(tex.xyz*colDiffuse.xyz*v_color0.xyz);
 float r = clamp(rough.x+hR,0.04,1.0); float a = r*r; float m = clamp(metal.x,0.0,1.0);
 vec3 dif = base*(1.0-m); vec3 f0 = mix(vec3_splat(0.04),base,m);
 float NoV = max(dot(n,V),0.001);
 vec3 acc = vec3_splat(0.0);
 float sunK = shadowOn.x > 0.5 ? 2.9 : 2.3;
 acc += lightOne(L,n,V,lin(lightCol.xyz)*sunK*sh,dif,f0,a);
 acc += lightOne(Fd,n,V,lin(fillCol.xyz)*0.55,dif,f0,max(a,0.25));
 vec3 sky = lin(ambSky.xyz); vec3 gnd = lin(ambGround.xyz);
 float ambK = shadowOn.x > 0.5 ? (0.95+0.25*sh) : 1.25;
 vec3 irr = mix(gnd,sky,0.5+0.5*n.y)*ambK;
 vec3 R = reflect(-V,n);
 vec3 envSharp = mix(gnd*0.7,sky*1.5,smoothstep(-0.3,0.45,R.y))+sky*2.2*smoothstep(0.55,0.95,R.y)
              +lin(lightCol.xyz)*pow(max(dot(R,L),0.0),48.0)*1.2*(1.0-r)*sh;
 vec3 env = mix(envSharp,irr,r*r)*ambK;
 vec3 kS = envBRDF(f0,r,NoV);
 acc *= mix(1.0,ao,0.35);
 acc += (dif*irr*(vec3_splat(1.0)-kS)+env*kS)*ao;
 int nl = int(nLamps.x + 0.5);
 for (int i = 0; i < 16; i++) {
  if (i >= nl) break;
  vec3 Lv = lampPos[i].xyz-v_pos; float dl = length(Lv); float rr = lampPos[i].w;
  if (dl > rr) continue;
  vec3 l = Lv/max(dl,1e-4); float q = dl/rr; float w = max(0.0,1.0-q*q*q*q);
  float att = w*w/(1.0+dl*dl);
  if (lampDir[i].w > -1.5) { float cs = dot(-l,lampDir[i].xyz); float inner = min(1.0,lampDir[i].w+0.08); att *= smoothstep(lampDir[i].w,inner,cs); }
  vec3 lc = lampCol[i].xyz; lc = lc/(vec3_splat(1.0)+0.45*lc);
  acc += lightOne(l,n,V,lin(lc)*att*2.2,dif,f0,max(a,0.02));
 }
 if (aoOn.x > 1.5) { gl_FragColor = vec4(ao,ao,ao,1.0); return; }
 if (glowCol.w > 0.0) { float q = clamp(1.0-length(v_pos-glowPt.xyz)/max(glowPt.w,1e-4),0.0,1.0); float h = glowCol.w*q*q;
  acc += vec3(1.0, 0.08+0.5*h*h, 0.02+0.25*h*h*h)*h*2.6; }
 vec3 c = aces(acc*exposure.x);
 c = pow(c, vec3_splat(1.0/2.2));
 float dist = length(viewPos.xyz-v_pos); float f = clamp((dist-fogParam.x)/fogParam.y,0.0,fogParam.z); c = mix(c,fogColor.xyz,f);
 gl_FragColor = vec4(c, tex.w*colDiffuse.w);
}
