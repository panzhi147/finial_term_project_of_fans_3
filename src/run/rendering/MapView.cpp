#include "run/rendering/MapView.hpp"
#include "run/logic/core/model/RunState.h"
#include <algorithm>
namespace spire {
static render::RoomIcon roomIcon(RoomType type) {
    using Icon = render::RoomIcon;
    switch (type) {
        case RoomType::Monster: return Icon::Monster;
        case RoomType::Elite: return Icon::Elite;
        case RoomType::Rest: return Icon::Rest;
        case RoomType::Shop: return Icon::Shop;
        case RoomType::Treasure: return Icon::Chest;
        case RoomType::Boss: return Icon::Boss;
        default: return Icon::Event;
    }
}

render::RouteView makeRouteView(RunState& run, bool preview) {
    render::RouteView view;
    view.title = actNameCn(run.map().actNumber);
    view.overScene = true;
    view.readOnly = preview;
    const auto reachable = run.map().reachableNextNodes(run.currentNodeId());
    view.hero = std::string(characterSpriteKey(run.localPlayer().characterClass)).substr(5);
    const auto current = run.currentNodeId();
    for (const auto& n : run.map().nodes) {
        using State = render::RouteState;
        auto id = std::to_string(n.id.value());
        auto state = n.id == current ? State::Current : n.visited ? State::Visited : State::Locked;
        if (!preview && std::find(reachable.begin(), reachable.end(), n.id) != reachable.end())
            state = State::Available;
        auto art = n.type == RoomType::Boss ? render::bossMapImage(run.map().actBossId) : "";
        view.nodes.push_back({id, n.floor, roomIcon(n.type), state, roomTypeNameCn(n.type), art, n.col});
        for (auto to : n.nextNodes) {
            auto* next = run.map().findNode(to);
            view.edges.push_back({id, std::to_string(to.value()), n.visited && next && next->visited});
        }
    }
    return view;
}
}
