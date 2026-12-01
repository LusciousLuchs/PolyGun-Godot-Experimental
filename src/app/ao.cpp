// Gunsmith3D - Ambient occlusion: see ao.hpp.
#include "app/ao.hpp"
#include "app/gfx.hpp"
#include "app/settings.hpp"
#include "rlgl.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {
// the occlusion from the depth picture: for each point, samples in the half-ball over its surface; each one behind
// something nearer the camera (within reach) shades it
const char* SSAO_FS = R"(#version 330
// @gfx2:ssao
uniform sampler2D depthTex; uniform mat4 proj; uniform mat4 invProj; uniform vec2 size; uniform float radius; uniform int ortho;
out vec4 finalColor;
// depthTex holds each pixel's exact distance in front of the camera (float; 0 = nothing there)
vec3 viewPos(vec2 uv){ float z=texture(depthTex,uv).r; vec2 n=uv*2.0-1.0;
 if(ortho==1){ vec4 a=invProj*vec4(n,0.0,1.0); return vec3(a.xy/a.w,-z); }
 vec4 a=invProj*vec4(n,1.0,1.0); vec3 r=a.xyz/a.w; return r*(z/max(-r.z,1e-6)); }
void main(){
 vec2 uv=gl_FragCoord.xy/size;
 if(texture(depthTex,uv).r<=0.0){ finalColor=vec4(1.0); return; }
 vec3 P=viewPos(uv);
 vec2 px=1.0/size;
 vec3 Pr=viewPos(uv+vec2(px.x,0.0)), Pl=viewPos(uv-vec2(px.x,0.0)), Pu=viewPos(uv+vec2(0.0,px.y)), Pd=viewPos(uv-vec2(0.0,px.y));
 vec3 dx=abs(Pr.z-P.z)<abs(P.z-Pl.z)?Pr-P:P-Pl;   // (the nearer neighbour each way: no smeared normals at edges)
 vec3 dy=abs(Pu.z-P.z)<abs(P.z-Pd.z)?Pu-P:P-Pd;
 vec3 N=normalize(cross(dx,dy)); if(N.z<0.0) N=-N;
 vec3 T=normalize(cross(N,abs(N.y)<0.95?vec3(0.0,1.0,0.0):vec3(1.0,0.0,0.0))); vec3 B=cross(N,T);
 // the samples' turn: a 4x4 tile of 16 different turns, which the 4x4 blur averages out exactly on a flat surface
 ivec2 ip=ivec2(gl_FragCoord.xy)&3; const float ORD[16]=float[16](0.,8.,2.,10.,12.,4.,14.,6.,3.,11.,1.,9.,15.,7.,13.,5.);
 float rot=(ORD[ip.y*4+ip.x]+0.5)/16.0*6.2831853;
 // each sample: the real surface seen where a point in the half-ball over this one lands on screen. Occlusion is how
 // far that surface rises above this one's tangent plane (its angle seen from here), fading past the reach: a flat
 // floor or wall gives nothing at all, however noisy its depth, so there's no banding or streaking
 float occ=0.0; const int K=32;
 for(int i=0;i<K;i++){
  float t=(float(i)+0.5)/float(K); float r=sqrt(t); float ph=float(i)*2.3999632+rot;
  vec3 s=vec3(r*cos(ph),r*sin(ph),sqrt(1.0-t));
  float sc=radius*mix(0.12,1.0,t);
  vec3 Q=P+(T*s.x+B*s.y+N*s.z)*sc;
  vec4 c=proj*vec4(Q,1.0); vec2 q=c.xy/c.w*0.5+0.5;
  if(q.x<0.0||q.x>1.0||q.y<0.0||q.y>1.0) continue;
  vec3 v=viewPos(q)-P; float L=length(v);
  if(L<1e-5) continue;
  float fall=1.0-smoothstep(0.5,1.0,L/radius);
  occ+=max(0.0,dot(v/L,N)-0.12)*fall;
 }
 // a surface seen nearly edge-on samples the depth picture too coarsely (stripes): its shading fades out
 float facing=smoothstep(0.12,0.4,abs(dot(N,normalize(-P))));
 float ao=clamp(1.0-occ/float(K)*3.0*facing,0.0,1.0);
 finalColor=vec4(ao,ao,ao,1.0);
})";
// a 5x5 blur that doesn't bleed across depth edges
// a 4x4 blur that stays on the surface: neighbours count by how close they are to this point's plane (not its depth,
// which changes across a wall seen at an angle)
const char* BLUR_FS = R"(#version 330
// @gfx2:blur
uniform sampler2D occTex; uniform sampler2D depthTex; uniform mat4 invProj; uniform vec2 size; uniform float radius; uniform int ortho; uniform float spread;
out vec4 finalColor;
vec3 viewPos(vec2 uv){ float z=texture(depthTex,uv).r; vec2 n=uv*2.0-1.0;
 if(ortho==1){ vec4 a=invProj*vec4(n,0.0,1.0); return vec3(a.xy/a.w,-z); }
 vec4 a=invProj*vec4(n,1.0,1.0); vec3 r=a.xyz/a.w; return r*(z/max(-r.z,1e-6)); }
