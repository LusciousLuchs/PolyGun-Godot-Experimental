// Gunsmith3D - Graphics kit: lit shader, primitive meshes, extruding outlines into meshes.
#include "app/app.hpp"
#include "app/gfx.hpp"
#include "rlgl.h"
#include "csg.hpp"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <cstring>
#include <vector>

// ---------------------------------------------------------------- graphics kit
static const char* VS = R"(#version 330
// @gfx2:lit
in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;
uniform mat4 mvp; uniform mat4 matModel; uniform mat4 matNormal;
out vec2 fragTexCoord; out vec3 fragNormal; out vec3 fragPos; out vec4 fragTint;
void main(){ fragTexCoord=vertexTexCoord; fragTint=vertexColor; fragNormal=normalize(vec3(matNormal*vec4(vertexNormal,0.0)));
 fragPos=vec3(matModel*vec4(vertexPosition,1.0)); gl_Position=mvp*vec4(vertexPosition,1.0); })";
static const char* FS = R"(#version 330
// @gfx2:lit
// Physically based shading (0.9.14): colours are taken into linear light, the sun, fill, sky and lamps light a
// surface by its metalness and roughness (GGX highlights, Fresnel at grazing angles, the sky's gradient reflected in
// metal), then filmic tone mapping (ACES) and back to the screen's gamma; fog last, in screen colours.
in vec2 fragTexCoord; in vec3 fragNormal; in vec3 fragPos; in vec4 fragTint;
uniform sampler2D texture0; uniform vec4 colDiffuse; uniform vec3 viewPos; uniform float metal; uniform float rough;
uniform vec3 lightDir; uniform vec3 lightCol; uniform vec3 fillDir; uniform vec3 fillCol;
uniform vec3 ambSky; uniform vec3 ambGround; uniform vec3 fogColor; uniform vec3 fogParam;
uniform int nLamps; uniform vec4 lampPos[16]; uniform vec4 lampCol[16]; uniform vec4 lampDir[16];
uniform int shadowOn; uniform mat4 lightVP; uniform sampler2D shadowMap; uniform float shadowTexel;
uniform float exposure;
uniform vec4 bumpK;   // (0.10.9) relief from the finish picture: x its depth as a share of one picture's width, y how much rougher its hollows are,
                      // (0.10.13) z parallax on, w the height picture's texel (0: none, the picture's brightness stands in)
uniform sampler2D heightMap;
uniform vec4 glowPt; uniform vec4 glowCol;   // heat (0.9.27): a glow from glowPt.xyz fading out over glowPt.w; glowCol.w how hot
uniform int depthOnly;   // (the occlusion's depth picture: nothing worked out)
uniform int aoOn; uniform sampler2D aoMap; uniform vec4 aoRect;   // shading in corners and crevices (ao.cpp)
out vec4 finalColor;
const float PI=3.14159265;
vec3 lin(vec3 c){ return pow(max(c,vec3(0.0)),vec3(2.2)); }
float D_GGX(float NoH,float a){ float a2=a*a; float d=NoH*NoH*(a2-1.0)+1.0; return a2/(PI*d*d); }
float Vis(float NoV,float NoL,float a){ float k=a*0.5+0.0001; return 0.25/((NoV*(1.0-k)+k)*(NoL*(1.0-k)+k)); }
vec3 F_S(vec3 f0,float c){ return f0+(1.0-f0)*pow(1.0-c,5.0); }
vec3 envBRDF(vec3 f0,float r,float NoV){ vec4 c0=vec4(-1.0,-0.0275,-0.572,0.022); vec4 c1=vec4(1.0,0.0425,1.04,-0.04);
 vec4 q=r*c0+c1; float a004=min(q.x*q.x,exp2(-9.28*NoV))*q.x+q.y; vec2 AB=vec2(-1.04,1.04)*a004+q.zw; return f0*AB.x+AB.y; }
vec3 aces(vec3 x){ return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14),0.0,1.0); }
// one light's diffuse and highlight
void light(vec3 L, vec3 n, vec3 V, vec3 rad, vec3 dif, vec3 f0, float a, inout vec3 acc){
 float NoL=max(dot(n,L),0.0); if(NoL<=0.0) return; vec3 H=normalize(L+V);
 float NoV=max(dot(n,V),0.001), NoH=max(dot(n,H),0.0), VoH=max(dot(V,H),0.0);
 vec3 F=F_S(f0,VoH); vec3 spec=D_GGX(NoH,a)*Vis(NoV,NoL,a)*F;
 acc+=((1.0-F)*dif/PI+spec)*rad*NoL; }
uniform vec3 camFwd;
void main(){ if(depthOnly==1){ finalColor=vec4(max(dot(fragPos-viewPos,camFwd),1e-4),0.0,0.0,1.0); return; }   // (the occlusion's prepass: distance in front of the camera)
 vec2 uv=fragTexCoord; vec3 n=normalize(fragNormal);
 vec3 V=normalize(viewPos-fragPos);
 if(dot(n,V)<0.0) n=-n;
 float hR=0.0;
 vec2 dux=dFdx(fragTexCoord), duy=dFdy(fragTexCoord);
 if(bumpK.x>0.0 && bumpK.w>0.0){   // (0.10.13) the finish's own height picture: parallax depth (the picture moved as if sunk into the surface), then the slope
  vec3 dpx=dFdx(fragPos), dpy=dFdy(fragPos);
  vec3 r1=cross(dpy,n), r2=cross(n,dpx); float det=dot(dpx,r1);
  if(abs(det)>1e-24){
   vec3 gu=(r1*dux.x+r2*duy.x)/det, gv=(r1*dux.y+r2*duy.y)/det;   // how fast the picture's u and v change across the surface
   float tile=inversesqrt(max(0.5*(dot(gu,gu)+dot(gv,gv)),1e-24));   // (one picture's width in world units)
   float dw=bumpK.x*tile;   // the deepest hollow, world units
   float NoV0=max(dot(n,V),0.0);
   vec2 dir=-vec2(dot(V,gu),dot(V,gv))*dw/max(NoV0,0.3);   // how far the picture shifts at the full depth
   float pxs=max(length(dux),length(duy)), dl=length(dir);
   if(bumpK.z>0.0 && dl>0.5*pxs){
    float steps=floor(mix(24.0,8.0,NoV0)), st=1.0/steps;
    vec2 cuv=uv, puv=uv; float cur=0.0, prevL=0.0;
    float dAt=1.0-textureGrad(heightMap,cuv,dux,duy).r; float prevD=dAt;
    for(int i=0;i<24;i++){ if(cur>=dAt || float(i)>=steps) break; puv=cuv; prevD=dAt; prevL=cur; cuv+=dir*st; cur+=st; dAt=1.0-textureGrad(heightMap,cuv,dux,duy).r; }
    float aft=dAt-cur, bef=prevD-prevL; float wgt=(aft-bef)<-1e-6 ? aft/(aft-bef) : 0.0;
    uv=mix(uv,mix(cuv,puv,wgt),smoothstep(0.5*pxs,1.5*pxs,dl)); }
   float e=bumpK.w;
   float hc=textureGrad(heightMap,uv,dux,duy).r;
   float dhu=(textureGrad(heightMap,uv+vec2(e,0.0),dux,duy).r-textureGrad(heightMap,uv-vec2(e,0.0),dux,duy).r)/(2.0*e);
   float dhv=(textureGrad(heightMap,uv+vec2(0.0,e),dux,duy).r-textureGrad(heightMap,uv-vec2(0.0,e),dux,duy).r)/(2.0*e);
   n=normalize(n-dw*(dhu*gu+dhv*gv));
   if(dot(n,V)<0.02) n=normalize(n+V*(0.02-dot(n,V)));
   hR=(0.5-hc)*bumpK.y; } }
 vec4 tex=textureGrad(texture0,uv,dux,duy);
 if(bumpK.x>0.0 && bumpK.w<=0.0){   // (0.10.9) no height picture: the picture's brightness taken as height (dark = a hollow), the surface's slope from how it changes across the screen
  float h=dot(tex.rgb,vec3(0.299,0.587,0.114));
  vec3 dpx=dFdx(fragPos), dpy=dFdy(fragPos);
  float tile=sqrt((dot(dpx,dpx)+dot(dpy,dpy))/max(dot(dux,dux)+dot(duy,duy),1e-14));   // (one picture's width in world units: the same look at any scale)
  vec3 r1=cross(dpy,n), r2=cross(n,dpx); float det=dot(dpx,r1);
  vec3 g=(dFdx(h)*r1+dFdy(h)*r2)*bumpK.x*tile;
  if(abs(det)>1e-14) n=normalize(abs(det)*n-sign(det)*g);
  if(dot(n,V)<0.02) n=normalize(n+V*(0.02-dot(n,V)));
  hR=(0.5-h)*bumpK.y; }
 float ao=1.0;
 if(aoOn>=1){ vec2 auv=(gl_FragCoord.xy-aoRect.xy)/aoRect.zw; if(auv.x>=0.0&&auv.x<=1.0&&auv.y>=0.0&&auv.y<=1.0) ao=texture(aoMap,auv).r; }
 vec3 L=normalize(lightDir); vec3 Fd=normalize(fillDir);
 float sh=1.0;   // in the sun's shadow: something between here and the sun (3x3 soft edge)
 float dsun=dot(n,L);
 if(shadowOn==1 && dsun>0.0){ vec4 lp=lightVP*vec4(fragPos+n*0.03,1.0); vec3 pc=lp.xyz/lp.w*0.5+0.5;   // (lifted 3 cm off the face: no speckles)
  if(pc.x>0.0&&pc.x<1.0&&pc.y>0.0&&pc.y<1.0&&pc.z<1.0){ float bias=0.00004+0.0001*(1.0-dsun); float sum=0.0;   // (depth 0..1 is 1000 m: 4-14 cm)
   for(int x=-1;x<=1;x++) for(int y=-1;y<=1;y++){ float dd=texture(shadowMap,pc.xy+vec2(x,y)*shadowTexel).r; sum+=(pc.z-bias>dd)?0.0:1.0; }
   sh=sum/9.0; } }
 vec3 base=lin(tex.rgb*colDiffuse.rgb*fragTint.rgb);   // (a mesh with no colours: white)
 float r=clamp(rough+hR,0.04,1.0), a=r*r, m=clamp(metal,0.0,1.0);
 vec3 dif=base*(1.0-m); vec3 f0=mix(vec3(0.04),base,m);
 float NoV=max(dot(n,V),0.001);
 vec3 acc=vec3(0.0);
 float sunK=shadowOn==1 ? 2.9 : 2.3;   // (with sun shadows: a stronger sun, deeper shade)
 light(L,n,V,lin(lightCol)*sunK*sh,dif,f0,a,acc);
 light(Fd,n,V,lin(fillCol)*0.55,dif,f0,max(a,0.25),acc);
 // the sky and ground all round: diffuse from the hemisphere, and the sky's gradient seen in the surface (blurred by roughness)
 vec3 sky=lin(ambSky), gnd=lin(ambGround);
 float ambK=shadowOn==1 ? (0.95+0.25*sh) : 1.25;
 vec3 irr=mix(gnd,sky,0.5+0.5*n.y)*ambK;
 vec3 R=reflect(-V,n);
 // the surroundings seen in a shiny surface: ground below, sky above, a bright band overhead (as a studio's softbox or
 // an open sky) and a glint of the sun, so metal shows its shape instead of going flat black
 vec3 envSharp=mix(gnd*0.7,sky*1.5,smoothstep(-0.3,0.45,R.y))+sky*2.2*smoothstep(0.55,0.95,R.y)
              +lin(lightCol)*pow(max(dot(R,L),0.0),48.0)*1.2*(1.0-r)*sh;
 vec3 env=mix(envSharp,irr,r*r)*ambK;
 vec3 kS=envBRDF(f0,r,NoV);
 acc*=mix(1.0,ao,0.35);   // (direct light: only a touch, so crevices read without going black)
 acc+=(dif*irr*(1.0-kS)+env*kS)*ao;
 for(int i=0;i<nLamps;i++){   // the map's lamps, a gun's light, a muzzle flash: xyz + reach; colour x power; aim + cone
  vec3 Lv=lampPos[i].xyz-fragPos; float dl=length(Lv); float rr=lampPos[i].w;
  if(dl>rr) continue;
  vec3 l=Lv/max(dl,1e-4); float q=dl/rr; float w=max(0.0,1.0-q*q*q*q);
  float att=w*w/(1.0+dl*dl);
  if(lampDir[i].w>-1.5){ float cs=dot(-l,lampDir[i].xyz); float inner=min(1.0,lampDir[i].w+0.08); att*=smoothstep(lampDir[i].w,inner,cs); }
  vec3 lc=lampCol[i].rgb; lc=lc/(1.0+0.45*lc);   // (soft-limited so close lights don't burn out)
  light(l,n,V,lin(lc)*att*2.2,dif,f0,max(a,0.02),acc);
 }
 if(aoOn==2){ finalColor=vec4(vec3(ao),1.0); return; }   // (GUNSMITH_AOVIEW: the shading on its own)
 if(glowCol.w>0.0){ float q=clamp(1.0-length(fragPos-glowPt.xyz)/max(glowPt.w,1e-4),0.0,1.0); float h=glowCol.w*q*q;
  acc+=vec3(1.0,0.08+0.5*h*h,0.02+0.25*h*h*h)*h*2.6; }
 vec3 c=aces(acc*exposure);
 c=pow(c,vec3(1.0/2.2));
 float dist=length(viewPos-fragPos); float f=clamp((dist-fogParam.x)/fogParam.y,0.0,fogParam.z); c=mix(c,fogColor,f);
 finalColor=vec4(c,tex.a*colDiffuse.a); })";

