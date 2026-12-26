#pragma once

#include "cocos2d.h"
#include "core/model/Types.h"
#include <cstdint>
#include <vector>

namespace spire {

class TouchInputField;

class TitleScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();
    bool init() override;
    void update(float dt) override;
    void refreshCharacter() { selectCharacter(selectedClass_); }
    CREATE_FUNC(TitleScene);

private:
    struct Ember {
        cocos2d::DrawNode* node = nullptr;
        float vx = 0.0f;
        float vy = 0.0f;
        float phase = 0.0f;
    };

    void selectCharacter(CharacterClass cls);
    void refreshSeedUi();

    CharacterClass selectedClass_ = CharacterClass::Ironclad;
    std::uint64_t seed_ = 20261208ULL;
    std::string customSeedInput_;
    TouchInputField* seedField_ = nullptr;
    cocos2d::Label* seedLabel_ = nullptr;
    cocos2d::Sprite* heroShowcase_ = nullptr;
    cocos2d::Label* heroNameLabel_ = nullptr;
    cocos2d::Label* heroMetaLabel_ = nullptr;
    cocos2d::Sprite* starterRelicIcon_ = nullptr;
    cocos2d::Label* starterRelicLabel_ = nullptr;
    cocos2d::Label* charDescLabel_ = nullptr;
    cocos2d::Sprite* crestRing_ = nullptr;
    cocos2d::Vec2 ironCrestPos_;
    cocos2d::Vec2 silentCrestPos_;
    cocos2d::Vec2 necroCrestPos_;
    cocos2d::Vec2 regentCrestPos_;
    std::vector<Ember> embers_;
    float elapsedTime_ = 0.0f;

private:
    // Implemented in the interaction layer.
    void handleHomeAction(const std::string& id);
    static void resumeRun();
    void beginRun();
    static void openLobby();
    void showCompendium();
    void openSettings();
    static void quitGame();
    void rerollSeed();
};

} // namespace spire
