#include "run/rendering/ui/CardAnimEffects.h"
#include "run/rendering/ui/CardNode.h"
#include "global/rendering/ui/UiTheme.h"
#include <algorithm>
#include <cmath>
#include <memory>

USING_NS_CC;

namespace spire {

namespace {

void spawnDiamondSparks(Node* layer,
                        const Vec2& origin,
                        int count,
                        float minRadius,
                        float maxRadius,
                        float duration,
                        const Color4F& coreColor,
                        const Color4F& altColor) {
    if (!layer || count <= 0) return;
    constexpr float kTwoPi = 6.2831853f;
    for (int i = 0; i < count; ++i) {
        const float angle = (kTwoPi * static_cast<float>(i)) / static_cast<float>(count) +
                            static_cast<float>((i % 3) - 1) * 0.14f;
        const float dist = minRadius + (maxRadius - minRadius) *
                           (static_cast<float>((i * 37) % 100) / 100.0f);
        const Vec2 delta(std::cos(angle) * dist, std::sin(angle) * dist);
        const Color4F col = (i % 2 == 0) ? coreColor : altColor;

        auto* spark = DrawNode::create();
        const float r = (i % 3 == 0) ? 7.5f : 5.2f;
        Vec2 diamond[4] = {Vec2(0.0f, r * 1.45f), Vec2(r * 0.85f, 0.0f), Vec2(0.0f, -r * 1.45f), Vec2(-r * 0.85f, 0.0f)};
        spark->drawSolidPoly(diamond, 4, col);
        spark->setPosition(origin);
        spark->setRotation(-CC_RADIANS_TO_DEGREES(angle));
        layer->addChild(spark, 30);

        spark->runAction(Sequence::create(
            Spawn::create(
                EaseExponentialOut::create(MoveBy::create(duration, delta)),
                Sequence::create(
                    ScaleTo::create(duration * 0.35f, 1.35f),
                    EaseQuadraticActionIn::create(ScaleTo::create(duration * 0.65f, 0.02f)),
                    nullptr),
                nullptr),
            RemoveSelf::create(),
            nullptr));
    }
}

void spawnShockwaveRing(Node* layer,
                        const Vec2& center,
                        float baseRadius,
                        float endScale,
                        float duration,
                        const Color4F& color,
                        int zOrder = 26) {
    if (!layer) return;
    auto* ring = DrawNode::create();
    ring->drawCircle(Vec2::ZERO, baseRadius, 0.0f, 40, false, color);
    ring->drawCircle(Vec2::ZERO, baseRadius * 0.86f, 0.0f, 40, false, Color4F(color.r, color.g, color.b, color.a * 0.5f));
    ring->setPosition(center);
    ring->setScale(0.35f);
    layer->addChild(ring, zOrder);
    ring->runAction(Sequence::create(
        EaseExponentialOut::create(ScaleTo::create(duration * 0.78f, endScale)),
        ScaleTo::create(duration * 0.22f, endScale * 1.08f, 0.02f),
        RemoveSelf::create(),
        nullptr));
}

Node* makeMiniCardBackNode() {
    auto* root = Node::create();
    auto* dn = DrawNode::create();
    const float hw = 30.0f;
    const float hh = 42.0f;
    dn->drawSolidRect(Vec2(-hw, -hh), Vec2(hw, hh), Color4F(0.11f, 0.14f, 0.26f, 0.96f));
    dn->drawRect(Vec2(-hw, -hh), Vec2(hw, hh), Color4F(0.92f, 0.75f, 0.30f, 0.98f));
    dn->drawRect(Vec2(-hw + 5.0f, -hh + 5.0f), Vec2(hw - 5.0f, hh - 5.0f), Color4F(0.60f, 0.48f, 0.24f, 0.82f));
    Vec2 emblem[4] = {Vec2(0.0f, 16.0f), Vec2(11.0f, 0.0f), Vec2(0.0f, -16.0f), Vec2(-11.0f, 0.0f)};
    dn->drawSolidPoly(emblem, 4, Color4F(0.88f, 0.68f, 0.24f, 0.90f));
    root->addChild(dn);
    return root;
}

} // namespace

void CardAnimEffects::playCardUpgradeShowcase(Node* host,
                                              const std::vector<CardShowcasePair>& pairs,
                                              std::function<void()> onComplete,
                                              bool fastMode) {
    if (!host || pairs.empty()) {
        if (onComplete) onComplete();
        return;
    }

    const float spd = fastMode ? 0.58f : 1.0f;
    const int count = static_cast<int>(std::min<std::size_t>(pairs.size(), 3));

    auto* overlay = Node::create();
    overlay->setContentSize(Size(theme::kDesignW, theme::kDesignH));
    overlay->setName("card_upgrade_showcase");

    auto* shade = LayerColor::create(Color4B(6, 8, 14, 0), theme::kDesignW, theme::kDesignH);
    shade->runAction(FadeTo::create(0.18f * spd, 210));
    overlay->addChild(shade, 0);

    auto allowSkip = std::make_shared<bool>(false);
    overlay->runAction(Sequence::create(
        DelayTime::create(0.25f),
        CallFunc::create([allowSkip]() { *allowSkip = true; }),
        nullptr));

    auto finishedFlag = std::make_shared<bool>(false);
    auto cbHolder = std::make_shared<std::function<void()>>(std::move(onComplete));
    auto finishAll = [overlay, finishedFlag, cbHolder]() {
        if (*finishedFlag) return;
        *finishedFlag = true;
        auto cb = *cbHolder;
        overlay->removeFromParent();
        if (cb) cb();
    };

    auto touchLock = EventListenerTouchOneByOne::create();
    touchLock->setSwallowTouches(true);
    touchLock->onTouchBegan = [](Touch*, Event*) { return true; };
    touchLock->onTouchEnded = [allowSkip, finishedFlag, finishAll](Touch*, Event*) {
        if (*allowSkip && !*finishedFlag) finishAll();
    };
    overlay->getEventDispatcher()->addEventListenerWithSceneGraphPriority(touchLock, shade);
    UiTheme::blockMouseWheelPropagation(shade);

    auto* titleLbl = UiTheme::makeLabel(count > 1 ? "卡牌群体升级！" : "卡牌升级！", 34.0f, theme::kGoldText);
    titleLbl->setPosition(Vec2(theme::kDesignW * 0.5f, 616.0f));
    titleLbl->setOpacity(0);
    titleLbl->runAction(Sequence::create(
        DelayTime::create(0.08f * spd),
        Spawn::create(FadeIn::create(0.16f * spd),
                      EaseBackOut::create(MoveTo::create(0.20f * spd, Vec2(theme::kDesignW * 0.5f, 598.0f))),
                      nullptr),
        nullptr));
    overlay->addChild(titleLbl, 10);

    auto* skipHint = UiTheme::makeLabel("点击任意位置跳过", 15.0f, theme::kMutedText);
    skipHint->setPosition(Vec2(theme::kDesignW * 0.5f, 76.0f));
    skipHint->setOpacity(0);
    skipHint->runAction(Sequence::create(DelayTime::create(0.35f * spd), FadeTo::create(0.2f * spd, 190), nullptr));
    overlay->addChild(skipHint, 10);

    const float spacing = (count == 1) ? 0.0f : 288.0f;
    const float startX = theme::kDesignW * 0.5f - (count - 1) * 0.5f * spacing;
    const Vec2 deckHudTarget(1180.0f, 688.0f);

    float maxTotalTime = 0.0f;
    for (int i = 0; i < count; ++i) {
        const auto& pair = pairs[static_cast<std::size_t>(i)];
        const Vec2 cardPos(startX + i * spacing, 355.0f);
        const float stagger = i * 0.10f * spd;

        auto* cn = CardNode::create(pair.before, -1, -1, false);
        cn->setPosition(cardPos);
        cn->setScale(0.25f);
        cn->setOpacity(0);
        overlay->addChild(cn, 5);

        auto* halo = UiTheme::makeSpriteOrFallback("images/cards/card_glow.png", Size(290, 384), Color4B(255, 214, 92, 200));
        halo->setPosition(cardPos);
        halo->setColor(Color3B(255, 212, 84));
        halo->setScale(0.75f);
        halo->setOpacity(0);
        overlay->addChild(halo, 3);

        const float flipMidOffset = 0.42f * spd + stagger;
        const float exitStart = 1.24f * spd + stagger;
        const float exitDur = 0.28f * spd;
        maxTotalTime = std::max(maxTotalTime, exitStart + exitDur);

        halo->runAction(Sequence::create(
            DelayTime::create(stagger),
            Spawn::create(FadeTo::create(0.24f * spd, 190), ScaleTo::create(0.26f * spd, 1.05f), nullptr),
            DelayTime::create(0.16f * spd),
            Spawn::create(FadeTo::create(0.10f * spd, 255), ScaleTo::create(0.12f * spd, 1.32f), nullptr),
            DelayTime::create(0.55f * spd),
            FadeOut::create(0.18f * spd),
            nullptr));

        cn->runAction(Sequence::create(
            DelayTime::create(stagger),
            Spawn::create(FadeIn::create(0.14f * spd), EaseBackOut::create(ScaleTo::create(0.22f * spd, 0.96f)), nullptr),
            // Charge micro-tremor
            MoveTo::create(0.03f * spd, cardPos + Vec2(-5.0f, 3.0f)),
            MoveTo::create(0.03f * spd, cardPos + Vec2(5.0f, -2.0f)),
            MoveTo::create(0.03f * spd, cardPos),
            // Horizontal flip edge-on
            ScaleTo::create(0.09f * spd, 0.04f, 1.16f),
            CallFunc::create([cn, overlay, cardPos, afterCard = pair.after, spd]() {
                cn->refresh(afterCard, -1, -1, true);
                cn->setHighlighted(true);
                spawnShockwaveRing(overlay, cardPos, 86.0f, 2.35f, 0.36f * spd, Color4F(1.0f, 0.86f, 0.28f, 0.95f));
                spawnDiamondSparks(overlay, cardPos, 14, 95.0f, 185.0f, 0.46f * spd,
                                   Color4F(1.0f, 0.90f, 0.35f, 1.0f), Color4F(0.48f, 0.96f, 0.56f, 1.0f));

                auto* badge = UiTheme::makeLabel("+ 强化升级", 24.0f, theme::kGreenText);
                badge->setPosition(cardPos + Vec2(0.0f, 185.0f));
                overlay->addChild(badge, 12);
                badge->runAction(Sequence::create(
                    Spawn::create(MoveBy::create(0.65f * spd, Vec2(0.0f, 36.0f)),
                                  Sequence::create(DelayTime::create(0.35f * spd), FadeOut::create(0.30f * spd), nullptr),
                                  nullptr),
                    RemoveSelf::create(),
                    nullptr));
            }),
            EaseBackOut::create(ScaleTo::create(0.16f * spd, 1.06f, 1.06f)),
            DelayTime::create(0.56f * spd),
            Spawn::create(
                EaseExponentialIn::create(MoveTo::create(exitDur, deckHudTarget)),
                ScaleTo::create(exitDur, 0.12f),
                FadeOut::create(exitDur),
                nullptr),
            nullptr));
        (void)flipMidOffset;
    }

    overlay->runAction(Sequence::create(
        DelayTime::create(maxTotalTime + 0.06f),
        CallFunc::create([finishAll]() { finishAll(); }),
        nullptr));
    host->addChild(overlay, 60);
}

void CardAnimEffects::playCardTransformShowcase(Node* host,
                                                const CardInstance& before,
                                                const CardInstance& after,
                                                std::function<void()> onComplete,
                                                bool fastMode) {
    if (!host) {
        if (onComplete) onComplete();
        return;
    }

    const float spd = fastMode ? 0.58f : 1.0f;
    const Vec2 center(theme::kDesignW * 0.5f, 355.0f);
    const Vec2 deckHudTarget(1180.0f, 688.0f);

    auto* overlay = Node::create();
    overlay->setContentSize(Size(theme::kDesignW, theme::kDesignH));
    overlay->setName("card_transform_showcase");

    auto* shade = LayerColor::create(Color4B(10, 6, 20, 0), theme::kDesignW, theme::kDesignH);
    shade->runAction(FadeTo::create(0.18f * spd, 218));
    overlay->addChild(shade, 0);

    auto tAllowSkip = std::make_shared<bool>(false);
    overlay->runAction(Sequence::create(
        DelayTime::create(0.25f),
        CallFunc::create([tAllowSkip]() { *tAllowSkip = true; }),
        nullptr));

    auto finishedFlag = std::make_shared<bool>(false);
    auto cbHolder = std::make_shared<std::function<void()>>(std::move(onComplete));
    auto finishAll = [overlay, finishedFlag, cbHolder]() {
        if (*finishedFlag) return;
        *finishedFlag = true;
        auto cb = *cbHolder;
        overlay->removeFromParent();
        if (cb) cb();
    };

    auto touchLock = EventListenerTouchOneByOne::create();
    touchLock->setSwallowTouches(true);
    touchLock->onTouchBegan = [](Touch*, Event*) { return true; };
    touchLock->onTouchEnded = [tAllowSkip, finishedFlag, finishAll](Touch*, Event*) {
        if (*tAllowSkip && !*finishedFlag) finishAll();
    };
    overlay->getEventDispatcher()->addEventListenerWithSceneGraphPriority(touchLock, shade);
    UiTheme::blockMouseWheelPropagation(shade);

    auto* titleLbl = UiTheme::makeLabel("卡牌蜕变！", 34.0f, Color3B(204, 152, 255));
    titleLbl->setPosition(Vec2(theme::kDesignW * 0.5f, 616.0f));
    titleLbl->setOpacity(0);
    titleLbl->runAction(Sequence::create(
        DelayTime::create(0.06f * spd),
        Spawn::create(FadeIn::create(0.16f * spd),
                      EaseBackOut::create(MoveTo::create(0.20f * spd, Vec2(theme::kDesignW * 0.5f, 598.0f))),
                      nullptr),
        nullptr));
    overlay->addChild(titleLbl, 10);

    auto* skipHint = UiTheme::makeLabel("点击任意位置跳过", 15.0f, theme::kMutedText);
    skipHint->setPosition(Vec2(theme::kDesignW * 0.5f, 76.0f));
    skipHint->setOpacity(0);
    skipHint->runAction(Sequence::create(DelayTime::create(0.35f * spd), FadeTo::create(0.2f * spd, 190), nullptr));
    overlay->addChild(skipHint, 10);

    auto* vortex = DrawNode::create();
    vortex->drawCircle(Vec2::ZERO, 128.0f, 0.0f, 44, false, Color4F(0.68f, 0.34f, 0.96f, 0.85f));
    vortex->drawCircle(Vec2::ZERO, 96.0f, 0.0f, 36, false, Color4F(0.34f, 0.85f, 1.0f, 0.72f));
    vortex->setPosition(center);
    vortex->setScale(0.2f);
    overlay->addChild(vortex, 3);
    vortex->runAction(Sequence::create(
        Spawn::create(EaseBackOut::create(ScaleTo::create(0.28f * spd, 1.05f)), RotateBy::create(0.70f * spd, 220.0f), nullptr),
        ScaleTo::create(0.16f * spd, 0.02f),
        RemoveSelf::create(),
        nullptr));

    auto* cn = CardNode::create(before, -1, -1, false);
    cn->setPosition(center);
    cn->setScale(0.25f);
    cn->setOpacity(0);
    overlay->addChild(cn, 6);

    const float totalDur = 1.66f * spd;
    cn->runAction(Sequence::create(
        Spawn::create(FadeIn::create(0.14f * spd), EaseBackOut::create(ScaleTo::create(0.22f * spd, 0.96f)), nullptr),
        DelayTime::create(0.14f * spd),
        Spawn::create(
            RotateBy::create(0.28f * spd, 360.0f),
            EaseQuadraticActionIn::create(ScaleTo::create(0.28f * spd, 0.10f)),
            nullptr),
        CallFunc::create([cn, overlay, center, after, spd]() {
            cn->setRotation(0.0f);
            cn->refresh(after, -1, -1, true);
            cn->setHighlighted(true);
            spawnShockwaveRing(overlay, center, 82.0f, 2.55f, 0.42f * spd, Color4F(0.75f, 0.42f, 1.0f, 0.96f));
            spawnDiamondSparks(overlay, center, 16, 90.0f, 205.0f, 0.50f * spd,
                               Color4F(0.78f, 0.45f, 1.0f, 1.0f), Color4F(0.35f, 0.90f, 1.0f, 1.0f));

            auto* badge = UiTheme::makeLabel("蜕变为：" + after.displayName(), 24.0f, Color3B(188, 232, 255));
            badge->setPosition(center + Vec2(0.0f, 192.0f));
            overlay->addChild(badge, 12);
            badge->runAction(Sequence::create(
                Spawn::create(MoveBy::create(0.70f * spd, Vec2(0.0f, 34.0f)),
                              Sequence::create(DelayTime::create(0.38f * spd), FadeOut::create(0.32f * spd), nullptr),
                              nullptr),
                RemoveSelf::create(),
                nullptr));
        }),
        EaseBackOut::create(ScaleTo::create(0.22f * spd, 1.06f)),
        DelayTime::create(0.42f * spd),
        Spawn::create(
            EaseExponentialIn::create(MoveTo::create(0.28f * spd, deckHudTarget)),
            ScaleTo::create(0.28f * spd, 0.12f),
            FadeOut::create(0.28f * spd),
            nullptr),
        CallFunc::create([finishAll]() { finishAll(); }),
        nullptr));

    (void)totalDur;
    host->addChild(overlay, 60);
}

void CardAnimEffects::playDeckShuffleEffect(Node* vfxLayer,
                                            const Vec2& discardPos,
                                            const Vec2& drawPos,
                                            int cardCount,
                                            bool fastMode,
                                            std::function<void()> onDiscardPulse,
                                            std::function<void()> onDrawPulse) {
    if (!vfxLayer) return;
    const float spd = fastMode ? 0.56f : 1.0f;
    const int numCards = std::clamp(cardCount, 3, 10);
    const Vec2 startLocal = vfxLayer->convertToNodeSpace(discardPos);
    const Vec2 endLocal = vfxLayer->convertToNodeSpace(drawPos);

    if (onDiscardPulse) onDiscardPulse();

    auto* toast = UiTheme::makeLabel("弃牌堆洗入抽牌堆 (" + std::to_string(cardCount) + ")", 18.0f, theme::kGoldText);
    toast->setPosition((startLocal + endLocal) * 0.5f + Vec2(0.0f, 165.0f));
    toast->setOpacity(0);
    vfxLayer->addChild(toast, 30);
    toast->runAction(Sequence::create(
        FadeIn::create(0.10f * spd),
        DelayTime::create(0.32f * spd),
        FadeOut::create(0.20f * spd),
        RemoveSelf::create(),
        nullptr));

    for (int i = 0; i < numCards; ++i) {
        auto* cardBack = makeMiniCardBackNode();
        cardBack->setPosition(startLocal);
        cardBack->setScale(0.38f);
        cardBack->setVisible(false);
        vfxLayer->addChild(cardBack, 28 + i);

        const float stagger = i * 0.032f * spd;
        const float flightDur = (0.34f + (i % 3) * 0.035f) * spd;
        const float arcPeakY = 200.0f + static_cast<float>(i % 4) * 38.0f;

        ccBezierConfig cfg;
        cfg.controlPoint_1 = Vec2(startLocal.x * 0.68f + endLocal.x * 0.32f, arcPeakY);
        cfg.controlPoint_2 = Vec2(startLocal.x * 0.32f + endLocal.x * 0.68f, arcPeakY + 32.0f);
        cfg.endPosition = endLocal;

        const bool isLast = (i == numCards - 1);
        cardBack->runAction(Sequence::create(
            DelayTime::create(stagger),
            Show::create(),
            Spawn::create(
                EaseQuadraticActionOut::create(BezierTo::create(flightDur, cfg)),
                RotateBy::create(flightDur, (i % 2 == 0) ? -420.0f : -540.0f),
                Sequence::create(
                    ScaleTo::create(flightDur * 0.45f, 0.88f),
                    ScaleTo::create(flightDur * 0.55f, 0.34f),
                    nullptr),
                nullptr),
            CallFunc::create([vfxLayer, endLocal, onDrawPulse, isLast, spd]() {
                if (isLast) {
                    if (onDrawPulse) onDrawPulse();
                    spawnShockwaveRing(vfxLayer, endLocal, 34.0f, 1.95f, 0.28f * spd, Color4F(0.95f, 0.80f, 0.32f, 0.90f));
                }
            }),
            RemoveSelf::create(),
            nullptr));
    }
}

void CardAnimEffects::playCardFlyBetweenZones(Node* vfxLayer,
                                              const CardInstance& card,
                                              const Vec2& fromPos,
                                              const Vec2& toPos,
                                              bool briefShowcaseAtStart,
                                              bool fastMode,
                                              std::function<void()> onArrive) {
    if (!vfxLayer) {
        if (onArrive) onArrive();
        return;
    }
    const float spd = fastMode ? 0.58f : 1.0f;
    const Vec2 startLocal = vfxLayer->convertToNodeSpace(fromPos);
    const Vec2 endLocal = vfxLayer->convertToNodeSpace(toPos);

    auto* cn = CardNode::create(card, -1, -1, false);
    cn->setPosition(startLocal);
    cn->setScale(briefShowcaseAtStart ? 0.20f : 0.48f);
    cn->setHighlighted(true);
    vfxLayer->addChild(cn, 25);

    ccBezierConfig cfg;
    const float highY = std::max(startLocal.y, endLocal.y) + 145.0f;
    cfg.controlPoint_1 = Vec2(startLocal.x + (endLocal.x - startLocal.x) * 0.30f, highY);
    cfg.controlPoint_2 = Vec2(startLocal.x + (endLocal.x - startLocal.x) * 0.70f, highY);
    cfg.endPosition = endLocal;

    const float flyDur = 0.28f * spd;
    auto arriveCb = std::make_shared<std::function<void()>>(std::move(onArrive));

    Vector<FiniteTimeAction*> seq;
    if (briefShowcaseAtStart) {
        seq.pushBack(EaseBackOut::create(ScaleTo::create(0.14f * spd, 0.72f)));
        seq.pushBack(DelayTime::create(0.14f * spd));
    }
    seq.pushBack(Spawn::create(
        EaseQuadraticActionOut::create(BezierTo::create(flyDur, cfg)),
        RotateBy::create(flyDur, endLocal.x >= startLocal.x ? 160.0f : -160.0f),
        ScaleTo::create(flyDur, 0.18f),
        Sequence::create(DelayTime::create(flyDur * 0.55f), FadeOut::create(flyDur * 0.45f), nullptr),
        nullptr));
    seq.pushBack(CallFunc::create([arriveCb]() {
        if (*arriveCb) (*arriveCb)();
    }));
    seq.pushBack(RemoveSelf::create());
    cn->runAction(Sequence::create(seq));
}

void CardAnimEffects::playPilePulse(Node* pileBtn,
                                    Node* vfxLayer,
                                    const Vec2& worldPos,
                                    const Color4F& ringColor,
                                    const std::string& floatingLabel) {
    if (pileBtn) {
        pileBtn->stopActionByTag(9401);
        pileBtn->setScale(0.95f);
        auto* pulse = Sequence::create(
            ScaleTo::create(0.06f, 1.16f),
            EaseBackOut::create(ScaleTo::create(0.14f, 0.95f)),
            nullptr);
        pulse->setTag(9401);
        pileBtn->runAction(pulse);
    }
    if (vfxLayer) {
        const Vec2 localPos = vfxLayer->convertToNodeSpace(worldPos);
        spawnShockwaveRing(vfxLayer, localPos, 28.0f, 1.85f, 0.26f, ringColor, 24);
        if (!floatingLabel.empty()) {
            auto* lbl = UiTheme::makeLabel(floatingLabel, 16.0f, theme::kGoldText);
            lbl->setPosition(localPos + Vec2(0.0f, 36.0f));
            vfxLayer->addChild(lbl, 30);
            lbl->runAction(Sequence::create(
                Spawn::create(MoveBy::create(0.45f, Vec2(0.0f, 24.0f)),
                              Sequence::create(DelayTime::create(0.20f), FadeOut::create(0.25f), nullptr),
                              nullptr),
                RemoveSelf::create(),
                nullptr));
        }
    }
}

} // namespace spire
