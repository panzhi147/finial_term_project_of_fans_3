#include "battle/rendering/battle_board.hpp"
#if COCOS2D_VERSION >= 0x00040000
#include "renderer/backend/Device.h"
#include "renderer/backend/ProgramState.h"
#else
#include "renderer/CCGLProgramCache.h"
#endif
#include "renderer/ccShaders.h"

namespace spire::render {
using namespace battle;
using std::to_string;
namespace {
// Cocos 标签按内容缩放，先在 UTF-8 字符边界折行。
string wrap(const string &text) {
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
string Appearance::tr(const string &key, const string &fallback) const {
    auto it = text.find(key);
    if (it != text.end() && !it->second.empty())
        return it->second;
    // 交互接口既可传中文原文，也可传资源键。未命中的资源键不能直接显示。
    if (key.empty())
        return fallback;
    const bool resource = key.find('.') != string::npos &&
        key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == string::npos &&
        key.find_first_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") != string::npos;
    if (resource)
        return fallback.empty() ? "暂无说明" : fallback;
    return key;
}
string Appearance::icon(const string &key, const string &fallback) const {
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
string cardText(string text, const BattleCardView *view) {
    auto replace = [&](const string &token, int value) {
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

static const std::vector<std::pair<string, string>> terms = {
    {"虚无", "回合结束时仍在手牌中就会消耗。"},
    {"格挡", "在下个回合前阻挡伤害。"},
    {"保留", "回合结束时留在手牌中。"},
    {"消耗", "本场战斗中移入消耗堆。"},
    {"奥斯提", "替你承受未被格挡的攻击伤害。"},
    {"召唤", "召回奥斯提或增加它的生命。"},
    {"易伤", "受到的攻击伤害增加 50%。"},
    {"虚弱", "攻击造成的伤害降低 25%。"},
    {"力量", "提高攻击造成的伤害。"},
    {"敏捷", "增加卡牌提供的格挡。"},
    {"中毒", "回合开始时失去生命，随后中毒减少。"},
    {"辉星", "储君使用的额外资源，可跨回合保留。"},
    {"灾厄", "生命不高于灾厄时，在敌方回合结束时死亡。"},
    {"灵魂", "用来抽牌的临时技能牌。"},
    {"抽牌堆", "回合开始时从这里抽牌。"},
    {"弃牌堆", "抽牌堆不够时洗回抽牌堆。"},
    {"手牌", "你当前持有的卡牌。"},
    {"能量", "打出卡牌需要支付的资源。"}};
void cardHints(Node *p, const BattleCardView &c, const Appearance &a, float x, float y) {
    auto &descriptions = c.upgraded ? a.upgradedDescription : a.description;
    if (!descriptions.count(c.defId))
        return;
    string text = descriptions.at(c.defId);
    if (c.ethereal)
        text += "虚无";
    if (c.retain)
        text += "保留";
    if (c.exhaust)
        text += "消耗";
    int count = 0;
    y = std::clamp(y, 238.f, 620.f);
    for (auto &t : terms)
        if (text.find(t.first) != string::npos) {
            plate(p, box(x, y, 278, 78));
            caption(p, t.first, box(x, y + 17, 250, 28), 20, gold, true);
            caption(p, t.second, box(x, y - 14, 250, 26), 17, ivory, true);
            y -= 81;
            if (++count == 3)
                break;
        }
}
void cardFace(Node *p, Rect r, const BattleCardView &card, const Appearance &look, bool green,
              int energy) {
    auto *n = group(p, "Card_" + to_string(card.uid));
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
    auto rarity = look.rarity.count(id) ? look.rarity.at(id) : Rarity::Common;
    auto tint = rarity == Rarity::Rare       ? Color3B{255, 203, 59}
                : rarity == Rarity::Uncommon ? Color3B{85, 210, 255}
                                             : Color3B{212, 211, 202};
    if (auto ribbon = art(n, "rooms/card_banner", {0, 261, 240, 70}, true)) {
#if COCOS2D_VERSION >= 0x00040000
        static const char* kRarityRibbonFrag =
            "#ifdef GL_ES\n"
            "precision lowp float;\n"
            "#endif\n"
            "varying vec4 v_fragmentColor;\n"
            "varying vec2 v_texCoord;\n"
            "uniform sampler2D u_texture;\n"
            "void main(){\n"
            "    vec4 t = texture2D(u_texture, v_texCoord);\n"
            "    gl_FragColor = vec4(v_fragmentColor.rgb * t.g, t.a * v_fragmentColor.a);\n"
            "}\n";
        auto* program = cocos2d::backend::Device::getInstance()->newProgram(
            cocos2d::positionTextureColor_vert, kRarityRibbonFrag);
        if (program) {
            auto* ps = new (std::nothrow) cocos2d::backend::ProgramState(program);
            if (ps) {
                ribbon->setProgramState(ps);
                ps->release();
            }
            program->release();
        }
#else
        auto cache = cocos2d::GLProgramCache::getInstance();
        auto program = cache->getGLProgram("RarityRibbon");
        if (!program) {
            program = cocos2d::GLProgram::createWithByteArrays(
                cocos2d::ccPositionTextureColor_noMVP_vert,
                "varying vec4 v_fragmentColor; varying vec2 v_texCoord;"
                "void main(){vec4 t=texture2D(CC_Texture0,v_texCoord);"
                "gl_FragColor=vec4(v_fragmentColor.rgb*t.g,t.a*v_fragmentColor.a);}");
            if (program)
                cache->addGLProgram(program, "RarityRibbon");
        }
        if (program)
            ribbon->setGLProgram(program);
#endif
        ribbon->setColor(tint);
    }
    string display =
        look.tr(card.nameKey, look.cardNames.count(id) ? look.cardNames.at(id) : "#" + to_string(id));
    caption(n, display + (card.upgraded ? "+" : ""), box(126, 306, 142, 29), 26,
            card.upgraded ? Color3B{12, 83, 39} : ink);
    art(n, look.icon("cost." + to_string(id), green ? "cards/orb_silent" : "cards/orb_ironclad"),
        box(29, 298, 62, 62));
    caption(n,
            card.xCost      ? "X"
            : card.cost < 0 ? "—"
                            : to_string(card.cost),
            box(29, 298, 38, 42), 32,
            energy >= 0 && !card.xCost && card.cost > energy ? Color3B{255, 73, 82} : ivory);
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
    caption(n, category, box(120, 129, 187, 27), 20, tint);
    const auto &descriptions = card.upgraded ? look.upgradedDescription : look.description;
    string body;
    if (descriptions.count(id))
        body = wrap(cardText(descriptions.at(id), &card));
    auto lines = std::count(body.begin(), body.end(), '\n') + 1;
    float step = std::min(21.f, 92.f / lines), y = 69 + (lines - 1) * step / 2;
    for (size_t pos = 0; pos < body.size();) {
        auto end = body.find('\n', pos);
        auto line = body.substr(pos, end - pos);
        auto row = group(n);
        float w = 0;
        for (size_t j = 0; j < line.size();) {
            bool marked = false;
            size_t len = 1;
            for (auto &term : terms)
                if (line.compare(j, term.first.size(), term.first) == 0) {
                    marked = true;
                    len = term.first.size();
                    break;
                }
            if (!marked)
                while (j + len < line.size() && (line[j + len] & 192) == 128)
                    ++len;
            auto label = caption(row, line.substr(j, len), {w, -step / 2, 130, step}, step * .84f,
                                 marked ? gold : ivory, true);
            if (label)
                w += label->getBoundingBox().size.width;
            j += len;
        }
        float scale = std::min(1.f, 197.f / std::max(1.f, w));
        row->setScale(scale);
        row->setPosition(120 - w * scale / 2, y);
        y -= step;
        if (end == string::npos)
            break;
        pos = end + 1;
    }
}
} // namespace spire::render
