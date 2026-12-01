$input v_normal, v_pos, v_color
// Gunsmith3D - the lit shader (the new engine), first cut: the same physically based model as gfx.cpp's (GGX sun, sky
// and ground light, ACES), lamps, shadows and the occlusion still to come over
#include <bgfx_shader.sh>
uniform vec4 u_base;      // rgb colour, a opacity
uniform vec4 u_surface;   // x metal, y rough, z exposure
uniform vec4 u_viewPos;
uniform vec4 u_lightDir;  // toward the sun
uniform vec4 u_lightCol;
uniform vec4 u_ambSky;
uniform vec4 u_ambGround;
#define PI 3.14159265
vec3 lin(vec3 c){ return pow(max(c, vec3_splat(0.0)), vec3_splat(2.2)); }
float D_GGX(float NoH, float a){ float a2 = a*a; float d = NoH*NoH*(a2-1.0)+1.0; return a2/(PI*d*d); }
float Vis(float NoV, float NoL, float a){ float k = a*0.5+0.0001; return 0.25/((NoV*(1.0-k)+k)*(NoL*(1.0-k)+k)); }
vec3 F_S(vec3 f0, float c){ return f0+(1.0-f0)*pow(1.0-c, 5.0); }
vec3 aces(vec3 x){ return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14), 0.0, 1.0); }
void main()
{
    vec3 n = normalize(v_normal);
    vec3 V = normalize(u_viewPos.xyz - v_pos);
    if (dot(n, V) < 0.0) n = -n;
    vec3 L = normalize(u_lightDir.xyz);
    vec3 base = lin(u_base.rgb * v_color.rgb);
    float m = clamp(u_surface.x, 0.0, 1.0), r = clamp(u_surface.y, 0.04, 1.0), a = r*r;
    vec3 dif = base*(1.0-m); vec3 f0 = mix(vec3_splat(0.04), base, m);
    float NoL = max(dot(n, L), 0.0), NoV = max(dot(n, V), 0.001);
    vec3 H = normalize(L+V); float NoH = max(dot(n, H), 0.0), VoH = max(dot(V, H), 0.0);
    vec3 F = F_S(f0, VoH);
    vec3 acc = ((1.0-F)*dif/PI + D_GGX(NoH, a)*Vis(NoV, NoL, a)*F) * lin(u_lightCol.rgb)*2.3*NoL;
    vec3 irr = mix(lin(u_ambGround.rgb), lin(u_ambSky.rgb), 0.5+0.5*n.y)*1.25;
    acc += dif*irr + f0*irr*0.5;
    vec3 c = pow(aces(acc*u_surface.z), vec3_splat(1.0/2.2));
    gl_FragColor = vec4(c, u_base.a);
}