Gfx G;

void setShadow(bool on, const Matrix& lightVP, unsigned depthTex, float texel) {
    int o = on && depthTex ? 1 : 0;
    SetShaderValue(G.lit, G.locShadowOn, &o, SHADER_UNIFORM_INT);
    if (!o) return;
    SetShaderValueMatrix(G.lit, G.locLightVP, lightVP);
    // depth range in the shader is 0..1 of the light's clip space: the bias is given in that, about a texel's worth
    float t = texel;
    SetShaderValue(G.lit, G.locShadowTexel, &t, SHADER_UNIFORM_FLOAT);
    int unit = 7;   // (a unit nothing else uses: meshes bind their own maps from 0 up)
    SetShaderValue(G.lit, G.locShadowMap, &unit, SHADER_UNIFORM_INT);
    rlActiveTextureSlot(unit);
    rlEnableTexture(depthTex);
    rlActiveTextureSlot(0);
}
void setSurface(float metal, float rough) {
    SetShaderValue(G.lit, G.locMetal, &metal, SHADER_UNIFORM_FLOAT);
    SetShaderValue(G.lit, G.locSpec, &rough, SHADER_UNIFORM_FLOAT);
}
void setSpecular(float s) { setSurface(0.f, std::clamp(0.9f - 0.75f * s, 0.12f, 1.f)); }   // (older callers: a shine 0..1 on a non-metal)
bool gDepthPrepass = false;
void setDepthOnly(bool on, Vector3 camFwd) {
    gDepthPrepass = on;
    static int loc = GetShaderLocation(G.lit, "depthOnly"), locF = GetShaderLocation(G.lit, "camFwd");
    int v = on ? 1 : 0;
    SetShaderValue(G.lit, loc, &v, SHADER_UNIFORM_INT);
    float f[3] = {camFwd.x, camFwd.y, camFwd.z};
    SetShaderValue(G.lit, locF, f, SHADER_UNIFORM_VEC3);
}
void setGlow(Vector3 at, float radius, float heat) {   // heat 0: none
    static int lp = GetShaderLocation(G.lit, "glowPt"), lc = GetShaderLocation(G.lit, "glowCol");
    float p[4] = {at.x, at.y, at.z, radius}, c[4] = {1, 1, 1, heat};
    SetShaderValue(G.lit, lp, p, SHADER_UNIFORM_VEC4);
    SetShaderValue(G.lit, lc, c, SHADER_UNIFORM_VEC4);
}
void setBump(float depth, float roughVar, unsigned heightTex, float texel, bool parallax) {   // (0.10.9) 0: flat
    static int loc = GetShaderLocation(G.lit, "bumpK"), locH = GetShaderLocation(G.lit, "heightMap");
    bool h = heightTex && texel > 0 && depth > 0;
    float v[4] = {depth, roughVar, h && parallax ? 1.f : 0.f, h ? texel : 0.f};
    SetShaderValue(G.lit, loc, v, SHADER_UNIFORM_VEC4);
    if (h) {   // (0.10.13) the finish's height picture on unit 3 (meshes bind only their diffuse map, on 0)
        int unit = 3;
        SetShaderValue(G.lit, locH, &unit, SHADER_UNIFORM_INT);
        rlActiveTextureSlot(unit);
        rlEnableTexture(heightTex);
        rlActiveTextureSlot(0);
    }
}
void setExposure(float e) { SetShaderValue(G.lit, G.locExposure, &e, SHADER_UNIFORM_FLOAT); }
void setSurfaceFor(const std::string& material, float wear) {   // a part's material: how metallic and how rough it looks
    static const struct { const char* id; float metal, rough; } T[] = {
        {"", 0.7f, 0.4f}, {"steel", 0.7f, 0.4f}, {"iron", 0.85f, 0.55f}, {"brass", 1.f, 0.28f}, {"aluminum", 0.95f, 0.42f},
        {"alloy", 0.95f, 0.4f}, {"wood", 0.f, 0.62f}, {"polymer", 0.f, 0.5f}, {"rubber", 0.f, 0.9f}, {"glass", 0.f, 0.06f}, {"clear", 0.f, 0.1f},
        {"copper", 1.f, 0.3f}, {"bronze", 1.f, 0.36f}, {"gunmetal", 0.9f, 0.42f}};
    float metal = 0.f, rough = 0.55f;
    for (auto& t : T) if (material == t.id) { metal = t.metal; rough = t.rough; break; }
    if (wear > 0) {   // (0.9.30) rust and grime: rough and dull, the metal no longer shines through
        static const float CUT[6] = {0.8f, 0.55f, 0.4f, 0.f, 0.f, 0.f};
        metal *= 1 - CUT[wearKind(material)] * wear;
        rough += (0.9f - rough) * 0.7f * wear;
    }
    setSurface(metal, rough);
}
void setLighting(const Lighting& L) {
    SetShaderValue(G.lit, G.locLight, L.dir, SHADER_UNIFORM_VEC3);
    SetShaderValue(G.lit, G.locLightCol, L.col, SHADER_UNIFORM_VEC3);
    SetShaderValue(G.lit, G.locFill, L.fill, SHADER_UNIFORM_VEC3);
    SetShaderValue(G.lit, G.locFillCol, L.fillCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(G.lit, G.locAmbSky, L.ambSky, SHADER_UNIFORM_VEC3);
    SetShaderValue(G.lit, G.locAmbGround, L.ambGround, SHADER_UNIFORM_VEC3);
    SetShaderValue(G.lit, G.locFogParam, L.fog, SHADER_UNIFORM_VEC3);
}
void setLamps(const std::vector<Lamp>& lamps) {
    int n = std::min((int)lamps.size(), MAX_LAMPS);
    float P[MAX_LAMPS * 4] = {0}, C[MAX_LAMPS * 4] = {0}, D[MAX_LAMPS * 4] = {0};
    for (int i = 0; i < n; i++) {
        const Lamp& L = lamps[i];
        for (int k = 0; k < 3; k++) { P[i * 4 + k] = L.pos[k]; C[i * 4 + k] = L.col[k] * L.power; D[i * 4 + k] = L.dir[k]; }
        P[i * 4 + 3] = L.range; D[i * 4 + 3] = L.cosCone;
    }
    SetShaderValue(G.lit, G.locNLamps, &n, SHADER_UNIFORM_INT);
    if (n > 0) {
        SetShaderValueV(G.lit, G.locLampPos, P, SHADER_UNIFORM_VEC4, n);
        SetShaderValueV(G.lit, G.locLampCol, C, SHADER_UNIFORM_VEC4, n);
        SetShaderValueV(G.lit, G.locLampDir, D, SHADER_UNIFORM_VEC4, n);
    }
}
void setFog(Color c) { float f[3] = {c.r / 255.f, c.g / 255.f, c.b / 255.f}; SetShaderValue(G.lit, G.locFog, f, SHADER_UNIFORM_VEC3); }
void drawMesh(const Mesh& m, Matrix M, Color c, float alpha) {
    G.mat.maps[MATERIAL_MAP_DIFFUSE].color = Color{c.r, c.g, c.b, (unsigned char)(255 * alpha)};
    DrawMesh(m, G.mat, M);
}
void drawMeshUnlit(const Mesh& m, Matrix M, Color c) {   // its own colour, no lighting (it glows)
    static Material mat = LoadMaterialDefault();
    mat.maps[MATERIAL_MAP_DIFFUSE].color = c;
    DrawMesh(m, mat, M);
}
void drawMeshTex(const Mesh& m, Matrix M, Color c, Texture2D tex, float alpha) {
    Texture2D was = G.mat.maps[MATERIAL_MAP_DIFFUSE].texture;
    if (tex.id) G.mat.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    drawMesh(m, M, c, alpha);
    G.mat.maps[MATERIAL_MAP_DIFFUSE].texture = was;
}
void drawBox(Vector3 center, Vector3 size, Color c, Matrix rot, float alpha) {
    drawMesh(G.cube, MatrixMultiply(MatrixMultiply(MatrixScale(size.x, size.y, size.z), rot), MatrixTranslate(center.x, center.y, center.z)), c, alpha);
}
static Matrix alignY(Vector3 dir) {  // rotation taking +Y onto dir
    Vector3 y{0, 1, 0};
    Vector3 d = Vector3Normalize(dir);
    float dot = Vector3DotProduct(y, d);
    if (dot > 0.9999f) return MatrixIdentity();
    if (dot < -0.9999f) return MatrixRotateX(PI);
    Vector3 ax = Vector3Normalize(Vector3CrossProduct(y, d));
    return MatrixRotate(ax, std::acos(dot));
}
void drawCyl(Vector3 a, Vector3 b, float r, Color c, float alpha, const Mesh* mesh) {
    Vector3 d = Vector3Subtract(b, a);
    float len = Vector3Length(d);
    if (len < 1e-5f) return;
    Matrix M = MatrixMultiply(MatrixMultiply(MatrixScale(r, len, r), alignY(d)), MatrixTranslate(a.x, a.y, a.z));
    drawMesh(mesh ? *mesh : G.cyl, M, c, alpha);
}
void drawSphereLit(Vector3 p, float r, Color c, float alpha) {
    drawMesh(G.sphere, MatrixMultiply(MatrixScale(r, r, r), MatrixTranslate(p.x, p.y, p.z)), c, alpha);
}

// polygon triangulation (ear clipping) for extruded parts
static bool pointInTri(V2 p, V2 a, V2 b, V2 c) {
    auto s = [](V2 p1, V2 p2, V2 p3) { return (p1.x - p3.x) * (p2.y - p3.y) - (p2.x - p3.x) * (p1.y - p3.y); };
    double d1 = s(p, a, b), d2 = s(p, b, c), d3 = s(p, c, a);
    bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}
static std::vector<int> triangulate(const std::vector<V2>& p) {  // p must be CCW
    std::vector<int> idx(p.size()), out;
    for (size_t i = 0; i < p.size(); i++) idx[i] = (int)i;
    int guard = 0;
    while (idx.size() > 3 && guard++ < 5000) {
        bool cut = false;
        for (size_t i = 0; i < idx.size(); i++) {
            int i0 = idx[(i + idx.size() - 1) % idx.size()], i1 = idx[i], i2 = idx[(i + 1) % idx.size()];
            V2 a = p[i0], b = p[i1], c = p[i2];
            double cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            if (cr <= 1e-12) continue;
            bool inside = false;
            for (int k : idx) {
                if (k == i0 || k == i1 || k == i2) continue;
                if (pointInTri(p[k], a, b, c)) { inside = true; break; }
            }
            if (inside) continue;
            out.insert(out.end(), {i0, i1, i2});
            idx.erase(idx.begin() + i);
            cut = true;
            break;
        }
        if (!cut) break;
    }
    if (idx.size() == 3) out.insert(out.end(), {idx[0], idx[1], idx[2]});
    else for (size_t i = 1; i + 1 < idx.size(); i++) out.insert(out.end(), {idx[0], idx[i], idx[i + 1]});  // fallback fan
    return out;
}
// Extrude a polygon given in local mm (y down) into a flat-shaded prism centred on z=0.
// `round` (mm) rounds the edges where the sides meet the front and back faces: a quarter circle in a few steps.
Mesh extrude(const std::vector<V2>& localMM, float depth, float roundMM) {
    std::vector<V2> q;
    for (auto& p : localMM) q.push_back({p.x * U, -p.y * U});
    if (sim::polyArea(q) < 0) std::reverse(q.begin(), q.end());
    auto tri = triangulate(q);
    int n = (int)q.size();
    float h = depth / 2;
    // outward normal of each edge
    std::vector<V2> en(n);
    double perim = 0;
    for (int i = 0; i < n; i++) {
        V2 a = q[i], b = q[(i + 1) % n];
        double dx = b.x - a.x, dy = b.y - a.y, l = std::sqrt(dx * dx + dy * dy);
        en[i] = l > 0 ? V2{dy / l, -dx / l} : V2{0, 0};
        perim += l;
    }
    // how far the faces can be pulled in before the shape folds over: about half the part's narrowest width
    double r = std::max(0.0, (double)roundMM * U);
    if (r > 0) r = std::min({r, h * 0.95, 0.4 * 2 * std::fabs(sim::polyArea(q)) / std::max(perim, 1e-9)});
    int steps = r > 1e-4 ? 5 : 0;
    // inward offset direction at each corner (mitred, limited at sharp points)
    std::vector<V2> mit(n);
    for (int i = 0; i < n; i++) {
        V2 a = en[(i + n - 1) % n], b = en[i];
        double d = 1 + a.x * b.x + a.y * b.y;
        V2 m = d > 1e-6 ? V2{(a.x + b.x) / d, (a.y + b.y) / d} : b;
        double l = std::sqrt(m.x * m.x + m.y * m.y);
        if (l > 2.5) m = {m.x / l * 2.5, m.y / l * 2.5};
        mit[i] = m;
    }
    int bandTris = n * 2 * steps * 2;
    int vc = (int)tri.size() * 2 + n * 6 + bandTris * 3;
    Mesh m{};
    m.vertexCount = vc;
    m.triangleCount = vc / 3;
    m.vertices = (float*)MemAlloc(vc * 3 * sizeof(float));
    m.normals = (float*)MemAlloc(vc * 3 * sizeof(float));
    m.texcoords = (float*)MemAlloc(vc * 2 * sizeof(float));
    int k = 0;
    auto put = [&](float x, float y, float z, float nx, float ny, float nz) {
        m.vertices[k * 3] = x; m.vertices[k * 3 + 1] = y; m.vertices[k * 3 + 2] = z;
        m.normals[k * 3] = nx; m.normals[k * 3 + 1] = ny; m.normals[k * 3 + 2] = nz;
        m.texcoords[k * 2] = 0; m.texcoords[k * 2 + 1] = 0; k++;
    };
    // the outline pulled in by d: where tight corners would fold over, the points meet instead (as a true offset does)
    auto insetRing = [&](double d) {
        std::vector<V2> o(n);
        for (int i = 0; i < n; i++) o[i] = {q[i].x - mit[i].x * d, q[i].y - mit[i].y * d};
        if (d <= 0) return o;
        for (int pass = 0; pass < 8; pass++) {
            bool any = false;
            for (int i = 0; i < n; i++) {
                int j = (i + 1) % n;
                double ox = q[j].x - q[i].x, oy = q[j].y - q[i].y, nx = o[j].x - o[i].x, ny = o[j].y - o[i].y;
                if (ox * nx + oy * ny < 0) {  // this edge turned back on itself: collapse it
                    V2 c{(o[i].x + o[j].x) / 2, (o[i].y + o[j].y) / 2};
                    o[i] = o[j] = c; any = true;
                }
            }
            if (!any) break;
        }
        return o;
    };
    std::vector<std::vector<V2>> rings;
    if (steps == 0) rings.push_back(q);
    else for (int st = 0; st <= steps; st++) rings.push_back(insetRing(r * (1 - std::cos((PI / 2) * st / steps))));
    auto inset = [&](int i, double) { return rings.back()[i]; };
    // front and back faces (pulled in by the rounding; the original triangulation still fits the inset outline)
    for (size_t t = 0; t < tri.size(); t += 3) {
        for (int s = 0; s < 3; s++) { V2 p = inset(tri[t + s], r); put((float)p.x, (float)p.y, h, 0, 0, 1); }
        for (int s = 2; s >= 0; s--) { V2 p = inset(tri[t + s], r); put((float)p.x, (float)p.y, -h, 0, 0, -1); }
    }
    // side walls: flat across sharp corners, smooth along curves (where the outline turns only a little per point)
    auto vn = [&](int edge, int vert) {  // normal at outline point `vert` for the wall of `edge`
        int other = vert == edge ? (edge + n - 1) % n : (edge + 1) % n;
        V2 e = en[edge], o = en[other];
        if (e.x * o.x + e.y * o.y < std::cos(25 * DEG2RAD)) return e;
        double sx = e.x + o.x, sy = e.y + o.y, l = std::sqrt(sx * sx + sy * sy);
        return l > 0 ? V2{sx / l, sy / l} : e;
    };
    float hw = (float)(h - r);
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        V2 a = q[i], b = q[j], na = vn(i, i), nb = vn(i, j);
        put((float)a.x, (float)a.y, -hw, (float)na.x, (float)na.y, 0); put((float)b.x, (float)b.y, -hw, (float)nb.x, (float)nb.y, 0); put((float)b.x, (float)b.y, hw, (float)nb.x, (float)nb.y, 0);
        put((float)a.x, (float)a.y, -hw, (float)na.x, (float)na.y, 0); put((float)b.x, (float)b.y, hw, (float)nb.x, (float)nb.y, 0); put((float)a.x, (float)a.y, hw, (float)na.x, (float)na.y, 0);
    }
    // the rounded bands between the walls and the faces
    for (int side = -1; side <= 1; side += 2) {
        for (int st = 0; st < steps; st++) {
            double t0 = (PI / 2) * st / steps, t1 = (PI / 2) * (st + 1) / steps;
            for (int i = 0; i < n; i++) {
                int j = (i + 1) % n;
                V2 na = vn(i, i), nb = vn(i, j);
                V2 a0 = rings[st][i], b0 = rings[st][j], a1 = rings[st + 1][i], b1 = rings[st + 1][j];
                float z0 = side * (float)(hw + r * std::sin(t0)), z1 = side * (float)(hw + r * std::sin(t1));
                float c0 = (float)std::cos(t0), s0 = side * (float)std::sin(t0), c1 = (float)std::cos(t1), s1 = side * (float)std::sin(t1);
                struct P { V2 p; float z, nx, ny, nz; };
                P A0{a0, z0, (float)na.x * c0, (float)na.y * c0, s0}, B0{b0, z0, (float)nb.x * c0, (float)nb.y * c0, s0};
                P A1{a1, z1, (float)na.x * c1, (float)na.y * c1, s1}, B1{b1, z1, (float)nb.x * c1, (float)nb.y * c1, s1};
                auto emit = [&](const P& p) { put((float)p.p.x, (float)p.p.y, p.z, p.nx, p.ny, p.nz); };
                if (side > 0) { emit(A0); emit(B0); emit(B1); emit(A0); emit(B1); emit(A1); }
                else { emit(A0); emit(B1); emit(B0); emit(A0); emit(A1); emit(B1); }
            }
        }
    }
    m.vertexCount = k; m.triangleCount = k / 3;
    UploadMesh(&m, false);
    return m;
}

