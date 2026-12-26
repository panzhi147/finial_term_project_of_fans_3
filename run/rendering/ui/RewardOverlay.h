#pragma once

#include "cocos2d.h"
#include "run/logic/core/model/RunState.h"
#include <functional>

namespace spire {

class RewardOverlay : public cocos2d::Node {
public:
    static RewardOverlay* create(RunState& run,
                                 std::function<void()> onProceed,
                                 std::function<void()> onRewardClaimed = nullptr);
    bool init(RunState& run, std::function<void()> onProceed, std::function<void()> onRewardClaimed);
    void refresh();

private:
    void rebuildList();
    void rebuildPotionBar();
    void showCardPicker();

    RunState* run_ = nullptr;
    std::function<void()> onProceed_;
    std::function<void()> onRewardClaimed_;
    cocos2d::Node* contentNode_ = nullptr;
    cocos2d::Node* potionBarNode_ = nullptr;
    cocos2d::Label* hintLabel_ = nullptr;
    cocos2d::Node* pickerNode_ = nullptr;
    cocos2d::Label* nextBtnLabel_ = nullptr;
    int selectedPotionSlot_ = -1;

private:
    // Implemented in the interaction layer.
    void proceed();
    void takeGold();
    void takeRelic();
    void takeExtraRelic();
    void takePotion();
    void chooseCard();
    void selectSlot(int i);
    void discardPotion(int slotToDiscard);
    void takeCard(const CardInstance& card, int i);
    void skipCard();
};

} // namespace spire
