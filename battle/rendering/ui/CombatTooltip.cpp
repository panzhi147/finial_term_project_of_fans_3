#include "battle/rendering/ui/CombatTooltip.h"
#include "global/rendering/ui/UiTheme.h"
#include <algorithm>
#include <cmath>

USING_NS_CC;

namespace spire {

CombatTooltip* CombatTooltip::create() {
    auto* node = new (std::nothrow) CombatTooltip();
    if (node && node->init()) {
        node->autorelease();
        return node;
    }
    delete node;
    return nullptr;
}

bool CombatTooltip::init() {
    if (!Node::init()) return false;
    setCascadeOpacityEnabled(true);

    bg_ = DrawNode::create();
    addChild(bg_, 0);

    content_ = Node::create();
    addChild(content_, 1);

    setVisible(false);
    return true;
}

void CombatTooltip::showForHero(const Player& player, const Vec2& anchorPos) {
    renderData(StatusInspector::inspectPlayer(player), anchorPos, true);
}

void CombatTooltip::showForMonster(const Monster& monster, const Player& player, const Vec2& anchorPos) {
    renderData(StatusInspector::inspectMonster(monster, player), anchorPos, false);
}

void CombatTooltip::hide() {
    setVisible(false);
}

void CombatTooltip::renderData(const CombatantTooltipData& data, const Vec2& anchorPos, bool placeRightOfAnchor) {
    bg_->clear();
    content_->removeAllChildren();

    constexpr float kPanelW = 344.0f;
    constexpr float kPadX = 14.0f;
    constexpr float kPadY = 12.0f;
    constexpr float kTextW = kPanelW - 2.0f * kPadX;

    // Build layout top-down in local coords relative to y = 0 (we'll shift or measure totalH afterwards)
    float cursorY = -kPadY;
    std::vector<float> dividerYs;

    auto addWrappedLabel = [&](const std::string& text, float fontSize, const Color3B& col,
                               float x, float maxW) -> Label* {
        auto* lbl = UiTheme::makeLabel(text, fontSize, col, TextHAlignment::LEFT, maxW);
        lbl->setAnchorPoint(Vec2(0.0f, 1.0f));
        lbl->setPosition(Vec2(x, cursorY));
        content_->addChild(lbl, 1);
        const float h = std::max(fontSize + 4.0f, lbl->getContentSize().height);
        cursorY -= h + 4.0f;
        return lbl;
    };

    // Header: Name + HP/Block
    addWrappedLabel(data.headerTitle, 19.0f, data.isMonster ? Color3B(255, 200, 120) : theme::kGoldText, kPadX, kTextW);
    addWrappedLabel(data.hpBlockLine, 14.0f, theme::kCreamText, kPadX, kTextW);

    // Monster Intent section
    if (data.isMonster) {
        cursorY -= 3.0f;
        dividerYs.push_back(cursorY);
        cursorY -= 6.0f;
        addWrappedLabel("即将释放：【" + data.intent.moveTitle + "】", 15.0f, Color3B(255, 130, 115), kPadX, kTextW);
        addWrappedLabel(data.intent.detailText, 13.5f, theme::kCreamText, kPadX, kTextW);
    }

    auto renderStatusGroup = [&](const std::string& sectionTitle,
                                 const Color3B& sectionCol,
                                 const std::vector<StatusEntry>& list,
                                 const std::string& emptyText) {
        cursorY -= 3.0f;
        dividerYs.push_back(cursorY);
        cursorY -= 6.0f;
        addWrappedLabel(sectionTitle, 14.5f, sectionCol, kPadX, kTextW);

        if (list.empty()) {
            addWrappedLabel(emptyText, 13.0f, theme::kMutedText, kPadX, kTextW);
            return;
        }
        for (const auto& entry : list) {
            const float rowTop = cursorY;
            const std::string iconPath = "images/powers/" + entry.iconKey + ".png";
            auto* icon = UiTheme::makeSpriteOrFallback(iconPath, Size(24, 24),
                                                       entry.isDebuff ? Color4B(200, 70, 70, 255) : Color4B(90, 175, 220, 255));
            icon->setScale(20.0f / std::max(1.0f, icon->getContentSize().width));
            icon->setAnchorPoint(Vec2(0.0f, 1.0f));
            icon->setPosition(Vec2(kPadX, rowTop - 1.0f));
            content_->addChild(icon, 1);

            std::string heading = entry.name;
            if (entry.showAmount) {
                heading += " (" + std::to_string(entry.amount) + ")";
            }
            const Color3B headCol = entry.isDebuff ? theme::kRedText : theme::kGreenText;
            auto* headLbl = UiTheme::makeLabel(heading, 14.0f, headCol, TextHAlignment::LEFT, kTextW - 26.0f);
            headLbl->setAnchorPoint(Vec2(0.0f, 1.0f));
            headLbl->setPosition(Vec2(kPadX + 26.0f, rowTop));
            content_->addChild(headLbl, 1);

            const float headH = std::max(18.0f, headLbl->getContentSize().height);
            auto* descLbl = UiTheme::makeLabel(entry.description, 12.5f, theme::kCreamText, TextHAlignment::LEFT, kTextW - 26.0f);
            descLbl->setAnchorPoint(Vec2(0.0f, 1.0f));
            descLbl->setPosition(Vec2(kPadX + 26.0f, rowTop - headH - 2.0f));
            content_->addChild(descLbl, 1);

            const float descH = std::max(16.0f, descLbl->getContentSize().height);
            cursorY = rowTop - headH - descH - 8.0f;
        }
    };

    // Buffs & Active Power Cards section
    renderStatusGroup(data.isMonster ? "被动与增益状态" : "已拥有能力 / 增益",
                      theme::kBlueText, data.buffsAndPowers, "无");

    // Debuffs section (always shown for monsters; shown for player if non-empty or omitted? Wait: user wants buffs/powers + enemy debuffs; showing Hero debuffs when non-empty is clean!)
    if (data.isMonster || !data.debuffs.empty()) {
        renderStatusGroup("受到的减益 (Debuff)", theme::kRedText, data.debuffs, "无");
    }

    const float totalH = std::max(90.0f, -cursorY + kPadY);

    // Shift all children up by totalH so node origin is bottom-left (0, 0) .. (kPanelW, totalH)
    for (auto* child : content_->getChildren()) {
        child->setPositionY(child->getPositionY() + totalH);
    }

    bg_->drawSolidRect(Vec2(0.0f, 0.0f), Vec2(kPanelW, totalH), Color4F(0.06f, 0.08f, 0.13f, 0.94f));
    bg_->drawRect(Vec2(0.0f, 0.0f), Vec2(kPanelW, totalH),
                  data.isMonster ? Color4F(0.82f, 0.42f, 0.28f, 0.95f) : Color4F(0.82f, 0.68f, 0.30f, 0.95f));
    bg_->drawRect(Vec2(2.0f, 2.0f), Vec2(kPanelW - 2.0f, totalH - 2.0f), Color4F(0.25f, 0.25f, 0.34f, 0.85f));
    for (float dy : dividerYs) {
        const float yPos = dy + totalH;
        bg_->drawLine(Vec2(kPadX, yPos), Vec2(kPanelW - kPadX, yPos), Color4F(0.42f, 0.44f, 0.54f, 0.55f));
    }

    // Position next to combatant without clipping off screen or under TopHudBar
    const float maxAllowedH = theme::kDesignH - 84.0f;
    const float tipScale = (totalH > maxAllowedH) ? (maxAllowedH / totalH) : 1.0f;
    setScale(tipScale);
    const float scaledW = kPanelW * tipScale;
    const float scaledH = totalH * tipScale;

    const float desiredX = placeRightOfAnchor ? (anchorPos.x + 120.0f) : (anchorPos.x - 125.0f - scaledW);
    const float desiredY = anchorPos.y + 40.0f;
    const float clampedX = std::clamp(desiredX, 14.0f, std::max(14.0f, theme::kDesignW - scaledW - 14.0f));
    const float maxY = std::max(14.0f, theme::kDesignH - 68.0f - scaledH);
    const float clampedY = std::clamp(desiredY, 14.0f, maxY);

    setContentSize(Size(kPanelW, totalH));
    setPosition(Vec2(clampedX, clampedY));
    setVisible(true);
}

} // namespace spire