// A part turned on a lathe: `st` is (along the axis, radius) in mm, front to back; the axis runs through `o` (mm, in the
// mesh's frame but y down, as designs are) along `dir`. `S` is the cross-section for radius 1, as (up, toward the
// near side), counter-clockwise; `smooth` marks its points on curves (shaded round, the rest flat).
Mesh latheMesh(const std::vector<V2>& st, V2 o, V2 dir, const std::vector<V2>& S, const std::vector<char>& smooth) {
    std::vector<float> P, Nm;
    auto put = [&](Vector3 p, Vector3 n) { P.insert(P.end(), {p.x, p.y, p.z}); Nm.insert(Nm.end(), {n.x, n.y, n.z}); };
    Vector3 D{(float)dir.x, (float)-dir.y, 0}, UP{(float)dir.y, (float)dir.x, 0}, Z{0, 0, 1};
    auto at = [&](double u, double r, V2 s) {
        double ax = o.x + dir.x * u, ay = o.y + dir.y * u;
        Vector3 c{(float)(ax * U), (float)(-ay * U), 0};
        return Vector3Add(c, Vector3Add(Vector3Scale(UP, (float)(r * s.x * U)), Vector3Scale(Z, (float)(r * s.y * U))));
    };
    auto tri = [&](Vector3 a, Vector3 b, Vector3 c, Vector3 na, Vector3 nb, Vector3 nc) {
        Vector3 g = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
        if (Vector3LengthSqr(g) < 1e-14f) return;
        if (Vector3DotProduct(g, Vector3Add(Vector3Add(na, nb), nc)) < 0) { std::swap(b, c); std::swap(nb, nc); }
        put(a, na); put(b, nb); put(c, nc);
    };
    size_t n = S.size();
    if (n < 3 || st.size() < 2) { Mesh m{}; return m; }
    // outward normal of each side of the cross-section, and at each point (for curves)
    std::vector<V2> en(n), vn(n);
    for (size_t j = 0; j < n; j++) {
        V2 a = S[j], c = S[(j + 1) % n];
        double ex = c.x - a.x, ey = c.y - a.y, l = std::hypot(ex, ey);
        en[j] = l > 0 ? V2{ey / l, -ex / l} : V2{0, 0};
    }
    for (size_t j = 0; j < n; j++) {
        V2 a = en[(j + n - 1) % n], c = en[j];
        double x = a.x + c.x, y = a.y + c.y, l = std::hypot(x, y);
        vn[j] = l > 0 ? V2{x / l, y / l} : c;
    }
    auto normal = [&](V2 n2, V2 s, double slope) {  // tilted back where the part tapers
        Vector3 v = Vector3Add(Vector3Scale(UP, (float)n2.x), Vector3Scale(Z, (float)n2.y));
        return Vector3Normalize(Vector3Subtract(v, Vector3Scale(D, (float)(slope * (n2.x * s.x + n2.y * s.y)))));
    };
    for (size_t i = 0; i + 1 < st.size(); i++) {
        double u0 = st[i].x, r0 = st[i].y, u1 = st[i + 1].x, r1 = st[i + 1].y, du = u1 - u0, dr = r1 - r0;
        if (r0 < 1e-6 && r1 < 1e-6) continue;
        if (std::fabs(du) < 1e-9) {  // a shoulder: a flat ring facing along the axis
            Vector3 f = dr > 0 ? Vector3Negate(D) : D;
            for (size_t j = 0; j < n; j++) {
                V2 a = S[j], c = S[(j + 1) % n];
                tri(at(u0, r0, a), at(u1, r1, a), at(u1, r1, c), f, f, f);
                tri(at(u0, r0, a), at(u1, r1, c), at(u0, r0, c), f, f, f);
            }
            continue;
        }
        double slope = dr / du;
        for (size_t j = 0; j < n; j++) {
            size_t k = (j + 1) % n;
            V2 a = S[j], c = S[k];
            bool sm = smooth[j] && smooth[k];
            Vector3 na = normal(sm ? vn[j] : en[j], a, slope), nc = normal(sm ? vn[k] : en[j], c, slope);
            tri(at(u0, r0, a), at(u1, r1, a), at(u1, r1, c), na, na, nc);
            tri(at(u0, r0, a), at(u1, r1, c), at(u0, r0, c), na, nc, nc);
        }
    }
    for (int end = 0; end < 2; end++) {  // flat ends, fanned from the axis
        const V2& e = end == 0 ? st.front() : st.back();
        if (e.y < 1e-6) continue;
        Vector3 cn = end == 0 ? Vector3Negate(D) : D, ctr = at(e.x, 0, {0, 0});
        for (size_t j = 0; j < n; j++) tri(ctr, at(e.x, e.y, S[j]), at(e.x, e.y, S[(j + 1) % n]), cn, cn, cn);
    }
    Mesh m{};
    m.vertexCount = (int)P.size() / 3; m.triangleCount = m.vertexCount / 3;
    m.vertices = (float*)MemAlloc(std::max<size_t>(1, P.size()) * sizeof(float));
    m.normals = (float*)MemAlloc(std::max<size_t>(1, Nm.size()) * sizeof(float));
    m.texcoords = (float*)MemAlloc(std::max(1, m.vertexCount) * 2 * sizeof(float));
    std::copy(P.begin(), P.end(), m.vertices);
    std::copy(Nm.begin(), Nm.end(), m.normals);
    for (int i = 0; i < m.vertexCount * 2; i++) m.texcoords[i] = 0;
    UploadMesh(&m, false);
    return m;
}

