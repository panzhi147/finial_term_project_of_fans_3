#include "run/rendering/event_panel.hpp"
#include "core/model/ContentDatabase.h"
#include <stdexcept>
namespace spire::render {
size_t testEventPanels() {
    ContentDatabase catalog;
    std::string error;
    if (!catalog.loadFromDirectory("Resources/data", &error))
        throw std::runtime_error(error);
    auto parent = Node::create();
    for (const auto &event : catalog.allEvents()) {
        auto panel = eventPanel(parent, event);
        if (!panel->getChildByName("Illustration"))
            throw std::runtime_error(event.image);
        for (auto &choice : event.choices)
            if (!panel->getChildByName(choice.id))
                throw std::runtime_error(choice.id);
        panel->removeFromParent();
    }
    return catalog.allEvents().size();
}
} // namespace spire::render
