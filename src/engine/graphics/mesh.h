#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <vector>

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;

    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};
};

struct Mesh {
    GLuint VAO = 0;
    GLuint VBO = 0;
    GLuint EBO = 0;
    GLsizei indexCount = 0;

    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};

    bool valid() const { return VAO != 0 && indexCount > 0; }
    glm::vec3 size() const { return boundsMax - boundsMin; }
};

Mesh uploadMesh(const MeshData& data);
void destroyMesh(Mesh& mesh);