// Cut solids out of a part's mesh. `cutters` are closed solids in the mesh's own frame, in millimetres.
CarvedTris carveTris(const std::vector<float>& bv, const std::vector<float>& bn, const std::vector<std::vector<csg::Poly>>& cutters) {
    std::vector<csg::Poly> solid;
    int count = (int)(bv.size() / 3);
    for (int t = 0; t < count / 3; t++) {
        std::vector<csg::Vert> v;
        csg::P3 ns{0, 0, 0};
        for (int k = 0; k < 3; k++) {
            int i = t * 3 + k;
            csg::P3 p{bv[i * 3] / U, bv[i * 3 + 1] / U, bv[i * 3 + 2] / U};
            csg::P3 n{bn[i * 3], bn[i * 3 + 1], bn[i * 3 + 2]};
            v.push_back({p, n}); ns = ns + n;
        }
        csg::Poly q = csg::makePoly(v);
        if (csg::dot(csg::cross(v[1].p - v[0].p, v[2].p - v[0].p), csg::cross(v[1].p - v[0].p, v[2].p - v[0].p)) < 1e-14) continue;  // sliver
        if (csg::dot(q.pn, ns) < 0) { std::swap(v[1], v[2]); q = csg::makePoly(v); }  // keep every face pointing out
        solid.push_back(q);
    }
    for (auto& c : cutters) solid = csg::subtract(solid, c);
    CarvedTris out;
    auto put = [&](const csg::Vert& v) {
        out.v.push_back((float)(v.p.x * U)); out.v.push_back((float)(v.p.y * U)); out.v.push_back((float)(v.p.z * U));
        csg::P3 n = csg::unit(v.n);
        out.n.push_back((float)n.x); out.n.push_back((float)n.y); out.n.push_back((float)n.z);
    };
    for (auto& q : solid)
        for (size_t i = 1; i + 1 < q.v.size(); i++) { put(q.v[0]); put(q.v[i]); put(q.v[i + 1]); }
    return out;
}
Mesh uploadTris(const CarvedTris& t) {
    Mesh m{};
    m.vertexCount = (int)(t.v.size() / 3); m.triangleCount = m.vertexCount / 3;
    m.vertices = (float*)MemAlloc(std::max(1, m.vertexCount) * 3 * sizeof(float));
    m.normals = (float*)MemAlloc(std::max(1, m.vertexCount) * 3 * sizeof(float));
    m.texcoords = (float*)MemAlloc(std::max(1, m.vertexCount) * 2 * sizeof(float));
    if (!t.v.empty()) { std::memcpy(m.vertices, t.v.data(), t.v.size() * sizeof(float)); std::memcpy(m.normals, t.n.data(), t.n.size() * sizeof(float)); }
    std::memset(m.texcoords, 0, std::max(1, m.vertexCount) * 2 * sizeof(float));
    UploadMesh(&m, false);
    return m;
}
Mesh carveMesh(const Mesh& base, const std::vector<std::vector<csg::Poly>>& cutters) {
    std::vector<float> v(base.vertices, base.vertices + base.vertexCount * 3), n(base.normals, base.normals + base.vertexCount * 3);
    return uploadTris(carveTris(v, n, cutters));
}

