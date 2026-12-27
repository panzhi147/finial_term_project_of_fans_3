#include "shared/EventLog.h"
#include "application/scenes/SceneNavigator.h"
#include "core/model/DeveloperApi.h"
#include "run/logic/core/model/SaveManager.h"
#include "run/logic/core/multiplayer/CoopAuthority.h"
#include "core/multiplayer/CoopCoordinator.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"
#include "battle/interaction/scenes/CombatScene.h"
#include "battle/interaction/scenes/ServiceCombatScene.h"
#include "run/rendering/scenes/EventScene.h"
#include "run/rendering/scenes/GameOverScene.h"
#include "run/rendering/scenes/MapScene.h"
#include "global/rendering/scenes/MultiplayerLobbyScene.h"
#include "run/rendering/scenes/NeowScene.h"
#include "run/rendering/scenes/RestScene.h"
#include "run/rendering/scenes/ShopScene.h"
#include "global/rendering/scenes/TitleScene.h"
#include "run/rendering/scenes/TreasureScene.h"
#include "global/rendering/ui/PauseMenuOverlay.h"
#include "global/rendering/ui/UiTheme.h"
#include "run/rendering/ui/DeckViewerOverlay.h"

USING_NS_CC;

namespace spire {

void SceneNavigator::attachGlobalHotkeys(Scene* scene) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    auto altHeld = std::make_shared<bool>(false);
    auto* kb = EventListenerKeyboard::create();
    kb->onKeyPressed = [this, scene, altHeld](EventKeyboard::KeyCode code, Event*) {
        if (code == EventKeyboard::KeyCode::KEY_ALT || code == EventKeyboard::KeyCode::KEY_RIGHT_ALT) {
            *altHeld = true;
            return;
        }
        if (code == EventKeyboard::KeyCode::KEY_F11) {
            toggleFullscreen();
        } else if (code == EventKeyboard::KeyCode::KEY_F5) {
            std::string summary;
            const bool ok = reloadContent(summary);
            journal::write((ok ? "【设置】" : "【操作失败】") + summary);
            if (auto* old = scene->getChildByName("dev_reload_banner")) {
                old->removeFromParent();
            }
            auto* banner = ui::Scale9Sprite::create();
            auto* lbl = UiTheme::makeLabel(summary, 18.0f, ok ? theme::kGreenText : theme::kRedText);
            auto* box = DrawNode::create();
            box->drawSolidRect(Vec2(-360.0f, -20.0f), Vec2(360.0f, 20.0f), Color4F(0.05f, 0.06f, 0.10f, 0.92f));
            box->drawRect(Vec2(-360.0f, -20.0f), Vec2(360.0f, 20.0f), ok ? Color4F(0.35f, 0.85f, 0.45f, 0.95f) : Color4F(0.92f, 0.30f, 0.30f, 0.95f));
            banner->addChild(box, 0);
            banner->addChild(lbl, 1);
            banner->setName("dev_reload_banner");
            banner->setPosition(Vec2(640.0f, 650.0f));
            scene->addChild(banner, 95);
            banner->runAction(Sequence::create(DelayTime::create(2.2f), RemoveSelf::create(), nullptr));
        } else if (code == EventKeyboard::KeyCode::KEY_RETURN && *altHeld) {
            toggleFullscreen();
        } else if (code == EventKeyboard::KeyCode::KEY_ESCAPE) {
            if (auto* pauseOv = scene->getChildByName("pause_overlay")) {
                if (auto* menu = dynamic_cast<PauseMenuOverlay*>(pauseOv)) menu->logClose();
                pauseOv->removeFromParent();
            } else if (isActiveRunPhase(run_.phase()) &&
                       dynamic_cast<TitleScene*>(scene) == nullptr &&
                       dynamic_cast<MultiplayerLobbyScene*>(scene) == nullptr) {
                togglePauseMenu(scene);
            } else if (isFullscreen()) {
                toggleFullscreen();
            }
        }
    };
    kb->onKeyReleased = [altHeld](EventKeyboard::KeyCode code, Event*) {
        if (code == EventKeyboard::KeyCode::KEY_ALT || code == EventKeyboard::KeyCode::KEY_RIGHT_ALT) {
            *altHeld = false;
        }
    };
    scene->getEventDispatcher()->addEventListenerWithSceneGraphPriority(kb, scene);
#else
    // Mobile hardware Back button support (Android KEY_BACK / KEY_ESCAPE)
    auto* kb = EventListenerKeyboard::create();
    kb->onKeyReleased = [this, scene](EventKeyboard::KeyCode code, Event*) {
        if (code != EventKeyboard::KeyCode::KEY_BACK && code != EventKeyboard::KeyCode::KEY_ESCAPE) {
            return;
        }
        if (auto* pauseOv = scene->getChildByName("pause_overlay")) {
            if (auto* menu = dynamic_cast<PauseMenuOverlay*>(pauseOv)) menu->logClose();
            pauseOv->removeFromParent();
        } else if (auto* combat = dynamic_cast<CombatScene*>(scene); combat && combat->handleBackKey()) {
            return;
        } else if (auto* modal = scene->getChildByName("modal_overlay");
                   dynamic_cast<DeckViewerOverlay*>(modal) != nullptr) {
            modal->removeFromParent();
        } else if (isActiveRunPhase(run_.phase()) &&
                   dynamic_cast<TitleScene*>(scene) == nullptr &&
                   dynamic_cast<MultiplayerLobbyScene*>(scene) == nullptr) {
            togglePauseMenu(scene);
        } else if (dynamic_cast<MultiplayerLobbyScene*>(scene) != nullptr) {
            disconnectMultiplayer(true);
        } else if (dynamic_cast<GameOverScene*>(scene) != nullptr) {
            gotoTitle();
        }
    };
    scene->getEventDispatcher()->addEventListenerWithSceneGraphPriority(kb, scene);
#endif
}

} // namespace spire
