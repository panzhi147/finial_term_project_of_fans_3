#pragma once

#include "cocos2d.h"
#include "core/model/CombatEngine.h"
#include "core/model/GameEvents.h"
#include "run/rendering/ui/CardNode.h"
#include <functional>
#include <unordered_map>
#include <vector>

namespace spire {

/**
 * @brief Curved fan layout for player's hand with smooth hover spread, drag-to-play, and pile transitions.
 */
class HandView : public cocos2d::Node {
public:
    static HandView* create();
    bool init() override;

    void syncWithEngine(const CombatEngine& engine, const Monster* hoveredTarget, PlayerId actorId = PlayerId(1));
    void updateLayout(float dt);

    CardNode* hitTestCard(const cocos2d::Vec2& worldPos) const;
    CardNode* findCardNode(CardInstanceId uid) const;

    void setHoveredCard(CardInstanceId uid);
    void setSelectedCard(CardInstanceId uid);
    CardInstanceId hoveredCard() const noexcept { return hoveredUid_; }
    CardInstanceId selectedCard() const noexcept { return selectedUid_; }
    void setDraggedCard(CardInstanceId uid, const cocos2d::Vec2& worldPos);
    void clearDrag();

    void setPileWorldPositions(const cocos2d::Vec2& drawPos,
                               const cocos2d::Vec2& discardPos,
                               const cocos2d::Vec2& exhaustPos);
    void setOnCardDepartedZone(std::function<void(CardZone)> cb) { onCardDepartedZone_ = std::move(cb); }
    void setFastMode(bool fast) noexcept { fastMode_ = fast; }

    void queueIncomingCardAnim(CardInstanceId uid,
                               CardZone sourceZone,
                               int batchIndex,
                               int batchTotal,
                               float extraDelay = 0.0f);

    void animateAndDetachPlayedCard(CardInstanceId uid,
                                      const cocos2d::Vec2& targetWorldPos,
                                      bool isExhaust,
                                      bool isPower,
                                      cocos2d::Node* vfxLayer,
                                      std::function<void()> onArrivePile = nullptr);

    void animateAndDetachCardToPile(CardInstanceId uid,
                                      CardZone targetZone,
                                      int batchIndex,
                                      int batchTotal,
                                      cocos2d::Node* vfxLayer,
                                      std::function<void()> onArrivePile = nullptr);

private:
    struct IncomingAnimHint {
        CardZone sourceZone = CardZone::DrawPile;
        int batchIndex = 0;
        int batchTotal = 1;
        float extraDelay = 0.0f;
    };

    struct SlotState {
        CardNode* node = nullptr;
        cocos2d::Vec2 targetPos;
        float targetRot = 0.0f;
        float targetScale = 0.62f;
        int zOrder = 0;

        bool animatingArrival = false;
        bool arrivalStarted = false;
        float arrivalDelay = 0.0f;
        float arrivalElapsed = 0.0f;
        float arrivalDuration = 0.30f;
        cocos2d::Vec2 arrivalStart;
        cocos2d::Vec2 arrivalCtrl;
        float arrivalStartRot = -34.0f;
        float arrivalStartScale = 0.18f;
        CardZone arrivalSourceZone = CardZone::DrawPile;
    };

    void recomputeTargets();

    std::vector<SlotState> slots_;
    std::unordered_map<std::uint32_t, IncomingAnimHint> pendingIncoming_;
    CardInstanceId hoveredUid_;
    CardInstanceId selectedUid_;
    CardInstanceId draggedUid_;
    cocos2d::Vec2 dragWorldPos_;

    cocos2d::Vec2 drawWorldPos_{64.0f, 72.0f};
    cocos2d::Vec2 discardWorldPos_{1216.0f, 72.0f};
    cocos2d::Vec2 exhaustWorldPos_{1216.0f, 142.0f};
    std::function<void(CardZone)> onCardDepartedZone_;
    bool fastMode_ = false;
};

} // namespace spire
