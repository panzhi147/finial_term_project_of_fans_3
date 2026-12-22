#pragma once
#include "widgets.hpp"
#include "battle/content/battle_content_api.hpp"
#include <map>

namespace spire::render {

// 路径相对 Resources/images，不带扩展名。由宿主提供 BattleView 之外的显示信息。
struct Appearance {
    const battle::content::IContentCatalog* catalog = nullptr;
    std::map<string, string> text, images;
    std::map<battle::EntityId, string> heroes, names;
    std::map<battle::CardId, string> artById, description, upgradedDescription;
    std::map<battle::EnemyDefId, string> enemies;
    std::map<battle::MoveId, string> intents;
    string tr(const string& key, const string& fallback = {}) const;
    string icon(const string& key, const string& fallback) const;
    string cardArt(battle::CardId id, bool green = false) const;
    string potion(battle::PotionId id) const;
    string relic(battle::RelicId id) const;
};
struct Area {
    std::uint32_t id;
    Rect bounds;
};
struct Board {
    std::map<battle::EntityId, Rect> units;
    std::map<battle::EntityId, Node*> figures;
    std::vector<Area> cards, potions;
    std::map<string, Rect> buttons;
    std::map<battle::PileType, Rect> piles;
    // 重绘指定容器，所有矩形使用画布局部坐标。
    void draw(Node* layer, const battle::BattleView& view, battle::EntityId selected,
              const Appearance& look);
};
void cardFace(Node* parent, Rect area, const battle::BattleCardView& card, const Appearance& look,
              bool green = false);
} // namespace spire::render
