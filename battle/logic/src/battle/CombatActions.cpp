#include "core/model/CombatActions.h"
#include "core/model/CombatEngine.h"
#include "core/model/DamageCalculator.h"
#include "core/model/MonsterAI.h"
#include <algorithm>

namespace spire {

namespace {

Player& resolvePlayer(CombatEngine& ctx, PlayerId pid) {
    if (Player* p = ctx.findPlayer(pid)) return *p;
    return ctx.player();
}

} // namespace

void DamageAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;

    if (targetIsPlayer_) {
        Player& player = resolvePlayer(ctx, playerId_);
        if (!player.isAlive()) return;

        // STS2 Co-op Tank redirection: split incoming enemy attack damage with living Tank ally
        if (type_ == DamageType::Normal && !fromTankRedirect_ && sourceMonster_.isValid() && amount_ > 1) {
            Player* tankAlly = nullptr;
            for (Player* ally : ctx.livingPlayers()) {
                if (ally->uid != player.uid && ally->powers().has(PowerId::Tank)) {
                    tankAlly = ally;
                    break;
                }
            }
            if (tankAlly) {
                const int allyShare = amount_ / 2;
                const int tankShare = amount_ - allyShare;
                if (tankShare > 0) {
                    ctx.actions().emplaceTop<DamageAction>(target_, tankShare, type_, true, true, sourceMonster_, tankAlly->uid, true);
                }
                amount_ = allyShare;
            }
        }

        const bool hasTorii = player.hasRelic("torii");
        if (amount_ > 1 && player.powers().has(PowerId::Intangible)) {
            amount_ = 1;
        }

        // Resolve Block + Osty interception + Torii + Beating Remnant cleanly
        HitResolution hit;
        if (type_ == DamageType::HpLoss) {
            int rem = std::max(0, amount_);
            if (player.hasRelic("beating_remnant")) {
                const int allowed = std::max(0, 20 - player.hpLostThisTurn);
                if (rem > allowed) {
                    rem = allowed;
                    ctx.bus().publish(RelicTriggeredEvent{"beating_remnant", player.uid});
                }
            }
            hit.hpLost = player.takeUnblockedHpLoss(rem);
        } else {
            int remaining = std::max(0, amount_);
            if (player.block() > 0 && remaining > 0) {
                const int absorbed = std::min(player.block(), remaining);
                player.setBlock(player.block() - absorbed);
                hit.blocked = absorbed;
                remaining -= absorbed;
            }
            if (remaining > 0 && type_ == DamageType::Normal && player.ostyHp > 0) {
                const int ostyAbsorbed = std::min(player.ostyHp, remaining);
                player.ostyHp -= ostyAbsorbed;
                remaining -= ostyAbsorbed;
                if (player.ostyHp <= 0) {
                    player.ostyHp = 0;
                    player.ostyMaxHp = 0;
                }
                ctx.bus().publish(OstyChangedEvent{player.ostyHp, player.ostyMaxHp, player.uid});
                ctx.refreshHandDisplay(player.uid);
            }
            if (remaining > 0) {
                if (hasTorii && type_ == DamageType::Normal && remaining >= 2 && remaining <= 5) {
                    remaining = 1;
                    hit.toriiTriggered = true;
                }
                if (player.hasRelic("beating_remnant")) {
                    const int allowed = std::max(0, 20 - player.hpLostThisTurn);
                    if (remaining > allowed) {
                        remaining = allowed;
                        ctx.bus().publish(RelicTriggeredEvent{"beating_remnant", player.uid});
                    }
                }
                hit.hpLost = player.takeUnblockedHpLoss(remaining);
            }
        }
        if (hit.hpLost > 0) {
            player.hpLostThisTurn += hit.hpLost;
            ctx.onPlayerLostHp(hit.hpLost, player.uid);
        }
        ctx.bus().publish(DamageDealtEvent{
            true, MonsterInstanceId::invalid(), sourceMonster_, hit.hpLost, hit.blocked, type_, !player.isAlive(), player.uid
        });
        // Flame Barrier & Thorns retaliation when player is attacked by a monster
        if (type_ == DamageType::Normal && sourceMonster_.isValid()) {
            const int fb = player.powers().get(PowerId::FlameBarrier);
            if (fb > 0) {
                ctx.actions().emplaceTop<DamageAction>(sourceMonster_, fb, DamageType::Thorns, true, false, MonsterInstanceId::invalid(), player.uid);
            }
            const int thorns = player.powers().get(PowerId::Thorns);
            if (thorns > 0) {
                ctx.actions().emplaceTop<DamageAction>(sourceMonster_, thorns, DamageType::Thorns, true, false, MonsterInstanceId::invalid(), player.uid);
            }
        }
        ctx.checkEndOfCombatConditions();
        return;
    }

