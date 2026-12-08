#include "engine/scene/scene.h"

#include <glm/gtc/matrix_transform.hpp>

#include <iostream>

glm::mat4 Transform::matrix() const {
    glm::mat4 m(1.0f);
    m = glm::translate(m, position);
    m = glm::rotate(m, glm::radians(rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, scale);
    return m;
}

int Scene::spawn(const std::string& name, const Mesh* mesh, glm::vec3 position, glm::vec3 scale, glm::vec3 color) {
    if (!mesh) {
        std::cerr << "[Scene] not spawning '" << name << "': no mesh\n";
        return -1;
    }

    Object obj;
    obj.name = name;
    obj.mesh = mesh;
    obj.transform.position = position;
    obj.transform.scale = scale;
    obj.material.color = color;

    objects.push_back(obj);
    return (int)objects.size() - 1;
}

Object* Scene::find(const std::string& name) {
    for (Object& obj : objects)
        if (obj.name == name)
            return &obj;
    return nullptr;
}
