#pragma once

#include <string>

class Window;
class Camera;
struct Scene;
struct RenderSettings;

class Overlay {
public:
    Overlay() = default;
    ~Overlay();

    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    bool init(Window& window, std::string iniPath);

    void beginFrame();
    void endFrame();

    void setMouseEnabled(bool enabled);
    bool wantsTextInput() const;

    void drawScenePanel(Scene& scene, RenderSettings& settings, Camera& camera);

private:
    void drawRenderSection(RenderSettings& settings);
    void drawLightSection(Scene& scene);
    void drawObjectSection(Scene& scene);
    void drawCameraSection(Camera& camera);

    std::string iniPath;
    bool initialized = false;
    int selected = 0;
};
