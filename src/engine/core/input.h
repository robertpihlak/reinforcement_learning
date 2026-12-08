#pragma once

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

#include <array>

class Window;

class Input {
public:
    Input() = default;

    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    void attach(Window& window);
    void update();

    bool held(int key) const;
    bool pressed(int key) const;
    bool released(int key) const;

    glm::vec2 mouseDelta() const { return mouseMove; }
    float     scroll() const     { return scrollAmount; }

    void resetMouse();

private:
    static void scrollCallback(GLFWwindow* window, double xOffset, double yOffset);

    GLFWwindow* window = nullptr;

    std::array<bool, GLFW_KEY_LAST + 1> now{};
    std::array<bool, GLFW_KEY_LAST + 1> prev{};

    glm::dvec2 lastMouse{0.0};
    bool       firstMouse = true;
    glm::vec2  mouseMove{0.0f};

    double scrollPending = 0.0;
    float  scrollAmount  = 0.0f;
};
