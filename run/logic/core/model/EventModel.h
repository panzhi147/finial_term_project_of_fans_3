#pragma once

#include "core/model/Card.h"
#include "core/model/ContentDatabase.h"
#include "core/model/Types.h"
#include <string>
#include <vector>

namespace spire {

class RunState;

struct EventCardChange {
    CardInstance before;
    CardInstance after;
    bool isTransform = false;
};

struct EventExecutionResult {
    bool completed = true;
    bool needsCardSelectionForUpgrade = false;
    bool needsCardSelectionForRemove = false;
    bool needsCardSelectionForTransform = false;
    std::string summaryText;
    std::vector<EventCardChange> cardChanges;
};

class EventModel {
public:
    /*
        isChoiceAvailable 检查玩家是否满足事件选项的条件。
        -run      当前单局状态。
        -choice   事件选项定义。
    */
    static bool isChoiceAvailable(const RunState& run, const EventChoiceDef& choice);
    /*
        isChoiceAvailableForPlayer 检查玩家是否满足事件选项的条件。
        -run      当前单局状态。
        -pid      目标玩家 ID。
        -choice   事件选项定义。
    */
    static bool isChoiceAvailableForPlayer(const RunState& run, PlayerId pid, const EventChoiceDef& choice);
    /*
        applyChoice 执行事件选项并记录影响。
        -run      当前单局状态。
        -choice   事件选项定义。
        返回 事件执行结果。
    */
    static EventExecutionResult applyChoice(RunState& run, const EventChoiceDef& choice);
    /*
        applyChoiceForPlayer 执行事件选项并记录影响。
        -run      当前单局状态。
        -pid      目标玩家 ID。
        -choice   事件选项定义。
        返回 事件执行结果。
    */
    static EventExecutionResult applyChoiceForPlayer(RunState& run, PlayerId pid, const EventChoiceDef& choice);
};

} // namespace spire
