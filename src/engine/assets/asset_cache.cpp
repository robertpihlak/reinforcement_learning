#include "engine/assets/asset_cache.h"
#include "engine/assets/obj_loader.h"

AssetCache::~AssetCache() {
    for (auto& [name, m] : meshes)
        destroyMesh(m);
    for (auto& [name, t] : textures)
        destroyTexture(t);
}

const Mesh* AssetCache::loadMesh(const std::string& name, const std::string& path) {
    if (const Mesh* existing = mesh(name))
        return existing;

    MeshData data;
    if (!loadOBJ(path, data))
        return nullptr;

    return &(meshes[name] = uploadMesh(data));
}

const Texture* AssetCache::loadTexture(const std::string& name, const std::string& path) {
    if (const Texture* existing = texture(name))
        return existing;

    Texture t;
    if (!loadTextureFile(path, t))
        return nullptr;

    return &(textures[name] = t);
}

const Mesh* AssetCache::mesh(const std::string& name) const {
    auto it = meshes.find(name);
    return it != meshes.end() ? &it->second : nullptr;
}

const Texture* AssetCache::texture(const std::string& name) const {
    auto it = textures.find(name);
    return it != textures.end() ? &it->second : nullptr;
}
