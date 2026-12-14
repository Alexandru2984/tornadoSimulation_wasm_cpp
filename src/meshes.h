#pragma once
// =====================================================================
// Procedural high-detail 3D meshes (architectural buildings, trees,
// vehicles, props, livestock, birds, multi-shape debris)
//
// Vertex layout matches vertex.glsl:
//   location 0: vec3 pos
//   location 1: vec3 normal
//   location 2: vec3 color (albedo + material color tags)
//   location 3: vec2 uv
// =====================================================================

#include <glm/glm.hpp>
#include <vector>
#include <cmath>
#include <cstddef>

struct RichVertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec3 col;
    glm::vec2 uv;
};

struct MeshBuilder {
    std::vector<RichVertex> verts;
    std::vector<unsigned int> idx;

    void addTri(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                const glm::vec3& col, bool doubleSided = false) {
        glm::vec3 n = glm::cross(b - a, c - a);
        float len = glm::length(n);
        n = (len > 1e-6f) ? (n / len) : glm::vec3(0.0f, 1.0f, 0.0f);
        unsigned int base = (unsigned int)verts.size();
        verts.push_back({a, n, col, {0.0f, 0.0f}});
        verts.push_back({b, n, col, {1.0f, 0.0f}});
        verts.push_back({c, n, col, {0.5f, 1.0f}});
        idx.insert(idx.end(), {base, base + 1, base + 2});
        if (doubleSided) {
            unsigned int b2 = (unsigned int)verts.size();
            verts.push_back({a, -n, col, {0.0f, 0.0f}});
            verts.push_back({c, -n, col, {0.5f, 1.0f}});
            verts.push_back({b, -n, col, {1.0f, 0.0f}});
            idx.insert(idx.end(), {b2, b2 + 1, b2 + 2});
        }
    }