void main(){
 vec2 uv=gl_FragCoord.xy/size; vec2 px=1.0/size;
 vec3 P=viewPos(uv);
 vec3 Pr=viewPos(uv+vec2(px.x,0.0)), Pl=viewPos(uv-vec2(px.x,0.0)), Pu=viewPos(uv+vec2(0.0,px.y)), Pd=viewPos(uv-vec2(0.0,px.y));
 vec3 dx=abs(Pr.z-P.z)<abs(P.z-Pl.z)?Pr-P:P-Pl; vec3 dy=abs(Pu.z-P.z)<abs(P.z-Pd.z)?Pu-P:P-Pd;
 vec3 N=normalize(cross(dx,dy));
 float sum=0.0, w=0.0;
 for(int x=-2;x<=1;x++) for(int y=-2;y<=1;y++){   // (the 4x4 tile of the samples' turns)
  vec2 q=uv+(vec2(x,y)+0.5)*px*spread-0.5*px; float off=abs(dot(viewPos(q)-P,N));
  float k=exp(-off/(radius*0.2+1e-5));
  sum+=texture(occTex,q).r*k; w+=k; }
 float ao=sum/max(w,1e-4); finalColor=vec4(ao,ao,ao,1.0);
})";

unsigned gFbo = 0, gDepthRB = 0;
Texture2D gDepth{};
RenderTexture2D gOcc{}, gBlur{};
Shader gSsao{}, gBlurS{};
int sDepth, sProj, sInv, sSize, sRad, bOcc, bDepth, bInv, bSize, bRad;
int gW = 0, gH = 0;
bool gReady = false, gTried = false;
int locOn = -1, locMap = -1, locRect = -1;

