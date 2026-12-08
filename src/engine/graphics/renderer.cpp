#include "engine/graphics/renderer.h"
#include "engine/graphics/camera.h"
#include "engine/graphics/mesh.h"
#include "engine/graphics/texture.h"
#include "engine/scene/scene.h"

#include <glad/glad.h>
#include <glm/gtc/matrix_transform.hpp>

namespace {

const GLenum POLYGON_MODES[] = {GL_FILL, GL_LINE, GL_POINT};
constexpr float LIGHT_MARKER_SCALE = 0.1f;

}

bool Renderer::init(const Mesh* marker) {
    lightMarker = marker;

    if (!litShader.load("content/shaders/lit.vs", "content/shaders/lit.fs"))
        return false;
    if (!unlitShader.load("content/shaders/unlit.vs", "content/shaders/unlit.fs"))
        return false;

    glEnable(GL_DEPTH_TEST);
    glPointSize(3.0f);
    return true;
}

void Renderer::draw(const Scene& scene, const Camera& camera, float aspect) const {
    int mode = glm::clamp(settings.polygonMode, 0, 2);
    glPolygonMode(GL_FRONT_AND_BACK, POLYGON_MODES[mode]);

    glClearColor(settings.background.r, settings.background.g, settings.background.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const glm::mat4 view = camera.view();
    const glm::mat4 projection = camera.projection(aspect);

    drawObjects(scene, view, projection, camera);
    drawLightMarker(scene, view, projection);

    glBindVertexArray(0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void Renderer::drawObjects(const Scene& scene, const glm::mat4& view, const glm::mat4& projection, const Camera& camera) const {
    litShader.use();
    litShader.setMat4("view", view);
    litShader.setMat4("projection", projection);
    litShader.setVec3("viewPos", camera.position);
    litShader.setVec3("lightPos", scene.light.position);
    litShader.setVec3("lightColor", scene.light.color);
    litShader.setFloat("ambientStrength", scene.light.ambient);
    litShader.setFloat("specularStrength", scene.light.specular);
    litShader.setInt("diffuseTexture", 0);

    for (const Object& obj : scene.objects) {
        if (!obj.visible || !obj.mesh || !obj.mesh->valid())
            continue;

        const Material& mat = obj.material;
        bool textured = mat.useTexture && mat.texture && mat.texture->valid();

        litShader.setMat4("model", obj.transform.matrix());
        litShader.setVec3("objectColor", mat.color);
        litShader.setBool("useTexture", textured);

        if (textured) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, mat.texture->id);
        }

        glBindVertexArray(obj.mesh->VAO);
        glDrawElements(GL_TRIANGLES, obj.mesh->indexCount, GL_UNSIGNED_INT, nullptr);
    }
}

void Renderer::drawLightMarker(const Scene& scene, const glm::mat4& view, const glm::mat4& projection) const {
    if (!scene.light.visible || !lightMarker || !lightMarker->valid())
        return;

    glm::mat4 model = glm::translate(glm::mat4(1.0f), scene.light.position);
    model = glm::scale(model, glm::vec3(LIGHT_MARKER_SCALE));

    unlitShader.use();
    unlitShader.setMat4("view", view);
    unlitShader.setMat4("projection", projection);
    unlitShader.setMat4("model", model);
    unlitShader.setVec3("color", scene.light.color);

    glBindVertexArray(lightMarker->VAO);
    glDrawElements(GL_TRIANGLES, lightMarker->indexCount, GL_UNSIGNED_INT, nullptr);
}
