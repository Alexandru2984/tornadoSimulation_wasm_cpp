#version 330 core
out vec2 vNDC;
void main() {
    // Fullscreen triangle via gl_VertexID (3 verts cover entire screen)
    vec2 uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vNDC = uv * 2.0 - 1.0;
    gl_Position = vec4(vNDC, 0.9999, 1.0);
}