void initGfx() {
    G.lit = LoadShaderFromMemory(VS, FS);
    G.lit.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(G.lit, "matModel");
    G.lit.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(G.lit, "matNormal");
    G.locView = GetShaderLocation(G.lit, "viewPos");
    G.locFog = GetShaderLocation(G.lit, "fogColor");
    G.locSpec = GetShaderLocation(G.lit, "rough"); G.locMetal = GetShaderLocation(G.lit, "metal"); G.locExposure = GetShaderLocation(G.lit, "exposure");
    G.locLight = GetShaderLocation(G.lit, "lightDir"); G.locLightCol = GetShaderLocation(G.lit, "lightCol");
    G.locFill = GetShaderLocation(G.lit, "fillDir"); G.locFillCol = GetShaderLocation(G.lit, "fillCol");
    G.locAmbSky = GetShaderLocation(G.lit, "ambSky"); G.locAmbGround = GetShaderLocation(G.lit, "ambGround");
    G.locFogParam = GetShaderLocation(G.lit, "fogParam");
    G.locNLamps = GetShaderLocation(G.lit, "nLamps");
    G.locShadowOn = GetShaderLocation(G.lit, "shadowOn"); G.locLightVP = GetShaderLocation(G.lit, "lightVP");
    G.locShadowMap = GetShaderLocation(G.lit, "shadowMap"); G.locShadowTexel = GetShaderLocation(G.lit, "shadowTexel");
    setShadow(false);
    G.locLampPos = GetShaderLocation(G.lit, "lampPos"); G.locLampCol = GetShaderLocation(G.lit, "lampCol"); G.locLampDir = GetShaderLocation(G.lit, "lampDir");
    setLamps({});
    setLighting(Lighting{});
    setSpecular(0.3f);
    setExposure(1.3f);
    setFog(Color{199, 219, 239, 255});
    G.mat = LoadMaterialDefault();
    G.mat.shader = G.lit;
    G.cube = GenMeshCube(1, 1, 1);
    G.cyl = GenMeshCylinder(1, 1, 14);
    G.cone = GenMeshCone(1, 1, 14);
    G.sphere = GenMeshSphere(1, 10, 14);
    // studded baseplate tile: one tile = 10 mm
    Image img = GenImageColor(32, 32, Color{124, 132, 140, 255});
    ImageDrawRectangle(&img, 0, 0, 32, 1, Color{104, 111, 119, 255});
    ImageDrawRectangle(&img, 0, 0, 1, 32, Color{104, 111, 119, 255});
    ImageDrawCircle(&img, 16, 16, 9, Color{134, 142, 150, 255});
    ImageDrawCircle(&img, 15, 15, 7, Color{142, 150, 158, 255});
    G.plateTex = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&G.plateTex);
    SetTextureFilter(G.plateTex, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(G.plateTex, TEXTURE_WRAP_REPEAT);
    const float S = 300.f;
    Mesh p{};
    p.vertexCount = 6; p.triangleCount = 2;
    p.vertices = (float*)MemAlloc(18 * sizeof(float));
    p.normals = (float*)MemAlloc(18 * sizeof(float));
    p.texcoords = (float*)MemAlloc(12 * sizeof(float));
    float V[6][2] = {{-S, -S}, {S, S}, {S, -S}, {-S, -S}, {-S, S}, {S, S}};
    for (int i = 0; i < 6; i++) {
        p.vertices[i * 3] = V[i][0]; p.vertices[i * 3 + 1] = 0; p.vertices[i * 3 + 2] = V[i][1];
        p.normals[i * 3] = 0; p.normals[i * 3 + 1] = 1; p.normals[i * 3 + 2] = 0;
        p.texcoords[i * 2] = V[i][0]; p.texcoords[i * 2 + 1] = V[i][1];
    }
    UploadMesh(&p, false);
    G.plate = p;
    G.plateMat = LoadMaterialDefault();
    G.plateMat.shader = G.lit;
    G.plateMat.maps[MATERIAL_MAP_DIFFUSE].texture = G.plateTex;
}

Mesh depthMesh(const BodyDef& d, V2 c) {
    std::vector<P3d> v; std::vector<int> tri;
    depthTriangles(d, v, tri);
    int nt = (int)tri.size() / 3;
    Mesh m{};
    m.vertexCount = nt * 3; m.triangleCount = nt;
    m.vertices = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.normals = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.texcoords = (float*)MemAlloc(m.vertexCount * 2 * sizeof(float));
    auto at = [&](int i) { return Vector3{(float)((v[i].x - c.x) * U), (float)(-(v[i].y - c.y) * U), (float)((v[i].z - d.z) * U)}; };
    int k = 0;
    for (int t = 0; t < nt; t++) {
        // turning y up mirrors the solid, so each triangle's order is turned round to keep it facing out
        Vector3 a = at(tri[t * 3]), b = at(tri[t * 3 + 2]), cc = at(tri[t * 3 + 1]);
        Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(cc, a)));
        for (Vector3 p : {a, b, cc}) {
            m.vertices[k * 3] = p.x; m.vertices[k * 3 + 1] = p.y; m.vertices[k * 3 + 2] = p.z;
            m.normals[k * 3] = n.x; m.normals[k * 3 + 1] = n.y; m.normals[k * 3 + 2] = n.z;
            m.texcoords[k * 2] = (float)(p.x / U / 40); m.texcoords[k * 2 + 1] = (float)(p.y / U / 40); k++;
        }
    }
    UploadMesh(&m, false);
    return m;
}

Mesh freeMesh(const BodyDef& d, V2 c) {
    std::vector<int> tri;
    meshTriangles(d.mesh, tri);
    const auto& v = d.mesh.v;
    int nt = (int)tri.size() / 3;
    Mesh m{};
    m.vertexCount = nt * 3; m.triangleCount = nt;
    m.vertices = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.normals = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.texcoords = (float*)MemAlloc(m.vertexCount * 2 * sizeof(float));
    auto at = [&](int i) { return Vector3{(float)((v[i].x - c.x) * U), (float)(-(v[i].y - c.y) * U), (float)((v[i].z - d.z) * U)}; };
    int k = 0;
    for (int t = 0; t < nt; t++) {
        Vector3 a = at(tri[t * 3]), b = at(tri[t * 3 + 2]), cc = at(tri[t * 3 + 1]);   // (y up mirrors it: the order turns round)
        Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(cc, a)));
        for (Vector3 p : {a, b, cc}) {
            m.vertices[k * 3] = p.x; m.vertices[k * 3 + 1] = p.y; m.vertices[k * 3 + 2] = p.z;
            m.normals[k * 3] = n.x; m.normals[k * 3 + 1] = n.y; m.normals[k * 3 + 2] = n.z;
            m.texcoords[k * 2] = (float)(p.x / U / 40); m.texcoords[k * 2 + 1] = (float)(p.y / U / 40); k++;
        }
    }
    UploadMesh(&m, false);
    return m;
}

void drawArmorPlate(Vector3 base, float yawDeg, Color tint) {
    // a ballistic plate in an olive cover, gently curved: a thick middle and thinner shoulders, lying flat
    Matrix R = MatrixRotateY(-yawDeg * DEG2RAD);
    Color cover = tint.a ? tint : Color{78, 84, 62, 255}, edge{58, 62, 46, 255};
    drawBox(Vector3Add(base, {0, 0.014f, 0}), {0.25f, 0.024f, 0.30f}, edge, R);
    drawBox(Vector3Add(base, {0, 0.026f, 0}), {0.21f, 0.008f, 0.27f}, cover, R);
}

