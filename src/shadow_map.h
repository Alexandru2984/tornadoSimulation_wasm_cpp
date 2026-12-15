#pragma once
// =====================================================================
// Directional shadow map (OpenGL 3.3 Core & WebGL 2 / OpenGL ES 3.0)
// =====================================================================

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <iostream>

struct ShadowMap {
    GLuint fbo = 0;
    GLuint depthTex = 0;
    int size = 1024;
    bool ready = false;

    bool init(int resolution) {
        destroy();
        size = resolution;
        glGenFramebuffers(1, &fbo);
        glGenTextures(1, &depthTex);

        glBindTexture(GL_TEXTURE_2D, depthTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0,
                     GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        // GL_NEAREST is guaranteed filterable for depth textures in WebGL 2
        // without needing sampler2DShadow compare mode; shader does 3x3 PCF.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                               GL_TEXTURE_2D, depthTex, 0);
        GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
        glReadBuffer(GL_NONE);

        GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);

        ready = (status == GL_FRAMEBUFFER_COMPLETE);
        if (!ready) {
            std::cerr << "Shadow map FBO incomplete (status 0x" << std::hex << status << std::dec << ")\n";
            destroy();
        }
        return ready;
    }

    void destroy() {
        if (depthTex) { glDeleteTextures(1, &depthTex); depthTex = 0; }
        if (fbo)      { glDeleteFramebuffers(1, &fbo);  fbo = 0; }
        ready = false;
    }

    // Compute a texel-snapped orthographic light-space matrix focused around
    // `focusCenter` so shadow edges never crawl as the camera moves.
    glm::mat4 computeLightSpace(const glm::vec3& focusCenter, float timeOfDay, float halfExtent = 34.0f) const {
        float sunAngle = (timeOfDay - 0.25f) * 6.2831853f;
        glm::vec3 sunDir = glm::normalize(glm::vec3(cosf(sunAngle) * 0.72f, sinf(sunAngle), -0.45f));
        glm::vec3 lightDir;
        if (sunDir.y >= -0.04f) {
            // Clamp low sun elevation slightly so shadows stay crisp and don't stretch to infinity
            lightDir = glm::normalize(glm::vec3(sunDir.x, std::max(sunDir.y, 0.22f), sunDir.z));
        } else {
            lightDir = glm::normalize(glm::vec3(-sunDir.x, std::max(-sunDir.y, 0.30f), -sunDir.z));
        }

        glm::vec3 up(0.0f, 1.0f, 0.0f);
        if (fabsf(glm::dot(lightDir, up)) > 0.98f) up = glm::vec3(0.0f, 0.0f, 1.0f);

        glm::vec3 center(focusCenter.x, 0.0f, focusCenter.z);
        glm::mat4 lightView = glm::lookAt(center + lightDir * 55.0f, center, up);

        // Snap center to shadow-map texel grid in light view space
        float worldUnitsPerTexel = (halfExtent * 2.0f) / (float)std::max(size, 1);
        glm::vec4 lsCenter = lightView * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        float snapX = floorf(lsCenter.x / worldUnitsPerTexel) * worldUnitsPerTexel - lsCenter.x;
        float snapY = floorf(lsCenter.y / worldUnitsPerTexel) * worldUnitsPerTexel - lsCenter.y;
        lightView[3][0] += snapX;
        lightView[3][1] += snapY;

        glm::mat4 lightProj = glm::ortho(-halfExtent, halfExtent, -halfExtent, halfExtent, 2.0f, 130.0f);
        return lightProj * lightView;
    }
};