    Monster* m = ctx.findMonster(target_);
    if (!m || !m->isAlive()) return;

    Player& actor = resolvePlayer(ctx, playerId_);
    const int dmg = isPrecomputed_
                        ? std::max(0, amount_)
                        : DamageCalculator::computePlayerAttackDamage(amount_, actor, m, 1, true);

    if (type_ == DamageType::Normal) {
        m->attacksReceivedByPlayerThisTurn[actor.uid.value()] += 1;
    }

    const HitResolution hit = DamageCalculator::resolveIncomingHit(*m, dmg, type_, false, false);
    ctx.recordPlayerDamageDealt(hit.hpLost);
    ctx.bus().publish(DamageDealtEvent{
        false, m->uid, MonsterInstanceId::invalid(), hit.hpLost, hit.blocked, type_, !m->isAlive(), actor.uid
    });

    if (hit.hpLost > 0) {
        ctx.onMonsterTookUnblockedDamage(*m, hit.hpLost, type_, actor.uid);
    }
    m = ctx.findMonster(target_);
    if (type_ == DamageType::Normal && m && m->isAlive() && m->powers().has(PowerId::Thorns)) {
        const int thorns = m->powers().get(PowerId::Thorns);
        ctx.actions().emplaceTop<DamageAction>(MonsterInstanceId::invalid(), thorns, DamageType::Thorns, true, true, m->uid, actor.uid);
    }
    if (m && !m->isAlive() && !m->splitTriggered) {
        ctx.onMonsterDied(*m);
        if (fatalMaxHpGain_ > 0) {
            actor.increaseMaxHp(fatalMaxHpGain_);
            ctx.bus().publish(HealedEvent{true, MonsterInstanceId::invalid(), fatalMaxHpGain_, actor.uid});
        }
        if (fatalGoldGain_ > 0) {
            actor.gold += fatalGoldGain_;
        }
    }
    ctx.checkEndOfCombatConditions();
}

void DamageAllEnemiesAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    Player& actor = resolvePlayer(ctx, actorId_);
    int totalUnblocked = 0;
    std::vector<MonsterInstanceId> targets;
    for (const auto& m : ctx.monsters()) {
        if (m.isAlive()) targets.push_back(m.uid);
    }

    for (MonsterInstanceId uid : targets) {
        Monster* m = ctx.findMonster(uid);
        if (!m || !m->isAlive()) continue;
        const int dmg = (isPrecomputed_ || damageType_ != DamageType::Normal)
                            ? std::max(0, baseDamage_)
                            : DamageCalculator::computePlayerAttackDamage(baseDamage_, actor, m, 1, true, extraFlatBonus_);
        if (damageType_ == DamageType::Normal) {
            m->attacksReceivedByPlayerThisTurn[actor.uid.value()] += 1;
        }
        const HitResolution hit = DamageCalculator::resolveIncomingHit(*m, dmg, damageType_, false, false);
        totalUnblocked += hit.hpLost;
        ctx.recordPlayerDamageDealt(hit.hpLost);
        ctx.bus().publish(DamageDealtEvent{
            false, m->uid, MonsterInstanceId::invalid(), hit.hpLost, hit.blocked, damageType_, !m->isAlive(), actor.uid
        });
        if (hit.hpLost > 0) {
            ctx.onMonsterTookUnblockedDamage(*m, hit.hpLost, damageType_, actor.uid);
        }
        m = ctx.findMonster(uid);
        if (damageType_ == DamageType::Normal && m && m->isAlive() && m->powers().has(PowerId::Thorns)) {
            const int thorns = m->powers().get(PowerId::Thorns);
            ctx.actions().emplaceTop<DamageAction>(MonsterInstanceId::invalid(), thorns, DamageType::Thorns, true, true, m->uid, actor.uid);
        }
        if (m && !m->isAlive() && !m->splitTriggered) {
            ctx.onMonsterDied(*m);
        }
    }

    if (healFromUnblocked_ && totalUnblocked > 0 && actor.isAlive()) {
        const int healed = actor.heal(totalUnblocked);
        if (healed > 0) {
            ctx.bus().publish(HealedEvent{true, MonsterInstanceId::invalid(), healed, actor.uid});
        }
    }
    ctx.checkEndOfCombatConditions();
}

void RandomEnemyDamageAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    Monster* m = ctx.pickRandomLivingMonster();
    if (!m) return;
    Player& actor = resolvePlayer(ctx, actorId_);
    const int dmg = DamageCalculator::computePlayerAttackDamage(baseDamage_, actor, m, 1, true, extraFlatBonus_);
    m->attacksReceivedByPlayerThisTurn[actor.uid.value()] += 1;
    const HitResolution hit = DamageCalculator::resolveIncomingHit(*m, dmg, DamageType::Normal, false, false);
    ctx.recordPlayerDamageDealt(hit.hpLost);
    ctx.bus().publish(DamageDealtEvent{
        false, m->uid, MonsterInstanceId::invalid(), hit.hpLost, hit.blocked, DamageType::Normal, !m->isAlive(), actor.uid
    });
    MonsterInstanceId uid = m->uid;
    if (hit.hpLost > 0) {
        ctx.onMonsterTookUnblockedDamage(*m, hit.hpLost, DamageType::Normal, actor.uid);
    }
    m = ctx.findMonster(uid);
    if (m && m->isAlive() && m->powers().has(PowerId::Thorns)) {
        const int thorns = m->powers().get(PowerId::Thorns);
        ctx.actions().emplaceTop<DamageAction>(MonsterInstanceId::invalid(), thorns, DamageType::Thorns, true, true, m->uid, actor.uid);
    }
    if (m && !m->isAlive() && !m->splitTriggered) {
        ctx.onMonsterDied(*m);
    }
    ctx.checkEndOfCombatConditions();
}

void GainBlockAction::execute(CombatEngine& ctx) {
    if (amount_ <= 0) return;
    if (targetIsPlayer_) {
        Player& player = resolvePlayer(ctx, playerId_);
        if (!player.isAlive()) return;
        player.gainBlock(amount_);
        ctx.bus().publish(BlockGainedEvent{true, MonsterInstanceId::invalid(), amount_, player.block(), player.uid});
        if (!fromBeaconShare_ && player.powers().has(PowerId::BeaconOfHope)) {
            const int shared = amount_ / 2;
            if (shared > 0) {
                for (Player* ally : ctx.livingPlayers()) {
                    if (ally->uid != player.uid) {
                        ctx.actions().emplaceTop<GainBlockAction>(true, MonsterInstanceId::invalid(), shared, ally->uid, true);
                    }
                }
            }
        }
    } else {
        Monster* m = ctx.findMonster(targetMonster_);
        if (!m || !m->isAlive()) return;
        m->gainBlock(amount_);
        ctx.bus().publish(BlockGainedEvent{false, m->uid, amount_, m->block()});
    }
}

void ApplyPowerAction::execute(CombatEngine& ctx) {
    if (amount_ == 0) return;
    if (targetIsPlayer_) {
        Player& player = resolvePlayer(ctx, playerId_);
        if (!player.isAlive()) return;
        const int applied = player.powers().apply(power_, amount_, markJustApplied_);
        if (applied != 0) {
            ctx.bus().publish(PowerChangedEvent{
                true, MonsterInstanceId::invalid(), power_, player.powers().get(power_), applied, player.uid
            });
        }
    } else {
        Monster* m = ctx.findMonster(targetMonster_);
        if (!m || !m->isAlive()) return;
        const int applied = m->powers().apply(power_, amount_, markJustApplied_);
        if (applied != 0) {
            ctx.bus().publish(PowerChangedEvent{
                false, m->uid, power_, m->powers().get(power_), applied, playerId_
            });
            const bool isDebuff = isDebuffPower(power_) ||
                                  ((power_ == PowerId::Strength || power_ == PowerId::Dexterity) && applied < 0);
            Player& actor = resolvePlayer(ctx, playerId_);
            if (isDebuff && actor.powers().has(PowerId::SadisticNature)) {
                const int sadDmg = actor.powers().get(PowerId::SadisticNature);
                ctx.actions().emplaceTop<DamageAction>(m->uid, sadDmg, DamageType::Thorns, true, false, MonsterInstanceId::invalid(), actor.uid);
            }
        }
    }
}

