#include "engine/core/input.h"
#include "engine/core/window.h"

namespace {

bool validKey(int key) {
    return key >= GLFW_KEY_SPACE && key <= GLFW_KEY_LAST;
}

}

void Input::attach(Window& w) {
    window = w.handle();

    glfwSetWindowUserPointer(window, this);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetInputMode(window, GLFW_STICKY_KEYS, GLFW_TRUE);
}

void Input::update() {
    prev = now;
    for (int key = GLFW_KEY_SPACE; key <= GLFW_KEY_LAST; key++)
        now[key] = glfwGetKey(window, key) == GLFW_PRESS;

    glm::dvec2 pos;
    glfwGetCursorPos(window, &pos.x, &pos.y);
    if (firstMouse) {
        lastMouse = pos;
        firstMouse = false;
    }
    mouseMove = glm::vec2(pos - lastMouse);
    lastMouse = pos;

    scrollAmount = (float)scrollPending;
    scrollPending = 0.0;
}

bool Input::held(int key) const {
    return validKey(key) && now[key];
}

bool Input::pressed(int key) const {
    return validKey(key) && now[key] && !prev[key];
}

bool Input::released(int key) const {
    return validKey(key) && !now[key] && prev[key];
}

void Input::resetMouse() {
    firstMouse = true;
}

void Input::scrollCallback(GLFWwindow* window, double, double yOffset) {
    auto* self = static_cast<Input*>(glfwGetWindowUserPointer(window));
    self->scrollPending += yOffset;
}
