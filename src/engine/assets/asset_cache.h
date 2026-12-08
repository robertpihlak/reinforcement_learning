#pragma once

#include "engine/graphics/mesh.h"
#include "engine/graphics/texture.h"

#include <string>
#include <unordered_map>

class AssetCache {
public:
    AssetCache() = default;
    ~AssetCache();

    AssetCache(const AssetCache&) = delete;
    AssetCache& operator=(const AssetCache&) = delete;

    const Mesh* loadMesh(const std::string& name, const std::string& path);
    const Texture* loadTexture(const std::string& name, const std::string& path);

    const Mesh* mesh(const std::string& name) const;
    const Texture* texture(const std::string& name) const;

private:
    std::unordered_map<std::string, Mesh> meshes;
    std::unordered_map<std::string, Texture> textures;
};
