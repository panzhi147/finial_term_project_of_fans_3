#pragma once
#include "run/logic/core/model/RunState.h"

#include "cocos2d.h"
#include "run/logic/core/model/RunState.h"
#include <functional>

namespace spire {

/**
 * @brief Persistent 56px top HUD bar: Hero, HP, Gold, Floor, Potions, Relics, Map & Deck buttons.
 */
class TopHudBar : public cocos2d::Node {
public:
    static TopHudBar* create(RunState& run);
    bool init(RunState& run);

    void refresh();
    void hidePotionPopup();
    cocos2d::Vec2 potionSlotWorldPos(int slot) const;
    void setOnPotionClicked(std::function<void(int slot)> cb) { onPotionUseRequested_ = std::move(cb); }
    void setOnPotionUseRequested(std::function<void(int slot)> cb) { onPotionUseRequested_ = std::move(cb); }
    void setOnPotionDiscarded(std::function<void()> cb) { onPotionDiscarded_ = std::move(cb); }
    void setOnDeckClicked(std::function<void()> cb) { onDeckClicked_ = std::move(cb); }
    void setOnMapClicked(std::function<void()> cb) { onMapClicked_ = std::move(cb); }
    void setOnPauseClicked(std::function<void()> cb) { onPauseClicked_ = std::move(cb); }

private:
    float potionSlotStep() const;
    void showTooltip(const std::string& text, float worldX);
    void showPotionPopup(int slot);

    RunState* run_ = nullptr;
    cocos2d::Label* hpLabel_ = nullptr;
    cocos2d::Label* goldLabel_ = nullptr;
    cocos2d::Label* floorLabel_ = nullptr;
    cocos2d::Label* deckCountLabel_ = nullptr;
    cocos2d::Label* fullscreenLabel_ = nullptr;
    cocos2d::Node* potionRow_ = nullptr;
    cocos2d::Node* relicRow_ = nullptr;
    cocos2d::Node* tooltipBox_ = nullptr;
    cocos2d::ui::Scale9Sprite* tooltipPanel_ = nullptr;
    cocos2d::Label* tooltipLabel_ = nullptr;
    cocos2d::Node* potionPopup_ = nullptr;
    int openPotionSlot_ = -1;
    int relicPage_ = 0;
    int relicTotalPages_ = 1;

    std::function<void(int)> onPotionUseRequested_;
    std::function<void()> onPotionDiscarded_;
    std::function<void()> onDeckClicked_;
    std::function<void()> onMapClicked_;
    std::function<void()> onPauseClicked_;

private:
    // Implemented in the interaction layer.
    void openMap(float x);
    void openDeck();
    void openPause();
    void switchWindowMode();
    void usePotion(int slot, const PotionDef* def);
    void discardPotion(int slot);
    void selectPotion(int i);
    void previousRelics();
    void nextRelics();
};

} // namespace spire
