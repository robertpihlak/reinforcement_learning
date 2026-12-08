#pragma once

#include "engine/assets/asset_cache.h"
#include "engine/core/input.h"
#include "engine/core/window.h"
#include "engine/graphics/camera.h"
#include "engine/graphics/renderer.h"
#include "engine/scene/scene.h"
#include "sandbox/ui/overlay.h"

class Sandbox {
public:
    Sandbox();

    bool init();
    void run();

private:
    bool loadScene();

    void handleInput();
    void update(float dt);
    void draw();
    void setUiMode(bool on);

    Window window;
    Input input;
    Camera camera;
    AssetCache assets;
    Scene scene;
    Renderer renderer;
    Overlay overlay;
    bool uiMode = false;
};