    void addQuad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                 const glm::vec3& n, const glm::vec3& col,
                 glm::vec2 uvScale = glm::vec2(1.0f)) {
        unsigned int base = (unsigned int)verts.size();
        verts.push_back({a, n, col, {0.0f, 0.0f}});
        verts.push_back({b, n, col, {uvScale.x, 0.0f}});
        verts.push_back({c, n, col, {uvScale.x, uvScale.y}});
        verts.push_back({d, n, col, {0.0f, uvScale.y}});
        idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }

    void addQuadAuto(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                     const glm::vec3& col, glm::vec2 uvScale = glm::vec2(1.0f)) {
        glm::vec3 n = glm::cross(b - a, c - a);
        float len = glm::length(n);
        n = (len > 1e-6f) ? (n / len) : glm::vec3(0.0f, 1.0f, 0.0f);
        addQuad(a, b, c, d, n, col, uvScale);
    }

    // Axis-aligned box defined by center and half-extents
    void addBox(const glm::vec3& c, const glm::vec3& h, const glm::vec3& col) {
        glm::vec3 v[8] = {
            {c.x - h.x, c.y - h.y, c.z - h.z}, {c.x + h.x, c.y - h.y, c.z - h.z},
            {c.x + h.x, c.y - h.y, c.z + h.z}, {c.x - h.x, c.y - h.y, c.z + h.z},
            {c.x - h.x, c.y + h.y, c.z - h.z}, {c.x + h.x, c.y + h.y, c.z - h.z},
            {c.x + h.x, c.y + h.y, c.z + h.z}, {c.x - h.x, c.y + h.y, c.z + h.z}
        };
        glm::vec2 uvXY(h.x * 2.0f, h.y * 2.0f);
        glm::vec2 uvZY(h.z * 2.0f, h.y * 2.0f);
        glm::vec2 uvXZ(h.x * 2.0f, h.z * 2.0f);
        addQuad(v[3], v[2], v[1], v[0], { 0, -1,  0}, col * 0.85f, uvXZ);
        addQuad(v[4], v[5], v[6], v[7], { 0,  1,  0}, col * 1.02f, uvXZ);
        addQuad(v[0], v[1], v[5], v[4], { 0,  0, -1}, col, uvXY);
        addQuad(v[1], v[2], v[6], v[5], { 1,  0,  0}, col * 0.96f, uvZY);
        addQuad(v[2], v[3], v[7], v[6], { 0,  0,  1}, col, uvXY);
        addQuad(v[3], v[0], v[4], v[7], {-1,  0,  0}, col * 0.96f, uvZY);
    }

    // Box defined by min/max corners
    void addBoxMinMax(const glm::vec3& mn, const glm::vec3& mx, const glm::vec3& col) {
        addBox((mn + mx) * 0.5f, (mx - mn) * 0.5f, col);
    }

    // Box rotated around Z (pitch/slope) or X/Y via basis vectors
    void addOrientedBox(const glm::vec3& center, const glm::vec3& axX,
                        const glm::vec3& axY, const glm::vec3& axZ,
                        const glm::vec3& halfExt, const glm::vec3& col) {
        glm::vec3 ex = axX * halfExt.x;
        glm::vec3 ey = axY * halfExt.y;
        glm::vec3 ez = axZ * halfExt.z;
        glm::vec3 v[8] = {
            center - ex - ey - ez, center + ex - ey - ez,
            center + ex - ey + ez, center - ex - ey + ez,
            center - ex + ey - ez, center + ex + ey - ez,
            center + ex + ey + ez, center - ex + ey + ez
        };
        addQuad(v[3], v[2], v[1], v[0], -axY, col * 0.88f);
        addQuad(v[4], v[5], v[6], v[7],  axY, col * 1.02f);
        addQuad(v[0], v[1], v[5], v[4], -axZ, col);
        addQuad(v[1], v[2], v[6], v[5],  axX, col * 0.96f);
        addQuad(v[2], v[3], v[7], v[6],  axZ, col);
        addQuad(v[3], v[0], v[4], v[7], -axX, col * 0.96f);
    }

    // Vertical tapered cylinder along Y
    void addCylinder(const glm::vec3& baseCenter, float rBot, float rTop, float h,
                     int segs, const glm::vec3& colBot, const glm::vec3& colTop,
                     bool capTop = true, bool capBot = false) {
        float dr = (rBot - rTop) / std::max(h, 0.001f);
        for (int i = 0; i < segs; ++i) {
            float a0 = (float)i / segs * 2.0f * (float)M_PI;
            float a1 = (float)(i + 1) / segs * 2.0f * (float)M_PI;
            float c0 = cosf(a0), s0 = sinf(a0);
            float c1 = cosf(a1), s1 = sinf(a1);
            glm::vec3 p00 = baseCenter + glm::vec3(c0 * rBot, 0.0f, s0 * rBot);
            glm::vec3 p10 = baseCenter + glm::vec3(c1 * rBot, 0.0f, s1 * rBot);
            glm::vec3 p11 = baseCenter + glm::vec3(c1 * rTop, h,    s1 * rTop);
            glm::vec3 p01 = baseCenter + glm::vec3(c0 * rTop, h,    s0 * rTop);
            glm::vec3 n0 = glm::normalize(glm::vec3(c0, dr, s0));
            glm::vec3 n1 = glm::normalize(glm::vec3(c1, dr, s1));
            unsigned int base = (unsigned int)verts.size();
            verts.push_back({p00, n0, colBot, {(float)i / segs, 0.0f}});
            verts.push_back({p10, n1, colBot, {(float)(i + 1) / segs, 0.0f}});
            verts.push_back({p11, n1, colTop, {(float)(i + 1) / segs, h}});
            verts.push_back({p01, n0, colTop, {(float)i / segs, h}});
            idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});

            if (capTop && rTop > 1e-4f) {
                unsigned int cb = (unsigned int)verts.size();
                glm::vec3 tc = baseCenter + glm::vec3(0.0f, h, 0.0f);
                verts.push_back({tc, {0, 1, 0}, colTop, {0.5f, 0.5f}});
                verts.push_back({p01, {0, 1, 0}, colTop, {0.0f, 0.0f}});
                verts.push_back({p11, {0, 1, 0}, colTop, {1.0f, 0.0f}});
                idx.insert(idx.end(), {cb, cb + 2, cb + 1});
            }
            if (capBot && rBot > 1e-4f) {
                unsigned int cb = (unsigned int)verts.size();
                verts.push_back({baseCenter, {0, -1, 0}, colBot, {0.5f, 0.5f}});
                verts.push_back({p10, {0, -1, 0}, colBot, {1.0f, 0.0f}});
                verts.push_back({p00, {0, -1, 0}, colBot, {0.0f, 0.0f}});
                idx.insert(idx.end(), {cb, cb + 2, cb + 1});
            }
        }
    }

    // Horizontal cylinder along Z (for vehicle wheels!)
    void addWheelZ(const glm::vec3& center, float radius, float halfWidth, int segs,
                   const glm::vec3& tireCol, const glm::vec3& rimCol) {
        for (int i = 0; i < segs; ++i) {
            float a0 = (float)i / segs * 2.0f * (float)M_PI;
            float a1 = (float)(i + 1) / segs * 2.0f * (float)M_PI;
            float c0 = cosf(a0), s0 = sinf(a0);
            float c1 = cosf(a1), s1 = sinf(a1);
            glm::vec3 p00 = center + glm::vec3(c0 * radius, s0 * radius, -halfWidth);
            glm::vec3 p10 = center + glm::vec3(c1 * radius, s1 * radius, -halfWidth);
            glm::vec3 p11 = center + glm::vec3(c1 * radius, s1 * radius,  halfWidth);
            glm::vec3 p01 = center + glm::vec3(c0 * radius, s0 * radius,  halfWidth);
            glm::vec3 n0(c0, s0, 0.0f), n1(c1, s1, 0.0f);
            unsigned int b = (unsigned int)verts.size();
            verts.push_back({p00, n0, tireCol, {0, 0}});
            verts.push_back({p10, n1, tireCol, {1, 0}});
            verts.push_back({p11, n1, tireCol, {1, 1}});
            verts.push_back({p01, n0, tireCol, {0, 1}});
            idx.insert(idx.end(), {b, b + 1, b + 2, b, b + 2, b + 3});

            // Outer & inner caps with inner metallic hubcap disc
            for (int side = -1; side <= 1; side += 2) {
                float zs = (float)side * halfWidth;
                glm::vec3 capN(0.0f, 0.0f, (float)side);
                float rRim = radius * 0.56f;
                glm::vec3 hC = center + glm::vec3(0.0f, 0.0f, zs + side * 0.008f);
                glm::vec3 r0 = center + glm::vec3(c0 * rRim, s0 * rRim, zs + side * 0.008f);
                glm::vec3 r1 = center + glm::vec3(c1 * rRim, s1 * rRim, zs + side * 0.008f);
                glm::vec3 t0 = center + glm::vec3(c0 * radius, s0 * radius, zs);
                glm::vec3 t1 = center + glm::vec3(c1 * radius, s1 * radius, zs);
                unsigned int cb = (unsigned int)verts.size();
                if (side > 0) {
                    verts.push_back({hC, capN, rimCol, {0.5f, 0.5f}});
                    verts.push_back({r0, capN, rimCol, {0, 0}});
                    verts.push_back({r1, capN, rimCol, {1, 0}});
                    idx.insert(idx.end(), {cb, cb + 1, cb + 2});
                    addQuad(r0, t0, t1, r1, capN, tireCol);
                } else {
                    verts.push_back({hC, capN, rimCol, {0.5f, 0.5f}});
                    verts.push_back({r1, capN, rimCol, {1, 0}});
                    verts.push_back({r0, capN, rimCol, {0, 0}});
                    idx.insert(idx.end(), {cb, cb + 1, cb + 2});
                    addQuad(r1, t1, t0, r0, capN, tireCol);
                }
            }
        }
    }

    // Hemisphere dome (for silos & water towers)
    void addDome(const glm::vec3& baseCenter, float radius, float height,
                 int segs, int rings, const glm::vec3& col) {
        for (int r = 0; r < rings; ++r) {
            float t0 = (float)r / rings * (float)(M_PI * 0.5);
            float t1 = (float)(r + 1) / rings * (float)(M_PI * 0.5);
            float y0 = sinf(t0) * height, y1 = sinf(t1) * height;
            float r0 = cosf(t0) * radius, r1 = cosf(t1) * radius;
            for (int i = 0; i < segs; ++i) {
                float a0 = (float)i / segs * 2.0f * (float)M_PI;
                float a1 = (float)(i + 1) / segs * 2.0f * (float)M_PI;
                glm::vec3 p00 = baseCenter + glm::vec3(cosf(a0) * r0, y0, sinf(a0) * r0);
                glm::vec3 p10 = baseCenter + glm::vec3(cosf(a1) * r0, y0, sinf(a1) * r0);
                glm::vec3 p11 = baseCenter + glm::vec3(cosf(a1) * r1, y1, sinf(a1) * r1);
                glm::vec3 p01 = baseCenter + glm::vec3(cosf(a0) * r1, y1, sinf(a0) * r1);
                glm::vec3 n00 = glm::normalize(glm::vec3(cosf(a0) * cosf(t0), sinf(t0), sinf(a0) * cosf(t0)));
                glm::vec3 n10 = glm::normalize(glm::vec3(cosf(a1) * cosf(t0), sinf(t0), sinf(a1) * cosf(t0)));
                glm::vec3 n11 = glm::normalize(glm::vec3(cosf(a1) * cosf(t1), sinf(t1), sinf(a1) * cosf(t1)));
                glm::vec3 n01 = glm::normalize(glm::vec3(cosf(a0) * cosf(t1), sinf(t1), sinf(a0) * cosf(t1)));
                unsigned int b = (unsigned int)verts.size();
                verts.push_back({p00, n00, col, {0, 0}});
                verts.push_back({p10, n10, col, {1, 0}});
                verts.push_back({p11, n11, col, {1, 1}});
                verts.push_back({p01, n01, col, {0, 1}});
                idx.insert(idx.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
            }
        }
    }

    // Organic low-poly sphere lobe (for oak canopies & fluffy sheep wool)
    void addSphereLobe(const glm::vec3& center, const glm::vec3& radii,
                       int segs, int rings, const glm::vec3& colBot, const glm::vec3& colTop) {
        for (int r = 0; r < rings; ++r) {
            float p0 = -(float)M_PI * 0.5f + (float)r / rings * (float)M_PI;
            float p1 = -(float)M_PI * 0.5f + (float)(r + 1) / rings * (float)M_PI;
            float cp0 = cosf(p0), sp0 = sinf(p0);
            float cp1 = cosf(p1), sp1 = sinf(p1);
            glm::vec3 cBot = glm::mix(colBot, colTop, (sp0 + 1.0f) * 0.5f);
            glm::vec3 cTop = glm::mix(colBot, colTop, (sp1 + 1.0f) * 0.5f);
            for (int i = 0; i < segs; ++i) {
                float a0 = (float)i / segs * 2.0f * (float)M_PI;
                float a1 = (float)(i + 1) / segs * 2.0f * (float)M_PI;
                auto pt = [&](float a, float cp, float sp) {
                    return center + glm::vec3(cosf(a) * cp * radii.x, sp * radii.y, sinf(a) * cp * radii.z);
                };
                auto nm = [&](float a, float cp, float sp) {
                    return glm::normalize(glm::vec3(cosf(a) * cp / radii.x, sp / radii.y, sinf(a) * cp / radii.z));
                };
                unsigned int b = (unsigned int)verts.size();
                verts.push_back({pt(a0, cp0, sp0), nm(a0, cp0, sp0), cBot, {0, 0}});
                verts.push_back({pt(a1, cp0, sp0), nm(a1, cp0, sp0), cBot, {1, 0}});
                verts.push_back({pt(a1, cp1, sp1), nm(a1, cp1, sp1), cTop, {1, 1}});
                verts.push_back({pt(a0, cp1, sp1), nm(a0, cp1, sp1), cTop, {0, 1}});
                idx.insert(idx.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
            }
        }
    }

    // Strut connecting point A to point B with square cross-section `thick`
    void addStrut(const glm::vec3& a, const glm::vec3& b, float halfThick, const glm::vec3& col) {
        glm::vec3 dir = b - a;
        float len = glm::length(dir);
        if (len < 1e-4f) return;
        glm::vec3 axY = dir / len;
        glm::vec3 ref = (fabsf(axY.y) < 0.9f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        glm::vec3 axX = glm::normalize(glm::cross(ref, axY));
        glm::vec3 axZ = glm::cross(axY, axX);
        addOrientedBox((a + b) * 0.5f, axX, axY, axZ, glm::vec3(halfThick, len * 0.5f, halfThick), col);
    }

    // Framed glass window protruding slightly from a wall (axis: 0=+/-Z wall, 1=+/-X wall)
    void addWindow(const glm::vec3& center, float w, float h, int faceAxis, float sign,
                   const glm::vec3& frameCol) {
        // Glass color tagged to trigger reflective glass + warm night interior glow in fragment.glsl
        const glm::vec3 glassCol(0.20f, 0.32f, 0.46f);
        float dFrame = 0.028f;
        float dGlass = 0.036f;
        float sillH  = 0.035f;
        if (faceAxis == 0) {
            // Front/back wall along Z
            glm::vec3 fOff(0.0f, 0.0f, sign * dFrame * 0.5f);
            addBox(center + fOff, glm::vec3(w * 0.5f + 0.03f, h * 0.5f + 0.03f, dFrame * 0.5f), frameCol);
            addBox(center + glm::vec3(0.0f, -h * 0.5f - 0.025f, sign * 0.04f),
                   glm::vec3(w * 0.5f + 0.055f, sillH * 0.5f, 0.045f), frameCol * 1.08f);
            addBox(center + glm::vec3(0.0f, 0.0f, sign * dGlass * 0.5f),
                   glm::vec3(w * 0.5f - 0.015f, h * 0.5f - 0.015f, 0.015f), glassCol);
            // Cross mullion bars
            addBox(center + glm::vec3(0.0f, 0.0f, sign * (dGlass * 0.5f + 0.01f)),
                   glm::vec3(0.014f, h * 0.5f, 0.012f), frameCol);
            addBox(center + glm::vec3(0.0f, 0.0f, sign * (dGlass * 0.5f + 0.01f)),
                   glm::vec3(w * 0.5f, 0.014f, 0.012f), frameCol);
        } else {
            // Left/right wall along X
            glm::vec3 fOff(sign * dFrame * 0.5f, 0.0f, 0.0f);
            addBox(center + fOff, glm::vec3(dFrame * 0.5f, h * 0.5f + 0.03f, w * 0.5f + 0.03f), frameCol);
            addBox(center + glm::vec3(sign * 0.04f, -h * 0.5f - 0.025f, 0.0f),
                   glm::vec3(0.045f, sillH * 0.5f, w * 0.5f + 0.055f), frameCol * 1.08f);
            addBox(center + glm::vec3(sign * dGlass * 0.5f, 0.0f, 0.0f),
                   glm::vec3(0.015f, h * 0.5f - 0.015f, w * 0.5f - 0.015f), glassCol);
            addBox(center + glm::vec3(sign * (dGlass * 0.5f + 0.01f), 0.0f, 0.0f),
                   glm::vec3(0.012f, h * 0.5f, 0.014f), frameCol);
            addBox(center + glm::vec3(sign * (dGlass * 0.5f + 0.01f), 0.0f, 0.0f),
                   glm::vec3(0.012f, 0.014f, w * 0.5f), frameCol);
        }
    }

    // Pitched overhanging gable roof (ridge runs along X from -rx..rx, eaves along Z from -rz..rz)
    void addGableRoof(float baseY, float ridgeH, float halfX, float halfZ, float overhang,
                      const glm::vec3& wallCol, const glm::vec3& roofCol, const glm::vec3& trimCol) {
        float ox = halfX + overhang;
        float oz = halfZ + overhang;
        float topY = baseY + ridgeH;

        // Gable triangular end walls
        addTri({-halfX, baseY, -halfZ}, {-halfX, baseY,  halfZ}, {-halfX, topY, 0.0f}, wallCol);
        addTri({ halfX, baseY,  halfZ}, { halfX, baseY, -halfZ}, { halfX, topY, 0.0f}, wallCol);

        // Two sloped roof slabs with real thickness
        float slopeLen = sqrtf(oz * oz + ridgeH * ridgeH);
        float thick = 0.055f;
        for (int side = -1; side <= 1; side += 2) {
            glm::vec3 axX(1.0f, 0.0f, 0.0f);
            glm::vec3 downSlope = glm::normalize(glm::vec3(0.0f, -ridgeH, side * oz));
            glm::vec3 roofN = glm::normalize(glm::vec3(0.0f, oz, side * ridgeH));
            glm::vec3 center(0.0f, baseY + ridgeH * 0.5f + roofN.y * (thick * 0.5f),
                             side * oz * 0.5f + roofN.z * (thick * 0.5f));
            addOrientedBox(center, axX, roofN, downSlope,
                           glm::vec3(ox, thick * 0.5f, slopeLen * 0.5f + 0.02f), roofCol);
        }
        // Ridge beam cap
        addBox(glm::vec3(0.0f, topY + 0.05f, 0.0f), glm::vec3(ox + 0.015f, 0.045f, 0.055f), trimCol);
    }

    void upload(SimpleModel& mdl) const {
        glGenVertexArrays(1, &mdl.vao);
        glGenBuffers(1, &mdl.vbo);
        glGenBuffers(1, &mdl.ebo);
        glBindVertexArray(mdl.vao);
        glBindBuffer(GL_ARRAY_BUFFER, mdl.vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(RichVertex)),
                     verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mdl.ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(unsigned int)),
                     idx.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(RichVertex), (void*)offsetof(RichVertex, pos));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(RichVertex), (void*)offsetof(RichVertex, normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(RichVertex), (void*)offsetof(RichVertex, col));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(RichVertex), (void*)offsetof(RichVertex, uv));
        glBindVertexArray(0);
        mdl.indexCount = (GLsizei)idx.size();
    }
};

