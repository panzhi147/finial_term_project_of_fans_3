#include "core/model/DeveloperApi.h"
#include "core/model/CombatActions.h"
#include "core/model/CombatEngine.h"
#include <algorithm>
#include <sstream>
#include <unordered_map>

namespace spire {

namespace {

std::unordered_map<std::string, CustomCardEffectFn>& cardEffectMap() {
    static std::unordered_map<std::string, CustomCardEffectFn> m;
    return m;
}

std::unordered_map<std::string, CustomRelicHooks>& relicHookMap() {
    static std::unordered_map<std::string, CustomRelicHooks> m;
    return m;
}

struct PowerMapEntry {
    const char* name;
    PowerId id;
};

constexpr PowerMapEntry kPowerTable[] = {
    {"Strength", PowerId::Strength},
    {"Dexterity", PowerId::Dexterity},
    {"Vulnerable", PowerId::Vulnerable},
    {"Weak", PowerId::Weak},
    {"Frail", PowerId::Frail},
    {"Ritual", PowerId::Ritual},
    {"Enrage", PowerId::Enrage},
    {"Metallicize", PowerId::Metallicize},
    {"Barricade", PowerId::Barricade},
    {"DemonForm", PowerId::DemonForm},
    {"SharpHide", PowerId::SharpHide},
    {"CurlUp", PowerId::CurlUp},
    {"Artifact", PowerId::Artifact},
    {"FlameBarrier", PowerId::FlameBarrier},
    {"FeelNoPain", PowerId::FeelNoPain},
    {"Combust", PowerId::Combust},
    {"DarkEmbrace", PowerId::DarkEmbrace},
    {"LoseStrengthEot", PowerId::LoseStrengthEot},
    {"NoDraw", PowerId::NoDraw},
    {"SporeCloud", PowerId::SporeCloud},
    {"ModeShift", PowerId::ModeShift},
    {"Sleeping", PowerId::Sleeping},
    {"Poison", PowerId::Poison},
    {"Accuracy", PowerId::Accuracy},
    {"NoxiousFumes", PowerId::NoxiousFumes},
    {"InfiniteBlades", PowerId::InfiniteBlades},
    {"Blur", PowerId::Blur},
    {"NextTurnBlock", PowerId::NextTurnBlock},
    {"NextTurnEnergy", PowerId::NextTurnEnergy},
    {"NextTurnDraw", PowerId::NextTurnDraw},
    {"AfterImage", PowerId::AfterImage},
    {"ThousandCuts", PowerId::ThousandCuts},
    {"Envenom", PowerId::Envenom},
    {"GainStrengthEot", PowerId::GainStrengthEot},
    {"Doom", PowerId::Doom},
    {"Thorns", PowerId::Thorns},
    {"Plow", PowerId::Plow},
    {"Ringing", PowerId::Ringing},
    {"SteamEruption", PowerId::SteamEruption},
    {"Reanimate", PowerId::Reanimate},
    {"ChildOfStars", PowerId::ChildOfStars},
    {"SeekingEdge", PowerId::SeekingEdge},
    {"Haunt", PowerId::Haunt},
    {"LichForm", PowerId::LichForm},
    {"Furnace", PowerId::Furnace},
    {"Genesis", PowerId::Genesis},
    {"NextTurnStars", PowerId::NextTurnStars},
    {"SadisticNature", PowerId::SadisticNature},
    {"StarEmperor", PowerId::StarEmperor},
    {"Tank", PowerId::Tank},
    {"BeaconOfHope", PowerId::BeaconOfHope},
    {"Flanking", PowerId::Flanking},
    {"PlatedArmor", PowerId::PlatedArmor},
    {"Curiosity", PowerId::Curiosity},
    {"TimeWarp", PowerId::TimeWarp},
    {"Unawakened", PowerId::Unawakened},
    {"Fading", PowerId::Fading},
    {"Explosive", PowerId::Explosive},
    {"Hex", PowerId::Hex},
    {"Intangible", PowerId::Intangible}
};

PileDestination parseDest(const std::string& s) {
    if (s == "Hand") return PileDestination::Hand;
    if (s == "DrawTop") return PileDestination::DrawTop;
    if (s == "DrawRandom") return PileDestination::DrawRandom;
    return PileDestination::Discard;
}

} // namespace

void CardEffectRegistry::registerEffect(const std::string& cardId, CustomCardEffectFn fn) {
    cardEffectMap()[cardId] = std::move(fn);
}

void CardEffectRegistry::unregisterEffect(const std::string& cardId) {
    cardEffectMap().erase(cardId);
}

CustomCardEffectFn CardEffectRegistry::findEffect(const std::string& cardId) {
    auto& m = cardEffectMap();
    auto it = m.find(cardId);
    return (it == m.end()) ? CustomCardEffectFn{} : it->second;
}

void CardEffectRegistry::clear() {
    cardEffectMap().clear();
}

void RelicHookRegistry::registerHooks(const std::string& relicId, CustomRelicHooks hooks) {
    relicHookMap()[relicId] = std::move(hooks);
}

void RelicHookRegistry::unregisterHooks(const std::string& relicId) {
    relicHookMap().erase(relicId);
}

const CustomRelicHooks* RelicHookRegistry::findHooks(const std::string& relicId) {
    auto& m = relicHookMap();
    auto it = m.find(relicId);
    return (it == m.end()) ? nullptr : &it->second;
}

void RelicHookRegistry::clear() {
    relicHookMap().clear();
}

bool DeveloperApi::parsePowerId(const std::string& name, PowerId& out) {
    for (const auto& entry : kPowerTable) {
        if (name == entry.name) {
            out = entry.id;
            return true;
        }
    }
    return false;
}

std::string DeveloperApi::powerIdKey(PowerId id) {
    for (const auto& entry : kPowerTable) {
        if (entry.id == id) return entry.name;
    }
    return "Strength";
}

bool DeveloperApi::parseIntentType(const std::string& name, IntentType& out) {
    if (name == "Attack")       { out = IntentType::Attack; return true; }
    if (name == "AttackDefend") { out = IntentType::AttackDefend; return true; }
    if (name == "AttackDebuff") { out = IntentType::AttackDebuff; return true; }
    if (name == "AttackBuff")   { out = IntentType::AttackBuff; return true; }
    if (name == "Defend")       { out = IntentType::Defend; return true; }
    if (name == "DefendBuff")   { out = IntentType::DefendBuff; return true; }
    if (name == "Buff")         { out = IntentType::Buff; return true; }
    if (name == "Debuff")       { out = IntentType::Debuff; return true; }
    if (name == "StrongDebuff") { out = IntentType::StrongDebuff; return true; }
    if (name == "Sleep")        { out = IntentType::Sleep; return true; }
    if (name == "Escape")       { out = IntentType::Escape; return true; }
    if (name == "Unknown")      { out = IntentType::Unknown; return true; }
    return false;
}

bool DeveloperApi::reloadContentAndMods(std::string* outSummary) {
    auto& db = ContentDatabase::instance();
    std::string err;
    if (!db.reload(&err)) {
        if (outSummary) *outSummary = "重载失败: " + err;
        return false;
    }
    if (outSummary) {
        std::ostringstream ss;
        ss << "重载完成：卡牌 " << db.allCards().size()
           << " · 怪物 " << db.allMonsters().size()
           << " · 遗物 " << db.allRelics().size()
           << " · Mod " << db.loadedModNames().size() << " 个";
        *outSummary = ss.str();
    }
    return true;
}

void DeveloperApi::registerCustomCard(CardDef def, CustomCardEffectFn effectFn) {
    const std::string id = def.id;
    ContentDatabase::instance().upsertCard(std::move(def));
    if (effectFn) {
        CardEffectRegistry::registerEffect(id, std::move(effectFn));
    }
}

void DeveloperApi::registerCustomMonster(MonsterDef def,
                                         std::function<std::unique_ptr<IMonsterAI>()> aiFactory) {
    const std::string id = def.id;
    ContentDatabase::instance().upsertMonster(std::move(def));
    if (aiFactory) {
        MonsterAIRegistry::registerCustomAI(id, std::move(aiFactory));
    }
}

void DeveloperApi::registerCustomRelic(RelicDef def, CustomRelicHooks hooks) {
    const std::string id = def.id;
    ContentDatabase::instance().upsertRelic(std::move(def));
    RelicHookRegistry::registerHooks(id, std::move(hooks));
}

bool DeveloperApi::executeDeclarativeCardEffects(CombatEngine& engine,
                                                 const CardInstance& card,
                                                 PlayerId actorId,
                                                 MonsterInstanceId target,
                                                 PlayerId targetAlly,
                                                 int xValue) {
    const auto* def = card.def();
    if (!def) return false;
    const auto& effects = card.upgraded && !def->upgradedEffects.empty() ? def->upgradedEffects : def->customEffects;
    if (effects.empty()) return false;

    const Player* actor = engine.findPlayer(actorId);
    const PlayerId resolvedAlly = targetAlly.isValid() ? targetAlly : actorId;
    std::vector<PlayerId> recipients;
    if (def->target == TargetType::AllAllies) {
        for (const auto* p : engine.livingPlayers()) recipients.push_back(p->uid);
    } else recipients.push_back(resolvedAlly);

    for (const auto& ef : effects) {
        int val = card.upgraded ? ef.upgradedValue : ef.value;
        int hits = card.upgraded ? ef.upgradedHits : ef.hits;
        if (ef.useCardStat) {
            if (ef.op == "damage" || ef.op == "damage_all" || ef.op == "damage_random") {
                val = card.baseDamage();
            } else if (ef.op == "block") {
                val = card.baseBlock();
            } else {
                val = card.magic();
            }
        }
        if (card.isXCost() && ef.op != "apply_power_target" && ef.op != "apply_power_self") {
            hits = std::max(0, xValue) * std::max(1, hits);
            if (!hits) continue;
        }

        if (ef.op == "damage") {
            const int dmg = engine.previewDamageFor(actorId, card, engine.findMonster(target));
            for (int h = 0; h < std::max(1, hits); ++h) {
                engine.actions().emplaceBottom<DamageAction>(
                    target, ef.useCardStat ? dmg : val, DamageType::Normal,
                    ef.useCardStat, false, MonsterInstanceId::invalid(), actorId);
            }
        } else if (ef.op == "damage_all") {
            for (int h = 0; h < std::max(1, hits); ++h) {
                engine.actions().emplaceBottom<DamageAllEnemiesAction>(
                    val, false, false, DamageType::Normal, actorId);
            }
        } else if (ef.op == "damage_random") {
            for (int h = 0; h < std::max(1, hits); ++h) {
                engine.actions().emplaceBottom<RandomEnemyDamageAction>(val, actorId);
            }
        } else if (ef.op == "block") {
            const int blk = ef.useCardStat ? engine.previewBlockFor(actorId, card) : val;
            if (blk > 0) {
                for (auto id : recipients) engine.actions().emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), blk, id);
            }
        } else if (ef.op == "draw") {
            engine.actions().emplaceBottom<DrawCardsAction>(val, actorId);
        } else if (ef.op == "gain_energy") {
            engine.actions().emplaceBottom<GainEnergyAction>(val, actorId);
        } else if (ef.op == "gain_stars") {
            engine.actions().emplaceBottom<GainStarsAction>(val, actorId);
        } else if (ef.op == "heal") {
            for (auto id : recipients) engine.actions().emplaceBottom<HealAction>(true, MonsterInstanceId::invalid(), val, id);
        } else if (ef.op == "summon_osty") {
            engine.actions().emplaceBottom<SummonOstyAction>(val, resolvedAlly);
        } else if (ef.op == "forge") {
            engine.actions().emplaceBottom<ForgeAction>(val, actorId);
        } else if (ef.op == "add_temp_card") {
            if (!ef.param.empty()) {
                engine.actions().emplaceBottom<AddTempCardAction>(
                    ef.param, parseDest(ef.dest), card.upgraded && val > 0, std::max(1, hits), actorId);
            }
        } else if (ef.op == "lose_hp") {
            engine.actions().emplaceBottom<DamageAction>(
                MonsterInstanceId::invalid(), val, DamageType::HpLoss, true, true, MonsterInstanceId::invalid(), actorId);
        } else if (ef.op == "choose_discard" || ef.op == "choose_exhaust") {
            const auto purpose = ef.op == "choose_discard" ? CardChoicePurpose::DiscardFromHand : CardChoicePurpose::ExhaustFromHand;
            engine.actions().emplaceBottom<RequestCardChoiceAction>(purpose, card.choiceRange(val, &ef), ef.op, actorId);
        } else if (ef.op == "discard_random") {
            engine.actions().emplaceBottom<DiscardRandomHandAction>(std::max(1, val), actorId);
        } else if (ef.op == "exhaust_random") {
            engine.actions().emplaceBottom<ExhaustRandomHandAction>(std::max(1, val), actorId);
        } else if (ef.op == "upgrade_hand") {
            engine.actions().emplaceBottom<UpgradeHandAction>(val != 0 || card.upgraded, actorId);
        } else if (ef.op == "apply_power_self") {
            PowerId pid{};
            if (parsePowerId(ef.param, pid)) {
                for (auto id : recipients) engine.actions().emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), pid, val, false, id);
            }
        } else if (ef.op == "apply_power_target") {
            PowerId pid{};
            if (parsePowerId(ef.param, pid)) {
                if (pid == PowerId::Poison) {
                    engine.actions().emplaceBottom<ApplyPoisonAction>(target, val, false, actorId);
                } else {
                    engine.actions().emplaceBottom<ApplyPowerAction>(false, target, pid, val, isDebuffPower(pid), actorId);
                }
            }
        } else if (ef.op == "apply_power_all") {
            PowerId pid{};
            if (parsePowerId(ef.param, pid)) {
                for (const auto& m : engine.monsters()) {
                    if (!m.isAlive()) continue;
                    if (pid == PowerId::Poison) {
                        engine.actions().emplaceBottom<ApplyPoisonAction>(m.uid, val, false, actorId);
                    } else {
                        engine.actions().emplaceBottom<ApplyPowerAction>(false, m.uid, pid, val, isDebuffPower(pid), actorId);
                    }
                }
            }
        }
    }
    (void)actor;
    return true;
}

