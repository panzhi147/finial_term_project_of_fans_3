#include "battle_interaction_api.hpp"
#include "content_loader.hpp"
#include "base/CCDirector.h"
#include "base/CCEventMouse.h"
#include "base/CCEventDispatcher.h"
#include "2d/CCScene.h"
#include "platform/CCApplication.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace spire::battle;
using namespace spire::battle::ui;
using cocos2d::Vec2;
using Mouse = cocos2d::EventMouse;
using Type = Mouse::MouseEventType;
using Id = std::optional<std::uint32_t>;
static_assert(sizeof(void*) == 4, "Win32 required");

#define REQUIRE(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

struct App final : cocos2d::Application {
    bool applicationDidFinishLaunching() override { return true; }
    void applicationDidEnterBackground() override {}
    void applicationWillEnterForeground() override {}
};

void send(Type type, float x, float y = 40, float wheel = 0,
          Mouse::MouseButton button = Mouse::MouseButton::BUTTON_LEFT) {
    Mouse event(type);
    event.setMouseButton(button);
    event.setCursorPosition(x, y);
    event.setScrollData(0, wheel);
    cocos2d::Director::getInstance()->getEventDispatcher()->dispatchEvent(&event);
}

void click(float x) {
    send(Type::MOUSE_DOWN, x);
    send(Type::MOUSE_UP, x);
}

