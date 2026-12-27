#pragma once

#include "cocos2d.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace spire {

struct SpriteClipSpec {
    int start = 0;
    int count = 1;
    float fps = 12.0f;
    bool loop = true;
    bool pingPong = false;
    int hitFrame = 0;
    std::string texturePath;
    int cols = 0;
    int rows = 0;
    float frameW = 0.0f;
    float frameH = 0.0f;
};

struct ActorAnimSpec {
    std::string key;
    std::string texturePath;
    int cols = 6;
    int rows = 3;
    float frameW = 256.0f;
    float frameH = 256.0f;
    std::unordered_map<std::string, SpriteClipSpec> clips;
};

struct VfxAnimSpec {
    std::string key;
    std::string texturePath;
    int cols = 6;
    int rows = 1;
    float frameW = 224.0f;
    float frameH = 224.0f;
    float fps = 26.0f;
    int count = 6;
    bool additive = true;
};

class SpriteAnimLibrary {
public:
    static SpriteAnimLibrary& instance();

    void reload();
    const ActorAnimSpec* findActor(const std::string& spriteKey) const;
    const VfxAnimSpec* findVfx(const std::string& vfxKey) const;

    cocos2d::SpriteFrame* buildIdleFrame(const ActorAnimSpec& spec) const;
    cocos2d::ActionInterval* buildClipAction(const ActorAnimSpec& spec,
                                             const std::string& clipName,
                                             float speedScale = 1.0f) const;

    // Spawns either a loaded Sprite-sheet VFX or a high-contrast elemental procedural VFX fallback.
    void spawnVfxOnce(const std::string& vfxKey,
                      cocos2d::Node* parent,
                      const cocos2d::Vec2& pos,
                      int zOrder = 22,
                      float scale = 1.0f,
                      bool flipX = false,
                      const cocos2d::Color3B& tint = cocos2d::Color3B::WHITE) const;

private:
    SpriteAnimLibrary() = default;
    void ensureLoaded() const;

    mutable bool loaded_ = false;
    mutable std::unordered_map<std::string, ActorAnimSpec> actors_;
    mutable std::unordered_map<std::string, VfxAnimSpec> vfx_;
};

} // namespace spire