void DrawCardsAction::execute(CombatEngine& ctx) {
    ctx.drawCardsImmediate(count_, actorId_);
}

void HealAction::execute(CombatEngine& ctx) {
    if (amount_ <= 0) return;
    if (targetIsPlayer_) {
        Player& player = resolvePlayer(ctx, playerId_);
        const int h = player.heal(amount_);
        if (h > 0) ctx.bus().publish(HealedEvent{true, MonsterInstanceId::invalid(), h, player.uid});
    } else {
        Monster* m = ctx.findMonster(targetMonster_);
        if (m && m->isAlive()) {
            const int h = m->heal(amount_);
            if (h > 0) ctx.bus().publish(HealedEvent{false, m->uid, h});
        }
    }
}

void GainEnergyAction::execute(CombatEngine& ctx) {
    Player& actor = resolvePlayer(ctx, actorId_);
    actor.energy = std::max(0, actor.energy + amount_);
    ctx.bus().publish(EnergyChangedEvent{actor.energy, actor.maxEnergy, actor.uid});
}

void AddTempCardAction::execute(CombatEngine& ctx) {
    for (int i = 0; i < count_; ++i) {
        ctx.addTempCard(cardId_, dest_, upgraded_, actorId_);
    }
}

void ExhaustRandomHandAction::execute(CombatEngine& ctx) {
    for (int i = 0; i < count_; ++i) {
        ctx.exhaustRandomCardFromHand(actorId_);
    }
}

void DiscardRandomHandAction::execute(CombatEngine& ctx) {
    ctx.discardRandomCardsFromHand(count_, actorId_);
}

void ApplyPoisonAction::execute(CombatEngine& ctx) {
    if (amount_ <= 0 || ctx.isCombatOver()) return;
    Monster* m = randomEnemy_ ? ctx.pickRandomLivingMonster() : ctx.findMonster(target_);
    if (!m || !m->isAlive()) return;

    Player& actor = resolvePlayer(ctx, actorId_);
    int totalApplied = m->powers().apply(PowerId::Poison, amount_, false);
    if (totalApplied > 0 && actor.hasRelic("snecko_skull")) {
        totalApplied += m->powers().apply(PowerId::Poison, 1, false);
        ctx.bus().publish(RelicTriggeredEvent{"snecko_skull", actor.uid});
    }
    if (totalApplied != 0) {
        ctx.bus().publish(PowerChangedEvent{false, m->uid, PowerId::Poison, m->powers().get(PowerId::Poison), totalApplied, actor.uid});
        if (totalApplied > 0 && m->isAlive() && actor.powers().has(PowerId::SadisticNature)) {
            const int sadDmg = actor.powers().get(PowerId::SadisticNature);
            ctx.actions().emplaceTop<DamageAction>(m->uid, sadDmg, DamageType::Thorns, true, false, MonsterInstanceId::invalid(), actor.uid);
        }
    }
}

void PiercingWailAction::execute(CombatEngine& ctx) {
    if (amount_ <= 0 || ctx.isCombatOver()) return;
    Player& actor = resolvePlayer(ctx, actorId_);
    for (auto& m : ctx.monsters()) {
        if (!m.isAlive()) continue;
        const int applied = m.powers().apply(PowerId::Strength, -amount_, false);
        if (applied != 0) {
            ctx.bus().publish(PowerChangedEvent{false, m.uid, PowerId::Strength, m.powers().get(PowerId::Strength), applied, actor.uid});
            m.powers().apply(PowerId::GainStrengthEot, amount_, false);
            if (actor.powers().has(PowerId::SadisticNature)) {
                const int sadDmg = actor.powers().get(PowerId::SadisticNature);
                ctx.actions().emplaceTop<DamageAction>(m.uid, sadDmg, DamageType::Thorns, true, false, MonsterInstanceId::invalid(), actor.uid);
            }
        }
    }
}

