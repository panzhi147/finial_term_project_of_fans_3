#pragma once
#include "run/logic/core/model/RunState.h"

#include "cocos2d.h"

namespace spire {

class ShopScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();
    bool init() override;
    CREATE_FUNC(ShopScene);

private:
    void rebuildShelf();
    void bindHover();
    void showDetails(int index);
    void onExit() override;
    struct ProductTip {
        enum class Kind { Card, Relic, Potion };
        cocos2d::Rect bounds;
        std::string name, category, effect;
        Kind kind = Kind::Card;
        int slotIndex = -1;
        int price = 0;
        bool affordable = false;
        const RelicDef* relicDef = nullptr;
        const PotionDef* potionDef = nullptr;
    };
    std::vector<ProductTip> products_;
    int hovered_ = -1;
    int selectedProduct_ = -1;
    cocos2d::Node* details_ = nullptr;

    cocos2d::Node* shelfLayer_ = nullptr;
    class TopHudBar* hudBar_ = nullptr;
    cocos2d::Label* msgLabel_ = nullptr;

private:
    // Implemented in the interaction layer.
    void handleProductTap(int index);
    void purchaseProduct(int index);
    void buyCard(RunState& run, ShopInventory& shop, int i);
    void buyRelic(RunState& run, ShopInventory& shop, int i, const RelicDef* rdef);
    void buyPotion(RunState& run, ShopInventory& shop, int i, const PotionDef* pdef);
    void removeCard(RunState& run, ShopInventory& shop, int remCost);
};

} // namespace spire
