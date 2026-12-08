#pragma once

#include "engine/graphics/shader.h"

#include <glm/glm.hpp>

struct Mesh;
struct Scene;
class Camera;

enum PolygonMode : int {
    POLYGON_FILL = 0,
    POLYGON_WIREFRAME = 1,
    POLYGON_POINTS = 2,
};

struct RenderSettings {
    glm::vec3 background{0.05f, 0.05f, 0.08f};
    int polygonMode = POLYGON_FILL;
};

class Renderer {
public:
    bool init(const Mesh* lightMarker);
    void draw(const Scene& scene, const Camera& camera, float aspect) const;

    RenderSettings settings;

private:
    void drawObjects(const Scene& scene, const glm::mat4& view, const glm::mat4& projection, const Camera& camera) const;
    void drawLightMarker(const Scene& scene, const glm::mat4& view, const glm::mat4& projection) const;

    Shader litShader;
    Shader unlitShader;
    const Mesh* lightMarker = nullptr;
};
