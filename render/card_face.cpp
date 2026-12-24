#include "battle_board.hpp"

namespace spire::render {
using namespace battle;
using std::to_string;
namespace {
// Cocos 标签按内容缩放，先在 UTF-8 字符边界折行。
string wrap(const string& text) {
    string result;
    int columns = 0;
    for (unsigned char c : text) {
        if (c == '\n')
            columns = 0;
        else if ((c & 0xc0) != 0x80) {
            int width = c < 128 ? 1 : 2;
            if (columns + width > 20 && c != 0xef && c != 0xe3) {
                result += '\n';
                columns = 0;
            }
            columns += width;
        }
        result += c;
    }
    return result;
}
} // namespace
string Appearance::tr(const string& key, const string& fallback) const {
    auto it = text.find(key);
    return it != text.end() ? it->second : (fallback.empty() ? key : fallback);
}
string Appearance::icon(const string& key, const string& fallback) const {
    auto it = images.find(key);
    return it != images.end() ? it->second : fallback;
}
string Appearance::cardArt(CardId id, bool green) const {
    if (artById.count(id))
        return artById.at(id);
    return icon("card." + to_string(id) + ".art", "ui/hud_deck");
}
string Appearance::potion(PotionId id) const { return icon("potion." + to_string(id), ""); }
string Appearance::relic(RelicId id) const { return icon("relic." + to_string(id), ""); }

// 仅替换视图能提供的展示值。不解析效果，也不推算缺失的数值。
string cardText(string text, const BattleCardView* view) {
    auto replace = [&](const string& token, int value) {
        const string label = value < 0 ? "?" : to_string(value);
        size_t pos = 0;
        while ((pos = text.find(token, pos)) != string::npos) {
            text.replace(pos, token.size(), label);
            pos += label.size();
        }
    };
    // 文本中的冒号后是基础显示值。预览不可用时保留原文中的数字。
    for (char key : string("DBS")) {
        const string prefix = string("{") + key + ":";
        size_t pos = 0;
        while ((pos = text.find(prefix, pos)) != string::npos) {
            const auto end = text.find('}', pos);
            if (end == string::npos)
                break;
            int value = -1;
            if (view)
                value = key == 'D'   ? view->previewDamage
                        : key == 'B' ? view->previewBlock
                                     : view->starCost;
            auto label = value >= 0 ? to_string(value) : text.substr(pos + 3, end - pos - 3);
            if (key == 'D' && value < 0 && label == "动态")
                label = "随牌堆变化";
            text.replace(pos, end - pos + 1, label);
            pos += label.size();
        }
    }
    replace("{D}", view ? view->previewDamage : -1);
    replace("{B}", view ? view->previewBlock : -1);
    replace("{S}", view ? view->starCost : -1);
    replace("{M}", -1);
    return text;
}

void cardFace(Node* p, Rect r, const BattleCardView& card, const Appearance& look, bool green) {
    auto* n = group(p, "Card_" + to_string(card.uid));
    n->setPosition(r.origin);
    n->setScaleX(r.size.width / 240);
    n->setScaleY(r.size.height / 330);
    auto id = card.defId;
    string type = "attack", category = "攻击";
    switch (card.type) {
    case CardType::Skill:
        type = "skill";
        category = "技能";
        break;
    case CardType::Power:
        type = "power";
        category = "能力";
        break;
    case CardType::Curse:
        type = "curse";
        category = "诅咒";
        break;
    case CardType::Status:
        type = "status";
        category = "状态";
        break;
    default:
        break;
    }
    bool framed = type != "curse" && type != "status";
    auto border = "cards/card_frame_" + type;
    if (!framed)
        art(n, border, {0, 0, 240, 330}, true);
    if (!art(n, look.cardArt(id, green), framed ? Rect(14, 143, 212, 171) : Rect(25, 160, 190, 126),
             true))
        art(n, "ui/hud_deck", box(120, 221, 95, 95));
    if (framed)
        art(n, border, {0, 0, 240, 330}, true);
    art(n, "cards/banner_common", {0, 261, 240, 70}, true);
    string display =
        look.tr(card.nameKey, look.cardNames.count(id) ? look.cardNames.at(id) : "#" + to_string(id));
    caption(n, display + (card.upgraded ? "+" : ""), box(126, 306, 142, 29), 26,
            card.upgraded ? Color3B{12, 83, 39} : ink);
    art(n, look.icon("cost." + to_string(id), green ? "cards/orb_silent" : "cards/orb_ironclad"),
        box(29, 298, 62, 62));
    caption(n, card.xCost ? "X" : card.cost < 0 ? "—" : to_string(card.cost), box(29, 298, 38, 42), 32);
    if (card.starCost > 0) {
        art(n, "hud/energy_star", box(19, 246, 53, 58));
        caption(n, to_string(card.starCost), box(19, 246, 30, 34), 24, ink);
    }
    if (card.retain)
        category += " · 保留";
    if (card.ethereal)
        category += " · 虚无";
    if (card.exhaust)
        category += " · 消耗";
    caption(n, category, box(120, 129, 187, 27), 20, gold);
    const auto& descriptions = card.upgraded ? look.upgradedDescription : look.description;
    string body;
    if (descriptions.count(id))
        body = wrap(cardText(descriptions.at(id), &card));
    caption(n, body, box(120, 69, 185, 86), 20);
}
} // namespace spire::render
