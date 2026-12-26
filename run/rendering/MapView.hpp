#pragma once
#include "run/rendering/route_map.hpp"
namespace spire {
class RunState;
render::RouteView makeRouteView(RunState& run, bool preview);
}