void UpgradeHandAction::execute(CombatEngine& ctx) {
    ctx.upgradeCardsInHand(allCards_, actorId_);
}

void RequestCardChoiceAction::execute(CombatEngine& ctx) {
    ctx.beginCardChoice(purpose_, range_, promptTitle_, actorId_);
}

void FinishCardPlayAction::execute(CombatEngine& ctx) {
    ctx.finishInFlightCardPlay(actorId_);
}

void BaneSecondHitAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    Monster* m = ctx.findMonster(target_);
    if (!m || !m->isAlive() || !m->powers().has(PowerId::Poison)) return;
    Player& actor = resolvePlayer(ctx, actorId_);
    const int dmg = DamageCalculator::computePlayerAttackDamage(baseDamage_, actor, m, 1, true, extraFlatBonus_);
    ctx.actions().emplaceTop<DamageAction>(target_, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), actor.uid);
}

void BodySlamAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    Monster* m = ctx.findMonster(target_);
    if (!m || !m->isAlive()) return;
    Player& actor = resolvePlayer(ctx, actorId_);
    const int extraFlat = (isZeroCost_ && actor.hasRelic("wrist_blade")) ? 4 : 0;
    const int dmg = DamageCalculator::computePlayerAttackDamage(actor.block(), actor, m, 1, true, extraFlat);
    ctx.actions().emplaceTop<DamageAction>(target_, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), actor.uid);
}

void EntrenchAction::execute(CombatEngine& ctx) {
    Player& actor = resolvePlayer(ctx, actorId_);
    const int curBlock = actor.block();
    if (curBlock > 0) {
        ctx.actions().emplaceTop<GainBlockAction>(true, MonsterInstanceId::invalid(), curBlock, actor.uid);
    }
}

void EnemyExecuteIntentAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    Monster* m = ctx.findMonster(monsterUid_);
    if (!m || !m->isAlive()) return;

    const int prevBlock = m->block();
    if (!m->powers().has(PowerId::Barricade)) {
        m->clearBlock();
        if (prevBlock > 0) {
            ctx.bus().publish(BlockClearedEvent{false, m->uid, prevBlock});
        }
    }

    // 0. Poison ticks at the start of the enemy's turn (bypasses Block!)
    if (m->powers().has(PowerId::Poison)) {
        const int poisonDmg = m->powers().get(PowerId::Poison);
        const HitResolution phit = DamageCalculator::resolveIncomingHit(*m, poisonDmg, DamageType::HpLoss, false, false);
        ctx.recordPlayerDamageDealt(phit.hpLost);
        ctx.bus().publish(DamageDealtEvent{
            false, m->uid, MonsterInstanceId::invalid(), phit.hpLost, 0, DamageType::HpLoss, !m->isAlive()
        });
        m->powers().apply(PowerId::Poison, -1, false);
        ctx.bus().publish(PowerChangedEvent{false, m->uid, PowerId::Poison, m->powers().get(PowerId::Poison), -1});

        if (!m->isAlive()) {
            ctx.onMonsterDied(*m);
            ctx.checkEndOfCombatConditions();
            return;
        }
        if ((m->defId == "slime_boss" || m->defId == "acid_slime_l" || m->defId == "spike_slime_l") &&
            !m->splitTriggered && m->hp() * 2 <= m->maxHp()) {
            m->splitTriggered = true;
            ctx.spawnSplitSlimes(m->uid);
            return;
        }
    }

    const MonsterIntent intent = m->intent;
    ctx.bus().publish(EnemyActedEvent{m->uid, intent.moveId});
    m->moveHistory.push_back(intent.moveId);
    m->turnCount += 1;

    std::vector<ActionPipeline<CombatEngine>::ActionPtr> batch;

    // 1. Block first if Defend / AttackDefend / DefendBuff
    if (intent.blockGain > 0) {
        if (intent.blockAllMonsters) {
            for (const auto& allyM : ctx.monsters()) {
                if (allyM.isAlive()) {
                    batch.push_back(std::make_unique<GainBlockAction>(false, allyM.uid, intent.blockGain));
                }
            }
        } else {
            batch.push_back(std::make_unique<GainBlockAction>(false, m->uid, intent.blockGain));
        }
    }

    // 1b. Special Boss / Act 2 / Act 3 moves (Stun, Heal, BuffAll, Explosive/Fading)
    if (m->defId == "ceremonial_beast" && intent.moveId == 99) {
        m->aiPhase = 101;
    }
    if (m->defId == "waterfall_giant") {
        if (intent.moveId == 4) {
            batch.push_back(std::make_unique<HealAction>(false, m->uid, 15));
        } else if (intent.moveId == 5) {
            m->aiPhase += 1;
        }
    }
    if (m->defId == "time_eater" && intent.moveId == 4) {
        const int halfMax = m->maxHp() / 2;
        if (m->hp() < halfMax) {
            batch.push_back(std::make_unique<HealAction>(false, m->uid, halfMax - m->hp()));
        }
    }
    if (intent.healAllies > 0) {
        for (const auto& allyM : ctx.monsters()) {
            if (allyM.isAlive()) {
                batch.push_back(std::make_unique<HealAction>(false, allyM.uid, intent.healAllies));
            }
        }
    }

    // 2. Attack hits & Debuffs target all living party players
    const std::vector<Player*> living = ctx.livingPlayers();
    if (intent.baseDamage > 0 && intent.hitCount > 0) {
        ctx.bus().publish(MonsterAttackAnimEvent{m->uid, intent.type, intent.hitCount});
        for (Player* targetP : living) {
            for (int h = 0; h < intent.hitCount; ++h) {
                const int dmg = DamageCalculator::computeMonsterAttackDamage(intent.baseDamage, *m, *targetP);
                batch.push_back(std::make_unique<DamageAction>(
                    MonsterInstanceId::invalid(), dmg, DamageType::Normal, true, true, m->uid, targetP->uid));
            }
        }
    } else if (intent.blockGain > 0 || intent.buffAmount != 0 || intent.debuffAmount != 0 ||
               intent.healAllies > 0 || !intent.statusCardId.empty() ||
               (m->defId == "waterfall_giant" && (intent.moveId == 4 || intent.moveId == 5))) {
        ctx.bus().publish(MonsterAttackAnimEvent{m->uid, intent.type, 0});
    }

    // 3. Buffs (Strength / Ritual / Enrage / SteamEruption / Team buffs)
    if (intent.buffAmount != 0) {
        if (intent.buffAllMonsters ||
            (m->defId == "kin_follower" && intent.moveId == 2) ||
            (m->defId == "kin_priest" && intent.moveId == 4)) {
            batch.push_back(std::make_unique<BuffAllMonstersAction>(intent.buffPower, intent.buffAmount));
        } else {
            batch.push_back(std::make_unique<ApplyPowerAction>(false, m->uid, intent.buffPower, intent.buffAmount, false));
        }
    }

    // 4. Debuffs on all living players
    if (intent.debuffAmount != 0) {
        for (Player* targetP : living) {
            if (m->defId == "lagavulin" && intent.moveId == 2) {
                batch.push_back(std::make_unique<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, -1, false, targetP->uid));
                batch.push_back(std::make_unique<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Dexterity, -1, false, targetP->uid));
            } else if (m->defId == "the_guardian" && intent.moveId == 3) {
                batch.push_back(std::make_unique<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Weak, 2, true, targetP->uid));
                batch.push_back(std::make_unique<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Vulnerable, 2, true, targetP->uid));
            } else {
                batch.push_back(std::make_unique<ApplyPowerAction>(true, MonsterInstanceId::invalid(), intent.debuffPower, intent.debuffAmount, true, targetP->uid));
            }
        }
    }

    // 5. Status cards
    if (!intent.statusCardId.empty() && intent.statusCount > 0) {
        for (Player* targetP : living) {
            batch.push_back(std::make_unique<AddTempCardAction>(intent.statusCardId, PileDestination::Discard, false, intent.statusCount, targetP->uid));
        }
    }

    // 6. Monster end-of-turn powers (Ritual, Metallicize, debuff decrement) + Special Guardian Twin Slam transition
    if (m->defId == "the_guardian" && m->defensiveMode && intent.moveId == 11) {
        m->defensiveMode = false;
        m->powers().remove(PowerId::SharpHide);
        m->modeShiftBase += 10;
        m->modeShiftRemaining = m->modeShiftBase;
        m->powers().set(PowerId::ModeShift, m->modeShiftRemaining);
        m->aiPhase = 0;
    }

    if (m->powers().has(PowerId::Metallicize)) {
        batch.push_back(std::make_unique<GainBlockAction>(false, m->uid, m->powers().get(PowerId::Metallicize)));
    }
    if (m->powers().has(PowerId::PlatedArmor)) {
        batch.push_back(std::make_unique<GainBlockAction>(false, m->uid, m->powers().get(PowerId::PlatedArmor)));
    }
    if (m->powers().has(PowerId::Explosive)) {
        const int expLeft = m->powers().get(PowerId::Explosive) - 1;
        if (expLeft <= 0) {
            m->powers().remove(PowerId::Explosive);
            for (Player* targetP : living) {
                batch.push_back(std::make_unique<DamageAction>(
                    MonsterInstanceId::invalid(), 30, DamageType::Thorns, true, true, m->uid, targetP->uid));
            }
            batch.push_back(std::make_unique<DamageAction>(
                m->uid, m->maxHp() + m->block() + 10, DamageType::HpLoss, true, false));
        } else {
            m->powers().set(PowerId::Explosive, expLeft);
            ctx.bus().publish(PowerChangedEvent{false, m->uid, PowerId::Explosive, expLeft, -1});
        }
    }
    if (m->powers().has(PowerId::Fading)) {
        const int fadeLeft = m->powers().get(PowerId::Fading) - 1;
        if (fadeLeft <= 0) {
            m->powers().remove(PowerId::Fading);
            batch.push_back(std::make_unique<DamageAction>(
                m->uid, m->maxHp() + m->block() + 10, DamageType::HpLoss, true, false));
        } else {
            m->powers().set(PowerId::Fading, fadeLeft);
            ctx.bus().publish(PowerChangedEvent{false, m->uid, PowerId::Fading, fadeLeft, -1});
        }
    }
    if (m->powers().has(PowerId::Ritual)) {
        const int r = m->powers().get(PowerId::Ritual);
        batch.push_back(std::make_unique<ApplyPowerAction>(false, m->uid, PowerId::Strength, r, false));
    }
    if (m->powers().has(PowerId::GainStrengthEot)) {
        const int restore = m->powers().get(PowerId::GainStrengthEot);
        m->powers().remove(PowerId::GainStrengthEot);
        batch.push_back(std::make_unique<ApplyPowerAction>(false, m->uid, PowerId::Strength, restore, false));
    }

    // Tick monster turn-based debuffs
    for (PowerId changed : m->powers().tickEndOfRound()) {
        ctx.bus().publish(PowerChangedEvent{false, m->uid, changed, m->powers().get(changed), -1});
    }

    // End-of-enemy-turn Doom execution check (after all actions & debuff ticks)
    batch.push_back(std::make_unique<DoomCheckAction>(m->uid));

    // Push monster sub-actions to TOP in reverse order so they complete before next monster and FinishEnemyTurnAction
    for (auto it = batch.rbegin(); it != batch.rend(); ++it) {
        ctx.actions().addToTop(std::move(*it));
    }
}

