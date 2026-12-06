// Gunsmith3D - Graphics kit: lit shader, primitive meshes and extrusion.
#pragma once
#include <string>
#include "csg.hpp"
#include "app/app.hpp"

struct Gfx {
    Shader lit{};
    int locView = -1, locFog = -1, locSpec = -1, locMetal = -1, locExposure = -1;
    int locLight = -1, locLightCol = -1, locFill = -1, locFillCol = -1, locAmbSky = -1, locAmbGround = -1, locFogParam = -1, locNLamps = -1, locLampPos = -1, locLampCol = -1, locLampDir = -1;
    int locShadowOn = -1, locLightVP = -1, locShadowMap = -1, locShadowTexel = -1;
    Material mat{};
    Mesh cube{}, cyl{}, cone{}, sphere{}, plate{};
    Texture2D plateTex{};
    Material plateMat{};
};
extern Gfx G;

// The lit shader's lights. The defaults are the workshop's (designer and bench); a map sets its own sun and sky.
struct Lighting {
    float dir[3] = {-0.42f, 0.85f, 0.55f}, col[3] = {1.0f, 0.96f, 0.90f};
    float fill[3] = {0.6f, 0.15f, 0.75f}, fillCol[3] = {0.78f, 0.86f, 1.0f};
    float ambSky[3] = {0.70f, 0.75f, 0.84f}, ambGround[3] = {0.42f, 0.41f, 0.40f};
    float fog[3] = {90.f, 500.f, 0.65f};   // start distance, length, strongest fog
};
void setLighting(const Lighting& L);
// Lamps for the lit shader (world units, as drawn): a map's lights, a gun's light, a muzzle flash
constexpr int MAX_LAMPS = 16;
struct Lamp { float pos[3] = {0, 0, 0}, dir[3] = {0, -1, 0}, col[3] = {1, 1, 1}; float power = 1, range = 10, cosCone = -2; };
void setLamps(const std::vector<Lamp>& lamps);   // (the nearest MAX_LAMPS; empty: none)
// sun shadows: the depth picture seen from the sun (a depth texture) and its view-projection; off: no shadows
void setShadow(bool on, const Matrix& lightVP = Matrix{}, unsigned depthTex = 0, float texel = 0);
void setSpecular(float s);          // 0 matte .. 1 polished, for the following draws (a non-metal)
void setGlow(Vector3 at, float radius, float heat);   // heat 0..1 glowing from `at` (world), fading out over `radius`; 0: off
void setSurface(float metal, float rough);   // physically based: 0..1 metalness, 0..1 roughness, for the following draws
void setSurfaceFor(const std::string& material, float wear = 0);   // a part's material (materials() ids, "" = steel), rust and grime 0..1
void setExposure(float e);
// (0.10.9) bumpy finishes: depth as a share of the picture's width; 0 = flat. (0.10.13) with a height picture (texel =
// 1 / its width) the slope comes from it and, with parallax, the picture looks sunk into the surface; without one the
// colour picture's brightness stands in
void setBump(float depth, float roughVar, unsigned heightTex = 0, float texel = 0, bool parallax = false);
extern bool gDepthPrepass;          // the occlusion's prepass is drawing: lines and unlit things stay out of it
void setDepthOnly(bool on, Vector3 camFwd);   // the lit shader draws each pixel's distance in front of the camera (the occlusion's prepass)          // the tone mapper's exposure (1 = as tuned)
void setFog(Color c);               // far things fade to this colour
void drawMesh(const Mesh& m, Matrix M, Color c, float alpha = 1.f);
void drawMeshUnlit(const Mesh& m, Matrix M, Color c);   // unlit, in its own colour (glowing parts)
void drawMeshTex(const Mesh& m, Matrix M, Color c, Texture2D tex, float alpha = 1);  // with a picture on it (tinted by c)
void drawBox(Vector3 center, Vector3 size, Color c, Matrix rot = MatrixIdentity(), float alpha = 1.f);
void drawAttachmentCrate(Vector3 base, float yawDeg, Color tint = Color{0, 0, 0, 0});   // a crate of attachments (metres)
void drawAmmoBox(Vector3 base, float yawDeg, Color tint = Color{0, 0, 0, 0});           // ammo cans: take ammunition (metres)
void drawWeaponCrate(Vector3 base, float yawDeg, Color tint = Color{0, 0, 0, 0});       // a crate of guns (metres)
void drawStation(const std::string& type, Vector3 base, float yawDeg, Color tint = Color{0, 0, 0, 0});   // career: a workstation or the counter
void drawArmorPlate(Vector3 base, float yawDeg, Color tint = Color{0, 0, 0, 0});   // an armour plate lying flat (metres)
void drawCyl(Vector3 a, Vector3 b, float r, Color c, float alpha = 1.f, const Mesh* mesh = nullptr);
void drawSphereLit(Vector3 p, float r, Color c, float alpha = 1.f);
Mesh extrude(const std::vector<V2>& localMM, float depth, float roundMM = 0);
// A part shaped in depth (BodyDef::depthOff): its solid, flat-shaded, in the mesh frame (centred on c and the part's
// depth, y up)
struct BodyDef;
Mesh depthMesh(const BodyDef& d, V2 c);
Mesh freeMesh(const BodyDef& d, V2 c);   // a free 3D mesh part's solid (BodyDef::mesh), centred on c, y up
Mesh latheMesh(const std::vector<V2>& st, V2 o, V2 dir, const std::vector<V2>& S, const std::vector<char>& smooth);  // a round (turned) part
struct CarvedTris { std::vector<float> v, n; };   // triangles (world units, mesh frame) and their normals
// base minus the cutters, without graphics (safe on a worker thread), and its upload
CarvedTris carveTris(const std::vector<float>& v, const std::vector<float>& n, const std::vector<std::vector<csg::Poly>>& cutters);
Mesh uploadTris(const CarvedTris& t);
// Smooth shading: each corner's normal becomes the average of the faces round it that meet its own face at less than
// `deg` degrees (sharper corners stay crisp). The mesh is one triangle per three vertices; its normals are re-sent.
void smoothNormals(Mesh& m, double deg);
// The edges worth drawing on a mesh: where two of its faces meet at more than `deg` degrees (pairs of points)
std::vector<Vector3> featureEdges(const Mesh& m, double deg);
Mesh carveMesh(const Mesh& base, const std::vector<std::vector<csg::Poly>>& cutters);  // base minus the cutters (mm, mesh frame)
void initGfx();
