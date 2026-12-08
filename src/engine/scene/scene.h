#pragma once

#include <glm/glm.hpp>

#include <string>
#include <vector>

struct Mesh;
struct Texture;

struct Transform {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};
    glm::vec3 scale{1.0f};

    glm::mat4 matrix() const;
};

struct Material {
    glm::vec3 color{0.8f};
    const Texture* texture = nullptr;
    bool useTexture = false;
};

struct Light {
    glm::vec3 position{3.0f};
    glm::vec3 color{1.0f};
    float ambient = 0.3f;
    float specular = 0.3f;
    bool visible = true;
};

struct Object {
    std::string name = "Object";
    const Mesh* mesh = nullptr;
    Transform transform;
    Material material;
    bool visible = true;
};

struct Scene {
    std::vector<Object> objects;
    Light light;

    int spawn(const std::string& name, const Mesh* mesh, glm::vec3 position, glm::vec3 scale, glm::vec3 color);
    Object* find(const std::string& name);
};
