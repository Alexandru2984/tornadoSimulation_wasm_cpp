#version 330 core
in float vLife;
in float vSeed;
out vec4 FragColor;

uniform vec3  uColor;
uniform float uDayBright;
uniform float uLightningFlash;

void main() {
    vec2 uv = gl_PointCoord.xy - 0.5;
    float d = length(uv);
    if (d > 0.5) discard;

    // Soft organic billowy puff profile (slightly rotated per particle)
    float ang = vSeed * 6.28318;
    vec2 ruv = mat2(cos(ang), -sin(ang), sin(ang), cos(ang)) * uv;
    float puff = sin(ruv.x * 9.0 + vSeed * 12.0) * cos(ruv.y * 9.0 - vSeed * 7.0) * 0.08;
    float mask = smoothstep(0.5, 0.10, d + puff);

    // Volumetric brooding earth-dust & storm-vapor puff shading
    float topShade = clamp(0.62 - uv.y * 0.72, 0.28, 1.12);
    float lightScale = mix(0.24, 0.95, uDayBright) + uLightningFlash * 0.65;
    vec3 col = uColor * topShade * lightScale;
    col = col / (col + vec3(1.0));
    col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));

    float lifeFade = smoothstep(0.0, 0.30, vLife) * smoothstep(2.6, 1.1, vLife);
    float alpha = mask * clamp(vLife, 0.0, 1.0) * mix(0.22, 0.44, lifeFade);
    FragColor = vec4(col, alpha);
}
