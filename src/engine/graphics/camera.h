#pragma once

#include <glm/glm.hpp>

class Camera {
public:
    Camera();

    void look(glm::vec2 mouseDelta);
    void zoom(float scroll);
    void move(glm::vec3 localDir, float dt);

    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;
    glm::vec3 forward() const { return front; }

    glm::vec3 position{0.0f, 2.0f, 6.0f};
    float fov = 75.0f;
    float speed = 6.0f;
    float sensitivity = 0.1f;
    float zoomStep = 2.0f;

    static constexpr float MIN_FOV = 1.0f;
    static constexpr float MAX_FOV = 120.0f;
    static constexpr float NEAR_PLANE = 0.1f;
    static constexpr float FAR_PLANE = 100.0f;

private:
    void updateVectors();

    float yaw = -90.0f;
    float pitch = -15.0f;

    glm::vec3 front{0.0f, 0.0f, -1.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
};
