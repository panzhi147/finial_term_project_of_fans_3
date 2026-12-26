#pragma once
#include "global/rendering/widgets.hpp"
#include "spire/battle/battle_service_api.hpp"
#include <map>
#include <optional>

namespace spire::render {

// 路径相对 Resources/images，不带扩展名。由宿主提供 BattleView 之外的显示信息。
string cardText(string text, const battle::BattleCardView *view = nullptr);
struct Appearance {
    std::map<battle::CardId, battle::Rarity> rarity;
    std::map<battle::CardId, int> plusCost, plusStar;

    // 单局信息由宿主提供，未知数值不显示。
    std::optional<int> goldCount, floor, deckSize;
    std::map<battle::EnemyDefId, string> enemyNames;
    std::map<battle::CardId, string> cardNames;
    std::map<string, string> text, images;
    std::map<battle::EntityId, string> heroes, names;
    std::map<battle::CardId, string> artById, description, upgradedDescription;
    std::map<battle::EnemyDefId, string> enemies;
    std::map<battle::MoveId, string> intents;
    string tr(const string &key, const string &fallback = {}) const;
    string icon(const string &key, const string &fallback) const;
    string cardArt(battle::CardId id, bool green = false) const;
    string potion(battle::PotionId id) const;
    string relic(battle::RelicId id) const;
};
struct Area {
    std::uint32_t id;
    Rect bounds;
    float angle = 0;
};
struct Hint {
    Rect bounds;
    string title, detail;
};
struct Board {
    std::vector<Hint> hints;
    std::map<battle::EntityId, Rect> units;
    std::map<battle::EntityId, Node *> figures;
    std::vector<Area> cards, potions;
    std::map<string, Rect> buttons;
    std::map<battle::PileType, Rect> piles;
    // 重绘指定容器，所有矩形使用画布局部坐标。
    void hud(Node *, const battle::BattleView &, const battle::BattleActorView &, const Appearance &);
    void draw(Node *layer, const battle::BattleView &view, battle::EntityId selected,
              const Appearance &look);
};
void cardFace(Node *parent, Rect area, const battle::BattleCardView &card, const Appearance &look,
              bool green = false, int energy = -1);
void cardHints(Node *, const battle::BattleCardView &, const Appearance &, float x, float y);
cocos2d::Sprite *animatedArt(Node *, const string &, Rect);

} // namespace spire::render
