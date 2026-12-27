#pragma once

#include "cocos2d.h"
#include "core/model/Card.h"
#include <functional>
#include <string>
#include <vector>

namespace spire {

enum class DeckViewerMode {
    ViewOnly = 0,
    PickToUpgrade,
    PickToRemove,
    PickToTransform
};

class DeckViewerOverlay : public cocos2d::Node {
public:
    static DeckViewerOverlay* create(const std::string& title,
                                     const std::vector<CardInstance>& cards,
                                     DeckViewerMode mode = DeckViewerMode::ViewOnly,
                                     std::function<void(CardInstanceId)> onPick = nullptr,
                                     std::function<void()> onClose = nullptr);

    static DeckViewerOverlay* createCombatChoice(const std::string& title,
                                             const std::vector<CardInstance>& candidates,
                                             PickRange range,
                                             std::function<void(std::vector<CardInstanceId>)> onConfirm);

    bool init(const std::string& title,
              const std::vector<CardInstance>& cards,
              DeckViewerMode mode,
              std::function<void(CardInstanceId)> onPick,
              std::function<void()> onClose);

    bool initCombatChoice(const std::string& title,
                          const std::vector<CardInstance>& candidates,
                          PickRange range,
                          std::function<void(std::vector<CardInstanceId>)> onConfirm);

private:
    void showCardConfirmDetail(const CardInstance& card,
                               DeckViewerMode mode,
                               std::function<void(CardInstanceId)> onPick);
};

} // namespace spire
