#include "run/logic/core/model/EventModel.h"
#include "run/logic/core/model/RunState.h"
#include <algorithm>
#include <sstream>
#include <vector>

namespace spire {

namespace {
std::vector<std::string> splitEffect(const std::string& s) {
    std::vector<std::string> parts;
    std::istringstream ss(s);
    std::string tok;
    while (std::getline(ss, tok, ':')) {
        parts.push_back(tok);
    }
    return parts;
}
} // namespace

/*
    isChoiceAvailable 检查玩家是否满足事件选项的条件。
    -run      当前单局状态。
    -choice   事件选项定义。
*/
bool EventModel::isChoiceAvailable(const RunState& run, const EventChoiceDef& choice) {
    return isChoiceAvailableForPlayer(run, run.localPlayerId(), choice);
}

/*
    isChoiceAvailableForPlayer 检查玩家是否满足事件选项的条件。
    -run      当前单局状态。
    -pid      目标玩家 ID。
    -choice   事件选项定义。
*/
bool EventModel::isChoiceAvailableForPlayer(const RunState& run, PlayerId pid, const EventChoiceDef& choice) {
    const Player* p = run.findPlayerById(pid);
    if (!p) p = &run.player();
    return p->gold >= choice.minGold;
}

/*
    applyChoice 执行事件选项并记录影响。
    -run      当前单局状态。
    -choice   事件选项定义。
    返回 事件执行结果。
*/
EventExecutionResult EventModel::applyChoice(RunState& run, const EventChoiceDef& choice) {
    return applyChoiceForPlayer(run, run.localPlayerId(), choice);
}

/*
    applyChoiceForPlayer 执行事件选项并记录影响。
    -run      当前单局状态。
    -pid      目标玩家 ID。
    -choice   事件选项定义。
    返回 事件执行结果。
*/
EventExecutionResult EventModel::applyChoiceForPlayer(RunState& run, PlayerId pid, const EventChoiceDef& choice) {
    EventExecutionResult res;
    Player* actor = run.findPlayerById(pid);
    if (!actor) actor = &run.player();
    const PlayerId actorId = actor->uid;

    if (!isChoiceAvailableForPlayer(run, actorId, choice)) {
        res.completed = false;
        res.summaryText = "金币不足，无法选择该项。";
        return res;
    }

    const auto parts = splitEffect(choice.effect);
    if (parts.empty()) return res;
    const std::string& op = parts[0];

    if (op == "leave") {
        res.summaryText = "你转身离开了此地。";
    } else if (op == "gain_max_hp" && parts.size() >= 2) {
        const int amt = std::stoi(parts[1]);
        actor->increaseMaxHp(amt);
        res.summaryText = "最大生命值提高了 " + std::to_string(amt) + " 点。";
    } else if (op == "gain_gold" && parts.size() >= 2) {
        const int amt = std::stoi(parts[1]);
        actor->gold += amt;
        run.stats().goldEarned += amt;
        res.summaryText = "获得了 " + std::to_string(amt) + " 金币。";
    } else if (op == "gain_relic") {
        const std::string rid = run.grantRandomRelicForPlayer(actorId, RelicTier::Common);
        const auto* rdef = ContentDatabase::instance().findRelic(rid);
        res.summaryText = std::string("获得了遗物：") + (rdef ? rdef->name : rid);
    } else if (op == "upgrade_card") {
        res.completed = false;
        res.needsCardSelectionForUpgrade = true;
        res.summaryText = "请选择一张牌进行升级。";
    } else if (op == "remove_card") {
        res.completed = false;
        res.needsCardSelectionForRemove = true;
        res.summaryText = "请选择一张牌从牌组中移除。";
    } else if (op == "transform_card") {
        res.completed = false;
        res.needsCardSelectionForTransform = true;
        res.summaryText = "请选择一张牌进行随机蜕变。";
    } else if (op == "heal_percent" && parts.size() >= 2) {
        const int pct = std::stoi(parts[1]);
        const int amt = std::max(1, (actor->maxHp() * pct) / 100);
        const int healed = actor->heal(amt);
        res.summaryText = "回复了 " + std::to_string(healed) + " 点生命。";
    } else if (op == "relic_and_curse" && parts.size() >= 2) {
        const std::string rid = run.grantRandomRelicForPlayer(actorId, RelicTier::Common);
        run.addCardToPlayerDeck(actorId, parts[1], false);
        const auto* rdef = ContentDatabase::instance().findRelic(rid);
        res.summaryText = std::string("获得遗物：") + (rdef ? rdef->name : rid) + "，但牌组加入了诅咒“受伤”。";
    } else if (op == "pay_gold_heal" && parts.size() >= 3) {
        const int cost = std::stoi(parts[1]);
        const int pct = std::stoi(parts[2]);
        actor->gold -= cost;
        const int healed = actor->heal(std::max(1, (actor->maxHp() * pct) / 100));
        res.summaryText = "花费 " + std::to_string(cost) + " 金币，回复了 " + std::to_string(healed) + " 点生命。";
    } else if (op == "pay_gold_remove" && parts.size() >= 2) {
        const int cost = std::stoi(parts[1]);
        actor->gold -= cost;
        res.completed = false;
        res.needsCardSelectionForRemove = true;
        res.summaryText = "花费 " + std::to_string(cost) + " 金币，请选择要移除的牌。";
    } else if (op == "golden_idol_damage" && parts.size() >= 2) {
        const int pct = std::stoi(parts[1]);
        const int dmg = std::max(1, (actor->maxHp() * pct) / 100);
        run.grantRelicForPlayer(actorId, "golden_idol");
        actor->takeUnblockedHpLoss(dmg);
        res.summaryText = "获得金神像！同时受到 " + std::to_string(dmg) + " 点陷阱伤害。";
    } else if (op == "golden_idol_maxhp" && parts.size() >= 2) {
        const int pct = std::stoi(parts[1]);
        const int loss = std::max(1, (actor->maxHp() * pct) / 100);
        run.grantRelicForPlayer(actorId, "golden_idol");
        actor->decreaseMaxHp(loss);
        res.summaryText = "获得金神像！同时永久减少了 " + std::to_string(loss) + " 点最大生命。";
    } else if (op == "shining_light" && parts.size() >= 3) {
        const int pct = std::stoi(parts[1]);
        const int count = std::stoi(parts[2]);
        const int dmg = std::max(1, (actor->maxHp() * pct) / 100);
        actor->takeUnblockedHpLoss(dmg);
        const std::vector<CardInstance> deckSnapshot = run.deckForPlayer(actorId);
        std::vector<CardInstanceId> upgIds;
        const int upgraded = run.upgradeRandomCardsForPlayer(actorId, count, &upgIds);
        for (const CardInstanceId uid : upgIds) {
            const CardInstance* after = run.findPlayerDeckCard(actorId, uid);
            if (!after) continue;
            for (const auto& prev : deckSnapshot) {
                if (prev.uid == uid) {
                    res.cardChanges.push_back(EventCardChange{prev, *after, false});
                    break;
                }
            }
        }
        res.summaryText = "失去 " + std::to_string(dmg) + " 点生命，随机升级了 " + std::to_string(upgraded) + " 张牌。";
    } else if (op == "scrap_ooze" && parts.size() >= 3) {
        const int dmg = std::stoi(parts[1]);
        const int prob = std::stoi(parts[2]);
        actor->takeUnblockedHpLoss(dmg);
        if (run.rng().stream(RngChannel::Event).nextInt(0, 99) < prob) {
            const std::string rid = run.grantRandomRelicForPlayer(actorId, RelicTier::Common);
            const auto* rdef = ContentDatabase::instance().findRelic(rid);
            res.summaryText = std::string("忍受腐蚀，摸到了遗物：") + (rdef ? rdef->name : rid) + "！";
        } else {
            res.summaryText = "受到 " + std::to_string(dmg) + " 点伤害，但什么也没有摸到。";
        }
    } else if (op == "gain_colorless_card") {
        const CardRarity rar = (parts.size() >= 2 && parts[1] == "Rare") ? CardRarity::Rare : CardRarity::Uncommon;
        auto pool = ContentDatabase::instance().colorlessCardsByRarity(rar, run.isMultiplayer());
        if (pool.empty()) {
            pool = ContentDatabase::instance().colorlessCardsByRarity(CardRarity::Uncommon, run.isMultiplayer());
        }
        if (!pool.empty()) {
            const CardDef* picked = pool[static_cast<std::size_t>(
                run.rng().stream(RngChannel::Card).nextInt(0, static_cast<int>(pool.size()) - 1))];
            run.addCardToPlayerDeck(actorId, picked->id, false);
            res.summaryText = "将无色秘典【" + picked->name + "】加入了你的牌组。";
        }
    } else if (op == "gain_random_card") {
        const CardRarity rar = (parts.size() >= 2 && parts[1] == "Rare") ? CardRarity::Rare
                             : (parts.size() >= 2 && parts[1] == "Uncommon") ? CardRarity::Uncommon
                             : CardRarity::Common;
        auto pool = ContentDatabase::instance().cardsByRarity(rar, actor->characterClass, true, run.isMultiplayer());
        if (!pool.empty()) {
            const CardDef* picked = pool[static_cast<std::size_t>(
                run.rng().stream(RngChannel::Card).nextInt(0, static_cast<int>(pool.size()) - 1))];
            run.addCardToPlayerDeck(actorId, picked->id, false);
            res.summaryText = "将【" + picked->name + "】加入了你的牌组。";
        }
    } else if (op == "hp_loss_random_rare" && parts.size() >= 2) {
        const int dmg = std::stoi(parts[1]);
        actor->takeUnblockedHpLoss(dmg);
        auto pool = ContentDatabase::instance().cardsByRarity(CardRarity::Rare, actor->characterClass, true, run.isMultiplayer());
        if (pool.empty()) pool = ContentDatabase::instance().cardsByRarity(CardRarity::Uncommon, actor->characterClass, true, run.isMultiplayer());
        std::string cardTitle = "稀有卡牌";
        if (!pool.empty()) {
            const CardDef* picked = pool[static_cast<std::size_t>(
                run.rng().stream(RngChannel::Card).nextInt(0, static_cast<int>(pool.size()) - 1))];
            run.addCardToPlayerDeck(actorId, picked->id, true);
            cardTitle = picked->name + "+";
        }
        res.summaryText = "失去 " + std::to_string(dmg) + " 点生命，获得已升级的【" + cardTitle + "】！";
    } else if (op == "pay_gold_relic" && parts.size() >= 2) {
        const int cost = std::stoi(parts[1]);
        const RelicTier tier = (parts.size() >= 3 && parts[2] == "Rare") ? RelicTier::Rare
                             : (parts.size() >= 3 && parts[2] == "Uncommon") ? RelicTier::Uncommon
                             : RelicTier::Common;
        actor->gold -= cost;
        const std::string rid = run.grantRandomRelicForPlayer(actorId, tier);
        const auto* rdef = ContentDatabase::instance().findRelic(rid);
        res.summaryText = "花费 " + std::to_string(cost) + " 金币，品茗并获得了遗物：【" + (rdef ? rdef->name : rid) + "】！";
    } else if (op == "pay_gold_heal_upgrade" && parts.size() >= 3) {
        const int cost = std::stoi(parts[1]);
        const int healAmt = std::stoi(parts[2]);
        actor->gold -= cost;
        const int healed = actor->heal(healAmt);
        const std::vector<CardInstance> deckSnapshot = run.deckForPlayer(actorId);
        std::vector<CardInstanceId> upgIds;
        const int upg = run.upgradeRandomCardsForPlayer(actorId, 1, &upgIds);
        for (const CardInstanceId uid : upgIds) {
            const CardInstance* after = run.findPlayerDeckCard(actorId, uid);
            if (!after) continue;
            for (const auto& prev : deckSnapshot) {
                if (prev.uid == uid) {
                    res.cardChanges.push_back(EventCardChange{prev, *after, false});
                    break;
                }
            }
        }
        res.summaryText = "花费 " + std::to_string(cost) + " 金币，回复了 " + std::to_string(healed) +
                          " 点生命，并淬炼升级了 " + std::to_string(upg) + " 张牌。";
    } else if (op == "hp_loss_leave" && parts.size() >= 2) {
        const int dmg = std::stoi(parts[1]);
        actor->takeUnblockedHpLoss(dmg);
        res.summaryText = "匆忙拒绝离开时踩空受创，失去了 " + std::to_string(dmg) + " 点生命。";
    } else if (op == "heal_and_card" && parts.size() >= 2) {
        const int healAmt = std::stoi(parts[1]);
        const int healed = actor->heal(healAmt);
        auto pool = ContentDatabase::instance().cardsByRarity(CardRarity::Common, actor->characterClass, true, run.isMultiplayer());
        std::string cname = "卡牌";
        if (!pool.empty()) {
            const CardDef* picked = pool[static_cast<std::size_t>(
                run.rng().stream(RngChannel::Card).nextInt(0, static_cast<int>(pool.size()) - 1))];
            run.addCardToPlayerDeck(actorId, picked->id, false);
            cname = picked->name;
        }
        res.summaryText = "大快朵颐回复了 " + std::to_string(healed) + " 点生命，并获得【" + cname + "】！";
    } else if (op == "hp_loss_specific_relic" && parts.size() >= 3) {
        const int dmg = std::stoi(parts[1]);
        const std::string& rid = parts[2];
        actor->takeUnblockedHpLoss(dmg);
        run.grantRelicForPlayer(actorId, rid);
        const auto* rdef = ContentDatabase::instance().findRelic(rid);
        res.summaryText = "承受了 " + std::to_string(dmg) + " 点伤害，获得了珍稀遗物：【" + (rdef ? rdef->name : rid) + "】！";
    } else if (op == "hp_loss_relic_tier" && parts.size() >= 3) {
        const int dmg = std::stoi(parts[1]);
        const RelicTier tier = (parts[2] == "Rare") ? RelicTier::Rare
                             : (parts[2] == "Uncommon") ? RelicTier::Uncommon
                             : RelicTier::Common;
        actor->takeUnblockedHpLoss(dmg);
        const std::string rid = run.grantRandomRelicForPlayer(actorId, tier);
        const auto* rdef = ContentDatabase::instance().findRelic(rid);
        res.summaryText = "失去 " + std::to_string(dmg) + " 点生命，带走了遗物：【" + (rdef ? rdef->name : rid) + "】！";
    } else if (op == "gold_and_heal" && parts.size() >= 3) {
        const int g = std::stoi(parts[1]);
        const int h = std::stoi(parts[2]);
        actor->gold += g;
        run.stats().goldEarned += g;
        const int healed = actor->heal(h);
        res.summaryText = "搜刮了 " + std::to_string(g) + " 金币，并回复了 " + std::to_string(healed) + " 点生命。";
    } else if (op == "maxhp_loss_heal_percent" && parts.size() >= 3) {
        const int loss = std::stoi(parts[1]);
        const int pct = std::stoi(parts[2]);
        actor->decreaseMaxHp(loss);
        const int healed = actor->heal(std::max(1, (actor->maxHp() * pct) / 100));
        res.summaryText = "最大生命减少了 " + std::to_string(loss) + " 点，回复了 " + std::to_string(healed) + " 点生命。";
    } else if (op == "maxhp_loss_upgrade_random" && parts.size() >= 3) {
        const int loss = std::stoi(parts[1]);
        const int count = std::stoi(parts[2]);
        actor->decreaseMaxHp(loss);
        const std::vector<CardInstance> deckSnapshot = run.deckForPlayer(actorId);
        std::vector<CardInstanceId> upgIds;
        const int done = run.upgradeRandomCardsForPlayer(actorId, count, &upgIds);
        for (const CardInstanceId uid : upgIds) {
            const CardInstance* after = run.findPlayerDeckCard(actorId, uid);
            if (!after) continue;
            for (const auto& prev : deckSnapshot) {
                if (prev.uid == uid) {
                    res.cardChanges.push_back(EventCardChange{prev, *after, false});
                    break;
                }
            }
        }
        res.summaryText = "最大生命减少 " + std::to_string(loss) + " 点，从铭文中领悟并升级了 " + std::to_string(done) + " 张牌！";
    } else if (op == "grant_specific_relic" && parts.size() >= 2) {
        const std::string& rid = parts[1];
        run.grantRelicForPlayer(actorId, rid);
        const auto* rdef = ContentDatabase::instance().findRelic(rid);
        res.summaryText = "获得了特殊遗物：【" + (rdef ? rdef->name : rid) + "】！";
    } else if (op == "heal_flat" && parts.size() >= 2) {
        const int h = std::stoi(parts[1]);
        const int healed = actor->heal(h);
        res.summaryText = "平静地歇息片刻，回复了 " + std::to_string(healed) + " 点生命。";
    }
    return res;
}

} // namespace spire
