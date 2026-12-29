#include "core/model/Relic.h"
#include "core/model/CombatActions.h"
#include "core/model/CombatEngine.h"
#include "core/model/ContentDatabase.h"
#include "core/model/DeveloperApi.h"

namespace spire {

void RelicHooks::onRelicObtainedForPlayer(Player& player, const std::string& relicId) {
    if (const auto* custom = RelicHookRegistry::findHooks(relicId); custom && custom->onObtain) {
        custom->onObtain(player);
        return;
    }
    if (const auto* def = ContentDatabase::instance().findRelic(relicId); def && !def->triggers.empty()) {
        DeveloperApi::executeDeclarativeRelicTriggers(*def, "onObtain", nullptr, player);
    }
    if (relicId == "strawberry") {
        player.increaseMaxHp(7);
    } else if (relicId == "chosen_cheese") {
        player.increaseMaxHp(10);
    } else if (relicId == "big_mushroom") {
        player.increaseMaxHp(20);
    } else if (relicId == "philosophers_stone") {
        player.maxEnergy += 1;
    } else if (relicId == "velvet_choker") {
        player.maxEnergy += 1;
    } else if (relicId == "tiny_house") {
        player.increaseMaxHp(5);
        player.gold += 50;
    }
}


void RelicHooks::onCombatStart(CombatEngine& engine) {
    for (Player* p : engine.party()) {
        if (!p || !p->isAlive()) continue;
        for (auto& relic : p->relics) {
            relic.usedThisCombat = false;
            if (const auto* custom = RelicHookRegistry::findHooks(relic.defId); custom && custom->onCombatStart) {
                custom->onCombatStart(engine, *p);
                continue;
            }
            if (const auto* def = ContentDatabase::instance().findRelic(relic.defId); def && !def->triggers.empty()) {
                DeveloperApi::executeDeclarativeRelicTriggers(*def, "onCombatStart", &engine, *p);
            }
            if (relic.defId == "anchor") {
                engine.actions().emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), 10, p->uid);
                engine.bus().publish(RelicTriggeredEvent{"anchor", p->uid});
            } else if (relic.defId == "bag_of_marbles") {
                for (const auto& m : engine.monsters()) {
                    if (m.isAlive()) {
                        engine.actions().emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Vulnerable, 1, false, p->uid);
                    }
                }
                engine.bus().publish(RelicTriggeredEvent{"bag_of_marbles", p->uid});
            } else if (relic.defId == "vajra") {
                engine.actions().emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, 1, false, p->uid);
                engine.bus().publish(RelicTriggeredEvent{"vajra", p->uid});
            } else if (relic.defId == "oddly_smooth_stone") {
                engine.actions().emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Dexterity, 1, false, p->uid);
                engine.bus().publish(RelicTriggeredEvent{"oddly_smooth_stone", p->uid});
            } else if (relic.defId == "lantern") {
                engine.actions().emplaceBottom<GainEnergyAction>(1, p->uid);
                engine.bus().publish(RelicTriggeredEvent{"lantern", p->uid});
            } else if (relic.defId == "ring_of_the_snake" || relic.defId == "bag_of_preparation") {
                engine.actions().emplaceBottom<DrawCardsAction>(2, p->uid);
                engine.bus().publish(RelicTriggeredEvent{relic.defId, p->uid});
            } else if (relic.defId == "blood_vial") {
                engine.actions().emplaceBottom<HealAction>(true, MonsterInstanceId::invalid(), 2, p->uid);
                engine.bus().publish(RelicTriggeredEvent{"blood_vial", p->uid});
            } else if (relic.defId == "bronze_scales") {
                engine.actions().emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Thorns, 3, false, p->uid);
                engine.bus().publish(RelicTriggeredEvent{"bronze_scales", p->uid});
            } else if (relic.defId == "crown_of_stars") {
                engine.actions().emplaceBottom<GainStarsAction>(3, p->uid);
                engine.bus().publish(RelicTriggeredEvent{"crown_of_stars", p->uid});
            } else if (relic.defId == "fencing_manual") {
                engine.actions().emplaceBottom<ForgeAction>(6, p->uid);
                engine.bus().publish(RelicTriggeredEvent{"fencing_manual", p->uid});
            } else if (relic.defId == "philosophers_stone") {
                for (const auto& m : engine.monsters()) {
                    if (m.isAlive()) {
                        engine.actions().emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Strength, 1, false, p->uid);
                    }
                }
                engine.bus().publish(RelicTriggeredEvent{"philosophers_stone", p->uid});
            } else if (relic.defId == "slavers_collar" && (engine.isElite() || engine.isBoss())) {
                engine.bus().publish(RelicTriggeredEvent{"slavers_collar", p->uid});
            } else if (relic.defId == "pen_nib") {
                if (relic.counter < 0) relic.counter = 0;
            }
        }
    }
}

