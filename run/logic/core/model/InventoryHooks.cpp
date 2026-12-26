#include "core/model/Relic.h"
#include "core/model/Potion.h"
#include "run/logic/core/model/RunState.h"
#include "core/model/DeveloperApi.h"

namespace spire {
void RelicHooks::onRelicObtained(RunState& run, const std::string& relicId) {
    if (relicId == "tiny_house") {
        run.upgradeRandomCards(1);
    }
    onRelicObtainedForPlayer(run.player(), relicId);
}

bool PotionExecutor::useOutsideCombat(RunState& run, int slotIndex, PlayerId targetAlly) {
    return useOutsideCombatForPlayer(run, run.localPlayerId(), slotIndex, targetAlly);
}

bool PotionExecutor::useOutsideCombatForPlayer(RunState& run, PlayerId actorId, int slotIndex, PlayerId targetAlly) {
    if (run.phase() == RunPhase::InCombat) return false;
    Player* actor = run.findPlayerById(actorId);
    if (!actor) return false;
    if (slotIndex < 0 || slotIndex >= static_cast<int>(actor->potions.size())) return false;
    const std::string pid = actor->potions[static_cast<std::size_t>(slotIndex)].defId;
    if (!canUseOutsideCombat(pid)) return false;

    const auto* def = ContentDatabase::instance().findPotion(pid);
    if (!def) return false;

    Player* dest = (targetAlly.isValid() && run.findPlayerById(targetAlly)) ? run.findPlayerById(targetAlly) : actor;
    if (pid == "blood_potion") {
        const int amount = std::max(1, (dest->maxHp() * def->value) / 100);
        dest->heal(amount);
    }
    actor->potions.erase(actor->potions.begin() + slotIndex);
    run.bus().publish(PotionUsedEvent{slotIndex, pid, actor->uid});
    return true;
}

} // namespace spire
