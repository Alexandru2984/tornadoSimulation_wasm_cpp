#pragma once
// =====================================================================
// Procedural high-detail 3D meshes:
//   - 8 distinct architectural buildings (Farmhouse, Barn, Townhouse,
//     Silo, Water Tower, Brick Cottage, Village Church, Roadside Diner/Gas)
//   - 5 botanical tree species split into bark trunks + alpha-cutout
//     leaf/needle clusters (Spruce, Oak, Silver Birch, Poplar, Autumn Maple)
//   - 4 contoured vehicles (Sedan, Pickup, Farm Tractor, Delivery Truck)
//   - Fences, utility poles, cows, sheep, birds, multi-shape debris, rings
//
// Vertex layout matches vertex.glsl:
//   location 0: vec3 pos
//   location 1: vec3 normal
//   location 2: vec3 color (albedo + material tags)
//   location 3: vec2 uv
// =====================================================================

#include <glm/glm.hpp>
#include <vector>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <algorithm>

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

    // Oriented foliage/needle alpha-cutout card (uv 0..1 matches cutout texture with y=0 top, y=1 base)
    void addFoliageCard(const glm::vec3& center, const glm::vec3& rightDir, const glm::vec3& upDir,
                        float halfW, float halfH, const glm::vec3& col) {
        glm::vec3 rx = rightDir * halfW;
        glm::vec3 uy = upDir * halfH;
        glm::vec3 n = glm::normalize(glm::cross(rightDir, upDir) + glm::vec3(0.0f, 1e-4f, 0.0f));
        glm::vec3 a = center - rx - uy;
        glm::vec3 b = center + rx - uy;
        glm::vec3 c = center + rx + uy;
        glm::vec3 d = center - rx + uy;
        unsigned int base = (unsigned int)verts.size();
        verts.push_back({a, n, col * 0.86f, {0.0f, 1.0f}});
        verts.push_back({b, n, col * 0.86f, {1.0f, 1.0f}});
        verts.push_back({c, n, col * 1.08f, {1.0f, 0.0f}});
        verts.push_back({d, n, col * 1.08f, {0.0f, 0.0f}});
        idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }

    void addQuadAuto(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                     const glm::vec3& col, glm::vec2 uvScale = glm::vec2(1.0f)) {
        glm::vec3 n = glm::cross(b - a, c - a);
        float len = glm::length(n);
        n = (len > 1e-6f) ? (n / len) : glm::vec3(0.0f, 1.0f, 0.0f);
        addQuad(a, b, c, d, n, col, uvScale);
    }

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

    void addBoxMinMax(const glm::vec3& mn, const glm::vec3& mx, const glm::vec3& col) {
        addBox((mn + mx) * 0.5f, (mx - mn) * 0.5f, col);
    }

    // Tapered frustum / beveled box (great for sloped car hoods, cabins, spires & hipped roofs!)
    void addFrustumBox(float yBot, float yTop,
                       float x0b, float x1b, float z0b, float z1b,
                       float x0t, float x1t, float z0t, float z1t,
                       const glm::vec3& col, bool capTop = true, bool capBot = false) {
        glm::vec3 b0(x0b, yBot, z0b), b1(x1b, yBot, z0b), b2(x1b, yBot, z1b), b3(x0b, yBot, z1b);
        glm::vec3 t0(x0t, yTop, z0t), t1(x1t, yTop, z0t), t2(x1t, yTop, z1t), t3(x0t, yTop, z1t);
        addQuadAuto(b0, b1, t1, t0, col);          // -Z
        addQuadAuto(b1, b2, t2, t1, col * 0.97f);  // +X
        addQuadAuto(b2, b3, t3, t2, col);          // +Z
        addQuadAuto(b3, b0, t0, t3, col * 0.97f);  // -X
        if (capTop) addQuad(t0, t1, t2, t3, {0, 1, 0}, col * 1.03f);
        if (capBot) addQuad(b3, b2, b1, b0, {0,-1, 0}, col * 0.84f);
    }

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

    // Tapered organic branch limb between point A and B
    void addBranch(const glm::vec3& a, const glm::vec3& b, float rA, float rB, int segs,
                   const glm::vec3& colA, const glm::vec3& colB) {
        glm::vec3 d = b - a;
        float len = glm::length(d);
        if (len < 1e-4f) return;
        glm::vec3 axY = d / len;
        glm::vec3 ref = (fabsf(axY.y) < 0.9f) ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        glm::vec3 axX = glm::normalize(glm::cross(ref, axY));
        glm::vec3 axZ = glm::cross(axY, axX);
        for (int i = 0; i < segs; ++i) {
            float a0 = (float)i / segs * 6.2831853f;
            float a1 = (float)(i + 1) / segs * 6.2831853f;
            glm::vec3 n0 = axX * cosf(a0) + axZ * sinf(a0);
            glm::vec3 n1 = axX * cosf(a1) + axZ * sinf(a1);
            unsigned int base = (unsigned int)verts.size();
            verts.push_back({a + n0 * rA, n0, colA, {(float)i / segs, 0.0f}});
            verts.push_back({a + n1 * rA, n1, colA, {(float)(i + 1) / segs, 0.0f}});
            verts.push_back({b + n1 * rB, n1, colB, {(float)(i + 1) / segs, len}});
            verts.push_back({b + n0 * rB, n0, colB, {(float)i / segs, len}});
            idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }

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

    void addWindow(const glm::vec3& center, float w, float h, int faceAxis, float sign,
                   const glm::vec3& frameCol, bool shutters = false,
                   const glm::vec3& shutterCol = glm::vec3(0.16f, 0.28f, 0.20f)) {
        const glm::vec3 glassCol(0.20f, 0.32f, 0.46f);
        float dFrame = 0.028f;
        float dGlass = 0.036f;
        float sillH  = 0.035f;
        if (faceAxis == 0) {
            glm::vec3 fOff(0.0f, 0.0f, sign * dFrame * 0.5f);
            addBox(center + fOff, glm::vec3(w * 0.5f + 0.03f, h * 0.5f + 0.03f, dFrame * 0.5f), frameCol);
            addBox(center + glm::vec3(0.0f, -h * 0.5f - 0.025f, sign * 0.04f),
                   glm::vec3(w * 0.5f + 0.055f, sillH * 0.5f, 0.045f), frameCol * 1.08f);
            addBox(center + glm::vec3(0.0f, 0.0f, sign * dGlass * 0.5f),
                   glm::vec3(w * 0.5f - 0.015f, h * 0.5f - 0.015f, 0.015f), glassCol);
            addBox(center + glm::vec3(0.0f, 0.0f, sign * (dGlass * 0.5f + 0.01f)),
                   glm::vec3(0.014f, h * 0.5f, 0.012f), frameCol);
            addBox(center + glm::vec3(0.0f, 0.0f, sign * (dGlass * 0.5f + 0.01f)),
                   glm::vec3(w * 0.5f, 0.014f, 0.012f), frameCol);
            if (shutters) {
                float sw = w * 0.24f;
                addBox(center + glm::vec3(-(w * 0.5f + sw * 0.5f + 0.035f), 0.0f, sign * 0.022f),
                       glm::vec3(sw * 0.5f, h * 0.52f, 0.018f), shutterCol);
                addBox(center + glm::vec3( (w * 0.5f + sw * 0.5f + 0.035f), 0.0f, sign * 0.022f),
                       glm::vec3(sw * 0.5f, h * 0.52f, 0.018f), shutterCol);
            }
        } else {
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
            if (shutters) {
                float sw = w * 0.24f;
                addBox(center + glm::vec3(sign * 0.022f, 0.0f, -(w * 0.5f + sw * 0.5f + 0.035f)),
                       glm::vec3(0.018f, h * 0.52f, sw * 0.5f), shutterCol);
                addBox(center + glm::vec3(sign * 0.022f, 0.0f,  (w * 0.5f + sw * 0.5f + 0.035f)),
                       glm::vec3(0.018f, h * 0.52f, sw * 0.5f), shutterCol);
            }
        }
    }

    void addGableRoof(float baseY, float ridgeH, float halfX, float halfZ, float overhang,
                      const glm::vec3& wallCol, const glm::vec3& roofCol, const glm::vec3& trimCol,
                      float centerX = 0.0f, float centerZ = 0.0f) {
        float ox = halfX + overhang;
        float oz = halfZ + overhang;
        float topY = baseY + ridgeH;

        addTri({centerX - halfX, baseY, centerZ - halfZ},
               {centerX - halfX, baseY, centerZ + halfZ},
               {centerX - halfX, topY,  centerZ}, wallCol);
        addTri({centerX + halfX, baseY, centerZ + halfZ},
               {centerX + halfX, baseY, centerZ - halfZ},
               {centerX + halfX, topY,  centerZ}, wallCol);

        float slopeLen = sqrtf(oz * oz + ridgeH * ridgeH);
        float thick = 0.055f;
        for (int side = -1; side <= 1; side += 2) {
            glm::vec3 axX(1.0f, 0.0f, 0.0f);
            glm::vec3 downSlope = glm::normalize(glm::vec3(0.0f, -ridgeH, side * oz));
            glm::vec3 roofN = glm::normalize(glm::vec3(0.0f, oz, side * ridgeH));
            glm::vec3 center(centerX, baseY + ridgeH * 0.5f + roofN.y * (thick * 0.5f),
                             centerZ + side * oz * 0.5f + roofN.z * (thick * 0.5f));
            addOrientedBox(center, axX, roofN, downSlope,
                           glm::vec3(ox, thick * 0.5f, slopeLen * 0.5f + 0.02f), roofCol);
        }
        addBox(glm::vec3(centerX, topY + 0.05f, centerZ), glm::vec3(ox + 0.015f, 0.045f, 0.055f), trimCol);
    }

    void upload(SimpleModel& mdl) const {
        if (mdl.vao) {
            glDeleteBuffers(1, &mdl.vbo);
            glDeleteBuffers(1, &mdl.ebo);
            glDeleteVertexArrays(1, &mdl.vao);
            mdl = {};
        }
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
// BUILDINGS (8 genuinely distinct architectural archetypes)
// ═════════════════════════════════════════════════════════════════════

// Variant 0: Clapboard Rural Farmhouse with front veranda, roof dormer & brick chimney
static void buildFarmhouseMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 stoneCol(0.32f, 0.31f, 0.30f);
    const glm::vec3 wallCol(0.84f, 0.80f, 0.72f);
    const glm::vec3 roofCol(0.24f, 0.16f, 0.13f);
    const glm::vec3 trimCol(0.92f, 0.90f, 0.85f);
    const glm::vec3 woodCol(0.36f, 0.24f, 0.15f);
    const glm::vec3 brickCol(0.54f, 0.22f, 0.15f);

    mb.addBoxMinMax({-0.88f, 0.0f, -0.66f}, {0.88f, 0.18f, 0.66f}, stoneCol);
    mb.addBoxMinMax({-0.85f, 0.18f, -0.62f}, {0.85f, 1.12f, 0.62f}, wallCol);
    for (int sx : {-1, 1}) for (int sz : {-1, 1}) {
        mb.addBox({sx * 0.855f, 0.65f, sz * 0.625f}, {0.032f, 0.47f, 0.032f}, trimCol);
    }
    mb.addGableRoof(1.12f, 0.72f, 0.85f, 0.62f, 0.14f, wallCol, roofCol, roofCol * 0.82f);

    // Front roof dormer window for architectural depth
    mb.addBoxMinMax({-0.22f, 1.24f, 0.12f}, {0.22f, 1.62f, 0.56f}, wallCol);
    mb.addGableRoof(1.62f, 0.20f, 0.24f, 0.24f, 0.05f, wallCol, roofCol, trimCol, 0.0f, 0.34f);
    mb.addWindow({0.0f, 1.44f, 0.56f}, 0.22f, 0.24f, 0, 1.0f, trimCol);

    mb.addBoxMinMax({0.38f, 1.10f, -0.44f}, {0.62f, 2.02f, -0.20f}, brickCol);
    mb.addBoxMinMax({0.35f, 2.02f, -0.47f}, {0.65f, 2.08f, -0.17f}, stoneCol);

    // Front porch deck, rail & roof
    mb.addBoxMinMax({-0.66f, 0.0f, 0.62f}, {0.66f, 0.16f, 1.02f}, woodCol);
    mb.addBoxMinMax({-0.26f, 0.0f, 1.02f}, {0.26f, 0.08f, 1.14f}, stoneCol);
    for (float px : {-0.58f, -0.22f, 0.22f, 0.58f}) {
        mb.addBoxMinMax({px - 0.03f, 0.16f, 0.94f}, {px + 0.03f, 0.96f, 1.00f}, trimCol);
    }
    mb.addBoxMinMax({-0.58f, 0.44f, 0.95f}, {-0.22f, 0.49f, 0.99f}, trimCol);
    mb.addBoxMinMax({ 0.22f, 0.44f, 0.95f}, { 0.58f, 0.49f, 0.99f}, trimCol);
    mb.addOrientedBox({0.0f, 1.03f, 0.83f}, {1, 0, 0},
                      glm::normalize(glm::vec3(0, 1.0f, 0.26f)),
                      glm::normalize(glm::vec3(0, -0.26f, 1.0f)),
                      {0.72f, 0.03f, 0.26f}, roofCol);

    mb.addBox({0.0f, 0.55f, 0.635f}, {0.17f, 0.36f, 0.025f}, trimCol);
    mb.addBox({0.0f, 0.54f, 0.645f}, {0.14f, 0.34f, 0.022f}, woodCol);

    mb.addWindow({-0.52f, 0.66f,  0.62f}, 0.26f, 0.34f, 0,  1.0f, trimCol, true, {0.20f, 0.29f, 0.24f});
    mb.addWindow({ 0.52f, 0.66f,  0.62f}, 0.26f, 0.34f, 0,  1.0f, trimCol, true, {0.20f, 0.29f, 0.24f});
    mb.addWindow({-0.46f, 0.66f, -0.62f}, 0.28f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({ 0.46f, 0.66f, -0.62f}, 0.28f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({ 0.85f, 0.66f,  0.0f},  0.30f, 0.34f, 1,  1.0f, trimCol);
    mb.addWindow({-0.85f, 0.66f,  0.0f},  0.30f, 0.34f, 1, -1.0f, trimCol);
    mb.addWindow({ 0.85f, 1.40f,  0.0f},  0.20f, 0.22f, 1,  1.0f, trimCol);

    mb.upload(mdl);
}

// Variant 1: Iconic Red Timber Barn with Gambrel double-slope roof & cupola
static void buildBarnMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 baseCol(0.30f, 0.30f, 0.30f);
    const glm::vec3 barnRed(0.56f, 0.14f, 0.11f);
    const glm::vec3 trimCol(0.92f, 0.90f, 0.86f);
    const glm::vec3 roofCol(0.20f, 0.21f, 0.23f);

    float hx = 0.96f, hz = 0.72f, wallH = 1.05f;
    mb.addBoxMinMax({-hx - 0.03f, 0.0f, -hz - 0.03f}, {hx + 0.03f, 0.14f, hz + 0.03f}, baseCol);
    mb.addBoxMinMax({-hx, 0.14f, -hz}, {hx, wallH, hz}, barnRed);

    float midY = 1.60f, midZ = 0.44f, topY = 1.92f;
    float ox = hx + 0.10f;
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

    mb.addBoxMinMax({-0.18f, topY - 0.04f, -0.18f}, {0.18f, topY + 0.28f, 0.18f}, trimCol);
    mb.addGableRoof(topY + 0.28f, 0.16f, 0.19f, 0.19f, 0.05f, trimCol, roofCol, roofCol);

    for (int sx : {-1, 1}) for (int sz : {-1, 1}) {
        mb.addBox({sx * (hx + 0.01f), 0.60f, sz * (hz + 0.01f)}, {0.03f, 0.46f, 0.03f}, trimCol);
    }
    for (float sx : {-1.0f, 1.0f}) {
        float x = sx * (hx + 0.02f);
        mb.addBox({x, 0.52f, 0.0f}, {0.025f, 0.38f, 0.40f}, barnRed * 0.82f);
        mb.addBox({x + sx * 0.015f, 0.90f, 0.0f}, {0.02f, 0.03f, 0.43f}, trimCol);
        mb.addBox({x + sx * 0.015f, 0.15f, 0.0f}, {0.02f, 0.03f, 0.43f}, trimCol);
        mb.addBox({x + sx * 0.015f, 0.52f, -0.40f}, {0.02f, 0.39f, 0.028f}, trimCol);
        mb.addBox({x + sx * 0.015f, 0.52f,  0.40f}, {0.02f, 0.39f, 0.028f}, trimCol);
        mb.addBox({x + sx * 0.015f, 0.52f,  0.0f},  {0.02f, 0.39f, 0.022f}, trimCol);
        mb.addStrut({x + sx * 0.022f, 0.18f, -0.37f}, {x + sx * 0.022f, 0.87f, -0.02f}, 0.02f, trimCol);
        mb.addStrut({x + sx * 0.022f, 0.87f, -0.37f}, {x + sx * 0.022f, 0.18f, -0.02f}, 0.02f, trimCol);
        mb.addStrut({x + sx * 0.022f, 0.18f,  0.02f}, {x + sx * 0.022f, 0.87f,  0.37f}, 0.02f, trimCol);
        mb.addStrut({x + sx * 0.022f, 0.87f,  0.02f}, {x + sx * 0.022f, 0.18f,  0.37f}, 0.02f, trimCol);
        mb.addWindow({sx * hx, 1.38f, 0.0f}, 0.30f, 0.32f, 1, sx, trimCol);
    }
    for (float sz : {-1.0f, 1.0f}) {
        for (float wx : {-0.52f, 0.0f, 0.52f}) {
            mb.addWindow({wx, 0.62f, sz * hz}, 0.24f, 0.26f, 0, sz, trimCol);
        }
    }
    mb.upload(mdl);
}

// Variant 2: Two-Story Suburban House with brick lower floor, upper siding, balcony & attached garage
static void buildTownhouseMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 stoneCol(0.30f, 0.31f, 0.32f);
    const glm::vec3 lowerBrick(0.50f, 0.25f, 0.18f); // triggers brick texture!
    const glm::vec3 upperWall(0.82f, 0.81f, 0.78f);
    const glm::vec3 roofCol(0.18f, 0.20f, 0.24f);
    const glm::vec3 trimCol(0.92f, 0.92f, 0.90f);
    const glm::vec3 doorCol(0.20f, 0.28f, 0.34f);

    mb.addBoxMinMax({-0.65f, 0.0f, -0.62f}, {0.65f, 0.16f, 0.62f}, stoneCol);
    // Ground floor brick + belt course + 2nd floor painted siding
    mb.addBoxMinMax({-0.62f, 0.16f, -0.58f}, {0.62f, 0.96f, 0.58f}, lowerBrick);
    mb.addBoxMinMax({-0.64f, 0.94f, -0.60f}, {0.64f, 1.00f, 0.60f}, trimCol);
    mb.addBoxMinMax({-0.62f, 1.00f, -0.58f}, {0.62f, 1.76f, 0.58f}, upperWall);
    mb.addGableRoof(1.76f, 0.58f, 0.62f, 0.58f, 0.12f, upperWall, roofCol, roofCol * 0.85f);

    // Attached 1-story side garage wing + upper terrace rail
    mb.addBoxMinMax({0.60f, 0.0f, -0.48f}, {1.34f, 0.12f, 0.50f}, stoneCol);
    mb.addBoxMinMax({0.62f, 0.12f, -0.46f}, {1.32f, 0.92f, 0.48f}, lowerBrick * 0.96f);
    mb.addOrientedBox({0.98f, 1.00f, 0.01f}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0.42f, 0.06f, 0.56f}, roofCol);
    mb.addBox({0.97f, 0.46f, 0.49f}, {0.26f, 0.34f, 0.02f}, trimCol * 0.92f);
    for (float gy : {0.26f, 0.42f, 0.58f, 0.72f}) {
        mb.addBox({0.97f, gy, 0.505f}, {0.25f, 0.012f, 0.01f}, stoneCol * 0.9f);
    }

    mb.addBoxMinMax({-0.46f, 1.70f, -0.38f}, {-0.26f, 2.48f, -0.18f}, lowerBrick);
    mb.addBoxMinMax({-0.22f, 0.0f, 0.58f}, {0.22f, 0.14f, 0.84f}, stoneCol);
    mb.addBox({0.0f, 0.50f, 0.595f}, {0.15f, 0.34f, 0.025f}, doorCol);
    mb.addBox({0.0f, 0.92f, 0.70f}, {0.26f, 0.035f, 0.15f}, roofCol);

    mb.addWindow({-0.38f, 0.58f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({ 0.38f, 0.58f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({-0.36f, 1.34f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({ 0.00f, 1.34f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({ 0.36f, 1.34f,  0.58f}, 0.24f, 0.34f, 0,  1.0f, trimCol);
    mb.addWindow({-0.34f, 0.58f, -0.58f}, 0.26f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({ 0.34f, 0.58f, -0.58f}, 0.26f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({-0.34f, 1.34f, -0.58f}, 0.26f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({ 0.34f, 1.34f, -0.58f}, 0.26f, 0.34f, 0, -1.0f, trimCol);
    mb.addWindow({-0.62f, 1.34f,  0.0f},  0.26f, 0.34f, 1, -1.0f, trimCol);
    mb.upload(mdl);
}

// Variant 3: Towering Ribbed Galvanized Grain Silo Complex (Landmark)
static void buildSiloMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 concrete(0.38f, 0.38f, 0.37f);
    const glm::vec3 steel(0.68f, 0.71f, 0.74f);
    const glm::vec3 steelDark(0.46f, 0.49f, 0.52f);
    const glm::vec3 roofSilver(0.76f, 0.79f, 0.82f);

    mb.addCylinder({0, 0, 0}, 0.80f, 0.78f, 0.20f, 12, concrete, concrete, true, false);
    mb.addCylinder({0, 0.20f, 0}, 0.70f, 0.70f, 2.55f, 12, steel * 0.92f, steel, false, false);
    for (float y = 0.65f; y <= 2.50f; y += 0.60f) {
        mb.addCylinder({0, y, 0}, 0.725f, 0.725f, 0.055f, 12, steelDark, steelDark, false, false);
    }
    mb.addDome({0, 2.74f, 0}, 0.73f, 0.48f, 12, 4, roofSilver);
    mb.addCylinder({0, 3.18f, 0}, 0.14f, 0.14f, 0.16f, 8, steelDark, roofSilver, true, false);
    mb.addBoxMinMax({0.66f, 0.20f, -0.14f}, {0.86f, 2.70f, 0.14f}, steelDark);
    mb.addBoxMinMax({-1.15f, 0.0f, -0.34f}, {-0.58f, 0.76f, 0.34f}, glm::vec3(0.55f, 0.18f, 0.14f));
    mb.addBoxMinMax({-1.18f, 0.76f, -0.38f}, {-0.56f, 0.84f, 0.38f}, steelDark);
    mb.upload(mdl);
}

// Variant 4: Municipal Water Tower (Landmark)
static void buildWaterTowerMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 steel(0.32f, 0.36f, 0.40f);
    const glm::vec3 tankCol(0.76f, 0.80f, 0.82f);
    const glm::vec3 bandCol(0.24f, 0.40f, 0.56f);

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
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        mb.addStrut(midP[i], midP[j], 0.025f, steel);
        mb.addStrut(botP[i], midP[j], 0.020f, steel * 0.9f);
        mb.addStrut(botP[j], midP[i], 0.020f, steel * 0.9f);
        mb.addStrut(midP[i], topP[j], 0.020f, steel * 0.9f);
        mb.addStrut(midP[j], topP[i], 0.020f, steel * 0.9f);
    }
    mb.addCylinder({0, 0, 0}, 0.15f, 0.14f, legH + 0.1f, 8, steel * 1.15f, steel * 1.15f, false, false);
    mb.addCylinder({0, legH - 0.04f, 0}, 0.86f, 0.86f, 0.06f, 12, steel, steel, true, true);
    mb.addCylinder({0, legH, 0}, 0.72f, 0.72f, 0.92f, 12, tankCol * 0.92f, tankCol, false, true);
    mb.addCylinder({0, legH + 0.34f, 0}, 0.73f, 0.73f, 0.22f, 12, bandCol, bandCol, false, false);
    mb.addCylinder({0, legH + 0.92f, 0}, 0.79f, 0.04f, 0.44f, 12, steel * 1.25f, tankCol, true, true);
    mb.addCylinder({0, legH + 1.34f, 0}, 0.02f, 0.01f, 0.28f, 6, steel, steel, true, false);
    mb.upload(mdl);
}

// Variant 5: Terracotta Brick Cottage with Hipped Clay-Tile Roof & Shuttered Windows
static void buildBrickCottageMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 plinth(0.36f, 0.34f, 0.31f);
    const glm::vec3 brick(0.60f, 0.28f, 0.20f);     // warm terracotta brick (triggers uAlbedo brick!)
    const glm::vec3 tileRoof(0.46f, 0.19f, 0.12f);  // Mediterranean/European clay tile roof!
    const glm::vec3 trim(0.92f, 0.89f, 0.82f);
    const glm::vec3 shutter(0.16f, 0.28f, 0.22f);
    const glm::vec3 doorWood(0.32f, 0.20f, 0.12f);

    // Wide L-shaped stone plinth & brick walls
    mb.addBoxMinMax({-0.96f, 0.0f, -0.72f}, {0.96f, 0.20f, 0.72f}, plinth);
    mb.addBoxMinMax({-0.92f, 0.20f, -0.68f}, {0.92f, 1.06f, 0.68f}, brick);
    // Crisp white eaves fascia band
    mb.addBoxMinMax({-0.96f, 1.02f, -0.72f}, {0.96f, 1.10f, 0.72f}, trim);
    // Hipped clay-tile roof (4-sided pyramidal frustum tapering to short ridge!)
    mb.addFrustumBox(1.08f, 1.76f, -1.08f, 1.08f, -0.82f, 0.82f, -0.42f, 0.42f, -0.04f, 0.04f, tileRoof, true, true);
    mb.addBox({0.0f, 1.78f, 0.0f}, {0.46f, 0.045f, 0.06f}, tileRoof * 0.82f);

    // Stone chimney & covered front entrance awning
    mb.addBoxMinMax({-0.64f, 1.05f, -0.42f}, {-0.38f, 2.02f, -0.18f}, plinth * 1.15f);
    mb.addBoxMinMax({-0.28f, 0.0f, 0.68f}, {0.28f, 0.16f, 1.00f}, plinth);
    mb.addBox({0.0f, 0.52f, 0.695f}, {0.17f, 0.35f, 0.025f}, trim);
    mb.addBox({0.0f, 0.51f, 0.705f}, {0.14f, 0.33f, 0.022f}, doorWood);
    mb.addGableRoof(0.92f, 0.24f, 0.34f, 0.22f, 0.06f, trim, tileRoof, trim, 0.0f, 0.82f);
    mb.addBoxMinMax({-0.26f, 0.16f, 0.92f}, {-0.20f, 0.94f, 0.98f}, trim);
    mb.addBoxMinMax({ 0.20f, 0.16f, 0.92f}, { 0.26f, 0.94f, 0.98f}, trim);

    // Shuttered multi-pane windows all around
    mb.addWindow({-0.58f, 0.62f,  0.68f}, 0.26f, 0.32f, 0,  1.0f, trim, true, shutter);
    mb.addWindow({ 0.58f, 0.62f,  0.68f}, 0.26f, 0.32f, 0,  1.0f, trim, true, shutter);
    mb.addWindow({-0.48f, 0.62f, -0.68f}, 0.28f, 0.32f, 0, -1.0f, trim, true, shutter);
    mb.addWindow({ 0.48f, 0.62f, -0.68f}, 0.28f, 0.32f, 0, -1.0f, trim, true, shutter);
    mb.addWindow({ 0.92f, 0.62f,  0.0f},  0.30f, 0.32f, 1,  1.0f, trim, true, shutter);
    mb.addWindow({-0.92f, 0.62f,  0.0f},  0.30f, 0.32f, 1, -1.0f, trim, true, shutter);
    mb.upload(mdl);
}

// Variant 6: Village Stone Church / Chapel with Tall Bell Tower & Spire
static void buildChurchMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 stone(0.46f, 0.44f, 0.40f);
    const glm::vec3 plaster(0.86f, 0.83f, 0.76f);
    const glm::vec3 slate(0.18f, 0.20f, 0.24f);
    const glm::vec3 copper(0.24f, 0.44f, 0.38f); // aged verdigris copper spire!
    const glm::vec3 trim(0.92f, 0.90f, 0.84f);
    const glm::vec3 wood(0.30f, 0.19f, 0.11f);

    // Main nave (elongated along X: -1.10..0.70, depth Z: -0.58..0.58)
    mb.addBoxMinMax({-1.12f, 0.0f, -0.62f}, {0.72f, 0.22f, 0.62f}, stone);
    mb.addBoxMinMax({-1.08f, 0.22f, -0.56f}, {0.68f, 1.34f, 0.56f}, plaster);
    mb.addGableRoof(1.34f, 0.72f, 0.88f, 0.56f, 0.12f, plaster, slate, slate * 0.8f, -0.20f, 0.0f);

    // Tall square bell tower on front (+X end: 0.46..1.14)
    mb.addBoxMinMax({0.44f, 0.0f, -0.36f}, {1.16f, 0.26f, 0.36f}, stone);
    mb.addBoxMinMax({0.48f, 0.26f, -0.32f}, {1.12f, 2.55f, 0.32f}, plaster * 0.96f);
    mb.addBoxMinMax({0.44f, 2.52f, -0.36f}, {1.16f, 2.62f, 0.36f}, stone);
    // Belfry louver dark openings on all 4 sides
    mb.addBox({0.80f, 2.22f,  0.33f}, {0.14f, 0.22f, 0.02f}, slate);
    mb.addBox({0.80f, 2.22f, -0.33f}, {0.14f, 0.22f, 0.02f}, slate);
    mb.addBox({1.13f, 2.22f,  0.0f},  {0.02f, 0.22f, 0.14f}, slate);
    mb.addBox({0.47f, 2.22f,  0.0f},  {0.02f, 0.22f, 0.14f}, slate);
    // Steep verdigris-copper spire + cross finial
    mb.addFrustumBox(2.62f, 3.85f, 0.44f, 1.16f, -0.36f, 0.36f, 0.78f, 0.82f, -0.02f, 0.02f, copper, true, false);
    mb.addBox({0.80f, 4.02f, 0.0f}, {0.022f, 0.22f, 0.022f}, {0.78f, 0.66f, 0.30f});
    mb.addBox({0.80f, 4.08f, 0.0f}, {0.022f, 0.022f, 0.13f}, {0.78f, 0.66f, 0.30f});

    // Heavy arched timber doors on tower front (+X) & tall glowing nave windows
    mb.addBox({1.13f, 0.60f, 0.0f}, {0.03f, 0.38f, 0.20f}, stone);
    mb.addBox({1.14f, 0.58f, 0.0f}, {0.025f, 0.34f, 0.16f}, wood);
    for (float wx : {-0.74f, -0.26f, 0.20f}) {
        mb.addWindow({wx, 0.84f,  0.56f}, 0.20f, 0.52f, 0,  1.0f, trim);
        mb.addWindow({wx, 0.84f, -0.56f}, 0.20f, 0.52f, 0, -1.0f, trim);
    }
    mb.addWindow({1.12f, 1.56f, 0.0f}, 0.22f, 0.32f, 1, 1.0f, trim);
    mb.upload(mdl);
}

// Variant 7: Roadside Gas Station / Country Store with Cantilevered Canopy & Fuel Pumps
static void buildGasStationMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 concrete(0.42f, 0.42f, 0.40f);
    const glm::vec3 wallCol(0.84f, 0.82f, 0.78f);
    const glm::vec3 trimAccent(0.72f, 0.20f, 0.14f);  // bold roadside red fascia
    const glm::vec3 trimAmber(0.86f, 0.62f, 0.16f);
    const glm::vec3 metalDark(0.24f, 0.26f, 0.29f);
    const glm::vec3 steel(0.70f, 0.73f, 0.76f);

    // Concrete apron pad
    mb.addBoxMinMax({-1.15f, 0.0f, -0.82f}, {1.15f, 0.08f, 1.08f}, concrete);
    // Main roadside store building (back half: Z -0.78..0.05)
    mb.addBoxMinMax({-1.05f, 0.08f, -0.76f}, {1.05f, 1.10f, 0.02f}, wallCol);
    mb.addBoxMinMax({-1.10f, 1.06f, -0.80f}, {1.10f, 1.24f, 0.08f}, trimAccent);
    mb.addBoxMinMax({-1.08f, 1.24f, -0.78f}, {1.08f, 1.30f, 0.06f}, metalDark);
    // Large glowing storefront windows + entrance door
    mb.addWindow({-0.58f, 0.56f, 0.02f}, 0.58f, 0.56f, 0, 1.0f, metalDark);
    mb.addWindow({ 0.58f, 0.56f, 0.02f}, 0.58f, 0.56f, 0, 1.0f, metalDark);
    mb.addWindow({ 0.00f, 0.52f, 0.02f}, 0.30f, 0.66f, 0, 1.0f, metalDark);

    // Forward cantilevered fuel canopy (Z 0.22..1.04) supported by steel columns
    mb.addBoxMinMax({-1.08f, 1.18f, 0.20f}, {1.08f, 1.38f, 1.06f}, trimAccent);
    mb.addBoxMinMax({-1.06f, 1.14f, 0.22f}, {1.06f, 1.20f, 1.04f}, steel);
    mb.addBoxMinMax({-1.09f, 1.26f, 1.05f}, {1.09f, 1.32f, 1.08f}, trimAmber);
    for (float cx : {-0.62f, 0.62f}) {
        mb.addBoxMinMax({cx - 0.06f, 0.08f, 0.58f}, {cx + 0.06f, 1.18f, 0.70f}, steel);
        // Fuel dispenser pump island
        mb.addBoxMinMax({cx - 0.16f, 0.08f, 0.50f}, {cx + 0.16f, 0.16f, 0.78f}, concrete * 0.9f);
        mb.addBoxMinMax({cx - 0.09f, 0.16f, 0.56f}, {cx + 0.09f, 0.62f, 0.72f}, trimAccent * 1.08f);
        mb.addBoxMinMax({cx - 0.07f, 0.44f, 0.71f}, {cx + 0.07f, 0.56f, 0.74f}, {0.92f, 0.92f, 0.88f});
    }
    mb.upload(mdl);
}

// ═════════════════════════════════════════════════════════════════════
// BOTANICAL TREES — 5 distinct species (bark trunks + alpha-cutout leaf/needle cards!)
// ZERO green plastic spheres or Playmobil cones!
// ═════════════════════════════════════════════════════════════════════

static inline float meshHash(int a, int b) {
    uint32_t n = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + 1442695041u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return (float)((n ^ (n >> 16)) & 0xFFFFu) / 65535.0f;
}

// Species 0: Nordic Spruce / Pine (bark trunk + 24 drooping needle-bough cutout cards -> pineTex)
static void buildSpruceTree(SimpleModel& trunk, SimpleModel& canopy) {
    MeshBuilder tb, cb;
    const glm::vec3 barkBot(0.18f, 0.11f, 0.065f);
    const glm::vec3 barkTop(0.24f, 0.15f, 0.09f);
    tb.addCylinder({0, 0, 0}, 0.115f, 0.028f, 1.98f, 7, barkBot, barkTop, true, false);
    tb.upload(trunk);

    // 6 natural whorl tiers of drooping needle boughs (uses pineTex!)
    struct Tier { float y; float rad; float cardW; float cardH; int count; float droop; };
    const Tier tiers[6] = {
        {0.48f, 0.44f, 0.48f, 0.46f, 5, -0.30f},
        {0.80f, 0.38f, 0.44f, 0.42f, 5, -0.24f},
        {1.10f, 0.31f, 0.38f, 0.38f, 5, -0.18f},
        {1.38f, 0.24f, 0.32f, 0.34f, 4, -0.12f},
        {1.64f, 0.16f, 0.25f, 0.28f, 3, -0.04f},
        {1.88f, 0.04f, 0.18f, 0.26f, 2,  0.40f},
    };
    for (int t = 0; t < 6; ++t) {
        float shade = 0.68f + 0.07f * t;
        glm::vec3 col(0.16f * shade, 0.30f * shade, 0.17f * shade);
        for (int i = 0; i < tiers[t].count; ++i) {
            float r0 = meshHash(t * 17 + i, 1);
            float a = (float)i / tiers[t].count * 6.2831853f + (float)t * 0.72f + (r0 - 0.5f) * 0.35f;
            glm::vec3 outDir(cosf(a), 0.0f, sinf(a));
            glm::vec3 sideDir(-sinf(a), 0.0f, cosf(a));
            glm::vec3 upDir = glm::normalize(outDir * (0.72f - tiers[t].droop * 0.3f) + glm::vec3(0.0f, 0.68f + tiers[t].droop, 0.0f));
            glm::vec3 pos(outDir.x * tiers[t].rad, tiers[t].y + (r0 - 0.5f) * 0.08f, outDir.z * tiers[t].rad);
            cb.addFoliageCard(pos, sideDir, upDir, tiers[t].cardW, tiers[t].cardH, col);
        }
    }
    cb.upload(canopy);
}

// Helper for broadleaf crown made of crossed multi-orientation leaf cluster cards (uses leafTex!)
static void addLeafClusterCloud(MeshBuilder& cb, const glm::vec3& center, float radius,
                                const glm::vec3& colInner, const glm::vec3& colOuter, int seed) {
    // 3 intersecting tilted cards per branch cluster -> rich 3D volume from every viewing angle!
    for (int k = 0; k < 3; ++k) {
        float a = (float)k * 1.0471975f + meshHash(seed, k) * 0.8f;
        float tilt = (meshHash(seed + 13, k) - 0.5f) * 0.75f;
        glm::vec3 rDir = glm::normalize(glm::vec3(cosf(a), tilt * 0.35f, sinf(a)));
        glm::vec3 uDir = glm::normalize(glm::vec3(-sinf(a) * tilt, 1.0f, cosf(a) * tilt));
        glm::vec3 col = glm::mix(colInner, colOuter, 0.35f + 0.65f * meshHash(seed + 31, k));
        cb.addFoliageCard(center + glm::vec3((meshHash(seed, k + 5) - 0.5f) * 0.14f,
                                             (meshHash(seed, k + 9) - 0.5f) * 0.10f,
                                             (meshHash(seed, k + 11) - 0.5f) * 0.14f),
                          rDir, uDir, radius, radius * 0.96f, col);
    }
}

// Species 1: Broadleaf Oak (gnarled branching trunk + 24 oriented oak leaf-cluster cards)
static void buildOakTree(SimpleModel& trunk, SimpleModel& canopy) {
    MeshBuilder tb, cb;
    const glm::vec3 barkBot(0.20f, 0.13f, 0.08f);
    const glm::vec3 barkTop(0.25f, 0.17f, 0.10f);
    tb.addCylinder({0, 0, 0}, 0.155f, 0.088f, 0.86f, 7, barkBot, barkTop, false, false);
    // 5 spreading structural oak limbs
    const glm::vec3 tips[5] = {
        { 0.44f, 1.38f,  0.22f},
        {-0.42f, 1.42f,  0.26f},
        {-0.12f, 1.44f, -0.44f},
        { 0.34f, 1.46f, -0.32f},
        { 0.02f, 1.72f,  0.04f},
    };
    for (int i = 0; i < 5; ++i) {
        tb.addBranch({0.0f, 0.68f, 0.0f}, tips[i], 0.068f, 0.025f, 5, barkBot, barkTop);
    }
    tb.upload(trunk);

    const glm::vec3 cIn (0.14f, 0.28f, 0.09f);
    const glm::vec3 cOut(0.26f, 0.44f, 0.13f);
    for (int i = 0; i < 5; ++i) {
        addLeafClusterCloud(cb, tips[i] + glm::vec3(0.0f, 0.14f, 0.0f), 0.52f, cIn, cOut, 100 + i * 7);
    }
    addLeafClusterCloud(cb, {0.0f, 1.92f, 0.0f}, 0.56f, cIn, cOut * 1.08f, 177);
    addLeafClusterCloud(cb, {-0.26f, 1.66f, -0.14f}, 0.46f, cIn, cOut, 193);
    addLeafClusterCloud(cb, { 0.26f, 1.64f,  0.12f}, 0.46f, cIn, cOut, 211);
    cb.upload(canopy);
}

// Species 2: Silver Birch (white-speckled slender trunk + airy golden-green canopy)
static void buildBirchTree(SimpleModel& trunk, SimpleModel& canopy) {
    MeshBuilder tb, cb;
    // Tagged bright birch bark (>0.72, 0.70, 0.64 triggers black horizontal lenticels in fragment.glsl!)
    const glm::vec3 birchBark(0.84f, 0.82f, 0.76f);
    tb.addCylinder({0, 0, 0}, 0.092f, 0.042f, 1.35f, 7, birchBark * 0.92f, birchBark, false, false);
    const glm::vec3 tips[4] = {
        { 0.28f, 1.82f,  0.16f},
        {-0.26f, 1.88f,  0.18f},
        { 0.04f, 1.92f, -0.28f},
        {-0.04f, 2.24f,  0.02f},
    };
    for (int i = 0; i < 4; ++i) {
        tb.addBranch({0.0f, 1.08f, 0.0f}, tips[i], 0.040f, 0.015f, 5, birchBark, birchBark);
    }
    tb.upload(trunk);

    const glm::vec3 cIn (0.28f, 0.44f, 0.12f);
    const glm::vec3 cOut(0.46f, 0.58f, 0.16f);
    for (int i = 0; i < 4; ++i) {
        addLeafClusterCloud(cb, tips[i] + glm::vec3(0.0f, 0.10f, 0.0f), 0.44f, cIn, cOut, 300 + i * 11);
    }
    addLeafClusterCloud(cb, {0.0f, 1.56f, 0.0f}, 0.42f, cIn, cOut, 355);
    addLeafClusterCloud(cb, {0.0f, 2.38f, 0.0f}, 0.40f, cIn, cOut * 1.08f, 377);
    cb.upload(canopy);
}

// Species 3: Columnar Poplar / Cypress (tall slender roadside windbreak)
static void buildPoplarTree(SimpleModel& trunk, SimpleModel& canopy) {
    MeshBuilder tb, cb;
    const glm::vec3 bark(0.24f, 0.20f, 0.15f);
    tb.addCylinder({0, 0, 0}, 0.10f, 0.032f, 2.25f, 6, bark * 0.85f, bark, true, false);
    tb.upload(trunk);

    const glm::vec3 cIn (0.12f, 0.24f, 0.08f);
    const glm::vec3 cOut(0.22f, 0.36f, 0.12f);
    const float ys[6]  = {0.72f, 1.08f, 1.44f, 1.80f, 2.14f, 2.44f};
    const float rs[6]  = {0.36f, 0.40f, 0.38f, 0.34f, 0.28f, 0.22f};
    for (int i = 0; i < 6; ++i) {
        addLeafClusterCloud(cb, {0.0f, ys[i], 0.0f}, rs[i], cIn, cOut, 410 + i * 13);
    }
    cb.upload(canopy);
}

// Species 4: Autumn Maple / Golden Elm (rich russet, burnt ochre & amber leaf clusters)
static void buildMapleTree(SimpleModel& trunk, SimpleModel& canopy) {
    MeshBuilder tb, cb;
    const glm::vec3 bark(0.21f, 0.14f, 0.09f);
    tb.addCylinder({0, 0, 0}, 0.135f, 0.075f, 0.90f, 7, bark * 0.88f, bark, false, false);
    const glm::vec3 tips[4] = {
        { 0.38f, 1.40f,  0.20f},
        {-0.36f, 1.44f,  0.22f},
        {-0.08f, 1.46f, -0.38f},
        { 0.12f, 1.72f,  0.02f},
    };
    for (int i = 0; i < 4; ++i) {
        tb.addBranch({0.0f, 0.72f, 0.0f}, tips[i], 0.056f, 0.022f, 5, bark, bark);
    }
    tb.upload(trunk);

    // Warm golden-amber & burnt-russet autumn foliage
    const glm::vec3 cIn (0.48f, 0.22f, 0.07f);
    const glm::vec3 cOut(0.74f, 0.44f, 0.11f);
    for (int i = 0; i < 4; ++i) {
        addLeafClusterCloud(cb, tips[i] + glm::vec3(0.0f, 0.12f, 0.0f), 0.48f, cIn, cOut, 510 + i * 9);
    }
    addLeafClusterCloud(cb, {0.0f, 1.88f, 0.0f}, 0.50f, cIn, cOut * 1.06f, 571);
    addLeafClusterCloud(cb, {0.26f, 1.58f, -0.22f}, 0.42f, cIn, cOut, 593);
    cb.upload(canopy);
}

// ═════════════════════════════════════════════════════════════════════
// VEHICLES (4 contoured archetypes facing +X; white panels take per-car paint)
// ═════════════════════════════════════════════════════════════════════

// Vehicle 0: Contoured Sedan (tapered nose, raked windshield & rear glass, chrome grille)
static void buildSedanMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 body(0.95f, 0.95f, 0.95f);
    const glm::vec3 trim(0.14f, 0.14f, 0.15f);
    const glm::vec3 chrome(0.76f, 0.78f, 0.80f);
    const glm::vec3 tire(0.08f, 0.08f, 0.09f);
    const glm::vec3 rim (0.74f, 0.76f, 0.80f);
    const glm::vec3 glass(0.16f, 0.28f, 0.42f);
    const glm::vec3 headLight(1.00f, 0.94f, 0.48f);
    const glm::vec3 tailLight(0.98f, 0.12f, 0.10f);

    // Sculpted lower body tapering cleanly toward nose & tail
    mb.addFrustumBox(0.20f, 0.48f, -1.08f, 1.08f, -0.46f, 0.46f, -1.04f, 1.04f, -0.43f, 0.43f, body, true, true);
    // Gently raked hood
    mb.addFrustumBox(0.46f, 0.53f, 0.36f, 1.04f, -0.42f, 0.42f, 0.38f, 0.98f, -0.39f, 0.39f, body * 0.99f, true, false);
    // Tapered aerodynamic greenhouse cabin
    mb.addFrustumBox(0.48f, 0.80f, -0.64f, 0.48f, -0.42f, 0.42f, -0.42f, 0.24f, -0.35f, 0.35f, body, true, false);
    // Flush raked windshield, rear glass & side glass
    mb.addFrustumBox(0.51f, 0.77f, -0.60f, 0.46f, -0.425f, 0.425f, -0.40f, 0.23f, -0.355f, 0.355f, glass, false, false);
    // Dark roof pillars & side mirrors
    mb.addBox({-0.08f, 0.64f,  0.395f}, {0.03f, 0.13f, 0.015f}, trim);
    mb.addBox({-0.08f, 0.64f, -0.395f}, {0.03f, 0.13f, 0.015f}, trim);
    mb.addBox({ 0.28f, 0.56f,  0.46f}, {0.04f, 0.03f, 0.05f}, body);
    mb.addBox({ 0.28f, 0.56f, -0.46f}, {0.04f, 0.03f, 0.05f}, body);
    // Bumpers, chrome grille & lamps
    mb.addBoxMinMax({ 1.02f, 0.17f, -0.47f}, { 1.13f, 0.31f,  0.47f}, trim);
    mb.addBoxMinMax({-1.13f, 0.17f, -0.47f}, {-1.02f, 0.31f,  0.47f}, trim);
    mb.addBoxMinMax({ 1.03f, 0.33f, -0.24f}, { 1.09f, 0.45f,  0.24f}, chrome);
    mb.addBoxMinMax({ 1.04f, 0.34f,  0.27f}, { 1.10f, 0.44f,  0.42f}, headLight);
    mb.addBoxMinMax({ 1.04f, 0.34f, -0.42f}, { 1.10f, 0.44f, -0.27f}, headLight);
    mb.addBoxMinMax({-1.10f, 0.34f,  0.26f}, {-1.04f, 0.44f,  0.42f}, tailLight);
    mb.addBoxMinMax({-1.10f, 0.34f, -0.42f}, {-1.04f, 0.44f, -0.26f}, tailLight);

    mb.addWheelZ({ 0.68f, 0.21f,  0.45f}, 0.21f, 0.085f, 10, tire, rim);
    mb.addWheelZ({ 0.68f, 0.21f, -0.45f}, 0.21f, 0.085f, 10, tire, rim);
    mb.addWheelZ({-0.68f, 0.21f,  0.45f}, 0.21f, 0.085f, 10, tire, rim);
    mb.addWheelZ({-0.68f, 0.21f, -0.45f}, 0.21f, 0.085f, 10, tire, rim);
    mb.upload(mdl);
}

// Vehicle 1: Contoured Pickup Truck with recessed cargo bed & roll bar
static void buildPickupMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 body(0.95f, 0.95f, 0.95f);
    const glm::vec3 trim(0.14f, 0.14f, 0.15f);
    const glm::vec3 chrome(0.76f, 0.78f, 0.80f);
    const glm::vec3 bedDark(0.16f, 0.16f, 0.18f);
    const glm::vec3 tire(0.08f, 0.08f, 0.09f);
    const glm::vec3 rim (0.74f, 0.76f, 0.80f);
    const glm::vec3 glass(0.16f, 0.28f, 0.42f);
    const glm::vec3 headLight(1.00f, 0.94f, 0.48f);
    const glm::vec3 tailLight(0.98f, 0.12f, 0.10f);

    mb.addBoxMinMax({-1.18f, 0.24f, -0.48f}, {1.16f, 0.44f, 0.48f}, body);
    mb.addFrustumBox(0.44f, 0.62f, 0.44f, 1.16f, -0.48f, 0.48f, 0.44f, 1.12f, -0.45f, 0.45f, body, true, false);
    // Open cargo bed walls + tailgate + liner + roll bar
    mb.addBoxMinMax({-1.18f, 0.44f,  0.41f}, {-0.14f, 0.62f,  0.48f}, body);
    mb.addBoxMinMax({-1.18f, 0.44f, -0.48f}, {-0.14f, 0.62f, -0.41f}, body);
    mb.addBoxMinMax({-1.18f, 0.44f, -0.48f}, {-1.10f, 0.62f,  0.48f}, body);
    mb.addBoxMinMax({-1.10f, 0.42f, -0.41f}, {-0.14f, 0.46f,  0.41f}, bedDark);
    mb.addStrut({-0.22f, 0.62f,  0.40f}, {-0.22f, 0.94f,  0.34f}, 0.025f, trim);
    mb.addStrut({-0.22f, 0.62f, -0.40f}, {-0.22f, 0.94f, -0.34f}, 0.025f, trim);
    mb.addStrut({-0.22f, 0.94f, -0.34f}, {-0.22f, 0.94f,  0.34f}, 0.025f, trim);

    // Tapered cab + wrap-around glass
    mb.addFrustumBox(0.44f, 0.94f, -0.14f, 0.50f, -0.46f, 0.46f, -0.12f, 0.34f, -0.40f, 0.40f, body, true, false);
    mb.addFrustumBox(0.60f, 0.90f, -0.15f, 0.48f, -0.465f, 0.465f, -0.13f, 0.33f, -0.405f, 0.405f, glass, false, false);

    mb.addBoxMinMax({ 1.12f, 0.22f, -0.50f}, { 1.22f, 0.35f,  0.50f}, chrome);
    mb.addBoxMinMax({-1.22f, 0.22f, -0.50f}, {-1.12f, 0.35f,  0.50f}, chrome);
    mb.addBoxMinMax({ 1.13f, 0.39f, -0.27f}, { 1.18f, 0.56f,  0.27f}, trim);
    mb.addBoxMinMax({ 1.13f, 0.42f,  0.30f}, { 1.19f, 0.54f,  0.45f}, headLight);
    mb.addBoxMinMax({ 1.13f, 0.42f, -0.45f}, { 1.19f, 0.54f, -0.30f}, headLight);
    mb.addBoxMinMax({-1.20f, 0.40f,  0.32f}, {-1.15f, 0.56f,  0.46f}, tailLight);
    mb.addBoxMinMax({-1.20f, 0.40f, -0.46f}, {-1.15f, 0.56f, -0.32f}, tailLight);

    mb.addWheelZ({ 0.74f, 0.25f,  0.48f}, 0.25f, 0.10f, 10, tire, rim);
    mb.addWheelZ({ 0.74f, 0.25f, -0.48f}, 0.25f, 0.10f, 10, tire, rim);
    mb.addWheelZ({-0.74f, 0.25f,  0.48f}, 0.25f, 0.10f, 10, tire, rim);
    mb.addWheelZ({-0.74f, 0.25f, -0.48f}, 0.25f, 0.10f, 10, tire, rim);
    mb.upload(mdl);
}

// Vehicle 2: Rural Farm Tractor (huge rear lugged wheels, narrow engine hood, exhaust stack, glass cab)
static void buildTractorMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 body(0.95f, 0.95f, 0.95f); // tinted tractor red/green/amber
    const glm::vec3 chassis(0.14f, 0.14f, 0.15f);
    const glm::vec3 tire(0.08f, 0.08f, 0.09f);
    const glm::vec3 rim(0.82f, 0.74f, 0.24f);  // classic farm-yellow wheel rims!
    const glm::vec3 glass(0.16f, 0.28f, 0.42f);
    const glm::vec3 headLight(1.00f, 0.94f, 0.48f);

    // Heavy iron chassis frame
    mb.addBoxMinMax({-0.82f, 0.28f, -0.26f}, {0.92f, 0.48f, 0.26f}, chassis);
    // Tall slender engine hood tapering forward (+X)
    mb.addFrustumBox(0.46f, 0.96f, -0.02f, 0.94f, -0.25f, 0.25f, 0.02f, 0.88f, -0.20f, 0.20f, body, true, false);
    mb.addBoxMinMax({0.90f, 0.50f, -0.18f}, {0.95f, 0.90f, 0.18f}, chassis);
    // Vertical exhaust smokestack
    mb.addCylinder({0.42f, 0.92f, 0.22f}, 0.032f, 0.032f, 0.56f, 6, chassis, chassis, true, false);
    // Tall operator glass cab + roof
    mb.addBoxMinMax({-0.78f, 0.52f, -0.38f}, {0.02f, 1.44f, 0.38f}, glass);
    mb.addBoxMinMax({-0.84f, 1.42f, -0.44f}, {0.08f, 1.52f, 0.44f}, body);
    // Corner cab pillars
    for (float px : {-0.77f, 0.01f}) for (float pz : {-0.37f, 0.37f}) {
        mb.addBox({px, 0.98f, pz}, {0.03f, 0.46f, 0.03f}, chassis);
    }
    // Wide fenders over giant rear wheels
    mb.addBoxMinMax({-0.88f, 0.86f,  0.34f}, {-0.08f, 0.94f,  0.64f}, body);
    mb.addBoxMinMax({-0.88f, 0.86f, -0.64f}, {-0.08f, 0.94f, -0.34f}, body);
    // Twin work headlights
    mb.addBox({0.92f, 0.72f,  0.26f}, {0.05f, 0.05f, 0.05f}, headLight);
    mb.addBox({0.92f, 0.72f, -0.26f}, {0.05f, 0.05f, 0.05f}, headLight);
    // Huge rear wheels + small front wheels
    mb.addWheelZ({-0.46f, 0.45f,  0.50f}, 0.45f, 0.14f, 12, tire, rim);
    mb.addWheelZ({-0.46f, 0.45f, -0.50f}, 0.45f, 0.14f, 12, tire, rim);
    mb.addWheelZ({ 0.72f, 0.24f,  0.40f}, 0.24f, 0.09f, 10, tire, rim);
    mb.addWheelZ({ 0.72f, 0.24f, -0.40f}, 0.24f, 0.09f, 10, tire, rim);
    mb.upload(mdl);
}

// Vehicle 3: Delivery Box Truck / Cargo Van (tall aluminum cargo box + cab-over front)
static void buildBoxTruckMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 body(0.95f, 0.95f, 0.95f);
    const glm::vec3 boxWhite(0.86f, 0.86f, 0.84f);
    const glm::vec3 trim(0.14f, 0.14f, 0.15f);
    const glm::vec3 tire(0.08f, 0.08f, 0.09f);
    const glm::vec3 rim (0.74f, 0.76f, 0.80f);
    const glm::vec3 glass(0.16f, 0.28f, 0.42f);
    const glm::vec3 headLight(1.00f, 0.94f, 0.48f);
    const glm::vec3 tailLight(0.98f, 0.12f, 0.10f);

    // Steel chassis rail
    mb.addBoxMinMax({-1.38f, 0.24f, -0.46f}, {1.26f, 0.42f, 0.46f}, trim);
    // Tall refrigerated/cargo box on rear (-1.38..0.42)
    mb.addBoxMinMax({-1.38f, 0.42f, -0.56f}, {0.42f, 1.46f, 0.56f}, boxWhite);
    mb.addBoxMinMax({-1.40f, 0.42f, -0.57f}, {0.44f, 0.48f, 0.57f}, trim);
    // Cab-over front cabin (0.46..1.26)
    mb.addFrustumBox(0.42f, 1.18f, 0.46f, 1.28f, -0.50f, 0.50f, 0.48f, 1.16f, -0.46f, 0.46f, body, true, false);
    mb.addFrustumBox(0.72f, 1.12f, 0.54f, 1.24f, -0.505f, 0.505f, 0.54f, 1.15f, -0.465f, 0.465f, glass, false, false);
    // Bumpers, grille & lights
    mb.addBoxMinMax({ 1.22f, 0.24f, -0.52f}, { 1.32f, 0.38f,  0.52f}, trim);
    mb.addBoxMinMax({ 1.23f, 0.44f, -0.28f}, { 1.29f, 0.64f,  0.28f}, trim);
    mb.addBoxMinMax({ 1.24f, 0.46f,  0.32f}, { 1.30f, 0.58f,  0.46f}, headLight);
    mb.addBoxMinMax({ 1.24f, 0.46f, -0.46f}, { 1.30f, 0.58f, -0.32f}, headLight);
    mb.addBoxMinMax({-1.40f, 0.34f,  0.32f}, {-1.35f, 0.46f,  0.48f}, tailLight);
    mb.addBoxMinMax({-1.40f, 0.34f, -0.48f}, {-1.35f, 0.46f, -0.32f}, tailLight);

    mb.addWheelZ({ 0.86f, 0.26f,  0.50f}, 0.26f, 0.11f, 10, tire, rim);
    mb.addWheelZ({ 0.86f, 0.26f, -0.50f}, 0.26f, 0.11f, 10, tire, rim);
    mb.addWheelZ({-0.84f, 0.26f,  0.50f}, 0.26f, 0.13f, 10, tire, rim);
    mb.addWheelZ({-0.84f, 0.26f, -0.50f}, 0.26f, 0.13f, 10, tire, rim);
    mb.upload(mdl);
}

// ═════════════════════════════════════════════════════════════════════
// PROPS, ANIMALS, BIRDS, DEBRIS & BEACON RING
// ═════════════════════════════════════════════════════════════════════

static void buildFenceMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 postCol(0.42f, 0.30f, 0.19f);
    const glm::vec3 railCol(0.50f, 0.37f, 0.24f);
    for (float x : {-1.10f, 0.0f, 1.10f}) {
        mb.addBoxMinMax({x - 0.055f, 0.0f, -0.055f}, {x + 0.055f, 0.68f, 0.055f}, postCol);
    }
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

    mb.addCylinder({0, 0, 0}, 0.095f, 0.062f, 3.40f, 8, wood * 0.85f, wood, true, false);
    mb.addBox({0.0f, 3.16f, 0.0f}, {0.62f, 0.045f, 0.045f}, crossCol);
    mb.addBox({0.0f, 2.86f, 0.0f}, {0.42f, 0.040f, 0.040f}, crossCol);
    mb.addStrut({0.0f, 2.94f, 0.0f}, { 0.32f, 3.14f, 0.0f}, 0.015f, metal);
    mb.addStrut({0.0f, 2.94f, 0.0f}, {-0.32f, 3.14f, 0.0f}, 0.015f, metal);
    for (float ix : {-0.54f, -0.24f, 0.24f, 0.54f}) {
        mb.addCylinder({ix, 3.20f, 0.0f}, 0.032f, 0.022f, 0.08f, 6, insul, insul, true, false);
    }
    mb.addCylinder({0.0f, 2.24f, 0.18f}, 0.13f, 0.13f, 0.36f, 8, metal * 0.9f, metal, true, true);
    mb.upload(mdl);
}