void ensure(int w, int h) {
    if (!gTried) {
        gTried = true;
        gSsao = LoadShaderFromMemory(nullptr, SSAO_FS);
        gBlurS = LoadShaderFromMemory(nullptr, BLUR_FS);
        sDepth = GetShaderLocation(gSsao, "depthTex"); sProj = GetShaderLocation(gSsao, "proj"); sInv = GetShaderLocation(gSsao, "invProj");
        sSize = GetShaderLocation(gSsao, "size"); sRad = GetShaderLocation(gSsao, "radius");
        bOcc = GetShaderLocation(gBlurS, "occTex"); bDepth = GetShaderLocation(gBlurS, "depthTex"); bInv = GetShaderLocation(gBlurS, "invProj");
        bSize = GetShaderLocation(gBlurS, "size"); bRad = GetShaderLocation(gBlurS, "radius");
        locOn = GetShaderLocation(G.lit, "aoOn"); locMap = GetShaderLocation(G.lit, "aoMap"); locRect = GetShaderLocation(G.lit, "aoRect");
        gReady = gSsao.id > 0 && gBlurS.id > 0 && locMap >= 0 && sDepth >= 0 && bOcc >= 0;   // (a shader that didn't compile has no samplers)
    }
    if (!gReady || (w == gW && h == gH)) return;
    if (gFbo) { rlUnloadFramebuffer(gFbo); rlUnloadTexture(gDepth.id); rlUnloadTexture(gDepthRB); UnloadRenderTexture(gOcc); UnloadRenderTexture(gBlur); }
    gW = w; gH = h;
    gFbo = rlLoadFramebuffer();
    rlEnableFramebuffer(gFbo);
    gDepth.id = rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R32, 1);   // (each pixel's distance, as a float)
    gDepth.width = w; gDepth.height = h; gDepth.format = PIXELFORMAT_UNCOMPRESSED_R32; gDepth.mipmaps = 1;
    rlFramebufferAttach(gFbo, gDepth.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    gDepthRB = rlLoadTextureDepth(w, h, true);
    rlFramebufferAttach(gFbo, gDepthRB, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_RENDERBUFFER, 0);
    if (!rlFramebufferComplete(gFbo)) { TraceLog(LOG_WARNING, "AO: the distance framebuffer isn't complete"); gReady = false; }
    rlDisableFramebuffer();
    gOcc = LoadRenderTexture(w, h);
    gBlur = LoadRenderTexture(w, h);
    for (auto* t : {&gOcc, &gBlur}) { SetTextureFilter(t->texture, TEXTURE_FILTER_BILINEAR); SetTextureWrap(t->texture, TEXTURE_WRAP_CLAMP); }
    SetTextureWrap(gDepth, TEXTURE_WRAP_CLAMP);
}
}  // namespace

bool aoEnabled() { return CFG.ao && !std::getenv("GUNSMITH_NOAO"); }

void aoOff() {
    if (locOn < 0) return;
    int o = 0;
    SetShaderValue(G.lit, locOn, &o, SHADER_UNIFORM_INT);
}