void FinishEnemyTurnAction::execute(CombatEngine& ctx) {
    ctx.onAllEnemiesFinishedTurn();
}

void SummonOstyAction::execute(CombatEngine& ctx) {
    if (amount_ <= 0 || ctx.isCombatOver()) return;
    Player& player = resolvePlayer(ctx, actorId_);
    if (!player.isAlive()) return;
    if (player.ostyHp <= 0) {
        player.ostyHp = 0;
        player.ostyMaxHp = 0;
    }
    player.ostyMaxHp += amount_;
    player.ostyHp += amount_;
    ctx.bus().publish(OstyChangedEvent{player.ostyHp, player.ostyMaxHp, player.uid});
    ctx.refreshHandDisplay(player.uid);
    if (player.hasRelic("bone_flute")) {
        ctx.actions().emplaceTop<GainBlockAction>(true, MonsterInstanceId::invalid(), 3, player.uid);
        ctx.bus().publish(RelicTriggeredEvent{"bone_flute", player.uid});
    }
}

void GainStarsAction::execute(CombatEngine& ctx) {
    if (amount_ == 0 || ctx.isCombatOver()) return;
    Player& player = resolvePlayer(ctx, actorId_);
    if (amount_ > 0) {
        player.starsGainedThisTurn += amount_;
    }
    player.stars = std::max(0, player.stars + amount_);
    ctx.bus().publish(StarChangedEvent{player.stars, player.uid});
    ctx.refreshHandDisplay(player.uid);
}

