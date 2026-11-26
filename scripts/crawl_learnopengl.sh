#!/usr/bin/env bash
set -euo pipefail
pages=(
Getting-started/OpenGL Getting-started/Creating-a-window Getting-started/Hello-Triangle
Getting-started/Shaders Getting-started/Textures Getting-started/Transformations
Getting-started/Coordinate-Systems Getting-started/Camera Getting-started/Review
Lighting/Colors Lighting/Basic-Lighting Lighting/Materials Lighting/Lighting-maps
Lighting/Light-casters Lighting/Multiple-lights Lighting/Review
Model-Loading/Assimp Model-Loading/Mesh Model-Loading/Model
Advanced-OpenGL/Depth-testing Advanced-OpenGL/Stencil-testing Advanced-OpenGL/Blending
Advanced-OpenGL/Face-culling Advanced-OpenGL/Framebuffers Advanced-OpenGL/Cubemaps
Advanced-OpenGL/Advanced-Data Advanced-OpenGL/Advanced-GLSL Advanced-OpenGL/Geometry-Shader
Advanced-OpenGL/Instancing Advanced-OpenGL/Anti-Aliasing
Advanced-Lighting/Advanced-Lighting Advanced-Lighting/Gamma-Correction
Advanced-Lighting/Shadows/Shadow-Mapping Advanced-Lighting/Shadows/Point-Shadows
Advanced-Lighting/Normal-Mapping Advanced-Lighting/Parallax-Mapping
Advanced-Lighting/HDR Advanced-Lighting/Bloom Advanced-Lighting/Deferred-Shading
Advanced-Lighting/SSAO
PBR/Theory PBR/Lighting PBR/IBL/Diffuse-irradiance PBR/IBL/Specular-IBL
In-Practice/Debugging In-Practice/Text-Rendering
)
for p in "${pages[@]}"; do
  out=".cache/learnopengl/$(echo "$p" | tr '/' '_').html"
  [ -s "$out" ] || curl -sL --max-time 60 "https://learnopengl.com/$p" -o "$out"
  echo "$p $(wc -c <"$out")"
done