void aoPass(const Camera3D& cam, bool ortho, int vx, int vy, int vw, int vh, float radius, const std::function<void()>& draw) {
    if (!aoEnabled() || vw < 8 || vh < 8) { aoOff(); return; }
    float sx = (float)GetRenderWidth() / std::max(1, GetScreenWidth()), sy = (float)GetRenderHeight() / std::max(1, GetScreenHeight());
    int w = std::max(8, (int)(vw * sx)), h = std::max(8, (int)(vh * sy));
    ensure(w, h);
    if (!gReady) { aoOff(); return; }
    aoOff();
    // 1. the view's depth, with the same camera and lens as the view itself
    rlDrawRenderBatchActive();
    rlEnableFramebuffer(gFbo);
    rlViewport(0, 0, w, h);
    rlEnableDepthMask();
    rlClearColor(0, 0, 0, 0);
    rlClearScreenBuffers();
    rlMatrixMode(RL_PROJECTION); rlPushMatrix(); rlLoadIdentity();
    double aspect = (double)vw / std::max(1, vh);
    // (its own near distance, a radius away, not the view's 0.01: depth steps 100x finer, so flat faces don't stripe)
    const double nearD = std::max((double)RL_CULL_DISTANCE_NEAR, radius * 0.4), farD = RL_CULL_DISTANCE_FAR;
    if (ortho) { double top = cam.fovy / 2.0, right = top * aspect; rlOrtho(-right, right, -top, top, nearD, farD); }
    else { double top = nearD * std::tan(cam.fovy * 0.5 * DEG2RAD), right = top * aspect; rlFrustum(-right, right, -top, top, nearD, farD); }
    Matrix proj = rlGetMatrixProjection();
    rlMatrixMode(RL_MODELVIEW); rlLoadIdentity();   // (as BeginMode3D: a push here would go to rlgl's transform, on one shared stack)
    rlMultMatrixf(MatrixToFloat(MatrixLookAt(cam.position, cam.target, cam.up)));
    rlEnableDepthTest();
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    { float vp[3] = {cam.position.x, cam.position.y, cam.position.z}; SetShaderValue(G.lit, G.locView, vp, SHADER_UNIFORM_VEC3); }   // (distances from this camera)
    setDepthOnly(true, fwd);
    draw();
    rlDrawRenderBatchActive();
    setDepthOnly(false, fwd);
    rlMatrixMode(RL_PROJECTION); rlPopMatrix();
    rlMatrixMode(RL_MODELVIEW); rlLoadIdentity();
    rlDisableFramebuffer();
    rlDisableDepthTest();
    // 2. the occlusion, then 3. blurred
    Matrix inv = MatrixInvert(proj);
    float size[2] = {(float)w, (float)h};
    BeginTextureMode(gOcc);
    ClearBackground(WHITE);
    BeginShaderMode(gSsao);
    SetShaderValueMatrix(gSsao, sProj, proj);
    SetShaderValueMatrix(gSsao, sInv, inv);
    SetShaderValue(gSsao, sSize, size, SHADER_UNIFORM_VEC2);
    SetShaderValue(gSsao, sRad, &radius, SHADER_UNIFORM_FLOAT);
    int orth = ortho ? 1 : 0;
    SetShaderValue(gSsao, GetShaderLocation(gSsao, "ortho"), &orth, SHADER_UNIFORM_INT);
    SetShaderValueTexture(gSsao, sDepth, gDepth);
    DrawRectangle(0, 0, w, h, WHITE);
    EndShaderMode();
    EndTextureMode();
    // blurred twice: tap by tap over the 4x4 tile of the samples' turns, then three times wider to smooth what's left
    auto blurInto = [&](RenderTexture2D& dst, const Texture2D& src, float spread) {
        BeginTextureMode(dst);
        ClearBackground(WHITE);
        BeginShaderMode(gBlurS);
        SetShaderValueMatrix(gBlurS, bInv, inv);
        SetShaderValue(gBlurS, bSize, size, SHADER_UNIFORM_VEC2);
        SetShaderValue(gBlurS, bRad, &radius, SHADER_UNIFORM_FLOAT);
        SetShaderValue(gBlurS, GetShaderLocation(gBlurS, "ortho"), &orth, SHADER_UNIFORM_INT);
        SetShaderValue(gBlurS, GetShaderLocation(gBlurS, "spread"), &spread, SHADER_UNIFORM_FLOAT);
        SetShaderValueTexture(gBlurS, bOcc, src);
        SetShaderValueTexture(gBlurS, bDepth, gDepth);
        DrawRectangle(0, 0, w, h, WHITE);
        EndShaderMode();
        EndTextureMode();
    };
    blurInto(gBlur, gOcc.texture, 1.f);
    blurInto(gOcc, gBlur.texture, 3.f);
    blurInto(gBlur, gOcc.texture, 1.f);
    rlEnableDepthTest();
    // 4. handed to the lit shader: where the view sits in the window (bottom-left origin, as the shader sees it)
    int on = std::getenv("GUNSMITH_AOVIEW") ? 2 : 1;
    float rect[4] = {vx * sx, (float)GetRenderHeight() - (vy + vh) * sy, (float)w, (float)h};
    SetShaderValue(G.lit, locOn, &on, SHADER_UNIFORM_INT);
    SetShaderValue(G.lit, locRect, rect, SHADER_UNIFORM_VEC4);
    int unit = 6;
    SetShaderValue(G.lit, locMap, &unit, SHADER_UNIFORM_INT);
    rlActiveTextureSlot(unit);
    rlEnableTexture(std::getenv("GUNSMITH_AORAW") ? gOcc.texture.id : gBlur.texture.id);
    rlActiveTextureSlot(0);
}
