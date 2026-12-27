#include "shared/EventLog.h"
#include "global/rendering/ui/PauseMenuOverlay.h"
#include "core/model/DeveloperApi.h"
#include "core/model/Types.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

void PauseMenuOverlay::logClose() const {
    if (abandonConfirm_) journal::write("取消放弃游戏；");
    journal::view(inRunMode_ ? "关闭暂停菜单" : "关闭设置");
}

void PauseMenuOverlay::switchWindowMode() {
    SceneNavigator::instance().toggleFullscreen();
}

void PauseMenuOverlay::toggleFastMode() {
    auto& nav = SceneNavigator::instance();
    nav.settings().fastMode = !nav.settings().fastMode;
    journal::view(nav.settings().fastMode ? "开启快速模式" : "关闭快速模式");
    nav.saveSettings();
}

void PauseMenuOverlay::toggleShake() {
    auto& nav = SceneNavigator::instance();
    nav.settings().screenShake = !nav.settings().screenShake;
    journal::view(nav.settings().screenShake ? "开启屏幕震动" : "关闭屏幕震动");
    nav.saveSettings();
}

void PauseMenuOverlay::toggleTooltips() {
    auto& nav = SceneNavigator::instance();
    nav.settings().showHoverTooltip = !nav.settings().showHoverTooltip;
    journal::view(nav.settings().showHoverTooltip ? "开启悬停提示" : "关闭悬停提示");
    nav.saveSettings();
}

void PauseMenuOverlay::saveAndExit() {
    SceneNavigator::instance().saveAndReturnToTitle();
}

void PauseMenuOverlay::confirmAbandon() {
    if (!abandonConfirm_) {
        journal::write("放弃游戏；");
        abandonConfirm_ = true;
        if (abandonLabel_) {
            abandonLabel_->setString("确认放弃？(再次点击放弃)");
            abandonLabel_->setColor(theme::kRedText);
        }
    } else {
        journal::write("确认放弃游戏；");
        SceneNavigator::instance().abandonRun();
    }
}

} // namespace spire
