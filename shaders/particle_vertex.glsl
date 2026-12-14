#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in float aLife;

uniform mat4 uProj;
uniform mat4 uView;
uniform mat4 uModel;
uniform float uPointScale;

out float vLife;
out float vSeed;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vec4 clip = uProj * uView * world;
    gl_Position = clip;
    vLife = aLife;
    vSeed = fract(sin(float(gl_VertexID) * 12.9898) * 43758.5453);

    // Perspective-attenuated volumetric dust/cloud puffs
    float ageSize = 0.50 + (1.0 - clamp(aLife * 0.5, 0.0, 1.0)) * 0.80;
    float dist = max(clip.w, 1.2);
    gl_PointSize = clamp(uPointScale * ageSize * 125.0 / dist, 2.0, 44.0);
}
