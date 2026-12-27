#pragma once
#include <functional>
namespace spire {
namespace render { class RouteMap; }
namespace rooms {
void bindMapInput(render::RouteMap* route, bool preview, std::function<void()> onClose = nullptr);
}
}
