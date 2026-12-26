#include "run/rendering/scenes/GameOverScene.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/UiTheme.h"
#include <chrono>

USING_NS_CC;

namespace spire {

Scene* GameOverScene::createScene(bool victory) {
    auto* sc = new (std::nothrow) GameOverScene();
    if (sc && sc->initWithResult(victory)) {
        sc->autorelease();
        return sc;
    }
    delete sc;
    return nullptr;
}

bool GameOverScene::initWithResult(bool victory) {
    if (!Scene::init()) return false;
    victory_ = victory;

    auto* bg = UiTheme::makeSpriteOrFallback("images/bg/bg_title.png", Size(1280, 720), Color4B(14, 14, 24, 255));
    bg->setPosition(Vec2(640.0f, 360.0f));
    addChild(bg, 0);

    auto* panel = UiTheme::makePanel(Size(640.0f, 470.0f));
    panel->setPosition(Vec2(640.0f, 365.0f));
    addChild(panel, 1);

    const auto& run = SceneNavigator::instance().run();

    auto* title = UiTheme::makeLabel(
        victory ? "征服高塔（三幕全通）— 胜利!" : ("止步于" + std::string(actNameCn(run.currentAct())) + " — 阵亡"),
        38.0f,
        victory ? theme::kGoldText : theme::kRedText);
    title->setDimensions(580.0f, 52.0f);
    title->setHorizontalAlignment(TextHAlignment::CENTER);
    title->setVerticalAlignment(TextVAlignment::CENTER);
    title->setOverflow(Label::Overflow::SHRINK);
    title->setPosition(Vec2(640.0f, 540.0f));
    addChild(title, 2);

    const std::string summary =
        "到达进度: " + std::string(actNameCn(run.currentAct())) + " · 第 " + std::to_string(run.currentFloor()) + " 层\n" +
        "最终生命: " + std::to_string(run.localPlayer().hp()) + " / " + std::to_string(run.localPlayer().maxHp()) + "\n" +
        "持有金币: " + std::to_string(run.localPlayer().gold) + "\n" +
        "牌组数量: " + std::to_string(run.localDeck().size()) + " 张\n" +
        "遗物数量: " + std::to_string(run.localPlayer().relics.size()) + " 件\n" +
        "击杀怪物: " + std::to_string(run.stats().monstersSlain) + "  (精英: " + std::to_string(run.stats().elitesSlain) + ")\n" +
        "累计伤害: " + std::to_string(run.stats().totalDamageDealt) + "\n" +
        "随机种子: " + std::to_string(run.rng().masterSeed());

    auto* statsLbl = UiTheme::makeLabel(summary, 21.0f, theme::kCreamText, TextHAlignment::CENTER, 540.0f);
    statsLbl->setPosition(Vec2(640.0f, 365.0f));
    addChild(statsLbl, 2);

    auto* againBtn = UiTheme::makeButton("再来一局", Size(210.0f, 50.0f), [&run]() { playAgain(run); }, true, 20.0f);
    againBtn->setPosition(Vec2(515.0f, 178.0f));
    addChild(againBtn, 3);

    auto* titleBtn = UiTheme::makeButton("返回主菜单", Size(210.0f, 50.0f), []() { returnToMenu(); }, false, 20.0f);
    titleBtn->setPosition(Vec2(765.0f, 178.0f));
    addChild(titleBtn, 3);

    return true;
}

} // namespace spire