void drawAttachmentCrate(Vector3 base, float yawDeg, Color tint) {
    // an olive crate with a lid and two dark bands, the size of a footlocker
    Matrix R = MatrixRotateY(-yawDeg * DEG2RAD);
    Color body = tint.a ? tint : Color{86, 92, 60, 255}, lid{70, 75, 50, 255}, band{36, 38, 32, 255};
    drawBox(Vector3Add(base, {0, 0.22f, 0}), {0.9f, 0.44f, 0.5f}, body, R);
    drawBox(Vector3Add(base, {0, 0.46f, 0}), {0.94f, 0.05f, 0.54f}, lid, R);
    for (float x : {-0.28f, 0.28f}) {
        Vector3 off = Vector3Transform({x, 0.24f, 0}, R);
        drawBox(Vector3Add(base, off), {0.05f, 0.46f, 0.52f}, band, R);
    }
}
void drawAmmoBox(Vector3 base, float yawDeg, Color tint) {
    // a stack of olive steel ammo cans, each with its lid latch and carry handle
    Matrix R = MatrixRotateY(-yawDeg * DEG2RAD);
    Color can = tint.a ? tint : Color{78, 88, 54, 255}, dark{44, 48, 34, 255}, mark{214, 196, 96, 255};
    for (int k = 0; k < 3; k++) {
        Vector3 off = Vector3Transform({k == 2 ? 0.0f : (k ? 0.17f : -0.17f), k == 2 ? 0.2f : 0.0f, 0}, R);
        Vector3 c = Vector3Add(base, off);
        drawBox(Vector3Add(c, {0, 0.1f, 0}), {0.3f, 0.2f, 0.16f}, can, R);                       // the can
        drawBox(Vector3Add(c, {0, 0.205f, 0}), {0.31f, 0.012f, 0.17f}, dark, R);                 // its lid
        drawBox(Vector3Add(c, {0, 0.215f, 0}), {0.12f, 0.012f, 0.025f}, dark, R);                // the handle
        drawBox(Vector3Add(c, Vector3Transform({0, 0.1f, 0.081f}, R)), {0.12f, 0.035f, 0.004f}, mark, R);   // a painted band
    }
}
void drawWeaponCrate(Vector3 base, float yawDeg, Color tint) {
    // a long wooden rifle crate with rope handles at the ends and stencilled boards
    Matrix R = MatrixRotateY(-yawDeg * DEG2RAD);
    Color wood = tint.a ? tint : Color{122, 96, 60, 255}, slat{96, 74, 46, 255}, rope{168, 150, 110, 255};
    drawBox(Vector3Add(base, {0, 0.2f, 0}), {1.3f, 0.4f, 0.48f}, wood, R);
    for (float x : {-0.6f, 0.0f, 0.6f}) drawBox(Vector3Add(base, Vector3Transform({x, 0.2f, 0}, R)), {0.06f, 0.42f, 0.5f}, slat, R);
    drawBox(Vector3Add(base, {0, 0.41f, 0}), {1.32f, 0.03f, 0.5f}, slat, R);
    for (float x : {-0.67f, 0.67f}) drawBox(Vector3Add(base, Vector3Transform({x, 0.3f, 0}, R)), {0.03f, 0.04f, 0.2f}, rope, R);
}
void drawStation(const std::string& type, Vector3 base, float yawDeg, Color tint) {
    // career mode's workstations and the shop counter (metres; it faces along +x turned by yaw)
    Matrix R = MatrixRotateY(-yawDeg * DEG2RAD);
    auto at = [&](float x, float y, float z) { return Vector3Add(base, Vector3Transform({x, y, z}, R)); };
    auto box = [&](float x, float y, float z, float sx, float sy, float sz, Color c) { drawBox(at(x, y, z), {sx, sy, sz}, tint.a ? tint : c, R); };
    const Color wood{140, 102, 64, 255}, top{170, 128, 82, 255}, grey{96, 102, 110, 255}, dark{52, 56, 62, 255}, green{64, 92, 78, 255}, steel{150, 156, 164, 255};
    if (type == "station_bench") {        // a workbench: thick top, legs, a shelf, a vise and a pegboard of tools
        box(0, 0.88f, 0, 0.75f, 0.06f, 1.8f, top);
        for (float z : {-0.82f, 0.82f}) for (float x : {-0.3f, 0.3f}) box(x, 0.43f, z, 0.07f, 0.86f, 0.07f, wood);
        box(0, 0.2f, 0, 0.7f, 0.03f, 1.7f, wood);
        box(0.1f, 0.98f, 0.65f, 0.16f, 0.12f, 0.2f, dark);              // the vise
        box(-0.36f, 1.35f, 0, 0.03f, 0.8f, 1.6f, Color{186, 160, 120, 255});   // pegboard
        for (int k = 0; k < 5; k++) box(-0.33f, 1.2f + 0.12f * (k % 2), -0.6f + 0.3f * k, 0.03f, 0.22f, 0.04f, steel);
    } else if (type == "station_lathe") { // a lathe: a stand, a long bed, the headstock with its chuck, a tailstock
        box(0, 0.42f, 0, 0.5f, 0.84f, 1.6f, green);
        box(0, 0.92f, 0, 0.32f, 0.16f, 1.7f, grey);
        box(0, 1.15f, -0.62f, 0.42f, 0.42f, 0.42f, green);
        drawCyl(at(0, 1.12f, -0.4f), at(0, 1.12f, -0.3f), 0.11f, tint.a ? tint : dark);
        box(0, 1.1f, 0.6f, 0.26f, 0.22f, 0.22f, green);
        box(0.05f, 1.06f, 0.05f, 0.3f, 0.12f, 0.18f, grey);              // the carriage
    } else if (type == "station_mill") {  // a milling machine: a base, a column, the head and its table
        box(0, 0.45f, 0, 0.7f, 0.9f, 0.7f, green);
        box(-0.2f, 1.35f, 0, 0.3f, 0.9f, 0.4f, green);
        box(0.12f, 1.65f, 0, 0.5f, 0.35f, 0.35f, green);
        drawCyl(at(0.25f, 1.45f, 0), at(0.25f, 1.2f, 0), 0.04f, tint.a ? tint : steel);
        box(0.25f, 0.98f, 0, 0.4f, 0.08f, 1.0f, grey);
    } else if (type == "station_qc") {    // a test bench: a short bench, a bullet trap box with an orange face, a chronograph
        box(0, 0.8f, 0, 0.7f, 0.06f, 1.4f, top);
        for (float z : {-0.62f, 0.62f}) for (float x : {-0.28f, 0.28f}) box(x, 0.39f, z, 0.07f, 0.78f, 0.07f, wood);
        box(0, 1.02f, 0.45f, 0.4f, 0.38f, 0.4f, dark);
        box(0.21f, 1.02f, 0.45f, 0.02f, 0.3f, 0.3f, Color{236, 112, 34, 255});
        box(0.05f, 0.88f, -0.2f, 0.12f, 0.1f, 0.3f, Color{40, 44, 48, 255});
    } else if (type == "station_weld") {   // a welding table: a thick steel top on legs, the welder on its cart, a gas bottle
        box(0, 0.85f, 0, 0.8f, 0.05f, 1.3f, Color{70, 74, 80, 255});
        for (float z : {-0.58f, 0.58f}) for (float x : {-0.34f, 0.34f}) box(x, 0.42f, z, 0.06f, 0.84f, 0.06f, dark);
        box(-0.1f, 0.18f, 0, 0.7f, 0.04f, 1.2f, dark);
        box(0, 0.52f, 0.95f, 0.45f, 0.5f, 0.35f, Color{36, 96, 168, 255});      // the welder
        box(0.23f, 0.6f, 0.95f, 0.02f, 0.2f, 0.25f, Color{30, 32, 36, 255});     // its face
        drawCyl(at(-0.2f, 0.05f, 1.22f), at(-0.2f, 1.25f, 1.22f), 0.1f, tint.a ? tint : Color{60, 120, 70, 255});   // the gas bottle
    } else if (type == "station_press") {  // a brake press: two side frames, the long bed, the ram above it
        for (float z : {-0.95f, 0.95f}) box(-0.1f, 1.0f, z, 0.6f, 2.0f, 0.15f, Color{196, 120, 40, 255});
        box(0, 0.45f, 0, 0.45f, 0.9f, 1.8f, Color{196, 120, 40, 255});          // the base
        box(0.1f, 0.96f, 0, 0.12f, 0.12f, 1.8f, steel);                         // the die
        box(0.1f, 1.55f, 0, 0.1f, 0.5f, 1.8f, Color{196, 120, 40, 255});        // the ram
        box(0.1f, 1.27f, 0, 0.06f, 0.08f, 1.8f, steel);                         // its punch
        box(0.35f, 0.05f, 0.6f, 0.3f, 0.06f, 0.3f, dark);                       // the foot pedal
    } else if (type == "station_furnace") { // a heat-treating furnace: a brick-lined box on legs, its door, a quench tank
        box(-0.05f, 1.05f, -0.25f, 0.8f, 0.7f, 0.8f, Color{120, 124, 130, 255});
        box(0.36f, 1.05f, -0.25f, 0.04f, 0.5f, 0.55f, dark);                    // the door
        box(0.39f, 1.05f, -0.25f, 0.02f, 0.2f, 0.3f, Color{255, 140, 40, 255}); // its glowing window
        for (float z : {-0.58f, 0.08f}) for (float x : {-0.38f, 0.28f}) box(x, 0.35f, z, 0.06f, 0.7f, 0.06f, dark);
        box(0, 0.4f, 0.65f, 0.6f, 0.8f, 0.6f, Color{60, 66, 72, 255});          // the quench tank
        box(0, 0.79f, 0.65f, 0.52f, 0.02f, 0.52f, Color{30, 28, 20, 255});      // its oil
    } else if (type == "station_cnc") {     // a CNC mill: a big enclosure with a window, the control panel
        box(-0.1f, 0.95f, 0, 1.1f, 1.9f, 1.6f, Color{210, 212, 214, 255});
        drawBox(at(0.46f, 1.1f, 0), {0.02f, 0.7f, 0.9f}, Color{150, 190, 210, 255}, R, 0.6f);   // (window)
        box(0.5f, 1.25f, 0.95f, 0.12f, 0.6f, 0.35f, dark);                      // the panel
        box(0.57f, 1.35f, 0.95f, 0.01f, 0.25f, 0.25f, Color{80, 170, 120, 255});
        box(-0.1f, 1.95f, -0.7f, 0.2f, 0.12f, 0.12f, Color{238, 122, 32, 255}); // the beacon
    } else if (type == "station_autolathe") {   // an automatic lathe: a long enclosure, a bar feeder behind
        box(-0.1f, 0.85f, 0, 0.9f, 1.7f, 1.9f, Color{205, 208, 210, 255});
        drawBox(at(0.36f, 1.05f, 0), {0.02f, 0.5f, 1.2f}, Color{150, 190, 210, 255}, R, 0.6f);
        box(-0.1f, 0.9f, 1.45f, 0.4f, 0.4f, 1.0f, Color{120, 124, 130, 255});  // the bar feeder
        box(0.4f, 1.2f, -0.85f, 0.1f, 0.5f, 0.3f, dark);
    } else if (type == "station_printer") {     // a 3D printer on a little table
        box(0, 0.72f, 0, 0.6f, 0.04f, 0.8f, top);
        for (float z : {-0.34f, 0.34f}) for (float x : {-0.25f, 0.25f}) box(x, 0.36f, z, 0.04f, 0.72f, 0.04f, wood);
        box(0, 1.0f, 0, 0.45f, 0.5f, 0.45f, Color{40, 42, 46, 255});
        drawBox(at(0.23f, 1.0f, 0), {0.01f, 0.4f, 0.38f}, Color{170, 200, 220, 255}, R, 0.5f);
        box(0, 0.88f, 0, 0.12f, 0.08f, 0.12f, Color{238, 122, 32, 255});       // a print
    } else if (type == "station_robotweld") {   // a welding robot: a table, the arm on its base, a safety screen
        box(0, 0.8f, 0, 0.9f, 0.06f, 1.2f, Color{70, 74, 80, 255});
        for (float z : {-0.52f, 0.52f}) for (float x : {-0.38f, 0.38f}) box(x, 0.4f, z, 0.06f, 0.8f, 0.06f, dark);
        box(-0.75f, 0.45f, 0, 0.4f, 0.9f, 0.4f, Color{238, 122, 32, 255});     // the arm's base
        box(-0.6f, 1.25f, 0, 0.16f, 0.8f, 0.16f, Color{238, 122, 32, 255});    // upper arm
        box(-0.3f, 1.55f, 0, 0.7f, 0.14f, 0.14f, Color{238, 122, 32, 255});    // forearm
        box(0.02f, 1.3f, 0, 0.06f, 0.4f, 0.06f, dark);                          // the torch
        drawBox(at(0, 1.1f, 0.75f), {1.0f, 1.4f, 0.03f}, Color{200, 60, 40, 255}, R, 0.5f);   // (red screen)
    } else if (type == "shop_counter") {  // a shop counter: a glass case on a wooden base, a till
        box(0, 0.45f, 0, 0.6f, 0.9f, 2.4f, wood);
        box(0, 0.95f, 0, 0.62f, 0.08f, 2.42f, top);
        drawBox(at(0, 1.0f, 0), {0.55f, 0.02f, 2.3f}, Color{170, 210, 230, 255}, R, 0.45f);   // (glass)
        box(0, 1.1f, -0.85f, 0.35f, 0.22f, 0.32f, dark);                // the till
    } else if (type == "shop_computer") { // your office desk: the computer for the online store, contracts and staff
        box(0, 0.74f, 0, 0.7f, 0.05f, 1.4f, top);
        for (float z : {-0.62f, 0.62f}) for (float x : {-0.28f, 0.28f}) box(x, 0.36f, z, 0.05f, 0.72f, 0.05f, wood);
        box(-0.2f, 1.04f, 0, 0.04f, 0.38f, 0.6f, dark);                  // the monitor
        drawBox(at(-0.175f, 1.05f, 0), {0.01f, 0.32f, 0.54f}, tint.a ? tint : Color{70, 120, 160, 255}, R);   // (its screen, lit blue)
        box(-0.24f, 0.8f, 0, 0.12f, 0.08f, 0.06f, dark);                // its stand
        box(0.1f, 0.78f, 0, 0.18f, 0.02f, 0.45f, dark);                 // keyboard
        box(0.75f, 0.45f, 0, 0.45f, 0.06f, 0.45f, grey);                // a chair
        box(0.95f, 0.75f, 0, 0.05f, 0.55f, 0.45f, grey);
        box(0.75f, 0.22f, 0, 0.06f, 0.44f, 0.06f, dark);
    } else if (type == "display_case") {  // a glass-topped case on a dark base, lit inside
        box(0, 0.4f, 0, 0.6f, 0.8f, 1.4f, dark);
        box(0, 0.82f, 0, 0.62f, 0.04f, 1.42f, top);
        rlDisableDepthMask();   // (glass: the guns behind it still show)
        drawBox(at(0, 0.97f, 0), {0.58f, 0.26f, 1.38f}, Color{190, 220, 235, 255}, R, 0.25f);   // (glass)
        rlEnableDepthMask();
        box(0, 0.85f, 0, 0.5f, 0.01f, 1.3f, Color{120, 30, 36, 255});   // the felt it lies on
    } else if (type == "display_rack") {  // a wall rack: a backboard with pegs, the gun hangs on its face
        box(-0.05f, 1.45f, 0, 0.04f, 1.0f, 1.3f, Color{60, 50, 42, 255});
        for (float y : {1.15f, 1.75f}) for (float z : {-0.45f, 0.45f}) box(0.02f, y, z, 0.1f, 0.03f, 0.03f, steel);
    } else if (type == "display_tallrack" || type == "display_shortrack") {   // a floor rack: guns stand on their butts in a slotted foot, muzzles in a notched bar
        bool tall = type == "display_tallrack";
        int n = tall ? 6 : 4;
        float w = tall ? 1.1f : 0.86f, h = tall ? 1.55f : 0.78f, step = tall ? 0.168f : 0.19f, z0 = tall ? -0.42f : -0.285f;
        Color oak{128, 86, 52, 255}, felt{40, 70, 52, 255};
        box(0, 0.06f, 0, 0.34f, 0.12f, w, oak);                          // the foot
        box(0.02f, 0.125f, 0, 0.26f, 0.01f, w - 0.06f, felt);            // its felt
        for (float z : {-w / 2 + 0.03f, w / 2 - 0.03f}) box(-0.13f, h / 2, z, 0.05f, h, 0.05f, oak);   // the uprights
        box(-0.15f, h * 0.55f, 0, 0.02f, h * 0.9f, w - 0.1f, Color{92, 62, 40, 255});   // the back
        float barY = tall ? 0.86f : 0.5f;
        box(-0.04f, barY, 0, 0.16f, 0.06f, w, oak);                      // the bar the muzzles rest in
        for (int i = 0; i <= n; i++) {                                   // the notches between places
            float z = z0 + step * (i - 0.5f);
            box(0.04f, barY + 0.01f, z, 0.08f, 0.06f, 0.025f, oak);
            box(0.06f, 0.16f, z, 0.1f, 0.07f, 0.025f, oak);
        }
        box(-0.13f, h + 0.03f, 0, 0.09f, 0.06f, w + 0.04f, oak);         // the top rail
    } else if (type == "display_cabinet") {  // a tall glass-fronted gun cabinet, lit inside
        Color oak{110, 72, 44, 255};
        box(0, 0.06f, 0, 0.5f, 0.12f, 0.95f, oak);                       // plinth
        box(0, 1.9f, 0, 0.52f, 0.1f, 0.97f, oak);                        // top
        for (float z : {-0.46f, 0.46f}) box(0, 1.0f, z, 0.5f, 1.8f, 0.04f, oak);   // sides
        box(-0.23f, 1.0f, 0, 0.04f, 1.8f, 0.9f, Color{60, 30, 34, 255}); // the back, in red felt
        box(-0.02f, 0.14f, 0, 0.42f, 0.02f, 0.88f, Color{60, 30, 34, 255});
        box(-0.12f, 0.86f, 0, 0.12f, 0.04f, 0.88f, oak);                 // the notched bar
        box(0, 1.83f, 0, 0.4f, 0.02f, 0.86f, Color{255, 240, 200, 255}); // the light strip
        for (float z : {-0.47f, 0.47f}) box(0.24f, 1.0f, z, 0.03f, 1.8f, 0.05f, oak);   // door frame
        rlDisableDepthMask();   // (glass: the guns behind it still show)
        drawBox(at(0.245f, 1.0f, 0), {0.01f, 1.76f, 0.9f}, Color{190, 220, 235, 255}, R, 0.22f);   // (the glass doors)
        rlEnableDepthMask();
        box(0.26f, 1.0f, 0, 0.02f, 0.14f, 0.02f, steel);                 // the handle and lock
    } else if (type == "display_pedestal") {   // a showpiece stand: a round plinth, a brass plate, a turning top under a light
        Color base{38, 40, 46, 255}, brass{196, 160, 86, 255};
        drawCyl(at(0, 0, 0), at(0, 0.05f, 0), 0.34f, tint.a ? tint : base);
        drawCyl(at(0, 0.05f, 0), at(0, 0.95f, 0), 0.26f, tint.a ? tint : Color{58, 60, 68, 255});
        drawCyl(at(0, 0.95f, 0), at(0, 1.0f, 0), 0.31f, tint.a ? tint : base);
        drawCyl(at(0, 1.0f, 0), at(0, 1.03f, 0), 0.27f, tint.a ? tint : Color{150, 30, 38, 255});   // the turning top, felt
        drawCyl(at(0, 1.03f, 0), at(0, 1.12f, 0), 0.012f, tint.a ? tint : brass);                    // the post the gun rests on
        box(0.255f, 0.78f, 0, 0.012f, 0.09f, 0.22f, brass);              // the plate
        drawCyl(at(0, 2.62f, 0), at(0, 3.4f, 0), 0.004f, tint.a ? tint : base);                      // (its cable, up to the ceiling)
        drawCyl(at(0, 2.45f, 0), at(0, 2.62f, 0), 0.09f, tint.a ? tint : base);                      // a spotlight hung over it
        drawCyl(at(0, 2.44f, 0), at(0, 2.45f, 0), 0.07f, tint.a ? tint : Color{255, 244, 214, 255});
    } else if (type == "display_stand") { // an accessory stand: three shelves of boxes, scopes and grips
        box(-0.15f, 0.8f, 0, 0.04f, 1.6f, 1.0f, dark);
        for (int k = 0; k < 3; k++) {
            float y = 0.45f + 0.45f * k;
            box(0, y, 0, 0.32f, 0.03f, 1.0f, top);
            for (int j = 0; j < 3; j++) box(0.02f, y + 0.07f, -0.32f + 0.32f * j, 0.16f, 0.11f, 0.18f, (k + j) % 3 == 0 ? Color{70, 90, 120, 255} : (k + j) % 3 == 1 ? Color{150, 60, 50, 255} : grey);
        }
        drawCyl(at(0.02f, 1.43f, -0.2f), at(0.02f, 1.43f, 0.2f), 0.035f, tint.a ? tint : dark);   // a scope
    } else if (type == "decor_plant") {   // a potted plant
        drawCyl(at(0, 0, 0), at(0, 0.35f, 0), 0.18f, tint.a ? tint : Color{150, 90, 60, 255});
        for (int k = 0; k < 7; k++) {
            float a = k * 0.9f, r = 0.12f + 0.05f * (k % 3);
            drawCyl(at(0, 0.32f, 0), at(r * std::cos(a), 0.75f + 0.12f * (k % 3), r * std::sin(a)), 0.05f, tint.a ? tint : Color{60, 120, 64, 255});
        }
    } else if (type == "decor_poster") {  // a framed poster on the wall
        box(-0.02f, 1.6f, 0, 0.02f, 0.9f, 0.65f, dark);
        box(0.0f, 1.6f, 0, 0.01f, 0.82f, 0.57f, Color{190, 150, 70, 255});
        box(0.01f, 1.75f, 0, 0.01f, 0.2f, 0.4f, Color{60, 70, 90, 255});
    } else if (type == "decor_rug") {     // a rug on the floor
        box(0, 0.006f, 0, 1.6f, 0.012f, 2.4f, Color{120, 50, 44, 255});
        box(0, 0.013f, 0, 1.2f, 0.004f, 2.0f, Color{170, 130, 80, 255});
    } else if (type == "decor_sign") {    // a hanging shop sign
        box(0, 2.25f, 0, 0.05f, 0.45f, 1.3f, Color{30, 34, 40, 255});
        box(0.03f, 2.25f, 0, 0.01f, 0.32f, 1.15f, tint.a ? tint : Color{230, 160, 60, 255});
        for (float z : {-0.5f, 0.5f}) box(0, 2.6f, z, 0.02f, 0.3f, 0.02f, steel);
    } else if (type == "decor_seat") {    // a bench seat for customers
        box(0, 0.45f, 0, 0.45f, 0.06f, 1.4f, wood);
        box(-0.2f, 0.75f, 0, 0.05f, 0.5f, 1.4f, wood);
        for (float z : {-0.6f, 0.6f}) box(0, 0.22f, z, 0.4f, 0.44f, 0.06f, dark);
    } else if (type == "shop_door") {     // the front door: close up here at the end of the day
        box(0, 0.01f, 0, 0.6f, 0.02f, 1.0f, Color{70, 60, 50, 255});      // the mat
        box(0.15f, 1.2f, 0.62f, 0.04f, 0.05f, 0.05f, dark);              // a sign by the door: OPEN
        box(0.15f, 0.6f, 0.62f, 0.04f, 1.2f, 0.04f, dark);
        box(0.15f, 1.4f, 0.62f, 0.03f, 0.25f, 0.5f, tint.a ? tint : Color{70, 150, 90, 255});
    }
}


