#pragma once

#include "cocos2d.h"
#include "core/model/Card.h"
#include <functional>
#include <vector>

namespace spire {

struct CardShowcasePair {
    CardInstance before;
    CardInstance after;
};

/**
 * @brief Reusable visual effects for card upgrades, transforms, deck reshuffles, and pile transitions.
 */
class CardAnimEffects {
public:
    static void playCardUpgradeShowcase(cocos2d::Node* host,
                                        const std::vector<CardShowcasePair>& pairs,
                                        std::function<void()> onComplete = nullptr,
                                        bool fastMode = false);

    static void playCardTransformShowcase(cocos2d::Node* host,
                                          const CardInstance& before,
                                          const CardInstance& after,
                                          std::function<void()> onComplete = nullptr,
                                          bool fastMode = false);

    static void playDeckShuffleEffect(cocos2d::Node* vfxLayer,
                                      const cocos2d::Vec2& discardPos,
                                      const cocos2d::Vec2& drawPos,
                                      int cardCount,
                                      bool fastMode = false,
                                      std::function<void()> onDiscardPulse = nullptr,
                                      std::function<void()> onDrawPulse = nullptr);

    static void playCardFlyBetweenZones(cocos2d::Node* vfxLayer,
                                        const CardInstance& card,
                                        const cocos2d::Vec2& fromPos,
                                        const cocos2d::Vec2& toPos,
                                        bool briefShowcaseAtStart = true,
                                        bool fastMode = false,
                                        std::function<void()> onArrive = nullptr);

    static void playPilePulse(cocos2d::Node* pileBtn,
                              cocos2d::Node* vfxLayer,
                              const cocos2d::Vec2& worldPos,
                              const cocos2d::Color4F& ringColor,
                              const std::string& floatingLabel = "");
};

} // namespace spire
