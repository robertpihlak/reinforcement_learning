#pragma once

#include <string>

struct GLFWwindow;

class Window {
public:
    Window(int width, int height, std::string title);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool init();

    bool shouldClose() const;
    void close();

    void beginFrame();
    void endFrame();

    float deltaTime() const { return dt; }
    float aspect() const;

    void toggleFullscreen();
    void setCursorCaptured(bool captured);

    GLFWwindow* handle() const { return window; }

private:
    int width;
    int height;
    std::string title;

    GLFWwindow* window = nullptr;
    bool glfwStarted = false;

    double lastTime = 0.0;
    float dt = 0.0f;
    int fbWidth = 0;
    int fbHeight = 0;

    bool fullscreen = false;
    int windowedX = 0;
    int windowedY = 0;
    int windowedW = 0;
    int windowedH = 0;
};
