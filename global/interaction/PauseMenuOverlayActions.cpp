#include "global/rendering/ui/PauseMenuOverlay.h"
#include "core/model/DeveloperApi.h"
#include "core/model/Types.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

void PauseMenuOverlay::switchWindowMode() {
    SceneNavigator::instance().toggleFullscreen();
}

void PauseMenuOverlay::toggleFastMode() {
    auto& nav = SceneNavigator::instance();
    nav.settings().fastMode = !nav.settings().fastMode;
    nav.saveSettings();
}

void PauseMenuOverlay::toggleShake() {
    auto& nav = SceneNavigator::instance();
    nav.settings().screenShake = !nav.settings().screenShake;
    nav.saveSettings();
}

void PauseMenuOverlay::toggleTooltips() {
    auto& nav = SceneNavigator::instance();
    nav.settings().showHoverTooltip = !nav.settings().showHoverTooltip;
    nav.saveSettings();
}

void PauseMenuOverlay::saveAndExit() {
    SceneNavigator::instance().saveAndReturnToTitle();
}

void PauseMenuOverlay::confirmAbandon() {
    if (!abandonConfirm_) {
        abandonConfirm_ = true;
        if (abandonLabel_) {
            abandonLabel_->setString("确认放弃？(再次点击放弃)");
            abandonLabel_->setColor(theme::kRedText);
        }
    } else {
        SceneNavigator::instance().abandonRun();
    }
}

} // namespace spire
