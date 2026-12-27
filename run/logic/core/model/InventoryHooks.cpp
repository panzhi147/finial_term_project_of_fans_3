#include "core/model/Relic.h"
#include "core/model/Potion.h"
#include "run/logic/core/model/RunState.h"
#include "core/model/DeveloperApi.h"

namespace spire {
/*
    onRelicObtained 触发获得遗物时的即时效果。
    -run       当前单局状态。
    -relicId   遗物定义 ID。
*/
void RelicHooks::onRelicObtained(RunState& run, const std::string& relicId) {
    if (relicId == "tiny_house") {
        run.upgradeRandomCards(1);
    }
    onRelicObtainedForPlayer(run.player(), relicId);
}

/*
    useOutsideCombat 在战斗外使用药水。
    -run          当前单局状态。
    -slotIndex    药水槽下标。
    -targetAlly   目标队友，无效时作用于使用者。
    返回 战斗中、槽位无效或药水不可用时返回 false。
*/
bool PotionExecutor::useOutsideCombat(RunState& run, int slotIndex, PlayerId targetAlly) {
    return useOutsideCombatForPlayer(run, run.localPlayerId(), slotIndex, targetAlly);
}

/*
    useOutsideCombatForPlayer 在战斗外使用药水。
    -run          当前单局状态。
    -actorId      使用药水的玩家 ID。
    -slotIndex    药水槽下标。
    -targetAlly   目标队友，无效时作用于使用者。
    返回 战斗中、槽位无效或药水不可用时返回 false。
*/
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
