#include "render/run_visuals.hpp"
#include "render/route_map.hpp"

// Header inclusion alone does not detect a missing override on the concrete renderer.
void verifyRendererConstruction(cocos2d::Node& owner) {
    spire::render::BattleRenderer renderer(owner);
}
