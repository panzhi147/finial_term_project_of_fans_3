#include "run/rendering/run_visuals.hpp"
#include "run/rendering/route_map.hpp"

// Header inclusion alone does not detect a missing override on the concrete renderer.
void verifyRendererConstruction(cocos2d::Node& owner) {
    spire::render::BattleRenderer renderer(owner);
}