void DeveloperApi::executeDeclarativeRelicTriggers(const RelicDef& def,
                                                 const std::string& hookName,
                                                 CombatEngine* engine,
                                                 Player& player,
                                                 int turnNumber) {
    for (const auto& tr : def.triggers) {
        if (tr.hook != hookName) continue;
        if (tr.hook == "onTurnStart" && tr.triggerTurn > 0 && tr.triggerTurn != turnNumber) continue;

        if (hookName == "onObtain") {
            if (tr.op == "increase_max_hp" && tr.value > 0) {
                player.increaseMaxHp(tr.value);
            } else if (tr.op == "gain_gold" && tr.value != 0) {
                player.gold = std::max(0, player.gold + tr.value);
            } else if (tr.op == "heal" && tr.value > 0) {
                player.heal(tr.value);
            }
            continue;
        }

        if (!engine) continue;
        if (hookName == "onVictory") {
            if (tr.op == "heal" && tr.value > 0) {
                const int h = player.heal(tr.value);
                if (h > 0) engine->bus().publish(HealedEvent{true, MonsterInstanceId::invalid(), h, player.uid});
            }
            engine->bus().publish(RelicTriggeredEvent{def.id, player.uid});
            continue;
        }

        if (tr.op == "block" && tr.value > 0) {
            engine->actions().emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), tr.value, player.uid);
        } else if (tr.op == "draw" && tr.value > 0) {
            engine->actions().emplaceBottom<DrawCardsAction>(tr.value, player.uid);
        } else if (tr.op == "gain_energy" && tr.value != 0) {
            engine->actions().emplaceBottom<GainEnergyAction>(tr.value, player.uid);
        } else if (tr.op == "gain_stars" && tr.value != 0) {
            engine->actions().emplaceBottom<GainStarsAction>(tr.value, player.uid);
        } else if (tr.op == "heal" && tr.value > 0) {
            engine->actions().emplaceBottom<HealAction>(true, MonsterInstanceId::invalid(), tr.value, player.uid);
        } else if (tr.op == "summon_osty" && tr.value > 0) {
            engine->actions().emplaceBottom<SummonOstyAction>(tr.value, player.uid);
        } else if (tr.op == "forge" && tr.value > 0) {
            engine->actions().emplaceBottom<ForgeAction>(tr.value, player.uid);
        } else if (tr.op == "apply_power_self") {
            PowerId pid{};
            if (parsePowerId(tr.param, pid)) {
                engine->actions().emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), pid, tr.value, false, player.uid);
            }
        } else if (tr.op == "apply_power_all") {
            PowerId pid{};
            if (parsePowerId(tr.param, pid)) {
                for (const auto& m : engine->monsters()) {
                    if (!m.isAlive()) continue;
                    if (pid == PowerId::Poison) {
                        engine->actions().emplaceBottom<ApplyPoisonAction>(m.uid, tr.value, false, player.uid);
                    } else {
                        engine->actions().emplaceBottom<ApplyPowerAction>(false, m.uid, pid, tr.value, isDebuffPower(pid), player.uid);
                    }
                }
            }
        } else if (tr.op == "damage_all" && tr.value > 0) {
            engine->actions().emplaceBottom<DamageAllEnemiesAction>(tr.value, false, true, DamageType::Thorns, player.uid);
        } else if (tr.op == "add_temp_card" && !tr.param.empty()) {
            engine->actions().emplaceBottom<AddTempCardAction>(tr.param, PileDestination::Hand, false, std::max(1, tr.value), player.uid);
        }
        engine->bus().publish(RelicTriggeredEvent{def.id, player.uid});
    }
}

} // namespace spire