struct Fixture final : IBattleLayoutQuery, IBattleUiFeedback, IDeckViewData,
                       IMapLayoutQuery, IMapSelectionHandler, IBattleSessionFlow,
                       IRewardSelectionHandler {
    BattleInteractionLayer* layer = BattleInteractionLayer::create();
    ContentRegistry content;
    EffectLibrary effects;
    std::unordered_map<std::string, CharacterPreset> presets;
    std::unique_ptr<BattleService> battle;
    EntityId selected{}, enemy{};
    Id card;
    bool dragging{}, preview{}, deck{}, choice{}, reward{};
    int mapClicks{}, finishes{}, selections{};
    mutable int checks{};
    int skips{};
    RewardRejectReason rewardFailure{}, shownFailure{};
    bool rebindOnClick{}, switchOnClose{};
    float scroll{};
    std::vector<EntityId> picks;
    RejectReason rejection{};
    void button(const std::string& name, float x) {
        auto* node = cocos2d::Node::create();
        node->setContentSize({12, 12});
        node->setPosition(x - 6, 34);
        layer->addChild(node, 1, name);
    }
    EntityId hitEntity(const Vec2& p) const override { return std::abs(p.x - 60) < 0.5f ? enemy : kNoEntity; }
    Id hitCard(const Vec2& p) const override { return std::abs(p.x - 20) < 0.5f ? card : std::nullopt; }
    Id hitPotion(const Vec2& p) const override { return p.x == 80 ? Id{0} : std::nullopt; }
    Id hitReward(const Vec2& p) const override { return p.x == 200 ? Id{7} : std::nullopt; }
    bool hitDeckScrollArea(const Vec2& p) const override { return std::abs(p.x - 20) < 0.5f; }
    std::uint32_t hitMapNode(const Vec2& p) const override { return std::abs(p.y - 40) < 0.5f ? 1 : 0; }
    void onMapNodeClicked(std::uint32_t) override {
        ++mapClicks;
        if (rebindOnClick) {
            rebindOnClick = false;
            start("strike_r");
        }
    }
    void onMapNodeHovered(std::uint32_t) override {}
    void setSelectedActor(EntityId id) override { selected = id; }
    void setHoveredActor(EntityId, const std::vector<ActionOption>&) override {}
    void beginDrag(ActionKind, EntityId, std::uint32_t, const std::vector<EntityId>&) override {
        REQUIRE(!dragging);
        dragging = true;
    }
    void moveDrag(const Vec2&, EntityId, bool) override {}
    void setDragPreview(std::optional<BattleCardView> p) override { preview = p.has_value(); }
    void endDrag() override { REQUIRE(dragging); dragging = false; }
    void showReject(RejectReason reason) override { rejection = reason; }
    std::vector<BattleCardView> getDeckCards() const override {
        return battle->pile(selected, PileType::Draw);
    }
    void openDeck(const std::vector<BattleCardView>& cards) override {
        REQUIRE(cards.size() == battle->view().party.front().drawPileCount);
        for (const auto& c : cards) REQUIRE(c.previewDamage == -1 && c.previewBlock == -1);
        deck = true;
    }
    void closeDeck() override {
        deck = false;
        if (switchOnClose) layer->setMode(InteractionMode::Map);
    }
    void scrollDeck(float dy) override { scroll += dy; }
    void showChoicePrompt(const ChoicePrompt& prompt) override {
        REQUIRE(!deck && !dragging && !prompt.options.empty());
        choice = true;
        button("ChoiceOption_" + std::to_string(prompt.options.front().id), 120);
    }
    void setChoiceSelection(const std::vector<EntityId>& ids) override {
        REQUIRE(choice);
        picks = ids;
    }
    void hideChoicePrompt() override { REQUIRE(picks.empty()); choice = false; }
    void requestAbandonBattle() override { REQUIRE(!selected); battle.reset(); }
    void notifyBattleFinished() override { ++finishes; battle.reset(); }
    void showRewardReject(RewardRejectReason r) override { shownFailure = r; }
    void showRewardWindow(const std::vector<RewardView>&) override { reward = true; }
    void hideRewardWindow() override { reward = false; }
    void setHoveredReward(std::uint32_t) override {}
    std::vector<RewardView> getPendingRewards() const override {
        RewardView view;
        view.rewardId = 7;
        return {view};
    }
    RewardResult checkReward(std::uint32_t id) const override {
        ++checks;
        REQUIRE(id == 7);
        if (rewardFailure != RewardRejectReason::None) return {false, rewardFailure};
        return {true, RewardRejectReason::None};
    }
    RewardResult selectReward(std::uint32_t id) override {
        REQUIRE(id == 7 && reward);
        ++selections;
        return {true, RewardRejectReason::None};
    }
    RewardResult skipReward() override {
        ++skips;
        return {true, RewardRejectReason::None};
    }

    void start(const char* slug) {
        layer->unbind();
        auto preset = presets.at("ironclad");
        preset.startingDeck.assign(10, content.cardId(slug));
        preset.startingPotions = {content.potionId("fire_potion")};
        BattleConfig config;
        config.encounter = 1;
        battle = BattleService::tryCreate(ContentLoader::buildSnapshotFromPreset(preset),
                                          config, content, effects);
        REQUIRE(battle && battle->status() == ServiceStatus::AwaitAction);
        enemy = battle->view().enemies.front().id;
        card = battle->view().party.front().hand.front().uid;
        layer->bind(battle.get(), this, this, this, this, this, nullptr, nullptr, nullptr);
        layer->setMode(InteractionMode::Battle);
        REQUIRE(selected == battle->view().party.front().id);
    }

    void run() {
        REQUIRE(ContentLoader::loadFromDirectory("battle/integration/data", content, presets));
        button("DeckButton", 100);
        button("ChoiceConfirmButton", 140);
        button("AbandonButton", 160);
        button("RewardSkipButton", 180);
        layer->bind(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, this, this, nullptr);
        layer->setMode(InteractionMode::Map);
        send(Type::MOUSE_DOWN, 20, 40, 0, Mouse::MouseButton::BUTTON_RIGHT);
        click(20);
        REQUIRE(mapClicks == 1);
        layer->unbind();
        click(20);
        REQUIRE(mapClicks == 1);
        layer->bind(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, this, this, nullptr);
        layer->setMode(InteractionMode::Map);
        auto* director = cocos2d::Director::getInstance();
        auto* view = director->getOpenGLView();
        auto* alternate = new cocos2d::EventDispatcher();
        layer->setEventDispatcher(alternate);
        alternate->release();
        click(20);
        REQUIRE(mapClicks == 1);
        layer->setEventDispatcher(director->getEventDispatcher());
        std::intptr_t id = 0;
        float x = 20, y = 200;
        rebindOnClick = true;
        view->handleTouchesBegin(1, &id, &x, &y);
        send(Type::MOUSE_DOWN, x);
        view->handleTouchesEnd(1, &id, &x, &y);
        send(Type::MOUSE_UP, x);
        REQUIRE(mapClicks == 2 && battle && !dragging);
        view->handleTouchesBegin(1, &id, &x, &y);
        REQUIRE(dragging);
        std::intptr_t other = 1;
        view->handleTouchesBegin(1, &other, &x, &y);
        view->handleTouchesEnd(1, &other, &x, &y);
        REQUIRE(dragging);
        x = 60;
        view->handleTouchesMove(1, &id, &x, &y);
        REQUIRE(preview);
        view->handleTouchesCancel(1, &id, &x, &y);
        REQUIRE(!dragging && !preview && battle->view().party.front().hand.size() == 5);
        click(100);
        REQUIRE(deck);
        layer->setMode(InteractionMode::Battle);
        REQUIRE(!deck);
        click(100);
        REQUIRE(deck);
        send(Type::MOUSE_SCROLL, 20, 40, 3);
        send(Type::MOUSE_SCROLL, 30, 40, 9);
        send(Type::MOUSE_DOWN, 20);
        send(Type::MOUSE_MOVE, 20, 30);
        send(Type::MOUSE_UP, 20, 30);
        REQUIRE(scroll == 13 && !dragging);
        click(100);
        send(Type::MOUSE_DOWN, 20);
        send(Type::MOUSE_MOVE, 60);
        REQUIRE(preview && dragging);
        send(Type::MOUSE_UP, 60);
        REQUIRE(!preview && !dragging && battle->view().party.front().hand.size() == 4);
        click(80);
        REQUIRE(dragging);
        click(80);
        REQUIRE(!dragging);
        click(160);
        REQUIRE(!battle && !selected);
        start("survivor");
        click(20);
        click(60);
        REQUIRE(!dragging && !choice && battle->view().party.front().hand.size() == 5);
        click(20);
        click(40);
        REQUIRE(choice && picks.empty());
        click(140);
        REQUIRE(rejection == RejectReason::ChoiceMismatch);
        click(120);
        layer->update(0);
        REQUIRE(picks.size() == 1);
        click(120);
        REQUIRE(picks.empty());
        click(120);
        click(140);
        REQUIRE(!choice && picks.empty() && battle->status() == ServiceStatus::AwaitAction);
        click(100);
        REQUIRE(deck);
        switchOnClose = true;
        layer->unbind();
        switchOnClose = false;
        layer->setMode(InteractionMode::Battle);
        REQUIRE(!selected && !deck);
        battle.reset();
        layer->update(0);
        start("bludgeon");
        layer->retain();
        layer->removeFromParentAndCleanup(true);
        director->getRunningScene()->addChild(layer);
        layer->release();
        click(80);
        click(60);
        REQUIRE(battle && selected);
        const IntentRequest play{ActionKind::PlayCard, selected, *card, enemy};
        REQUIRE(battle->submit(play).accepted);
        REQUIRE(battle->status() == ServiceStatus::Finished);
        director->mainLoop();
        REQUIRE(!battle && finishes == 1 && reward);
        rewardFailure = RewardRejectReason::NotAllowed;
        click(200);
        REQUIRE(reward && shownFailure == rewardFailure && selections == 0);
        rewardFailure = RewardRejectReason::None;
        click(200);
        REQUIRE(!reward && checks == 2 && selections == 1);
        layer->update(0);
        REQUIRE(finishes == 1);
        for (bool skip : {true, false}) {
            start("bludgeon");
            click(80);
            click(60);
            click(20);
            click(60);
            REQUIRE(!battle && reward);
            rewardFailure = RewardRejectReason::RewardExpired;
            click(skip ? 180.0f : 200.0f);
            REQUIRE(!reward && skips == 1 && selections == 1);
        }
        REQUIRE(finishes == 3 && shownFailure == RewardRejectReason::RewardExpired);
        layer->unbind();
    }
};
}  // namespace

int main() {
    try {
        App app;
        auto* director = cocos2d::Director::getInstance();
        auto* view = cocos2d::GLViewImpl::createWithRect("Interaction QA", {0, 0, 320, 240});
        REQUIRE(view);
        director->setOpenGLView(view);
        auto* scene = cocos2d::Scene::create();
        Fixture fixture;
        REQUIRE(fixture.layer);
        scene->addChild(fixture.layer);
        director->runWithScene(scene);
        director->mainLoop();
        fixture.run();
        director->end();
        director->mainLoop();
        std::puts("Win32 Cocos interaction tests passed");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Failed: %s\n", e.what());
        return 1;
    }
}
