#include "battle/rendering/ui/HandView.h"
#include <algorithm>
#include <cmath>
#include <memory>

USING_NS_CC;

namespace spire {

HandView* HandView::create() {
    auto* view = new (std::nothrow) HandView();
    if (view && view->init()) {
        view->autorelease();
        return view;
    }
    delete view;
    return nullptr;
}

bool HandView::init() {
    if (!Node::init()) return false;
    setContentSize(Size(1280.0f, 260.0f));
    setAnchorPoint(Vec2::ZERO);
    return true;
}

void HandView::setPileWorldPositions(const Vec2& drawPos, const Vec2& discardPos, const Vec2& exhaustPos) {
    drawWorldPos_ = drawPos;
    discardWorldPos_ = discardPos;
    exhaustWorldPos_ = exhaustPos;
}

void HandView::queueIncomingCardAnim(CardInstanceId uid,
                                     CardZone sourceZone,
                                     int batchIndex,
                                     int batchTotal,
                                     float extraDelay) {
    if (!uid.isValid()) return;
    pendingIncoming_[uid.value()] = IncomingAnimHint{sourceZone, batchIndex, batchTotal, extraDelay};
}

void HandView::syncWithEngine(const CombatEngine& engine, const Monster* hoveredTarget, PlayerId actorId) {
    const auto& hand = engine.handOf(actorId);
    const Player* actorPtr = const_cast<CombatEngine&>(engine).findPlayer(actorId);
    const Player& actor = actorPtr ? *actorPtr : engine.player();
    const bool turnEnded = engine.isPlayerTurnReady(actorId);
    const float spd = fastMode_ ? 0.58f : 1.0f;

    // Preserve existing CardNodes by CardInstanceId so hovering/aiming never jumps cards back to spawn
    std::vector<SlotState> nextSlots;
    nextSlots.reserve(hand.size());

    auto takeExisting = [&](CardInstanceId uid) -> std::pair<CardNode*, SlotState> {
        for (auto it = slots_.begin(); it != slots_.end(); ++it) {
            if (it->node && it->node->cardUid() == uid) {
                SlotState preserved = *it;
                CardNode* found = it->node;
                slots_.erase(it);
                return {found, preserved};
            }
        }
        return {nullptr, SlotState{}};
    };

    int defaultNewIdx = 0;
    for (const auto& card : hand) {
        const int dmg = engine.previewDamageFor(actorId, card, hoveredTarget);
        const int blk = engine.previewBlockFor(actorId, card);
        const bool canInput = (engine.phase() == CombatPhase::PlayerInput) &&
                              !engine.hasAnyPendingCardChoice() &&
                              !turnEnded &&
                              actor.isAlive();
        const int effCost = engine.effectiveCardCostFor(actor, card);
        const int sCost = card.starCost();
        const bool blockedByRinging = engine.isRestrictedByRinging(actorId);
        const bool blockedByChoker = engine.isRestrictedByVelvetChoker(actorId);
        const bool affordable = card.isPlayableType() && !blockedByRinging && !blockedByChoker &&
                                (card.isXCost() ? (actor.energy >= 0) : (actor.energy >= effCost)) &&
                                (actor.stars >= sCost);
        const bool playable = affordable && canInput;
        const bool showRedCost = !card.isPlayableType() || blockedByRinging || blockedByChoker ||
                                 (!card.isXCost() && actor.energy < effCost) ||
                                 (actor.stars < sCost);

        auto [node, slot] = takeExisting(card.uid);
        if (node) {
            node->refresh(card, dmg, blk, playable, showRedCost, effCost);
        } else {
            IncomingAnimHint hint;
            auto hintIt = pendingIncoming_.find(card.uid.value());
            if (hintIt != pendingIncoming_.end()) {
                hint = hintIt->second;
                pendingIncoming_.erase(hintIt);
            } else {
                hint.sourceZone = CardZone::DrawPile;
                hint.batchIndex = defaultNewIdx++;
                hint.batchTotal = 1;
                hint.extraDelay = 0.0f;
            }

            Vec2 startWorld = drawWorldPos_;
            float startRot = -34.0f;
            float startScale = 0.18f;
            float flyDur = 0.30f * spd;
            if (hint.sourceZone == CardZone::DiscardPile) {
                startWorld = discardWorldPos_;
                startRot = 34.0f;
            } else if (hint.sourceZone == CardZone::Generated) {
                startWorld = Vec2(430.0f, 340.0f);
                startRot = 0.0f;
                startScale = 0.34f;
                flyDur = 0.28f * spd;
            }
            const Vec2 startLocal = convertToNodeSpace(startWorld);

            node = CardNode::create(card, dmg, blk, playable, showRedCost);
            node->refresh(card, dmg, blk, playable, showRedCost, effCost);
            node->setPosition(startLocal);
            node->setScale(startScale);
            node->setRotation(startRot);
            node->setOpacity(110);
            const float delay = std::max(0.0f, hint.extraDelay + static_cast<float>(hint.batchIndex) * 0.06f * spd);
            node->setVisible(delay <= 0.001f);
            addChild(node, 1);

            slot = SlotState{};
            slot.node = node;
            slot.animatingArrival = true;
            slot.arrivalStarted = (delay <= 0.001f);
            slot.arrivalDelay = delay;
            slot.arrivalElapsed = 0.0f;
            slot.arrivalDuration = std::max(0.14f, flyDur);
            slot.arrivalStart = startLocal;
            slot.arrivalCtrl = startLocal + Vec2(hint.sourceZone == CardZone::DiscardPile ? -160.0f : 140.0f, 175.0f);
            slot.arrivalStartRot = startRot;
            slot.arrivalStartScale = startScale;
            slot.arrivalSourceZone = hint.sourceZone;
            if (slot.arrivalStarted && onCardDepartedZone_) {
                onCardDepartedZone_(slot.arrivalSourceZone);
            }
        }
        nextSlots.push_back(slot);
    }

    // Remove cards no longer in hand
    for (auto& leftover : slots_) {
        if (leftover.node) {
            leftover.node->removeFromParent();
        }
    }
    slots_ = std::move(nextSlots);

    auto existsInHand = [&](CardInstanceId uid) {
        if (!uid.isValid()) return false;
        for (const auto& s : slots_) {
            if (s.node && s.node->cardUid() == uid) return true;
        }
        return false;
    };
    if (!existsInHand(hoveredUid_)) hoveredUid_ = CardInstanceId::invalid();
    if (!existsInHand(selectedUid_)) selectedUid_ = CardInstanceId::invalid();
    if (!existsInHand(draggedUid_)) draggedUid_ = CardInstanceId::invalid();

    recomputeTargets();

    // Update control point with actual fan destination for smooth draw arc
    for (auto& s : slots_) {
        if (s.animatingArrival) {
            const float peakY = std::max(s.arrivalStart.y, s.targetPos.y) + 150.0f;
            s.arrivalCtrl = Vec2((s.arrivalStart.x + s.targetPos.x) * 0.5f, peakY);
        }
    }
}

void HandView::setHoveredCard(CardInstanceId uid) {
    if (hoveredUid_ == uid) return;
    hoveredUid_ = uid;
    recomputeTargets();
}

void HandView::setSelectedCard(CardInstanceId uid) {
    if (selectedUid_ == uid) return;
    selectedUid_ = uid;
    recomputeTargets();
}

void HandView::setDraggedCard(CardInstanceId uid, const Vec2& worldPos) {
    draggedUid_ = uid;
    dragWorldPos_ = worldPos;
    recomputeTargets();
}

void HandView::animateAndDetachPlayedCard(CardInstanceId uid,
                                              const Vec2& targetWorldPos,
                                              bool isExhaust,
                                              bool isPower,
                                              Node* vfxLayer,
                                              std::function<void()> onArrivePile) {
    if (!vfxLayer) return;
    const float spd = fastMode_ ? 0.58f : 1.0f;
    for (auto it = slots_.begin(); it != slots_.end(); ++it) {
        CardNode* node = it->node;
        if (!node || node->cardUid() != uid) continue;

        const Vec2 worldPos = node->getParent()->convertToWorldSpace(node->getPosition());
        const Vec2 startPos = vfxLayer->convertToNodeSpace(worldPos);
        const float curRot = node->getRotation();
        const float curScale = node->getScale();

        node->retain();
        node->removeFromParentAndCleanup(false);
        slots_.erase(it);

        if (hoveredUid_ == uid) hoveredUid_ = CardInstanceId::invalid();
        if (selectedUid_ == uid) selectedUid_ = CardInstanceId::invalid();
        if (draggedUid_ == uid) draggedUid_ = CardInstanceId::invalid();
        recomputeTargets();

        node->setVisible(true);
        node->setOpacity(255);
        node->setPosition(startPos);
        node->setRotation(curRot);
        node->setScale(curScale);
        node->setHoveredState(true);
        vfxLayer->addChild(node, 10);
        node->release();

        const Vec2 focusPos = startPos.lerp(vfxLayer->convertToNodeSpace(targetWorldPos), 0.55f);
        auto arriveCb = std::make_shared<std::function<void()>>(std::move(onArrivePile));

        FiniteTimeAction* finishAct = nullptr;
        if (isPower) {
            finishAct = Spawn::create(
                EaseQuadraticActionOut::create(MoveBy::create(0.24f * spd, Vec2(0.0f, 70.0f))),
                ScaleTo::create(0.24f * spd, 1.02f),
                FadeOut::create(0.24f * spd),
                nullptr);
        } else {
            const Vec2 destWorld = isExhaust ? exhaustWorldPos_ : discardWorldPos_;
            const Vec2 destLocal = vfxLayer->convertToNodeSpace(destWorld);
            ccBezierConfig cfg;
            const float highY = std::max(focusPos.y, destLocal.y) + 120.0f;
            cfg.controlPoint_1 = Vec2(focusPos.x + (destLocal.x - focusPos.x) * 0.35f, highY);
            cfg.controlPoint_2 = Vec2(focusPos.x + (destLocal.x - focusPos.x) * 0.72f, highY);
            cfg.endPosition = destLocal;
            const float dur = (isExhaust ? 0.24f : 0.22f) * spd;
            finishAct = Sequence::create(
                Spawn::create(
                    EaseQuadraticActionIn::create(BezierTo::create(dur, cfg)),
                    RotateBy::create(dur, isExhaust ? 210.0f : 165.0f),
                    ScaleTo::create(dur, isExhaust ? 0.16f : 0.18f),
                    Sequence::create(DelayTime::create(dur * 0.55f), FadeOut::create(dur * 0.45f), nullptr),
                    nullptr),
                CallFunc::create([arriveCb]() {
                    if (*arriveCb) (*arriveCb)();
                }),
                nullptr);
        }

        node->runAction(Sequence::create(
            Spawn::create(
                EaseExponentialOut::create(MoveTo::create(0.16f * spd, focusPos)),
                RotateTo::create(0.16f * spd, 0.0f),
                ScaleTo::create(0.16f * spd, 0.84f),
                nullptr),
            finishAct,
            RemoveSelf::create(),
            nullptr));
        return;
    }
}

void HandView::animateAndDetachCardToPile(CardInstanceId uid,
                                            CardZone targetZone,
                                            int batchIndex,
                                            int batchTotal,
                                            Node* vfxLayer,
                                            std::function<void()> onArrivePile) {
    if (!vfxLayer) return;
    const float spd = fastMode_ ? 0.58f : 1.0f;
    for (auto it = slots_.begin(); it != slots_.end(); ++it) {
        CardNode* node = it->node;
        if (!node || node->cardUid() != uid) continue;

        const Vec2 worldPos = node->getParent()->convertToWorldSpace(node->getPosition());
        const Vec2 startPos = vfxLayer->convertToNodeSpace(worldPos);
        const float curRot = node->getRotation();
        const float curScale = node->getScale();

        node->retain();
        node->removeFromParentAndCleanup(false);
        slots_.erase(it);

        if (hoveredUid_ == uid) hoveredUid_ = CardInstanceId::invalid();
        if (selectedUid_ == uid) selectedUid_ = CardInstanceId::invalid();
        if (draggedUid_ == uid) draggedUid_ = CardInstanceId::invalid();
        recomputeTargets();

        node->setVisible(true);
        node->setOpacity(255);
        node->setPosition(startPos);
        node->setRotation(curRot);
        node->setScale(curScale);
        node->setHighlighted(false);
        vfxLayer->addChild(node, 12 + batchIndex);
        node->release();

        Vec2 destWorld = discardWorldPos_;
        if (targetZone == CardZone::ExhaustPile) destWorld = exhaustWorldPos_;
        else if (targetZone == CardZone::DrawPile) destWorld = drawWorldPos_;
        const Vec2 destLocal = vfxLayer->convertToNodeSpace(destWorld);

        ccBezierConfig cfg;
        const float arcH = (targetZone == CardZone::DrawPile) ? 165.0f : 115.0f;
        const float highY = std::max(startPos.y, destLocal.y) + arcH;
        cfg.controlPoint_1 = Vec2(startPos.x + (destLocal.x - startPos.x) * 0.30f, highY);
        cfg.controlPoint_2 = Vec2(startPos.x + (destLocal.x - startPos.x) * 0.72f, highY);
        cfg.endPosition = destLocal;

        const float stagger = static_cast<float>(std::max(0, batchIndex)) * 0.042f * spd;
        const float flyDur = 0.25f * spd;
        const float spin = (targetZone == CardZone::DrawPile) ? -170.0f : 155.0f;
        auto arriveCb = std::make_shared<std::function<void()>>(std::move(onArrivePile));
        const bool isLast = (batchIndex + 1 >= std::max(1, batchTotal));

        node->runAction(Sequence::create(
            DelayTime::create(stagger),
            Spawn::create(
                EaseQuadraticActionOut::create(BezierTo::create(flyDur, cfg)),
                RotateBy::create(flyDur, spin),
                ScaleTo::create(flyDur, 0.16f),
                Sequence::create(DelayTime::create(flyDur * 0.55f), FadeOut::create(flyDur * 0.45f), nullptr),
                nullptr),
            CallFunc::create([arriveCb, isLast]() {
                if (isLast && *arriveCb) (*arriveCb)();
            }),
            RemoveSelf::create(),
            nullptr));
        return;
    }
}

void HandView::clearDrag() {
    draggedUid_ = CardInstanceId::invalid();
    recomputeTargets();
}

void HandView::recomputeTargets() {
    const int n = static_cast<int>(slots_.size());
    if (n == 0) return;

    const float centerX = 640.0f;
    const float baseY = 92.0f;
    const float spacing = std::min(138.0f, 820.0f / static_cast<float>(std::max(1, n)));
    const float mid = (n - 1) * 0.5f;

    int hoveredIdx = -1;
    for (int i = 0; i < n; ++i) {
        if (slots_[static_cast<std::size_t>(i)].node->cardUid() == hoveredUid_) {
            hoveredIdx = i;
            break;
        }
    }

    for (int i = 0; i < n; ++i) {
        auto& s = slots_[static_cast<std::size_t>(i)];
        const float offset = static_cast<float>(i) - mid;
        float spreadPush = 0.0f;
        if (hoveredIdx >= 0 && i != hoveredIdx) {
            spreadPush = (i < hoveredIdx) ? -28.0f : 28.0f;
        }

        const bool isDragged = (s.node->cardUid() == draggedUid_);
        const bool isSelected = (s.node->cardUid() == selectedUid_);
        const bool isHovered = (i == hoveredIdx);

        if (isDragged) {
            const Vec2 local = convertToNodeSpace(dragWorldPos_);
            s.targetPos = local;
            s.targetRot = 0.0f;
            s.targetScale = 0.74f;
            s.zOrder = 50;
            s.node->setHighlighted(true);
        } else if (isSelected) {
            s.targetPos = Vec2(centerX + offset * spacing, baseY + 75.0f);
            s.targetRot = 0.0f;
            s.targetScale = 0.80f;
            s.zOrder = 45;
            s.node->setHighlighted(true);
        } else if (isHovered) {
            s.targetPos = Vec2(centerX + offset * spacing, baseY + 68.0f);
            s.targetRot = 0.0f;
            s.targetScale = 0.82f;
            s.zOrder = 40;
            s.node->setHighlighted(true);
        } else {
            const float arcDrop = offset * offset * 3.8f;
            s.targetPos = Vec2(centerX + offset * spacing + spreadPush, baseY - arcDrop);
            s.targetRot = offset * 3.2f;
            s.targetScale = 0.60f;
            s.zOrder = 5 + i;
            s.node->setHighlighted(false);
        }
        s.node->setLocalZOrder(s.zOrder);
    }
}

void HandView::updateLayout(float dt) {
    const float alpha = std::min(1.0f, dt * 15.0f);
    for (auto& s : slots_) {
        if (!s.node) continue;
        if (s.node->cardUid() == draggedUid_) {
            s.animatingArrival = false;
            s.node->setVisible(true);
            s.node->setOpacity(255);
            s.node->setPosition(s.targetPos);
            s.node->setRotation(0.0f);
            s.node->setScale(s.targetScale);
            continue;
        }
        if (s.animatingArrival) {
            if (s.node->cardUid() == hoveredUid_ || s.node->cardUid() == selectedUid_) {
                s.animatingArrival = false;
                s.node->setVisible(true);
                s.node->setOpacity(255);
            } else {
                s.arrivalElapsed += dt;
                if (s.arrivalElapsed < s.arrivalDelay) {
                    s.node->setVisible(false);
                    continue;
                }
                if (!s.arrivalStarted) {
                    s.arrivalStarted = true;
                    s.node->setVisible(true);
                    if (onCardDepartedZone_) onCardDepartedZone_(s.arrivalSourceZone);
                }
                const float rawT = std::clamp((s.arrivalElapsed - s.arrivalDelay) / s.arrivalDuration, 0.0f, 1.0f);
                const float inv = 1.0f - rawT;
                const float u = 1.0f - inv * inv * inv; // cubic ease-out
                const float imu = 1.0f - u;
                const Vec2 p = s.arrivalStart * (imu * imu) +
                               s.arrivalCtrl * (2.0f * imu * u) +
                               s.targetPos * (u * u);
                s.node->setPosition(p);
                s.node->setRotation(s.arrivalStartRot + (s.targetRot - s.arrivalStartRot) * u);
                s.node->setScale(s.arrivalStartScale + (s.targetScale - s.arrivalStartScale) * u);
                s.node->setOpacity(static_cast<GLubyte>(std::clamp(115.0f + 140.0f * u, 0.0f, 255.0f)));
                if (rawT >= 1.0f) {
                    s.animatingArrival = false;
                    s.node->setOpacity(255);
                }
                continue;
            }
        }
        s.node->setPosition(s.node->getPosition().lerp(s.targetPos, alpha));
        const float r = s.node->getRotation();
        s.node->setRotation(r + (s.targetRot - r) * alpha);
        const float sc = s.node->getScale();
        s.node->setScale(sc + (s.targetScale - sc) * alpha);
    }
}

CardNode* HandView::hitTestCard(const Vec2& worldPos) const {
    // Check highest Z-order first
    std::vector<const SlotState*> ordered;
    ordered.reserve(slots_.size());
    for (const auto& s : slots_) ordered.push_back(&s);
    std::sort(ordered.begin(), ordered.end(), [](const SlotState* a, const SlotState* b) {
        return a->zOrder > b->zOrder;
    });
    for (const auto* s : ordered) {
        if (s->node->hitTestWorld(worldPos)) {
            return s->node;
        }
    }
    return nullptr;
}

CardNode* HandView::findCardNode(CardInstanceId uid) const {
    for (const auto& s : slots_) {
        if (s.node->cardUid() == uid) return s.node;
    }
    return nullptr;
}

} // namespace spire