// ═════════════════════════════════════════════════════════════════════
// BUILDINGS (5 distinct architectural archetypes)
// ═════════════════════════════════════════════════════════════════════

// Variant 0: Gabled Rural Farmhouse with front porch, brick chimney & glowing windows
static void buildFarmhouseMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 stoneCol(0.32f, 0.31f, 0.30f);
    const glm::vec3 wallCol(0.84f, 0.80f, 0.72f);
    const glm::vec3 roofCol(0.24f, 0.16f, 0.13f);
    const glm::vec3 trimCol(0.92f, 0.90f, 0.85f);
    const glm::vec3 woodCol(0.36f, 0.24f, 0.15f);
    const glm::vec3 brickCol(0.52f, 0.22f, 0.16f);

    // Stone foundation
    mb.addBoxMinMax({-0.88f, 0.0f, -0.66f}, {0.88f, 0.18f, 0.66f}, stoneCol);
    // Main walls
    mb.addBoxMinMax({-0.85f, 0.18f, -0.62f}, {0.85f, 1.12f, 0.62f}, wallCol);
    // Corner trim boards
    for (int sx : {-1, 1}) for (int sz : {-1, 1}) {
        mb.addBox({sx * 0.855f, 0.65f, sz * 0.625f}, {0.032f, 0.47f, 0.032f}, trimCol);
    }

    // Overhanging pitched gable roof
    mb.addGableRoof(1.12f, 0.68f, 0.85f, 0.62f, 0.14f, wallCol, roofCol, roofCol * 0.82f);

    // Brick chimney rising out of back roof slope
    mb.addBoxMinMax({0.36f, 1.10f, -0.44f}, {0.60f, 1.98f, -0.20f}, brickCol);
    mb.addBoxMinMax({0.33f, 1.98f, -0.47f}, {0.63f, 2.04f, -0.17f}, stoneCol);

    // Front porch deck (+Z side), steps, posts & lean-to porch roof
    mb.addBoxMinMax({-0.62f, 0.0f, 0.62f}, {0.62f, 0.16f, 1.00f}, woodCol);
    mb.addBoxMinMax({-0.26f, 0.0f, 1.00f}, {0.26f, 0.08f, 1.12f}, stoneCol);
    for (float px : {-0.54f, -0.22f, 0.22f, 0.54f}) {
        mb.addBoxMinMax({px - 0.03f, 0.16f, 0.92f}, {px + 0.03f, 0.96f, 0.98f}, trimCol);
    }
    mb.addOrientedBox({0.0f, 1.03f, 0.82f}, {1, 0, 0},
                      glm::normalize(glm::vec3(0, 1.0f, 0.26f)),
                      glm::normalize(glm::vec3(0, -0.26f, 1.0f)),
                      {0.68f, 0.03f, 0.26f}, roofCol);

    // Front paneled door + frame
    mb.addBox({0.0f, 0.55f, 0.635f}, {0.17f, 0.36f, 0.025f}, trimCol);
    mb.addBox({0.0f, 0.54f, 0.645f}, {0.14f, 0.34f, 0.022f}, woodCol);

    // Windows on all four facades
    mb.addWindow({-0.52f, 0.66f,  0.62f}, 0.26f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({ 0.52f, 0.66f,  0.62f}, 0.26f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({-0.46f, 0.66f, -0.62f}, 0.28f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({ 0.46f, 0.66f, -0.62f}, 0.28f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({ 0.85f, 0.66f,  0.0f},  0.30f, 0.34f, 1,  1.0f, trimCol);
    mb.addWindow({-0.85f, 0.66f,  0.0f},  0.30f, 0.34f, 1, -1.0f, trimCol);
    // Attic gable window
    mb.addWindow({ 0.85f, 1.38f,  0.0f},  0.20f, 0.22f, 1,  1.0f, trimCol);

    mb.upload(mdl);
}

// Variant 1: Iconic Red Timber Barn with Gambrel double-slope roof & ventilator cupola
static void buildBarnMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 baseCol(0.30f, 0.30f, 0.30f);
    const glm::vec3 barnRed(0.56f, 0.14f, 0.11f);
    const glm::vec3 trimCol(0.92f, 0.90f, 0.86f);
    const glm::vec3 roofCol(0.20f, 0.21f, 0.23f);

    float hx = 0.96f, hz = 0.72f, wallH = 1.05f;
    // Foundation & main barn walls
    mb.addBoxMinMax({-hx - 0.03f, 0.0f, -hz - 0.03f}, {hx + 0.03f, 0.14f, hz + 0.03f}, baseCol);
    mb.addBoxMinMax({-hx, 0.14f, -hz}, {hx, wallH, hz}, barnRed);

    // Gambrel roof profile (ridge runs along X)
    float midY = 1.60f, midZ = 0.44f, topY = 1.92f;
    float ox = hx + 0.10f;
    // Gable ends
    for (int sx : {-1, 1}) {
        float x = sx * hx;
        glm::vec3 a(x, wallH, -hz), b(x, wallH, hz), c(x, midY, midZ), d(x, midY, -midZ), e(x, topY, 0.0f);
        if (sx > 0) {
            mb.addQuadAuto(b, a, d, c, barnRed);
            mb.addTri(c, d, e, barnRed);
        } else {
            mb.addQuadAuto(a, b, c, d, barnRed);
            mb.addTri(d, c, e, barnRed);
        }
    }
    // 4 gambrel roof planes (steep lower slopes + gentler upper slopes)
    auto addSlope = [&](float y0, float z0, float y1, float z1, float sign) {
        glm::vec3 p0(0.0f, y0, sign * z0), p1(0.0f, y1, sign * z1);
        glm::vec3 delta = p1 - p0;
        float len = glm::length(delta);
        glm::vec3 along = delta / len;
        glm::vec3 axX(1.0f, 0.0f, 0.0f);
        glm::vec3 norm = glm::normalize(glm::vec3(0.0f, fabsf(delta.z), sign * fabsf(delta.y)));
        if (sign * (z0 - z1) < 0.0f) norm = glm::normalize(glm::vec3(0.0f, fabsf(delta.z), -sign * fabsf(delta.y)));
        glm::vec3 mid = (p0 + p1) * 0.5f + norm * 0.03f;
        mb.addOrientedBox(mid, axX, norm, along, {ox, 0.03f, len * 0.5f + 0.05f}, roofCol);
    };
    for (float s : {-1.0f, 1.0f}) {
        addSlope(wallH - 0.04f, hz + 0.08f, midY, midZ, s);
        addSlope(midY, midZ, topY, 0.0f, s);
    }

    // Roof ventilator cupola
    mb.addBoxMinMax({-0.18f, topY - 0.04f, -0.18f}, {0.18f, topY + 0.28f, 0.18f}, trimCol);
    mb.addGableRoof(topY + 0.28f, 0.16f, 0.19f, 0.19f, 0.05f, trimCol, roofCol, roofCol);

    // White corner trim & large X-braced barn doors on +X and -X gable fronts
    for (int sx : {-1, 1}) for (int sz : {-1, 1}) {
        mb.addBox({sx * (hx + 0.01f), 0.60f, sz * (hz + 0.01f)}, {0.03f, 0.46f, 0.03f}, trimCol);
    }
    for (float sx : {-1.0f, 1.0f}) {
        float x = sx * (hx + 0.02f);
        // Double barn door perimeter + vertical split
        mb.addBox({x, 0.52f, 0.0f}, {0.025f, 0.38f, 0.40f}, barnRed * 0.82f);
        mb.addBox({x + sx * 0.015f, 0.90f, 0.0f}, {0.02f, 0.03f, 0.43f}, trimCol);
        mb.addBox({x + sx * 0.015f, 0.15f, 0.0f}, {0.02f, 0.03f, 0.43f}, trimCol);
        mb.addBox({x + sx * 0.015f, 0.52f, -0.40f}, {0.02f, 0.39f, 0.028f}, trimCol);
        mb.addBox({x + sx * 0.015f, 0.52f,  0.40f}, {0.02f, 0.39f, 0.028f}, trimCol);
        mb.addBox({x + sx * 0.015f, 0.52f,  0.0f},  {0.02f, 0.39f, 0.022f}, trimCol);
        // X-brace struts across each door leaf
        mb.addStrut({x + sx * 0.022f, 0.18f, -0.37f}, {x + sx * 0.022f, 0.87f, -0.02f}, 0.02f, trimCol);
        mb.addStrut({x + sx * 0.022f, 0.87f, -0.37f}, {x + sx * 0.022f, 0.18f, -0.02f}, 0.02f, trimCol);
        mb.addStrut({x + sx * 0.022f, 0.18f,  0.02f}, {x + sx * 0.022f, 0.87f,  0.37f}, 0.02f, trimCol);
        mb.addStrut({x + sx * 0.022f, 0.87f,  0.02f}, {x + sx * 0.022f, 0.18f,  0.37f}, 0.02f, trimCol);
        // Hayloft window above doors
        mb.addWindow({sx * hx, 1.38f, 0.0f}, 0.30f, 0.32f, 1, sx, trimCol);
    }
    // Side stable windows
    for (float sz : {-1.0f, 1.0f}) {
        for (float wx : {-0.52f, 0.0f, 0.52f}) {
            mb.addWindow({wx, 0.62f, sz * hz}, 0.24f, 0.26f, 0, sz, trimCol);
        }
    }

    mb.upload(mdl);
}

// Variant 2: Two-Story Suburban / Town House with attached garage
static void buildTownhouseMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 stoneCol(0.30f, 0.31f, 0.32f);
    const glm::vec3 wallCol(0.76f, 0.78f, 0.80f);
    const glm::vec3 roofCol(0.18f, 0.20f, 0.24f);
    const glm::vec3 trimCol(0.92f, 0.92f, 0.90f);
    const glm::vec3 doorCol(0.22f, 0.28f, 0.34f);

    // Main 2-story block (left side X: -0.92..0.28)
    mb.addBoxMinMax({-0.94f, 0.0f, -0.64f}, {0.30f, 0.16f, 0.64f}, stoneCol);
    mb.addBoxMinMax({-0.92f, 0.16f, -0.60f}, {0.28f, 1.72f, 0.60f}, wallCol);
    mb.addGableRoof(1.72f, 0.62f, 0.60f, 0.60f, 0.12f, wallCol, roofCol, trimCol); // centered at X=0? shift verts
    // Actually center the 2-story main block cleanly at X = -0.30 and garage on +X!
    // Rebuild cleanly with centered coordinates so roof aligns properly:
    mb.verts.clear();
    mb.idx.clear();

    // Main 2-story house centered around X = 0 (width 1.24, depth 1.20)
    mb.addBoxMinMax({-0.65f, 0.0f, -0.62f}, {0.65f, 0.16f, 0.62f}, stoneCol);
    mb.addBoxMinMax({-0.62f, 0.16f, -0.58f}, {0.62f, 1.74f, 0.58f}, wallCol);
    mb.addGableRoof(1.74f, 0.58f, 0.62f, 0.58f, 0.12f, wallCol, roofCol, roofCol * 0.85f);

    // Attached 1-story side garage wing on +X (0.62..1.32)
    mb.addBoxMinMax({0.60f, 0.0f, -0.48f}, {1.34f, 0.12f, 0.50f}, stoneCol);
    mb.addBoxMinMax({0.62f, 0.12f, -0.46f}, {1.32f, 0.92f, 0.48f}, wallCol * 0.96f);
    // Garage sloped roof
    mb.addOrientedBox({0.98f, 1.02f, 0.01f}, {1, 0, 0},
                      glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f)),
                      {0, 0, 1}, {0.42f, 0.06f, 0.56f}, roofCol);
    // Paneled garage door on +Z
    mb.addBox({0.97f, 0.46f, 0.49f}, {0.26f, 0.34f, 0.02f}, trimCol * 0.92f);
    for (float gy : {0.26f, 0.42f, 0.58f, 0.72f}) {
        mb.addBox({0.97f, gy, 0.505f}, {0.25f, 0.012f, 0.01f}, stoneCol * 0.9f);
    }

    // Chimney
    mb.addBoxMinMax({-0.46f, 1.70f, -0.38f}, {-0.26f, 2.48f, -0.18f}, glm::vec3(0.42f, 0.24f, 0.18f));

    // Front door & stoop
    mb.addBoxMinMax({-0.22f, 0.0f, 0.58f}, {0.22f, 0.14f, 0.84f}, stoneCol);
    mb.addBox({0.0f, 0.50f, 0.595f}, {0.15f, 0.34f, 0.025f}, doorCol);
    mb.addBox({0.0f, 0.92f, 0.70f}, {0.26f, 0.035f, 0.15f}, roofCol);

    // Ground & 2nd floor windows
    mb.addWindow({-0.38f, 0.58f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({ 0.38f, 0.58f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({-0.36f, 1.32f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({ 0.00f, 1.32f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({ 0.36f, 1.32f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);

    mb.addWindow({-0.34f, 0.58f, -0.58f}, 0.26f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({ 0.34f, 0.58f, -0.58f}, 0.26f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({-0.34f, 1.32f, -0.58f}, 0.26f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({ 0.34f, 1.32f, -0.58f}, 0.26f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({-0.62f, 1.32f,  0.0f},  0.26f, 0.34f, 1, -1.0f, trimCol);

    mb.upload(mdl);
}

// Variant 3: Towering Ribbed Galvanized Grain Silo (Landmark / Farm Complex)
static void buildSiloMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 concrete(0.38f, 0.38f, 0.37f);
    const glm::vec3 steel(0.68f, 0.71f, 0.74f);
    const glm::vec3 steelDark(0.46f, 0.49f, 0.52f);
    const glm::vec3 roofSilver(0.76f, 0.79f, 0.82f);

    // Concrete foundation pad
    mb.addCylinder({0, 0, 0}, 0.80f, 0.78f, 0.20f, 12, concrete, concrete, true, false);
    // Main tall silo cylinder
    mb.addCylinder({0, 0.20f, 0}, 0.70f, 0.70f, 2.55f, 12, steel * 0.92f, steel, false, false);
    // Horizontal galvanized reinforcement hoop bands
    for (float y = 0.65f; y <= 2.50f; y += 0.60f) {
        mb.addCylinder({0, y, 0}, 0.725f, 0.725f, 0.055f, 12, steelDark, steelDark, false, false);
    }
    // Domed roof cap + top vent hatch
    mb.addDome({0, 2.74f, 0}, 0.73f, 0.48f, 12, 4, roofSilver);
    mb.addCylinder({0, 3.18f, 0}, 0.14f, 0.14f, 0.16f, 8, steelDark, roofSilver, true, false);
    // Side vertical chute / ladder cage
    mb.addBoxMinMax({0.66f, 0.20f, -0.14f}, {0.86f, 2.70f, 0.14f}, steelDark);
    // Small attached feed hopper shed at base
    mb.addBoxMinMax({-1.15f, 0.0f, -0.34f}, {-0.58f, 0.76f, 0.34f}, glm::vec3(0.55f, 0.18f, 0.14f));
    mb.addBoxMinMax({-1.18f, 0.76f, -0.38f}, {-0.56f, 0.84f, 0.38f}, steelDark);

    mb.upload(mdl);
}

// Variant 4: Municipal Water Tower (Landmark / Town)
static void buildWaterTowerMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 steel(0.32f, 0.36f, 0.40f);
    const glm::vec3 tankCol(0.76f, 0.80f, 0.82f);
    const glm::vec3 bandCol(0.24f, 0.40f, 0.56f);

    // 4 splayed steel legs + concrete footings
    const float botR = 0.76f, topR = 0.52f, legH = 1.95f;
    glm::vec3 botP[4], topP[4], midP[4];
    for (int i = 0; i < 4; ++i) {
        float a = (float)i * (float)M_PI * 0.5f + (float)M_PI * 0.25f;
        botP[i] = glm::vec3(cosf(a) * botR, 0.0f, sinf(a) * botR);
        topP[i] = glm::vec3(cosf(a) * topR, legH, sinf(a) * topR);
        midP[i] = glm::mix(botP[i], topP[i], 0.5f);
        mb.addBox(botP[i] + glm::vec3(0, 0.08f, 0), {0.11f, 0.08f, 0.11f}, glm::vec3(0.42f));
        mb.addStrut(botP[i], topP[i], 0.045f, steel);
    }
    // Horizontal rings & X-braces between legs
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        mb.addStrut(midP[i], midP[j], 0.025f, steel);
        mb.addStrut(botP[i], midP[j], 0.020f, steel * 0.9f);
        mb.addStrut(botP[j], midP[i], 0.020f, steel * 0.9f);
        mb.addStrut(midP[i], topP[j], 0.020f, steel * 0.9f);
        mb.addStrut(midP[j], topP[i], 0.020f, steel * 0.9f);
    }
    // Central vertical riser pipe
    mb.addCylinder({0, 0, 0}, 0.15f, 0.14f, legH + 0.1f, 8, steel * 1.15f, steel * 1.15f, false, false);
    // Catwalk platform ring
    mb.addCylinder({0, legH - 0.04f, 0}, 0.86f, 0.86f, 0.06f, 12, steel, steel, true, true);
    // Cylindrical riveted water tank + accent town stripe
    mb.addCylinder({0, legH, 0}, 0.72f, 0.72f, 0.92f, 12, tankCol * 0.92f, tankCol, false, true);
    mb.addCylinder({0, legH + 0.34f, 0}, 0.73f, 0.73f, 0.22f, 12, bandCol, bandCol, false, false);
    // Conical roof + lightning rod finial
    mb.addCylinder({0, legH + 0.92f, 0}, 0.79f, 0.04f, 0.44f, 12, steel * 1.25f, tankCol, true, true);
    mb.addCylinder({0, legH + 1.34f, 0}, 0.02f, 0.01f, 0.28f, 6, steel, steel, true, false);

    mb.upload(mdl);
}

// ═════════════════════════════════════════════════════════════════════
// TREES (2 natural botanical archetypes: Multi-tier Spruce & Broadleaf Oak)
// ═════════════════════════════════════════════════════════════════════

// Tree Variant 0: Realistic Multi-Tier Pine / Spruce
static void buildPineTreeMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 barkBot(0.18f, 0.11f, 0.065f);
    const glm::vec3 barkTop(0.24f, 0.15f, 0.09f);
    // Tapered cylindrical bark trunk
    mb.addCylinder({0, 0, 0}, 0.125f, 0.04f, 1.55f, 8, barkBot, barkTop, false, false);

    // 5 staggered irregular bough tiers (darker sheltered undersides, sunlit rich spruce needles)
    struct Tier { float y; float r; float h; float rot; };
    const Tier tiers[5] = {
        {0.42f, 0.64f, 0.50f, 0.00f},
        {0.72f, 0.54f, 0.48f, 0.38f},
        {1.02f, 0.43f, 0.45f, 0.15f},
        {1.30f, 0.31f, 0.42f, 0.52f},
        {1.56f, 0.19f, 0.36f, 0.25f},
    };
    const int segs = 9;
    for (int t = 0; t < 5; ++t) {
        float yBase = tiers[t].y;
        float rOuter = tiers[t].r;
        float yApex = yBase + tiers[t].h;
        float shade = 0.72f + 0.07f * t;
        glm::vec3 darkGreen(0.055f * shade, 0.155f * shade, 0.055f * shade);
        glm::vec3 tipGreen (0.095f * shade, 0.245f * shade, 0.075f * shade);
        glm::vec3 underCol (0.035f * shade, 0.090f * shade, 0.038f * shade);

        for (int i = 0; i < segs; ++i) {
            float a0 = tiers[t].rot + (float)i / segs * 2.0f * (float)M_PI;
            float a1 = tiers[t].rot + (float)(i + 1) / segs * 2.0f * (float)M_PI;
            float r0 = rOuter * (0.90f + 0.18f * ((i % 2 == 0) ? 1.0f : 0.0f));
            float r1 = rOuter * (0.90f + 0.18f * (((i + 1) % 2 == 0) ? 1.0f : 0.0f));
            float droop0 = (i % 2 == 0) ? -0.05f : 0.02f;
            float droop1 = ((i + 1) % 2 == 0) ? -0.05f : 0.02f;

            glm::vec3 p0(cosf(a0) * r0, yBase + droop0, sinf(a0) * r0);
            glm::vec3 p1(cosf(a1) * r1, yBase + droop1, sinf(a1) * r1);
            glm::vec3 apex(0.0f, yApex, 0.0f);
            glm::vec3 n = glm::normalize(glm::cross(p1 - p0, apex - p0));

            unsigned int b = (unsigned int)mb.verts.size();
            mb.verts.push_back({p0, n, darkGreen, {0.0f, 0.0f}});
            mb.verts.push_back({p1, n, darkGreen, {1.0f, 0.0f}});
            mb.verts.push_back({apex, glm::normalize(n + glm::vec3(0, 0.5f, 0)), tipGreen, {0.5f, 1.0f}});
            mb.idx.insert(mb.idx.end(), {b, b + 1, b + 2});

            // Underside skirt so looking up into pine canopies has solid shadow depth
            glm::vec3 inner(0.0f, yBase + 0.08f, 0.0f);
            unsigned int ub = (unsigned int)mb.verts.size();
            mb.verts.push_back({inner, {0, -1, 0}, underCol, {0.5f, 0.5f}});
            mb.verts.push_back({p1, {0, -1, 0}, underCol, {1.0f, 0.0f}});
            mb.verts.push_back({p0, {0, -1, 0}, underCol, {0.0f, 0.0f}});
            mb.idx.insert(mb.idx.end(), {ub, ub + 1, ub + 2});
        }
    }

    mb.upload(mdl);
}

// Tree Variant 1: Broadleaf Oak / Maple with forked branches & multi-lobe organic crown
static void buildOakTreeMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 barkBot(0.20f, 0.13f, 0.075f);
    const glm::vec3 barkTop(0.25f, 0.17f, 0.10f);

    // Tapered sturdy trunk + 3 structural limb forks
    mb.addCylinder({0, 0, 0}, 0.15f, 0.085f, 0.88f, 8, barkBot, barkTop, false, false);
    mb.addStrut({0.0f, 0.68f, 0.0f}, { 0.34f, 1.12f,  0.16f}, 0.048f, barkTop);
    mb.addStrut({0.0f, 0.72f, 0.0f}, {-0.30f, 1.14f,  0.22f}, 0.045f, barkTop);
    mb.addStrut({0.0f, 0.70f, 0.0f}, {-0.06f, 1.15f, -0.32f}, 0.045f, barkTop);

    // 5 organic clustered canopy lobes with shaded undersides & warm sunlit tops (lean tris)
    const glm::vec3 cDark(0.065f, 0.165f, 0.045f);
    const glm::vec3 cMid (0.115f, 0.255f, 0.065f);
    const glm::vec3 cSun (0.165f, 0.315f, 0.082f);

    mb.addSphereLobe({ 0.00f, 1.48f,  0.00f}, {0.52f, 0.42f, 0.52f}, 7, 3, cDark, cSun);
    mb.addSphereLobe({ 0.42f, 1.24f,  0.18f}, {0.40f, 0.33f, 0.38f}, 6, 3, cDark, cMid);
    mb.addSphereLobe({-0.38f, 1.26f,  0.24f}, {0.40f, 0.33f, 0.38f}, 6, 3, cDark, cMid);
    mb.addSphereLobe({-0.08f, 1.28f, -0.38f}, {0.42f, 0.34f, 0.40f}, 6, 3, cDark, cMid);
    mb.addSphereLobe({ 0.24f, 1.32f, -0.26f}, {0.34f, 0.29f, 0.34f}, 6, 3, cDark, cSun);

    mb.upload(mdl);
}

// ═════════════════════════════════════════════════════════════════════
// VEHICLES (faces +X; white body panels take per-car uTint cleanly!)
// ═════════════════════════════════════════════════════════════════════

// Vehicle Variant 0: Detailed Sedan
static void buildSedanMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 body(0.95f, 0.95f, 0.95f);       // receives per-car uTint
    const glm::vec3 trim(0.14f, 0.14f, 0.15f);       // dark bumper / trim (stays dark)
    const glm::vec3 tire(0.08f, 0.08f, 0.09f);       // black rubber
    const glm::vec3 rim (0.72f, 0.74f, 0.78f);       // silver alloy wheel
    const glm::vec3 glass(0.16f, 0.28f, 0.42f);      // reflective car glass tag
    const glm::vec3 headLight(1.00f, 0.94f, 0.48f);  // warm emissive headlights
    const glm::vec3 tailLight(0.98f, 0.12f, 0.10f);  // red emissive taillights

    // Lower body sill + sculpted hood & trunk
    mb.addBoxMinMax({-1.08f, 0.20f, -0.46f}, {1.08f, 0.48f, 0.46f}, body);
    // Slightly sloped nose hood
    mb.addBoxMinMax({0.46f, 0.44f, -0.44f}, {1.06f, 0.52f, 0.44f}, body * 0.98f);
    // Front & rear dark bumpers + grille
    mb.addBoxMinMax({1.04f, 0.18f, -0.47f}, {1.14f, 0.32f, 0.47f}, trim);
    mb.addBoxMinMax({-1.14f, 0.18f, -0.47f}, {-1.04f, 0.32f, 0.47f}, trim);
    mb.addBoxMinMax({1.06f, 0.33f, -0.26f}, {1.11f, 0.46f, 0.26f}, trim);

    // Tapered upper greenhouse cabin (pillars + roof)
    mb.addBoxMinMax({-0.56f, 0.48f, -0.40f}, {0.42f, 0.78f, 0.40f}, body);
    // Reflective windshield, rear window & side windows (flush with cabin greenhouse)
    mb.addOrientedBox({0.44f, 0.63f, 0.0f},
                      glm::normalize(glm::vec3(-0.42f, 0.91f, 0.0f)),
                      glm::normalize(glm::vec3(0.91f, 0.42f, 0.0f)),
                      {0, 0, 1}, {0.16f, 0.02f, 0.36f}, glass);
    mb.addOrientedBox({-0.58f, 0.63f, 0.0f},
                      glm::normalize(glm::vec3(0.42f, 0.91f, 0.0f)),
                      glm::normalize(glm::vec3(-0.91f, 0.42f, 0.0f)),
                      {0, 0, 1}, {0.16f, 0.02f, 0.36f}, glass);
    mb.addBoxMinMax({-0.46f, 0.52f,  0.39f}, {0.32f, 0.74f,  0.42f}, glass);
    mb.addBoxMinMax({-0.46f, 0.52f, -0.42f}, {0.32f, 0.74f, -0.39f}, glass);

    // Headlights (+X) & Taillights (-X)
    mb.addBoxMinMax({1.07f, 0.34f,  0.29f}, {1.12f, 0.44f,  0.43f}, headLight);
    mb.addBoxMinMax({1.07f, 0.34f, -0.43f}, {1.12f, 0.44f, -0.29f}, headLight);
    mb.addBoxMinMax({-1.12f, 0.34f,  0.28f}, {-1.07f, 0.44f,  0.43f}, tailLight);
    mb.addBoxMinMax({-1.12f, 0.34f, -0.43f}, {-1.07f, 0.44f, -0.28f}, tailLight);

    // 4 real rubber wheels with silver hubcaps
    mb.addWheelZ({ 0.68f, 0.21f,  0.45f}, 0.21f, 0.085f, 8, tire, rim);
    mb.addWheelZ({ 0.68f, 0.21f, -0.45f}, 0.21f, 0.085f, 8, tire, rim);
    mb.addWheelZ({-0.68f, 0.21f,  0.45f}, 0.21f, 0.085f, 8, tire, rim);
    mb.addWheelZ({-0.68f, 0.21f, -0.45f}, 0.21f, 0.085f, 8, tire, rim);

    mb.upload(mdl);
}

// Vehicle Variant 1: Rugged Rural Pickup Truck (faces +X)
static void buildPickupMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 body(0.95f, 0.95f, 0.95f);
    const glm::vec3 trim(0.14f, 0.14f, 0.15f);
    const glm::vec3 bedDark(0.18f, 0.18f, 0.19f);
    const glm::vec3 tire(0.08f, 0.08f, 0.09f);
    const glm::vec3 rim (0.72f, 0.74f, 0.78f);
    const glm::vec3 glass(0.16f, 0.28f, 0.42f);
    const glm::vec3 headLight(1.00f, 0.94f, 0.48f);
    const glm::vec3 tailLight(0.98f, 0.12f, 0.10f);

    // Front hood + chassis + recessed open cargo bed
    mb.addBoxMinMax({-1.18f, 0.24f, -0.48f}, {1.16f, 0.44f, 0.48f}, body);
    mb.addBoxMinMax({ 0.44f, 0.44f, -0.48f}, {1.16f, 0.62f, 0.48f}, body);
    // Open cargo bed side walls + tailgate + dark bed liner floor
    mb.addBoxMinMax({-1.18f, 0.44f,  0.41f}, {-0.14f, 0.62f,  0.48f}, body);
    mb.addBoxMinMax({-1.18f, 0.44f, -0.48f}, {-0.14f, 0.62f, -0.41f}, body);
    mb.addBoxMinMax({-1.18f, 0.44f, -0.48f}, {-1.10f, 0.62f,  0.48f}, body);
    mb.addBoxMinMax({-1.10f, 0.42f, -0.41f}, {-0.14f, 0.46f,  0.41f}, bedDark);

    // Tall cab + flush sloped windshield & cab windows
    mb.addBoxMinMax({-0.14f, 0.44f, -0.45f}, {0.48f, 0.92f, 0.45f}, body);
    mb.addOrientedBox({0.50f, 0.74f, 0.0f},
                      glm::normalize(glm::vec3(-0.34f, 0.94f, 0.0f)),
                      glm::normalize(glm::vec3(0.94f, 0.34f, 0.0f)),
                      {0, 0, 1}, {0.17f, 0.02f, 0.40f}, glass);
    mb.addBoxMinMax({-0.16f, 0.62f, -0.36f}, {-0.12f, 0.88f, 0.36f}, glass);
    mb.addBoxMinMax({-0.06f, 0.62f,  0.44f}, { 0.40f, 0.88f, 0.47f}, glass);
    mb.addBoxMinMax({-0.06f, 0.62f, -0.47f}, { 0.40f, 0.88f,-0.44f}, glass);

    // Chrome/dark bumpers + front grille + lights
    mb.addBoxMinMax({ 1.14f, 0.22f, -0.50f}, { 1.22f, 0.35f,  0.50f}, trim);
    mb.addBoxMinMax({-1.22f, 0.22f, -0.50f}, {-1.14f, 0.35f,  0.50f}, trim);
    mb.addBoxMinMax({ 1.15f, 0.39f, -0.28f}, { 1.19f, 0.56f,  0.28f}, trim);
    mb.addBoxMinMax({ 1.15f, 0.42f,  0.31f}, { 1.20f, 0.54f,  0.46f}, headLight);
    mb.addBoxMinMax({ 1.15f, 0.42f, -0.46f}, { 1.20f, 0.54f, -0.31f}, headLight);
    mb.addBoxMinMax({-1.20f, 0.40f,  0.33f}, {-1.16f, 0.56f,  0.46f}, tailLight);
    mb.addBoxMinMax({-1.20f, 0.40f, -0.46f}, {-1.16f, 0.56f, -0.33f}, tailLight);

    // 4 chunky off-road wheels
    mb.addWheelZ({ 0.74f, 0.25f,  0.48f}, 0.25f, 0.10f, 8, tire, rim);
    mb.addWheelZ({ 0.74f, 0.25f, -0.48f}, 0.25f, 0.10f, 8, tire, rim);
    mb.addWheelZ({-0.74f, 0.25f,  0.48f}, 0.25f, 0.10f, 8, tire, rim);
    mb.addWheelZ({-0.74f, 0.25f, -0.48f}, 0.25f, 0.10f, 8, tire, rim);

    mb.upload(mdl);
}

// ═════════════════════════════════════════════════════════════════════
// PROPS (Post-and-rail wooden fence & utility power pole with transformer)
// ═════════════════════════════════════════════════════════════════════

static void buildFenceMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 postCol(0.42f, 0.30f, 0.19f);
    const glm::vec3 railCol(0.50f, 0.37f, 0.24f);
    // 3 sturdy vertical wooden fence posts
    for (float x : {-1.10f, 0.0f, 1.10f}) {
        mb.addBoxMinMax({x - 0.055f, 0.0f, -0.055f}, {x + 0.055f, 0.68f, 0.055f}, postCol);
    }
    // 2 horizontal timber rails with open air gaps
    mb.addBoxMinMax({-1.15f, 0.24f, -0.03f}, {1.15f, 0.34f, 0.03f}, railCol);
    mb.addBoxMinMax({-1.15f, 0.50f, -0.03f}, {1.15f, 0.60f, 0.03f}, railCol);
    mb.upload(mdl);
}

static void buildPowerPoleMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 wood(0.28f, 0.21f, 0.15f);
    const glm::vec3 crossCol(0.32f, 0.24f, 0.17f);
    const glm::vec3 insul(0.68f, 0.78f, 0.84f);
    const glm::vec3 metal(0.42f, 0.45f, 0.48f);

    // Tall tapered creosote wooden utility pole
    mb.addCylinder({0, 0, 0}, 0.095f, 0.062f, 3.40f, 8, wood * 0.85f, wood, true, false);
    // Upper & lower wooden crossarms
    mb.addBox({0.0f, 3.16f, 0.0f}, {0.62f, 0.045f, 0.045f}, crossCol);
    mb.addBox({0.0f, 2.86f, 0.0f}, {0.42f, 0.040f, 0.040f}, crossCol);
    // Diagonal metal braces
    mb.addStrut({0.0f, 2.94f, 0.0f}, { 0.32f, 3.14f, 0.0f}, 0.015f, metal);
    mb.addStrut({0.0f, 2.94f, 0.0f}, {-0.32f, 3.14f, 0.0f}, 0.015f, metal);
    // Ceramic insulators
    for (float ix : {-0.54f, -0.24f, 0.24f, 0.54f}) {
        mb.addCylinder({ix, 3.20f, 0.0f}, 0.032f, 0.022f, 0.08f, 6, insul, insul, true, false);
    }
    // Pole-mounted cylindrical transformer drum
    mb.addCylinder({0.0f, 2.24f, 0.18f}, 0.13f, 0.13f, 0.36f, 10, metal * 0.9f, metal, true, true);
    mb.upload(mdl);
}

// ═════════════════════════════════════════════════════════════════════
// ANIMALS & BIRDS
// ═════════════════════════════════════════════════════════════════════

static void buildCowMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 hide(0.92f, 0.90f, 0.85f);
    const glm::vec3 spot(0.18f, 0.15f, 0.13f);
    const glm::vec3 muzzle(0.76f, 0.58f, 0.52f);
    const glm::vec3 horn(0.78f, 0.72f, 0.56f);

    // Barrel torso + saddle patch
    mb.addBox({0.0f, 0.54f, 0.0f}, {0.48f, 0.24f, 0.23f}, hide);
    mb.addBox({-0.08f, 0.62f, 0.0f}, {0.22f, 0.18f, 0.242f}, spot);
    mb.addBox({ 0.24f, 0.58f, 0.0f}, {0.14f, 0.14f, 0.240f}, spot);
    // Neck + head + pale muzzle + ears + horns
    mb.addBox({0.46f, 0.66f, 0.0f}, {0.14f, 0.14f, 0.12f}, hide);
    mb.addBox({0.62f, 0.70f, 0.0f}, {0.15f, 0.12f, 0.12f}, spot);
    mb.addBox({0.76f, 0.64f, 0.0f}, {0.07f, 0.08f, 0.10f}, muzzle);
    mb.addBox({0.58f, 0.79f,  0.14f}, {0.03f, 0.03f, 0.06f}, spot);
    mb.addBox({0.58f, 0.79f, -0.14f}, {0.03f, 0.03f, 0.06f}, spot);
    mb.addStrut({0.60f, 0.81f,  0.09f}, {0.64f, 0.91f,  0.16f}, 0.018f, horn);
    mb.addStrut({0.60f, 0.81f, -0.09f}, {0.64f, 0.91f, -0.16f}, 0.018f, horn);
    // 4 legs + dark hooves + tail
    for (float lx : {-0.34f, 0.34f}) for (float lz : {-0.14f, 0.14f}) {
        mb.addBox({lx, 0.20f, lz}, {0.055f, 0.16f, 0.055f}, hide);
        mb.addBox({lx, 0.035f, lz}, {0.06f, 0.035f, 0.06f}, spot);
    }
    mb.addStrut({-0.48f, 0.62f, 0.0f}, {-0.58f, 0.34f, 0.0f}, 0.02f, spot);
    mb.upload(mdl);
}

static void buildSheepMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 wool(0.92f, 0.90f, 0.84f);
    const glm::vec3 woolShade(0.76f, 0.74f, 0.68f);
    const glm::vec3 face(0.18f, 0.17f, 0.17f);

    // Multi-lobe puffy fleece body (lean tris)
    mb.addSphereLobe({ 0.00f, 0.44f, 0.0f}, {0.36f, 0.24f, 0.25f}, 6, 3, woolShade, wool);
    mb.addSphereLobe({ 0.18f, 0.48f, 0.0f}, {0.22f, 0.20f, 0.22f}, 6, 3, woolShade, wool);
    mb.addSphereLobe({-0.18f, 0.45f, 0.0f}, {0.22f, 0.20f, 0.22f}, 6, 3, woolShade, wool);
    // Dark head + drooping ears + wool crown tuft
    mb.addBox({0.42f, 0.50f, 0.0f}, {0.13f, 0.10f, 0.095f}, face);
    mb.addBox({0.38f, 0.50f,  0.12f}, {0.04f, 0.03f, 0.06f}, face);
    mb.addBox({0.38f, 0.50f, -0.12f}, {0.04f, 0.03f, 0.06f}, face);
    mb.addSphereLobe({0.36f, 0.60f, 0.0f}, {0.08f, 0.06f, 0.08f}, 5, 2, woolShade, wool);
    // 4 slender dark legs
    for (float lx : {-0.20f, 0.20f}) for (float lz : {-0.11f, 0.11f}) {
        mb.addBox({lx, 0.14f, lz}, {0.035f, 0.14f, 0.035f}, face);
    }
    mb.upload(mdl);
}

static void buildBirdMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 bodyCol(0.24f, 0.24f, 0.28f);
    const glm::vec3 wingCol(0.18f, 0.19f, 0.23f);

    // Tapered fuselage & fanned tail
    glm::vec3 nose(0.45f, 0.0f, 0.0f), mid(0.05f, 0.06f, 0.0f), belly(0.05f, -0.05f, 0.0f);
    glm::vec3 sideL(0.05f, 0.01f, 0.08f), sideR(0.05f, 0.01f, -0.08f), tail(-0.42f, 0.02f, 0.0f);
    mb.addTri(nose, mid, sideL, bodyCol, true);
    mb.addTri(nose, sideR, mid, bodyCol, true);
    mb.addTri(tail, sideL, mid, bodyCol, true);
    mb.addTri(tail, mid, sideR, bodyCol, true);
    mb.addTri(nose, sideL, belly, bodyCol * 0.85f, true);
    mb.addTri(nose, belly, sideR, bodyCol * 0.85f, true);
    // Tail fan
    mb.addTri(tail, {-0.58f, 0.03f, 0.14f}, {-0.58f, 0.03f, -0.14f}, wingCol, true);
    // Articulated two-segment gull wings (inner lift + swept outer pinion)
    for (float s : {-1.0f, 1.0f}) {
        glm::vec3 shF(0.14f, 0.04f, s * 0.06f);
        glm::vec3 shB(-0.18f, 0.02f, s * 0.06f);
        glm::vec3 elbowF(0.08f, 0.18f, s * 0.42f);
        glm::vec3 elbowB(-0.14f, 0.15f, s * 0.40f);
        glm::vec3 tip(-0.22f, 0.10f, s * 0.84f);
        mb.addTri(shF, elbowF, shB, wingCol, true);
        mb.addTri(elbowF, elbowB, shB, wingCol, true);
        mb.addTri(elbowF, tip, elbowB, wingCol * 0.85f, true);
    }
    mb.upload(mdl);
}

