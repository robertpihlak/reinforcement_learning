#include "engine/graphics/camera.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

namespace {

const glm::vec3 WORLD_UP(0.0f, 1.0f, 0.0f);

}

Camera::Camera() {
    updateVectors();
}

void Camera::look(glm::vec2 mouseDelta) {
    yaw += mouseDelta.x * sensitivity;
    pitch -= mouseDelta.y * sensitivity;
    pitch = glm::clamp(pitch, -89.0f, 89.0f);
    updateVectors();
}

void Camera::zoom(float scroll) {
    fov = glm::clamp(fov - scroll * zoomStep, MIN_FOV, MAX_FOV);
}

void Camera::move(glm::vec3 localDir, float dt) {
    if (glm::dot(localDir, localDir) == 0.0f)
        return;
    localDir = glm::normalize(localDir);

    glm::vec3 worldDir = right * localDir.x + WORLD_UP * localDir.y + front * localDir.z;
    position += worldDir * speed * dt;
}

glm::mat4 Camera::view() const {
    return glm::lookAt(position, position + front, up);
}

glm::mat4 Camera::projection(float aspect) const {
    return glm::perspective(glm::radians(fov), aspect, NEAR_PLANE, FAR_PLANE);
}

void Camera::updateVectors() {
    glm::vec3 dir;
    dir.x = std::cos(glm::radians(yaw)) * std::cos(glm::radians(pitch));
    dir.y = std::sin(glm::radians(pitch));
    dir.z = std::sin(glm::radians(yaw)) * std::cos(glm::radians(pitch));

    front = glm::normalize(dir);
    right = glm::normalize(glm::cross(front, WORLD_UP));
    up = glm::normalize(glm::cross(right, front));
}
