#include "battle_board.hpp"

namespace spire::render {
using namespace battle;
using std::to_string;
namespace {
const char* keys[] = {"",         "strike",       "defend", "bash",  "neutralize",
                      "survivor", "swift_strike", "slimed", "regret"};
const char* names[] = {"", "打击", "防御", "痛击", "中和", "生存者", "迅捷打击", "黏液", "懊悔"};
string keyFor(CardId id) { return id < 9 ? keys[id] : to_string(id); }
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
    auto* def = catalog ? catalog->findCard(id) : nullptr;
    string base = keyFor(id);
    string variant = (id == 1 || id == 2) ? (green ? "_g" : "_r") : "";
    return icon(def ? def->artKey : "card." + base + ".art",
                "cards/art_" + (id == 8 ? "curse" : base) + variant);
}
string Appearance::potion(PotionId id) const {
    return icon("potion." + to_string(id), id == 1   ? "potions/potion_fire"
                                           : id == 2 ? "potions/potion_block"
                                           : id == 3 ? "potions/potion_energy"
                                                     : "");
}
string Appearance::relic(RelicId id) const {
    return icon("relic." + to_string(id), id == 1   ? "relics/relic_burning_blood"
                                          : id == 2 ? "relics/relic_ring_of_the_snake"
                                                    : "");
}

void cardFace(Node* p, Rect r, const BattleCardView& card, const Appearance& look, bool green) {
    auto* n = group(p, "Card_" + to_string(card.uid));
    n->setPosition(r.origin);
    n->setScaleX(r.size.width / 240);
    n->setScaleY(r.size.height / 330);
    auto id = card.defId;
    const auto* def = look.catalog ? look.catalog->findCard(id) : nullptr;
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
    const bool normal = type != "curse" && type != "status";
    art(n, "cards/card_frame_" + string(green && normal ? "silent_" : "") + type, {0, 0, 240, 330},
        true);
    if (!art(n, look.cardArt(id, green), {25, 160, 190, 126}, true))
        art(n, "ui/hud_deck", box(120, 221, 95, 95));
    art(n, "cards/banner_common", {5, 269, 230, 55}, true);
    string title = card.nameKey.empty() && def ? def->nameKey : card.nameKey;
    if (title.empty())
        title = "card." + keyFor(id) + ".name";
    string display =
        look.tr(title, id > 0 && id < 9 && title == "card." + keyFor(id) + ".name" ? names[id] : title);
    caption(n, display + (card.upgraded ? "+" : ""), box(126, 299, 142, 35), 26,
            card.upgraded ? Color3B{12, 83, 39} : ink);
    art(n, green ? "cards/cost_orb_silent" : "cards/cost_orb", box(31, 294, 61, 61));
    caption(n, card.cost < 0 ? "—" : to_string(card.cost), box(31, 294, 38, 42), 32);
    caption(n, category, box(120, 139, 155, 32), 21, gold);
    string desc = def ? (card.upgraded ? def->upgradedDescriptionKey : def->descriptionKey)
                      : "card." + keyFor(id) + ".desc" + (card.upgraded ? ".upgraded" : "");
    const auto& descriptions = card.upgraded ? look.upgradedDescription : look.description;
    string preview;
    if (card.previewDamage >= 0)
        preview = "伤害 " + to_string(card.previewDamage);
    if (card.previewBlock >= 0)
        preview += (preview.empty() ? "" : "  ") + string("格挡 ") + to_string(card.previewBlock);
    if (!preview.empty() || descriptions.count(id)) {
        string body = descriptions.count(id) ? descriptions.at(id) : look.tr(desc, display);
        if (!preview.empty())
            body += "\n预览 " + preview;
        caption(n, body, box(120, 82, 179, 92), 21);
    } else if (look.text.count(desc))
        caption(n, look.tr(desc), box(120, 83, 179, 91), 22);
    else if (def) {
        // 仅显示目录参数，不推导伤害或计算目标修正。
        string lines;
        for (auto& fx : card.upgraded ? def->upgradedEffects : def->effects) {
            if (!lines.empty())
                lines += "\n";
            if (fx.tag == content::kEffectDamage)
                lines += "伤害 ";
            else if (fx.tag == content::kEffectGainBlock)
                lines += "格挡 ";
            else
                lines += look.tr("status." + to_string(fx.status), fx.status == 1   ? "易伤 "
                                                                   : fx.status == 2 ? "虚弱 "
                                                                                    : "效果 ");
            lines += to_string(fx.a);
        }
        caption(n, lines.empty() ? display : lines, box(120, 83, 179, 91), 23);
    } else
        caption(n, display, box(120, 83, 179, 90), 23, muted);
}
} // namespace spire::render
