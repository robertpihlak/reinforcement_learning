#include "engine/graphics/shader.h"

#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <iostream>
#include <sstream>

namespace {

bool readFile(const std::string& path, std::string& out) {
    std::ifstream file(path);
    if (!file) {
        std::cerr << "[Shader] cannot open '" << path << "' (check the working directory)\n";
        return false;
    }
    std::stringstream ss;
    ss << file.rdbuf();
    out = ss.str();
    return true;
}

GLuint compileStage(GLenum type, const std::string& source, const std::string& path) {
    GLuint shader = glCreateShader(type);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::cerr << "[Shader] compile error in '" << path << "':\n" << log << "\n";
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

}

Shader::~Shader() {
    if (id)
        glDeleteProgram(id);
}

bool Shader::load(const std::string& vertexPath, const std::string& fragmentPath) {
    std::string vertexSource;
    std::string fragmentSource;
    if (!readFile(vertexPath, vertexSource) || !readFile(fragmentPath, fragmentSource))
        return false;

    GLuint vs = compileStage(GL_VERTEX_SHADER, vertexSource, vertexPath);
    GLuint fs = compileStage(GL_FRAGMENT_SHADER, fragmentSource, fragmentPath);
    if (!vs || !fs) {
        glDeleteShader(vs);
        glDeleteShader(fs);
        return false;
    }

    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::cerr << "[Shader] link error ('" << vertexPath << "' + '" << fragmentPath << "'):\n" << log << "\n";
        glDeleteProgram(program);
        return false;
    }

    if (id)
        glDeleteProgram(id);
    id = program;
    uniformCache.clear();
    return true;
}

void Shader::use() const {
    glUseProgram(id);
}

GLint Shader::location(const std::string& name) const {
    auto it = uniformCache.find(name);
    if (it != uniformCache.end())
        return it->second;

    GLint loc = glGetUniformLocation(id, name.c_str());
    uniformCache[name] = loc;
    return loc;
}

void Shader::setBool(const std::string& name, bool value) const {
    glUniform1i(location(name), (int)value);
}

void Shader::setInt(const std::string& name, int value) const {
    glUniform1i(location(name), value);
}

void Shader::setFloat(const std::string& name, float value) const {
    glUniform1f(location(name), value);
}

void Shader::setVec3(const std::string& name, const glm::vec3& value) const {
    glUniform3fv(location(name), 1, glm::value_ptr(value));
}

void Shader::setMat4(const std::string& name, const glm::mat4& value) const {
    glUniformMatrix4fv(location(name), 1, GL_FALSE, glm::value_ptr(value));
}
