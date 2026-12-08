#include "engine/assets/obj_loader.h"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace {

struct Corner {
    int v = -1;
    int vt = -1;
    int vn = -1;
};

int resolveIndex(int idx, size_t count) {
    if (idx > 0)
        return idx - 1;
    if (idx < 0)
        return (int)count + idx;
    return -1;
}

bool parseCorner(const std::string& token, size_t nv, size_t nvt, size_t nvn, Corner& out) {
    int raw[3] = {0, 0, 0};

    size_t start = 0;
    for (int field = 0; field < 3; field++) {
        size_t slash = token.find('/', start);
        std::string part = token.substr(start, slash == std::string::npos ? std::string::npos : slash - start);

        if (!part.empty()) {
            try {
                raw[field] = std::stoi(part);
            } catch (...) {
                return false;
            }
        }
        if (slash == std::string::npos)
            break;
        start = slash + 1;
    }

    out.v = resolveIndex(raw[0], nv);
    out.vt = resolveIndex(raw[1], nvt);
    out.vn = resolveIndex(raw[2], nvn);

    if (out.v < 0 || out.v >= (int)nv)
        return false;
    if (out.vt >= (int)nvt)
        return false;
    if (out.vn >= (int)nvn)
        return false;
    return true;
}

uint64_t cornerKey(const Corner& c) {
    return ((uint64_t)(c.v + 1) << 42) |
           ((uint64_t)(c.vt + 1) << 21) |
           (uint64_t)(c.vn + 1);
}

}

bool loadOBJ(const std::string& path, MeshData& out) {
    out = MeshData{};

    std::ifstream file(path);
    if (!file) {
        std::cerr << "[OBJ] cannot open '" << path << "' (check the working directory)\n";
        return false;
    }

    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> uvs;
    std::vector<glm::vec3> normals;

    std::unordered_map<uint64_t, unsigned int> vertexLookup;

    std::vector<Corner> face;
    std::vector<unsigned int> faceIndices;
    size_t faceCount = 0;
    size_t skippedFaces = 0;

    std::string line;
    int lineNumber = 0;

    while (std::getline(file, line)) {
        lineNumber++;

        std::istringstream ss(line);
        std::string prefix;
        if (!(ss >> prefix) || prefix[0] == '#')
            continue;

        if (prefix == "v") {
            glm::vec3 p(0.0f);
            ss >> p.x >> p.y >> p.z;
            positions.push_back(p);
        } else if (prefix == "vt") {
            glm::vec2 t(0.0f);
            ss >> t.x >> t.y;
            uvs.push_back(t);
        } else if (prefix == "vn") {
            glm::vec3 n(0.0f);
            ss >> n.x >> n.y >> n.z;
            normals.push_back(n);
        } else if (prefix == "f") {
            face.clear();
            bool ok = true;
            std::string token;

            while (ss >> token) {
                Corner c;
                if (!parseCorner(token, positions.size(), uvs.size(), normals.size(), c)) {
                    ok = false;
                    break;
                }
                face.push_back(c);
            }

            if (!ok || face.size() < 3) {
                std::cerr << "[OBJ] " << path << ":" << lineNumber << " skipping malformed face\n";
                skippedFaces++;
                continue;
            }

            bool faceHasNormals = true;
            for (const Corner& c : face)
                if (c.vn < 0)
                    faceHasNormals = false;

            glm::vec3 flatNormal(0.0f, 1.0f, 0.0f);
            if (!faceHasNormals) {
                glm::vec3 a = positions[face[0].v];
                glm::vec3 b = positions[face[1].v];
                glm::vec3 c = positions[face[2].v];
                glm::vec3 n = glm::cross(b - a, c - a);
                if (glm::length(n) > 1e-12f)
                    flatNormal = glm::normalize(n);
            }

            faceIndices.clear();
            for (const Corner& c : face) {
                if (c.vn >= 0) {
                    auto it = vertexLookup.find(cornerKey(c));
                    if (it != vertexLookup.end()) {
                        faceIndices.push_back(it->second);
                        continue;
                    }
                }

                Vertex vert;
                vert.position = positions[c.v];
                vert.uv = (c.vt >= 0) ? uvs[c.vt] : glm::vec2(0.0f);
                vert.normal = (c.vn >= 0) ? glm::normalize(normals[c.vn]) : flatNormal;

                unsigned int newIndex = (unsigned int)out.vertices.size();
                out.vertices.push_back(vert);
                if (c.vn >= 0)
                    vertexLookup[cornerKey(c)] = newIndex;

                faceIndices.push_back(newIndex);
            }

            for (size_t i = 1; i + 1 < faceIndices.size(); i++) {
                out.indices.push_back(faceIndices[0]);
                out.indices.push_back(faceIndices[i]);
                out.indices.push_back(faceIndices[i + 1]);
            }
            faceCount++;
        }
    }

    if (out.indices.empty()) {
        std::cerr << "[OBJ] '" << path << "' contains no usable faces\n";
        out = MeshData{};
        return false;
    }

    out.boundsMin = out.boundsMax = out.vertices[0].position;
    for (const Vertex& v : out.vertices) {
        out.boundsMin = glm::min(out.boundsMin, v.position);
        out.boundsMax = glm::max(out.boundsMax, v.position);
    }

    std::cout << "[OBJ] loaded '" << path << "': "
              << positions.size() << " v, " << uvs.size() << " vt, " << normals.size() << " vn, "
              << faceCount << " faces -> "
              << out.vertices.size() << " GL vertices, " << out.indices.size() << " indices";
    if (skippedFaces)
        std::cout << " (" << skippedFaces << " faces skipped)";
    std::cout << "\n";

    return true;
}
