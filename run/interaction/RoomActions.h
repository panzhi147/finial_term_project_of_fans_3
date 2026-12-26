#pragma once
#include <functional>
#include "core/model/Types.h"
namespace cocos2d { class Node; class Label; }
namespace spire {
struct EventChoiceDef;
struct EventDef;
class SceneNavigator;
namespace rooms {
bool selectNode(SceneNavigator& nav, MapNodeId id);
void bindChoices(cocos2d::Node* container, const EventDef& event,
                 std::function<void(const EventChoiceDef&)> choose);
void voteEvent(cocos2d::Node* parent, const EventChoiceDef& choice, bool blessing);
void selectTreasure(int slot);
void watchNotice(cocos2d::Label* label);
void rewardClaimed();
void leave(SceneNavigator& nav);
}
}
