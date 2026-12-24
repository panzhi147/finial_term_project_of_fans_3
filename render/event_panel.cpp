#include "event_panel.hpp"
#include "battle_board.hpp"
#include "core/model/ContentDatabase.h"
namespace spire::render {
Node *eventPanel(Node *parent, const EventDef &event) {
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
    caption(root, event.body, box(883, 490, 617, 145), 22);
    float pitch = std::min(95.f, 352.f / std::max<size_t>(1, event.choices.size()));
    int i = 0;
    for (const auto &choice : event.choices) {
        auto tile = group(root, choice.id);
        tile->setPosition(568, 396 - pitch * (++i));
        tile->setContentSize({625, pitch - 4});
        art(tile, "rooms/event_button", {0, 0, 625, pitch - 4}, true);
        caption(tile, choice.label, {33, 5, 559, pitch - 14}, 20, gold, true);
    }
    return root;
}
} // namespace spire::render
