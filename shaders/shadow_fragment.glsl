#version 330 core
in vec2 vUV;
uniform int uUseCutout;
uniform sampler2D uCutoutTex;

void main() {
    if (uUseCutout == 1) {
        if (texture(uCutoutTex, vUV).a < 0.38) discard;
    }
}
