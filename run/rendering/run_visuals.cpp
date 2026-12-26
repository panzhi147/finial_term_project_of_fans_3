#include "run/rendering/run_visuals.hpp"
#include <sstream>

namespace spire::render {
namespace {
// 本地化资源按字符串 ID 匹配，译名仅影响显示。
std::map<string, string> readLabels(const string &path) {
    std::map<string, string> result;
    auto files = cocos2d::FileUtils::getInstance();
    if (!files->isFileExist(path))
        return result;
    std::istringstream input(files->getStringFromFile(path));
    string line;
    while (std::getline(input, line)) {
        if (line.compare(0, 3, "\xEF\xBB\xBF") == 0)
            line.erase(0, 3);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const auto tab = line.find('\t');
        if (tab != string::npos && tab + 1 < line.size())
            result[line.substr(0, tab)] = line.substr(tab + 1);
    }
    return result;
}
// 保留战斗层提供的数值和触发条件，只统一显示用语。
string relicDescription(string text) {
    auto replace = [&](const string &from, const string &to) {
        size_t pos = 0;
        while ((pos = text.find(from, pos)) != string::npos) {
            text.replace(pos, from.size(), to);
            pos += to.size();
        }
    };
    replace("星辰", "辉星");
    replace("奥斯蒂", "奥斯提");
    replace("厄运", "灾厄");
    replace("锻造", "铸造");
    return text;
}
} // namespace
// 仅复制展示字段，目录释放后仍可绘制。实体编号与定义编号分开处理。
Appearance battleAppearance(const battle::ContentRegistry &db, const HeroPresets &heroes) {
    Appearance look;
    const auto relicNames = readLabels("relic-names.tsv");
    const auto names = readLabels("card-names.tsv");
    const auto descriptions = readLabels("card-text.tsv");
    for (const auto &[id, h] : heroes) {
        for (auto idCard : h.startingDeck)
            look.images["cost." + std::to_string(idCard)] = "cards/orb_" + id;
        look.text[h.nameKey] = heroName(h);
        look.images["character." + id + ".portrait"] = "sprites/" + h.sprite;
    }
    for (const auto &c : db.cards) {
        look.rarity[c.id] = c.rarity;
        look.plusCost[c.id] = c.upgradedCost < 0 ? c.cost : c.upgradedCost;
        look.plusStar[c.id] = c.upgradedStarCost;
        look.cardNames[c.id] = look.text[c.key] = names.count(c.slug) ? names.at(c.slug) : c.name;
        look.artById[c.id] = c.art.empty() ? "ui/hud_deck" : "cards/" + c.art;
        if (c.slug == "gang_up" || c.slug == "beacon_of_hope")
            look.artById[c.id] = "cards/art_" + c.slug;
        // 公共目录提供展示文本。升级说明缺省时沿用普通说明。
        look.description[c.id] = c.description;
        look.upgradedDescription[c.id] =
            c.upgradedDescription.empty() ? c.description : c.upgradedDescription;
        auto entry = descriptions.find(c.slug);
        if (entry != descriptions.end()) {
            const auto tab = entry->second.find('\t');
            if (tab != string::npos) {
                look.description[c.id] = entry->second.substr(0, tab);
                look.upgradedDescription[c.id] = entry->second.substr(tab + 1);
            }
        }
        const auto key = "card." + std::to_string(c.id);
        look.text[key] = look.cardNames.at(c.id);
        look.text[key + ".desc"] = look.text["card." + c.slug + ".desc"] = cardText(look.description[c.id]);
    }
    for (const auto &e : db.enemies) {
        look.enemyNames[e.id] = look.text[e.key] = e.name;
        // 不同敌人可能共用同一占位图，优先按定义的字符串 ID 取独立立绘。
        const auto key = "first/" + e.slug;
        const bool available = cocos2d::FileUtils::getInstance()->isFileExist("Resources/images/" + key + ".png");
        look.enemies[e.id] = available ? key : "sprites/" + e.sprite;
    }
    auto item = [&](const auto &row, string type, const string &name, const string &description) {
        auto key = type + "." + std::to_string(row.id);
        look.text[key] = look.text[row.key] = name;
        look.text[key + ".desc"] = description;
        look.text[type + "." + row.slug + ".desc"] = description;
        look.images[key] = type + "s/" + row.icon;
    };
    for (const auto &p : db.potions)
        item(p, "potion", p.name, p.description);
    for (const auto &r : db.relics) {
        const auto it = relicNames.find(r.slug);
        item(r, "relic", it == relicNames.end() ? r.name : it->second, relicDescription(r.description));
        // 目录中几件遗物共用占位图，按实际标识选择独立贴图。
        if (r.slug == "philosophers_stone" || r.slug == "runic_cube" || r.slug == "velvet_choker" ||
            r.slug == "black_star")
            look.images["relic." + std::to_string(r.id)] = "relics/relic_" + r.slug;
    }
    const std::map<string, string> labels = {
        {"vulnerable", "易伤"}, {"weak", "虚弱"},   {"strength", "力量"},
        {"poison", "中毒"},     {"frail", "脆弱"},  {"dexterity", "敏捷"},
        {"doom", "灾厄"},       {"thorns", "荆棘"}, {"artifact", "人工制品"}};
    for (const auto &st : db.statuses) {
        auto key = "status." + std::to_string(st.id);
        string slug;
        if (st.key.size() > 12)
            for (char ch : st.key.substr(7, st.key.size() - 12)) {
                if (ch >= 'A' && ch <= 'Z') {
                    if (!slug.empty())
                        slug += '_';
                    ch = char(ch - 'A' + 'a');
                }
                slug += ch;
            }
        look.images[key] = "powers/power_" + slug;
        look.text[key] = look.text[st.key] = labels.count(slug) ? labels.at(slug) : slug;
    }
    return look;
}

// 名称、说明可以有多个检索键。每条定义只生成一行，顺序与内容目录一致。
std::vector<string> encyclopediaRows(const battle::ContentRegistry& db, const Appearance& look) {
    std::vector<string> rows;
    rows.reserve(db.cards.size() + db.relics.size());
    auto append = [&](const auto& entry, const string& type) {
        const auto id = type + "." + std::to_string(entry.id);
        const auto title = look.tr(id, entry.name);
        auto detail = look.tr(id + ".desc", entry.description);
        if (type == "card")
            detail = cardText(detail);
        rows.push_back(title + "    ·    " + (detail.empty() ? "暂无说明" : detail));
    };
    for (const auto& c : db.cards)
        append(c, "card");
    for (const auto& relic : db.relics)
        append(relic, "relic");
    return rows;
}
} // namespace spire::render