void ForgeAction::execute(CombatEngine& ctx) {
    if (amount_ <= 0 || ctx.isCombatOver()) return;
    Player& player = resolvePlayer(ctx, actorId_);
    player.forgeBonus += amount_;
    if (!ctx.hasCardInCombatPiles("sovereign_blade", player.uid)) {
        ctx.addTempCard("sovereign_blade", PileDestination::Hand, false, player.uid);
    } else {
        ctx.refreshHandDisplay(player.uid);
    }
}

void DoubleForgeAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    Player& player = resolvePlayer(ctx, actorId_);
    player.forgeBonus *= 2;
    ctx.refreshHandDisplay(player.uid);
}

void SummonForthAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    ctx.retrieveCardToHand("sovereign_blade", actorId_);
}

void BuffAllMonstersAction::execute(CombatEngine& ctx) {
    if (amount_ == 0 || ctx.isCombatOver()) return;
    for (auto& m : ctx.monsters()) {
        if (!m.isAlive()) continue;
        const int applied = m.powers().apply(power_, amount_, false);
        if (applied != 0) {
            ctx.bus().publish(PowerChangedEvent{false, m.uid, power_, m.powers().get(power_), applied});
        }
    }
}

void DoomCheckAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    Monster* m = ctx.findMonster(monsterUid_);
    if (!m || !m->isAlive()) return;
    const int doom = m->powers().get(PowerId::Doom);
    if (doom <= 0 || doom < m->hp()) return;

    const int leftoverHp = m->hp();
    const bool isMinion = (m->defId == "kin_follower" || m->defId == "bronze_orb" ||
                           m->defId == "torch_head" || m->defId == "dagger_minion");
    m->initHp(0, m->maxHp());
    m->clearBlock();
    ctx.recordPlayerDamageDealt(leftoverHp);
    ctx.bus().publish(DamageDealtEvent{false, m->uid, MonsterInstanceId::invalid(), leftoverHp, 0, DamageType::HpLoss, true});

    if (!isMinion) {
        for (Player* p : ctx.livingPlayers()) {
            if (p->hasRelic("book_repair_knife")) {
                const int healed = p->heal(4);
                if (healed > 0) {
                    ctx.bus().publish(HealedEvent{true, MonsterInstanceId::invalid(), healed, p->uid});
                }
                ctx.bus().publish(RelicTriggeredEvent{"book_repair_knife", p->uid});
            }
        }
    }

    ctx.onMonsterDied(*m);
    ctx.checkEndOfCombatConditions();
}

void UpgradeAllCombatCardsAction::execute(CombatEngine& ctx) {
    if (ctx.isCombatOver()) return;
    ctx.upgradeAllCombatCards(actorId_);
}

void HandOfGreedCheckAction::execute(CombatEngine& ctx) {
    const Monster* m = ctx.findMonster(target_);
    if (m && !m->isAlive() && !m->splitTriggered && goldGain_ > 0) {
        resolvePlayer(ctx, actorId_).gold += goldGain_;
    }
}

void TempStrengthDownAction::execute(CombatEngine& ctx) {
    if (amount_ <= 0 || ctx.isCombatOver()) return;
    Monster* m = ctx.findMonster(target_);
    if (!m || !m->isAlive()) return;
    const int applied = m->powers().apply(PowerId::Strength, -amount_, false);
    if (applied != 0) {
        ctx.bus().publish(PowerChangedEvent{false, m->uid, PowerId::Strength, m->powers().get(PowerId::Strength), applied, actorId_});
        m->powers().apply(PowerId::GainStrengthEot, amount_, false);
        Player& actor = resolvePlayer(ctx, actorId_);
        if (actor.powers().has(PowerId::SadisticNature)) {
            const int sadDmg = actor.powers().get(PowerId::SadisticNature);
            ctx.actions().emplaceTop<DamageAction>(m->uid, sadDmg, DamageType::Thorns, true, false, MonsterInstanceId::invalid(), actor.uid);
        }
    }
}

} // namespace spire
