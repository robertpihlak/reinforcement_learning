#pragma once

#include <glad/glad.h>

#include <string>

struct Texture {
    GLuint id = 0;
    int width = 0;
    int height = 0;

    bool valid() const { return id != 0; }
};

bool loadTextureFile(const std::string& path, Texture& out);
void destroyTexture(Texture& texture);