// ═════════════════════════════════════════════════════════════════════
// MULTI-SHAPE DEBRIS & GROUND TARGET RING
// ═════════════════════════════════════════════════════════════════════

static void buildDebrisShapes(SimpleModel& plank, SimpleModel& sheet, SimpleModel& brick) {
    {
        MeshBuilder mb;
        mb.addBox({0, 0, 0}, {0.95f, 0.14f, 0.24f}, glm::vec3(0.75f, 0.56f, 0.36f));
        mb.upload(plank);
    }
    {
        MeshBuilder mb;
        mb.addBox({0, 0, 0}, {0.72f, 0.06f, 0.58f}, glm::vec3(0.55f, 0.48f, 0.46f));
        mb.upload(sheet);
    }
    {
        MeshBuilder mb;
        mb.addBox({0, 0, 0}, {0.42f, 0.28f, 0.34f}, glm::vec3(0.78f, 0.46f, 0.36f));
        mb.upload(brick);
    }
}

// Crisp glowing ground ring for steering target / landmark beacon
static void buildGroundRingMesh(SimpleModel& ring, float innerR, float outerR, int segs) {
    MeshBuilder mb;
    glm::vec3 col(1.0f, 1.0f, 1.0f);
    for (int i = 0; i < segs; ++i) {
        float a0 = (float)i / segs * 2.0f * (float)M_PI;
        float a1 = (float)(i + 1) / segs * 2.0f * (float)M_PI;
        glm::vec3 p0(cosf(a0) * innerR, 0.0f, sinf(a0) * innerR);
        glm::vec3 p1(cosf(a0) * outerR, 0.0f, sinf(a0) * outerR);
        glm::vec3 p2(cosf(a1) * outerR, 0.0f, sinf(a1) * outerR);
        glm::vec3 p3(cosf(a1) * innerR, 0.0f, sinf(a1) * innerR);
        mb.addQuad(p0, p1, p2, p3, {0, 1, 0}, col);
    }
    mb.upload(ring);
}
