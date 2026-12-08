#include "sandbox/ui/overlay.h"

#include "engine/core/window.h"
#include "engine/graphics/camera.h"
#include "engine/graphics/renderer.h"
#include "engine/scene/scene.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <glm/gtc/type_ptr.hpp>

Overlay::~Overlay() {
    if (!initialized)
        return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

bool Overlay::init(Window& window, std::string path) {
    iniPath = std::move(path);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = iniPath.c_str();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();

    if (!ImGui_ImplGlfw_InitForOpenGL(window.handle(), true)) {
        ImGui::DestroyContext();
        return false;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 330")) {
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    initialized = true;
    return true;
}

void Overlay::beginFrame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void Overlay::endFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void Overlay::setMouseEnabled(bool enabled) {
    ImGuiIO& io = ImGui::GetIO();
    if (enabled)
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    else
        io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
}

bool Overlay::wantsTextInput() const {
    return ImGui::GetIO().WantTextInput;
}

void Overlay::drawScenePanel(Scene& scene, RenderSettings& settings, Camera& camera) {
    ImGui::Begin("Sandbox  |  C: toggle mouse  |  F11: fullscreen  |  Esc: quit");

    ImGui::Text("%.1f fps (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);

    drawRenderSection(settings);
    drawLightSection(scene);
    drawObjectSection(scene);
    drawCameraSection(camera);

    ImGui::End();
}

void Overlay::drawRenderSection(RenderSettings& settings) {
    if (!ImGui::CollapsingHeader("Render", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    ImGui::ColorEdit3("background", glm::value_ptr(settings.background));
    ImGui::Combo("polygon mode", &settings.polygonMode, "Fill\0Wireframe\0Points\0");
}

void Overlay::drawLightSection(Scene& scene) {
    if (!ImGui::CollapsingHeader("Light", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    Light& light = scene.light;
    ImGui::Checkbox("show marker", &light.visible);
    ImGui::DragFloat3("light position", glm::value_ptr(light.position), 0.1f);
    ImGui::ColorEdit3("light color", glm::value_ptr(light.color));
    ImGui::DragFloat("ambient", &light.ambient, 0.01f, 0.0f, 2.0f);
    ImGui::DragFloat("specular", &light.specular, 0.01f, 0.0f, 2.0f);
}

void Overlay::drawObjectSection(Scene& scene) {
    if (!ImGui::CollapsingHeader("Objects", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    if (scene.objects.empty()) {
        ImGui::TextUnformatted("No objects in scene.");
        return;
    }

    selected = glm::clamp(selected, 0, (int)scene.objects.size() - 1);

    if (ImGui::BeginCombo("object", scene.objects[selected].name.c_str())) {
        for (int i = 0; i < (int)scene.objects.size(); i++) {
            ImGui::PushID(i);
            if (ImGui::Selectable(scene.objects[i].name.c_str(), selected == i))
                selected = i;
            if (selected == i)
                ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    Object& obj = scene.objects[selected];

    ImGui::Checkbox("visible", &obj.visible);
    ImGui::DragFloat3("position", glm::value_ptr(obj.transform.position), 0.05f);
    ImGui::SliderFloat3("rotation", glm::value_ptr(obj.transform.rotation), 0.0f, 360.0f);
    ImGui::DragFloat3("scale", glm::value_ptr(obj.transform.scale), 0.05f, 0.01f, 100.0f);
    ImGui::ColorEdit3("color", glm::value_ptr(obj.material.color));

    ImGui::BeginDisabled(obj.material.texture == nullptr);
    ImGui::Checkbox("use texture", &obj.material.useTexture);
    ImGui::EndDisabled();

    if (ImGui::Button("apply material to all"))
        for (Object& other : scene.objects)
            other.material = obj.material;
}

void Overlay::drawCameraSection(Camera& camera) {
    if (!ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    ImGui::Text("position (%.2f, %.2f, %.2f)", camera.position.x, camera.position.y, camera.position.z);
    ImGui::SliderFloat("fov", &camera.fov, Camera::MIN_FOV, Camera::MAX_FOV);
    ImGui::SliderFloat("speed", &camera.speed, 1.0f, 30.0f);
    ImGui::SliderFloat("sensitivity", &camera.sensitivity, 0.01f, 1.0f);
}