// ---------------------------------------------------------------- smooth shading and drawn edges
namespace {
struct PKey { long long x, y, z; bool operator==(const PKey& o) const { return x == o.x && y == o.y && z == o.z; } };
struct PKeyHash { size_t operator()(const PKey& k) const { return (size_t)(k.x * 73856093LL ^ k.y * 19349663LL ^ k.z * 83492791LL); } };
PKey pkey(const float* v) { const double q = 1e4; return {std::llround(v[0] * q), std::llround(v[1] * q), std::llround(v[2] * q)}; }   // (0.01 mm in world units of 0.1 m/mm... fine enough to weld)
Vector3 faceN(const float* a, const float* b, const float* c) {   // unnormalised: its length is twice the area
    Vector3 u{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}
}  // namespace
void smoothNormals(Mesh& m, double deg) {
    if (!m.vertices || !m.normals || m.vertexCount < 3) return;
    int nv = m.vertexCount, nt = nv / 3;
    std::vector<Vector3> fu(nt);      // each face's unit normal (0 for a sliver)
    std::vector<float> ang(nv, 0);    // each corner's angle: a face counts at a corner by how wide it is there, not its
                                      // area, so long thin slivers (a fan across a curved outline) don't streak the shading
    for (int t = 0; t < nt; t++) {
        const float* P[3] = {m.vertices + t * 9, m.vertices + t * 9 + 3, m.vertices + t * 9 + 6};
        Vector3 n = faceN(P[0], P[1], P[2]);
        float l = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        fu[t] = l > 1e-10f ? Vector3{n.x / l, n.y / l, n.z / l} : Vector3{0, 0, 0};
        if (l > 1e-10f) {   // (follow the way its built normals point)
            const float* n0 = m.normals + t * 9;
            if (fu[t].x * n0[0] + fu[t].y * n0[1] + fu[t].z * n0[2] < 0) fu[t] = {-fu[t].x, -fu[t].y, -fu[t].z};
        }
        for (int k = 0; k < 3; k++) {
            const float *a = P[k], *b = P[(k + 1) % 3], *c = P[(k + 2) % 3];
            Vector3 u{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
            float lu = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z), lv = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            if (lu < 1e-9f || lv < 1e-9f) continue;
            float cs = (u.x * v.x + u.y * v.y + u.z * v.z) / (lu * lv);
            ang[t * 3 + k] = std::acos(std::clamp(cs, -1.f, 1.f));
        }
    }
    std::unordered_map<PKey, std::vector<int>, PKeyHash> at;   // the vertices at each place
    at.reserve(nv);
    for (int i = 0; i < nv; i++) at[pkey(m.vertices + i * 3)].push_back(i);
    float c = (float)std::cos(deg * 3.14159265358979 / 180);
    std::vector<float> out(m.normals, m.normals + nv * 3);
    for (int i = 0; i < nv; i++) {
        int t = i / 3;
        if (fu[t].x == 0 && fu[t].y == 0 && fu[t].z == 0) continue;
        const float* n0 = m.normals + i * 3;
        if (fu[t].x * n0[0] + fu[t].y * n0[1] + fu[t].z * n0[2] < 0.9998f) continue;   // (built smooth already: a turned part, a rounded edge)
        Vector3 s{0, 0, 0};
        int faces = 0;
        for (int j : at[pkey(m.vertices + i * 3)]) {
            int u = j / 3;
            if (fu[u].x * fu[t].x + fu[u].y * fu[t].y + fu[u].z * fu[t].z < c) continue;
            float w = ang[j];
            s.x += fu[u].x * w; s.y += fu[u].y * w; s.z += fu[u].z * w;
            if (u != t) faces++;
        }
        if (faces < 1) continue;   // (nothing to blend with, as where a cut split the faces: keep the normal it was built with)
        float l = std::sqrt(s.x * s.x + s.y * s.y + s.z * s.z);
        if (l > 1e-12f) { out[i * 3] = s.x / l; out[i * 3 + 1] = s.y / l; out[i * 3 + 2] = s.z / l; }
    }
    std::copy(out.begin(), out.end(), m.normals);
    if (m.vboId) UpdateMeshBuffer(m, 2, m.normals, nv * 3 * sizeof(float), 0);
}
std::vector<Vector3> featureEdges(const Mesh& m, double deg) {
    std::vector<Vector3> segs;
    if (!m.vertices || m.vertexCount < 3) return segs;
    int nt = m.vertexCount / 3;
    struct E { int a, b; std::vector<Vector3> n; };
    struct EKey { PKey a, b; bool operator==(const EKey& o) const { return a == o.a && b == o.b; } };
    struct EHash { size_t operator()(const EKey& k) const { PKeyHash h; return h(k.a) * 31 ^ h(k.b); } };
    std::unordered_map<EKey, E, EHash> edges;
    auto less = [](const PKey& p, const PKey& q) { return p.x != q.x ? p.x < q.x : p.y != q.y ? p.y < q.y : p.z < q.z; };
    for (int t = 0; t < nt; t++) {
        Vector3 n = faceN(m.vertices + t * 9, m.vertices + t * 9 + 3, m.vertices + t * 9 + 6);
        float l = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (l < 1e-12f) continue;
        // (0.9.10, the owner's: circles and lines inside a cut's flat floor) a sliver the cutting left (its height under
        // 1% of its longest side) has a normal that's only noise: it doesn't say where an edge is
        {
            const float* v = m.vertices + t * 9;
            float e2 = 0;
            for (int k = 0; k < 3; k++) {
                const float *p = v + k * 3, *q = v + ((k + 1) % 3) * 3;
                e2 = std::max(e2, (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
            }
            if (l < 0.01f * e2) continue;   // (l = twice the area; height = l / longest side)
        }
        n = {n.x / l, n.y / l, n.z / l};
        for (int k = 0; k < 3; k++) {
            int ia = t * 3 + k, ib = t * 3 + (k + 1) % 3;
            PKey a = pkey(m.vertices + ia * 3), b = pkey(m.vertices + ib * 3);
            if (a == b) continue;
            EKey key = less(a, b) ? EKey{a, b} : EKey{b, a};
            auto& e = edges[key];
            if (e.n.empty()) { e.a = ia; e.b = ib; }
            e.n.push_back(n);
        }
    }
    float c = (float)std::cos(deg * 3.14159265358979 / 180);
    for (auto& [k, e] : edges) {
        // only real corners: two faces meeting at an angle. An edge with one face is where a cut split the surface into
        // pieces whose corners don't line up (not an edge you'd see): drawing those gave hairy lines round every cut
        bool draw = false;
        for (size_t i = 0; i < e.n.size() && !draw; i++)
            for (size_t j = i + 1; j < e.n.size(); j++) {
                float d = e.n[i].x * e.n[j].x + e.n[i].y * e.n[j].y + e.n[i].z * e.n[j].z;
                if (std::fabs(d) < c) { draw = true; break; }   // (faces wound either way: compare the lines they lie in)
            }
        if (!draw) continue;
        segs.push_back({m.vertices[e.a * 3], m.vertices[e.a * 3 + 1], m.vertices[e.a * 3 + 2]});
        segs.push_back({m.vertices[e.b * 3], m.vertices[e.b * 3 + 1], m.vertices[e.b * 3 + 2]});
    }
    return segs;
}
