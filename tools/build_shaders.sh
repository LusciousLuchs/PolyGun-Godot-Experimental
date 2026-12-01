#!/usr/bin/env bash
# Gunsmith3D - compile the new engine's shaders (src/gfx2/shaders/*.sc) for each backend into C arrays the game embeds
# (src/gfx2/shaders/gen/*.h). Run on a Linux machine with bgfx's shaderc (built from bgfx.cmake with tools on):
#   tools/build_shaders.sh /path/to/shaderc /path/to/bgfx
# Backends: Vulkan (SPIR-V), OpenGL (GLSL 3.30) and Direct3D 12 (DXIL, s_6_0). Direct3D 11's bytecode needs Microsoft's
# compiler (Windows only): not built.
set -euo pipefail
SHADERC=${1:?shaderc}; BGFX=${2:?bgfx source}
cd "$(dirname "$0")/../src/gfx2/shaders"
mkdir -p gen
for sc in vs_*.sc fs_*.sc; do
  name=${sc%.sc}; type=vertex; [[ $name == fs_* ]] && type=fragment
  for be in "spirv:vk:linux" "330:gl:linux" "s_6_0:dx:windows"; do
    prof=${be%%:*}; rest=${be#*:}; tag=${rest%%:*}; plat=${rest##*:}
    "$SHADERC" -f "$sc" -o "gen/${name}_${tag}.h" --type $type --platform $plat -p $prof \
      -i "$BGFX/src" -i . --varyingdef varying.def.sc --bin2c "${name}_${tag}"
  done
done
echo "shaders built: $(ls gen | wc -l) files"
