#version 330 core
in float vAlpha;
out vec4 FragColor;

uniform float uDayBright;
uniform float uLightningFlash;

void main() {
    vec3 col = mix(vec3(0.45, 0.52, 0.64), vec3(0.78, 0.84, 0.90), uDayBright)
             + vec3(0.35, 0.42, 0.55) * uLightningFlash;
    FragColor = vec4(col, vAlpha * (0.28 + 0.16 * uDayBright + 0.25 * uLightningFlash));
}