static void buildCowMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 hide(0.92f, 0.90f, 0.85f);
    const glm::vec3 spot(0.18f, 0.15f, 0.13f);
    const glm::vec3 muzzle(0.76f, 0.58f, 0.52f);
    const glm::vec3 horn(0.78f, 0.72f, 0.56f);

    mb.addBox({0.0f, 0.54f, 0.0f}, {0.48f, 0.24f, 0.23f}, hide);
    mb.addBox({-0.08f, 0.62f, 0.0f}, {0.22f, 0.18f, 0.242f}, spot);
    mb.addBox({ 0.24f, 0.58f, 0.0f}, {0.14f, 0.14f, 0.240f}, spot);
    mb.addBox({0.46f, 0.66f, 0.0f}, {0.14f, 0.14f, 0.12f}, hide);
    mb.addBox({0.62f, 0.70f, 0.0f}, {0.15f, 0.12f, 0.12f}, spot);
    mb.addBox({0.76f, 0.64f, 0.0f}, {0.07f, 0.08f, 0.10f}, muzzle);
    mb.addBox({0.58f, 0.79f,  0.14f}, {0.03f, 0.03f, 0.06f}, spot);
    mb.addBox({0.58f, 0.79f, -0.14f}, {0.03f, 0.03f, 0.06f}, spot);
    mb.addStrut({0.60f, 0.81f,  0.09f}, {0.64f, 0.91f,  0.16f}, 0.018f, horn);
    mb.addStrut({0.60f, 0.81f, -0.09f}, {0.64f, 0.91f, -0.16f}, 0.018f, horn);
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

    mb.addSphereLobe({ 0.00f, 0.44f, 0.0f}, {0.36f, 0.24f, 0.25f}, 6, 3, woolShade, wool);
    mb.addSphereLobe({ 0.18f, 0.48f, 0.0f}, {0.22f, 0.20f, 0.22f}, 6, 3, woolShade, wool);
    mb.addSphereLobe({-0.18f, 0.45f, 0.0f}, {0.22f, 0.20f, 0.22f}, 6, 3, woolShade, wool);
    mb.addBox({0.42f, 0.50f, 0.0f}, {0.13f, 0.10f, 0.095f}, face);
    mb.addBox({0.38f, 0.50f,  0.12f}, {0.04f, 0.03f, 0.06f}, face);
    mb.addBox({0.38f, 0.50f, -0.12f}, {0.04f, 0.03f, 0.06f}, face);
    mb.addSphereLobe({0.36f, 0.60f, 0.0f}, {0.08f, 0.06f, 0.08f}, 5, 2, woolShade, wool);
    for (float lx : {-0.20f, 0.20f}) for (float lz : {-0.11f, 0.11f}) {
        mb.addBox({lx, 0.14f, lz}, {0.035f, 0.14f, 0.035f}, face);
    }
    mb.upload(mdl);
}

static void buildBirdMesh(SimpleModel& mdl) {
    MeshBuilder mb;
    const glm::vec3 bodyCol(0.24f, 0.24f, 0.28f);
    const glm::vec3 wingCol(0.18f, 0.19f, 0.23f);

    glm::vec3 nose(0.45f, 0.0f, 0.0f), mid(0.05f, 0.06f, 0.0f), belly(0.05f, -0.05f, 0.0f);
    glm::vec3 sideL(0.05f, 0.01f, 0.08f), sideR(0.05f, 0.01f, -0.08f), tail(-0.42f, 0.02f, 0.0f);
    mb.addTri(nose, mid, sideL, bodyCol, true);
    mb.addTri(nose, sideR, mid, bodyCol, true);
    mb.addTri(tail, sideL, mid, bodyCol, true);
    mb.addTri(tail, mid, sideR, bodyCol, true);
    mb.addTri(nose, sideL, belly, bodyCol * 0.85f, true);
    mb.addTri(nose, belly, sideR, bodyCol * 0.85f, true);
    mb.addTri(tail, {-0.58f, 0.03f, 0.14f}, {-0.58f, 0.03f, -0.14f}, wingCol, true);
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
