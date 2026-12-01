// Gunsmith3D - shared by the new engine's vertex shaders: the game's matrices are OpenGL's (depth -1..1, pictures
// stored bottom row first); u_clipFix turns the clip position into this backend's (depth 0..1 on Vulkan and
// Direct3D, and the picture flipped so render targets are laid out as OpenGL lays them out). See rlgl_bgfx.cpp.
uniform vec4 u_clipFix;   // y sign, z scale, z offset (times w)
vec4 clipFix(vec4 p) { return vec4(p.x, p.y * u_clipFix.x, p.z * u_clipFix.y + p.w * u_clipFix.z, p.w); }
