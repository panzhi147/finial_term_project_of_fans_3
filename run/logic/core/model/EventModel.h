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
    static bool isChoiceAvailable(const RunState& run, const EventChoiceDef& choice);
    static bool isChoiceAvailableForPlayer(const RunState& run, PlayerId pid, const EventChoiceDef& choice);
    static EventExecutionResult applyChoice(RunState& run, const EventChoiceDef& choice);
    static EventExecutionResult applyChoiceForPlayer(RunState& run, PlayerId pid, const EventChoiceDef& choice);
};

} // namespace spire
