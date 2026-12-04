// game_pack.cpp —— Task 3 GamePack 加载器实现
#include "gamepack/game_pack.h"

#include <string>
#include <utility>

bool LoadGamePack(const std::string &root, const IResourceProvider &provider,
                  GamePack &out, std::string &error) {
    std::string raw;
    if (!provider.read(JoinPath(root, "manifest.json"), raw)) {
        error = "cannot read manifest.json";
        return false;
    }
    Manifest manifest;
    if (LoadManifest(raw, manifest, error) != ManifestStatus::Ok) {
        return false;
    }
    GamePack loaded;
    loaded.root = root;
    loaded.manifest = manifest;
    out = loaded;
    error.clear();
    return true;
}

bool LoadGraphFromPack(const GamePack &pack, const IResourceProvider &provider,
                       Graph &out, std::string &error) {
    std::string raw;
    if (!provider.read(JoinPath(pack.root, pack.manifest.entry), raw)) {
        error = "cannot read script: " + pack.manifest.entry;
        return false;
    }
    Graph graph;
    if (LoadGraph(raw, graph) != Status::Ok) {
        error = "invalid script: " + pack.manifest.entry;
        return false;
    }
    out = std::move(graph);
    error.clear();
    return true;
}
