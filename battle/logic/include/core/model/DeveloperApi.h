#pragma once

#include "core/model/Card.h"
#include "core/model/ContentDatabase.h"
#include "core/model/MonsterAI.h"
#include "core/model/Types.h"
#include <functional>
#include <memory>
#include <string>

namespace spire {

class CombatEngine;
class Player;

using CustomCardEffectFn = std::function<void(CombatEngine& engine,
                                              const CardInstance& card,
                                              PlayerId actorId,
                                              MonsterInstanceId target,
                                              PlayerId targetAlly,
                                              int xValue)>;

struct CustomRelicHooks {
    std::function<void(Player&)> onObtain;
    std::function<void(CombatEngine&, Player&)> onCombatStart;
    std::function<void(CombatEngine&, Player&, int turnNumber)> onTurnStart;
    std::function<void(CombatEngine&, Player&)> onTurnEnd;
    std::function<void(CombatEngine&, Player&)> onVictory;
};

/**
 * @brief Runtime registry for creator C++ card effect overrides.
 */
class CardEffectRegistry {
public:
    static void registerEffect(const std::string& cardId, CustomCardEffectFn fn);
    static void unregisterEffect(const std::string& cardId);
    static CustomCardEffectFn findEffect(const std::string& cardId);
    static void clear();
};

/**
 * @brief Runtime registry for creator C++ relic hook overrides.
 */
class RelicHookRegistry {
public:
    static void registerHooks(const std::string& relicId, CustomRelicHooks hooks);
    static void unregisterHooks(const std::string& relicId);
    static const CustomRelicHooks* findHooks(const std::string& relicId);
    static void clear();
};

/**
 * @brief Creator-facing C++ & declarative JSON execution API (powers, intents, mods, hot-reload).
 */
class DeveloperApi {
public:
    static bool parsePowerId(const std::string& name, PowerId& out);
    static std::string powerIdKey(PowerId id);
    static bool parseIntentType(const std::string& name, IntentType& out);

    static bool reloadContentAndMods(std::string* outSummary = nullptr);
    static void registerCustomCard(CardDef def, CustomCardEffectFn effectFn = nullptr);
    static void registerCustomMonster(MonsterDef def,
                                      std::function<std::unique_ptr<IMonsterAI>()> aiFactory = nullptr);
    static void registerCustomRelic(RelicDef def, CustomRelicHooks hooks = {});

    static bool executeDeclarativeCardEffects(CombatEngine& engine,
                                              const CardInstance& card,
                                              PlayerId actorId,
                                              MonsterInstanceId target,
                                              PlayerId targetAlly,
                                              int xValue);

    static void executeDeclarativeRelicTriggers(const RelicDef& def,
                                                const std::string& hookName,
                                                CombatEngine* engine,
                                                Player& player,
                                                int turnNumber = 0);
};

} // namespace spire
