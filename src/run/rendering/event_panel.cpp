#include "ui/CocosGUI.h"
#include "run/rendering/event_panel.hpp"
#include "battle/rendering/battle_board.hpp"
#include "core/model/ContentDatabase.h"
namespace spire::render {
EventPanel buildEventPanel(Node *parent, const EventDef &event, bool interactive) {
    auto root = group(parent, event.id);
    fill(root, screen, {13, 30, 64});
    cocos2d::Sprite *illustration = nullptr;
    if (event.image == "event_neow") {
        art(root, "rooms/neow_bg", screen, true);
        illustration = animatedArt(root, "neow", box(270, 323, 529, 463));
    } else {
        auto image = "rooms/" + event.image;
        auto area = box(267, 348, 493, 598);
        illustration = art(root, image, area);
        if (!illustration)
            illustration = art(root, image + ".jpg", area);
    }
    if (illustration)
        illustration->setName("Illustration");
    fill(root, box(881, 354, 706, 657), {8, 20, 44}, 149);
    caption(root, event.title, box(883, 607, 648, 62), 36, gold);
    auto* body = caption(root, event.body, box(883, 490, 617, 145), 22);
    auto* choices = interactive ? group(root, "Choices") : root;
    float pitch = std::min(95.f, (interactive ? 235.f : 352.f) / std::max<size_t>(1, event.choices.size()));
    int i = 0;
    for (const auto &choice : event.choices) {
        auto* tile = cocos2d::ui::Layout::create();
        tile->setName(choice.id);
        tile->setTouchEnabled(interactive);
        choices->addChild(tile);
        tile->setPosition({568, 396 - pitch * (++i)});
        tile->setContentSize({625, pitch - 4});
        art(tile, "rooms/event_button", {0, 0, 625, pitch - 4}, true);
        caption(tile, choice.label, {33, 5, 559, pitch - 14}, 20, gold, true);
    }
    return {root, body, choices};
}
Node* eventPanel(Node* parent, const EventDef& event) {
    return buildEventPanel(parent, event, false).root;
}
} // namespace spire::render
