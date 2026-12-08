#include "sandbox/sandbox.h"

namespace {

constexpr int WINDOW_WIDTH = 1600;
constexpr int WINDOW_HEIGHT = 900;

glm::vec3 rgb(int r, int g, int b) {
    return glm::vec3(r, g, b) / 255.0f;
}

}

Sandbox::Sandbox()
    : window(WINDOW_WIDTH, WINDOW_HEIGHT, "Sandbox") {}

bool Sandbox::init() {
    if (!window.init())
        return false;

    input.attach(window);

    if (!loadScene())
        return false;

    if (!renderer.init(assets.mesh("cube")))
        return false;

    if (!overlay.init(window, "build/imgui.ini"))
        return false;

    setUiMode(false);
    return true;
}

bool Sandbox::loadScene() {
    const Mesh* cube = assets.loadMesh("cube", "content/models/cube.obj");
    const Mesh* bean = assets.loadMesh("bean", "content/models/bean.obj");
    const Mesh* plane = assets.loadMesh("plane", "content/models/plane.obj");
    if (!cube || !bean || !plane)
        return false;

    const Texture* defaultTexture = assets.loadTexture("texture", "content/textures/texture.jpg");

    scene.spawn("Plane", plane, {0.0f, 0.0f, 0.0f}, glm::vec3(10.0f), rgb(180, 180, 180));
    scene.spawn("Cube", cube, {0.0f, 0.5f, 0.0f}, glm::vec3(0.5f), rgb(200, 150, 80));
    scene.spawn("Bean", bean, {1.0f, 0.5f, 0.0f}, glm::vec3(0.5f), rgb(80, 100, 200));

    for (Object& obj : scene.objects)
        obj.material.texture = defaultTexture;

    return true;
}

void Sandbox::run() {
    while (!window.shouldClose()) {
        window.beginFrame();
        input.update();
        handleInput();
        update(window.deltaTime());
        draw();
        window.endFrame();
    }
}

void Sandbox::handleInput() {
    if (input.pressed(GLFW_KEY_ESCAPE))
        window.close();

    if (!overlay.wantsTextInput()) {
        if (input.pressed(GLFW_KEY_F11))
            window.toggleFullscreen();
        if (input.pressed(GLFW_KEY_C))
            setUiMode(!uiMode);
    }

    if (uiMode)
        return;

    camera.look(input.mouseDelta());
    camera.zoom(input.scroll());

    glm::vec3 dir(0.0f);
    if (input.held(GLFW_KEY_W)) dir.z += 1.0f;
    if (input.held(GLFW_KEY_S)) dir.z -= 1.0f;
    if (input.held(GLFW_KEY_D)) dir.x += 1.0f;
    if (input.held(GLFW_KEY_A)) dir.x -= 1.0f;
    if (input.held(GLFW_KEY_E)) dir.y += 1.0f;
    if (input.held(GLFW_KEY_Q)) dir.y -= 1.0f;
    camera.move(dir, window.deltaTime());
}

void Sandbox::update([[maybe_unused]] float dt) {
}

void Sandbox::draw() {
    renderer.draw(scene, camera, window.aspect());

    overlay.beginFrame();
    overlay.drawScenePanel(scene, renderer.settings, camera);
    overlay.endFrame();
}

void Sandbox::setUiMode(bool on) {
    uiMode = on;
    window.setCursorCaptured(!on);
    input.resetMouse();
    overlay.setMouseEnabled(on);
}
