#include "engine/core/window.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <iostream>

Window::Window(int width, int height, std::string title)
    : width(width), height(height), title(std::move(title)) {}

Window::~Window() {
    if (window)
        glfwDestroyWindow(window);
    if (glfwStarted)
        glfwTerminate();
}

bool Window::init() {
    glfwSetErrorCallback([](int code, const char* message) {
        std::cerr << "[GLFW] error " << code << ": " << message << "\n";
    });

    if (!glfwInit())
        return false;
    glfwStarted = true;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    if (!window)
        return false;

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "[GL] failed to load OpenGL functions\n";
        return false;
    }

    std::cout << "[GL] " << (const char*)glGetString(GL_VERSION)
              << " | " << (const char*)glGetString(GL_RENDERER) << "\n";

    lastTime = glfwGetTime();
    return true;
}

bool Window::shouldClose() const {
    return glfwWindowShouldClose(window);
}

void Window::close() {
    glfwSetWindowShouldClose(window, GLFW_TRUE);
}

void Window::beginFrame() {
    glfwPollEvents();

    double now = glfwGetTime();
    dt = (float)(now - lastTime);
    lastTime = now;

    glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
    glViewport(0, 0, fbWidth, fbHeight);
}

void Window::endFrame() {
    glfwSwapBuffers(window);
}

float Window::aspect() const {
    if (fbHeight == 0)
        return 1.0f;
    return (float)fbWidth / (float)fbHeight;
}

void Window::setCursorCaptured(bool captured) {
    glfwSetInputMode(window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
}

void Window::toggleFullscreen() {
    fullscreen = !fullscreen;

    if (fullscreen) {
        glfwGetWindowPos(window, &windowedX, &windowedY);
        glfwGetWindowSize(window, &windowedW, &windowedH);

        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = glfwGetVideoMode(monitor);
        glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(window, nullptr, windowedX, windowedY, windowedW, windowedH, 0);
    }
}
