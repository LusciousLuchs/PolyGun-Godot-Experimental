// PolyGun on Godot: small helpers shared by the bench's files.
#pragma once
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/variant/basis.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <functional>
#include <string>

#include "design.hpp"
#include "partmesh.hpp"
#include <vector>

namespace polygun {
constexpr double PI_ = 3.14159265358979323846;
constexpr double MM = 0.001;   // Godot works in metres; designs in millimetres

inline std::string str(const godot::String& s) { godot::CharString c = s.utf8(); return std::string(c.get_data(), c.length()); }
inline godot::String gstr(const std::string& s) { return godot::String::utf8(s.c_str(), (int)s.size()); }
godot::Color hexColor(const std::string& h, godot::Color def);
inline godot::Color rgba(unsigned v) { return godot::Color((v >> 24 & 255) / 255.f, (v >> 16 & 255) / 255.f, (v >> 8 & 255) / 255.f, (v & 255) / 255.f); }

// One surface from partmesh triangles (mm unless scale says otherwise) in metres, faces turned round for Godot.
void addSurface(godot::Ref<godot::ArrayMesh>& m, const partmesh::Tris& t, double scale = MM);
// Run f on a thread with a 64 MB stack (carving recurses deeply; Windows' main thread has 1 MB).
void onBigStack(const std::function<void()>& f);

inline godot::Basis rotZ(double a) { return godot::Basis(godot::Vector3(0, 0, 1), (real_t)a); }
inline godot::Basis rotX(double a) { return godot::Basis(godot::Vector3(1, 0, 0), (real_t)a); }
godot::Basis alongX(godot::Vector3 dir);   // a basis turning +x onto dir
godot::Basis frameX(godot::Vector3 dir);   // +x onto dir with the least roll (y kept up where it can be)

// A bolt handle as designed (BodyDef handleShape/handleKnob/handleAt/handleRest/knobSize), in the part's own frame
// (mm, round its middle, y up): the shaft's points from the axis out to the knob, and the knob (app/render.cpp handleGeo)
struct HandleGeo { std::vector<godot::Vector3> pts; double knobR = 0; godot::Vector3 knobDir{0, 0, 1}; double localX = 0; bool ok = false; };
HandleGeo handleGeo(const BodyDef& d);
}  // namespace polygun