void RelicHooks::onPlayerTurnStart(CombatEngine& engine, int turnNumber) {
    for (Player* p : engine.livingPlayers()) {
        for (const auto& relic : p->relics) {
            if (const auto* custom = RelicHookRegistry::findHooks(relic.defId); custom && custom->onTurnStart) {
                custom->onTurnStart(engine, *p, turnNumber);
                continue;
            }
            if (const auto* def = ContentDatabase::instance().findRelic(relic.defId); def && !def->triggers.empty()) {
                DeveloperApi::executeDeclarativeRelicTriggers(*def, "onTurnStart", &engine, *p, turnNumber);
            }
        }
        if (p->hasRelic("bound_phylactery")) {
            engine.actions().emplaceBottom<SummonOstyAction>(1, p->uid);
            engine.bus().publish(RelicTriggeredEvent{"bound_phylactery", p->uid});
        }
        if (turnNumber == 2 && p->hasRelic("horn_cleat")) {
            engine.actions().emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), 14, p->uid);
            engine.bus().publish(RelicTriggeredEvent{"horn_cleat", p->uid});
        }
        if (p->hasRelic("slavers_collar") && (engine.isElite() || engine.isBoss())) {
            engine.actions().emplaceBottom<GainEnergyAction>(1, p->uid);
        }
    }
}

void RelicHooks::onPlayerTurnEnd(CombatEngine& engine) {
    for (Player* p : engine.livingPlayers()) {
        for (const auto& relic : p->relics) {
            if (const auto* custom = RelicHookRegistry::findHooks(relic.defId); custom && custom->onTurnEnd) {
                custom->onTurnEnd(engine, *p);
                continue;
            }
            if (const auto* def = ContentDatabase::instance().findRelic(relic.defId); def && !def->triggers.empty()) {
                DeveloperApi::executeDeclarativeRelicTriggers(*def, "onTurnEnd", &engine, *p);
            }
        }
        if (p->hasRelic("orichalcum") && p->block() == 0) {
            engine.actions().emplaceTop<GainBlockAction>(true, MonsterInstanceId::invalid(), 6, p->uid);
            engine.bus().publish(RelicTriggeredEvent{"orichalcum", p->uid});
        }
        if (p->hasRelic("lunar_pastry")) {
            engine.actions().emplaceBottom<GainStarsAction>(1, p->uid);
            engine.bus().publish(RelicTriggeredEvent{"lunar_pastry", p->uid});
        }
        if (p->hasRelic("art_of_war") && p->attacksPlayedThisTurn == 0) {
            engine.actions().emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnEnergy, 1, false, p->uid);
            engine.bus().publish(RelicTriggeredEvent{"art_of_war", p->uid});
        }
    }
}

void RelicHooks::onVictory(CombatEngine& engine) {
    for (Player* p : engine.party()) {
        if (!p || !p->isAlive()) continue;
        for (const auto& relic : p->relics) {
            if (const auto* custom = RelicHookRegistry::findHooks(relic.defId); custom && custom->onVictory) {
                custom->onVictory(engine, *p);
                continue;
            }
            if (const auto* def = ContentDatabase::instance().findRelic(relic.defId); def && !def->triggers.empty()) {
                DeveloperApi::executeDeclarativeRelicTriggers(*def, "onVictory", &engine, *p);
            }
        }
        if (p->hasRelic("burning_blood")) {
            const int healed = p->heal(6);
            if (healed > 0) {
                engine.bus().publish(HealedEvent{true, MonsterInstanceId::invalid(), healed, p->uid});
            }
            engine.bus().publish(RelicTriggeredEvent{"burning_blood", p->uid});
        }
        if (p->hasRelic("meat_on_the_bone") && p->hp() * 2 <= p->maxHp()) {
            const int healed = p->heal(12);
            if (healed > 0) {
                engine.bus().publish(HealedEvent{true, MonsterInstanceId::invalid(), healed, p->uid});
            }
            engine.bus().publish(RelicTriggeredEvent{"meat_on_the_bone", p->uid});
        }
    }
}

} // namespace spire
