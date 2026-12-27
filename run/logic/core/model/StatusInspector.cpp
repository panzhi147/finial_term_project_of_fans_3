#include "run/logic/core/model/StatusInspector.h"
#include "core/model/DamageCalculator.h"
#include <algorithm>
#include <sstream>

namespace spire {

namespace {

std::string statusCardDisplayName(const std::string& id) {
    if (id == "slimed") return "黏液";
    if (id == "dazed")  return "晕眩";
    if (id == "burn")   return "灼伤";
    if (id == "wound")  return "伤口";
    return id;
}

std::string monsterTierTag(MonsterTier tier) {
    switch (tier) {
        case MonsterTier::Elite: return " [精英]";
        case MonsterTier::Boss:  return " [首领]";
        default:                 return "";
    }
}

void collectPowerLists(const PowerCollection& powers,
                       bool ownerIsPlayer,
                       const Player& player,
                       std::vector<StatusEntry>& outBuffs,
                       std::vector<StatusEntry>& outDebuffs) {
    std::vector<PowerInstance> sorted;
    sorted.reserve(powers.entries().size());
    for (const auto& kv : powers.entries()) {
        if (kv.second.amount != 0) {
            sorted.push_back(kv.second);
        }
    }
    std::sort(sorted.begin(), sorted.end(), [](const PowerInstance& a, const PowerInstance& b) {
        return static_cast<int>(a.id) < static_cast<int>(b.id);
    });

    for (const auto& inst : sorted) {
        const bool isNegStat = (inst.id == PowerId::Strength || inst.id == PowerId::Dexterity) && inst.amount < 0;
        const bool debuff = isDebuffPower(inst.id) || isNegStat;
        StatusEntry entry;
        entry.id = inst.id;
        entry.iconKey = powerIconKey(inst.id);
        entry.name = powerNameCn(inst.id);
        entry.amount = inst.amount;
        entry.isDebuff = debuff;
        entry.showAmount = (inst.id != PowerId::Barricade && inst.id != PowerId::Sleeping &&
                        inst.id != PowerId::NoDraw && inst.id != PowerId::Plow &&
                        inst.id != PowerId::Ringing && inst.id != PowerId::SeekingEdge &&
                        inst.id != PowerId::Unawakened);
        entry.description = StatusInspector::describePower(inst.id, inst.amount, ownerIsPlayer, player);
        if (debuff) {
            outDebuffs.push_back(std::move(entry));
        } else {
            outBuffs.push_back(std::move(entry));
        }
    }
}

} // namespace

/*
    describePower 生成状态效果的文字说明。
    -id              状态效果 ID。
    -amount          状态层数。
    -ownerIsPlayer   状态持有者是否为玩家。
    -player          用于计算或展示的玩家数据。
*/
std::string StatusInspector::describePower(PowerId id, int amount, bool ownerIsPlayer, const Player& player) {
    switch (id) {
        case PowerId::Strength:
            return amount >= 0
                       ? ("每次攻击造成的伤害提高 " + std::to_string(amount) + " 点。")
                       : ("每次攻击造成的伤害降低 " + std::to_string(-amount) + " 点。");
        case PowerId::Dexterity:
            return amount >= 0
                       ? ("从卡牌获得的格挡提高 " + std::to_string(amount) + " 点。")
                       : ("从卡牌获得的格挡降低 " + std::to_string(-amount) + " 点。");
        case PowerId::Vulnerable: {
            const int pct = (!ownerIsPlayer && player.hasRelic("paper_phrog")) ? 75 : 50;
            return "受到的攻击伤害提高 " + std::to_string(pct) + "%，持续 " + std::to_string(amount) + " 回合。";
        }
        case PowerId::Weak: {
            const int pct = (!ownerIsPlayer && player.hasRelic("paper_krane")) ? 40 : 25;
            return "造成的攻击伤害降低 " + std::to_string(pct) + "%，持续 " + std::to_string(amount) + " 回合。";
        }
        case PowerId::Frail:
            return "从卡牌获得的格挡降低 25%，持续 " + std::to_string(amount) + " 回合。";
        case PowerId::Ritual:
            return "每回合结束时获得 " + std::to_string(amount) + " 点力量。";
        case PowerId::Enrage:
            return "每当你打出一张技能牌时，获得 " + std::to_string(amount) + " 点力量。";
        case PowerId::Metallicize:
            return "回合结束时获得 " + std::to_string(amount) + " 点格挡。";
        case PowerId::Barricade:
            return "【能力】回合开始时格挡不再清零。";
        case PowerId::DemonForm:
            return "【能力】每回合开始时获得 " + std::to_string(amount) + " 点力量。";
        case PowerId::SharpHide:
            return "防御模式反伤：每当你对其打出攻击牌，受到 " + std::to_string(amount) + " 点伤害。";
        case PowerId::CurlUp:
            return "首次受到攻击伤害后，立即获得 " + std::to_string(amount) + " 点格挡。";
        case PowerId::Artifact:
            return "抵消接下来受到的 " + std::to_string(amount) + " 次负面效果（Debuff）。";
        case PowerId::FlameBarrier:
            return "本回合每次受到敌人攻击时，反弹 " + std::to_string(amount) + " 点伤害。";
        case PowerId::FeelNoPain:
            return "【能力】每消耗 1 张牌时，获得 " + std::to_string(amount) + " 点格挡。";
        case PowerId::Combust:
            return "【能力】回合结束失去 1 点生命，对所有敌人造成 " + std::to_string(amount) + " 点伤害。";
        case PowerId::DarkEmbrace:
            return "【能力】每消耗 1 张牌时，抽 " + std::to_string(amount) + " 张牌。";
        case PowerId::LoseStrengthEot:
            return "本回合结束时失去 " + std::to_string(amount) + " 点临时力量。";
        case PowerId::NoDraw:
            return "本回合内无法再抽取任何卡牌。";
        case PowerId::SporeCloud:
            return "死亡时对玩家施加 " + std::to_string(amount) + " 层易伤。";
        case PowerId::ModeShift:
            return "再受到 " + std::to_string(amount) + " 点攻击伤害将切换为防御模式（+20格挡与3点反伤）。";
        case PowerId::Sleeping:
            return "处于沉睡状态，受到未被格挡的攻击伤害将立即惊醒。";
        case PowerId::Poison:
            return "敌人回合开始时失去 " + std::to_string(amount) + " 点生命（无视格挡），随后层数减 1。";
        case PowerId::Accuracy:
            return "【能力】所有【小刀】造成的伤害额外增加 " + std::to_string(amount) + " 点。";
        case PowerId::NoxiousFumes:
            return "【能力】每回合开始时给予所有敌人 " + std::to_string(amount) + " 层中毒。";
        case PowerId::InfiniteBlades:
            return "【能力】每回合开始时将 " + std::to_string(amount) + " 张【小刀】放入手牌。";
        case PowerId::Blur:
            return "格挡在下回合开始时不会清零（剩余 " + std::to_string(amount) + " 回合）。";
        case PowerId::NextTurnBlock:
            return "下回合开始时获得 " + std::to_string(amount) + " 点格挡。";
        case PowerId::NextTurnEnergy:
            return "下回合开始时额外获得 " + std::to_string(amount) + " 点能量。";
        case PowerId::NextTurnDraw:
            return "下回合开始时额外抽 " + std::to_string(amount) + " 张牌。";
        case PowerId::AfterImage:
            return "【能力】每打出一张牌时，获得 " + std::to_string(amount) + " 点格挡。";
        case PowerId::ThousandCuts:
            return "【能力】每打出一张牌时，对所有敌人造成 " + std::to_string(amount) + " 点伤害。";
        case PowerId::Envenom:
            return "【能力】每当攻击造成未被格挡的伤害时，给予目标 " + std::to_string(amount) + " 层中毒。";
        case PowerId::GainStrengthEot:
            return "回合结束时恢复 " + std::to_string(amount) + " 点力量。";
        case PowerId::Doom:
            return "敌人回合结束时，若其剩余生命 <= " + std::to_string(amount) + " 点将立即被处决。";
        case PowerId::Thorns:
            return "每次受到攻击伤害时，向攻击者反弹 " + std::to_string(amount) + " 点伤害。";
        case PowerId::Plow:
            return "生命降至 150 或以下时将破防眩晕 1 回合并清空增益力量，随后转为耳鸣压制阶段。";
        case PowerId::Ringing:
            return "【减益】耳鸣震荡：本回合内你最多只能打出 1 张卡牌。";
        case PowerId::SteamEruption:
            return "死亡时引爆全部蓄压，向玩家造成 " + std::to_string(amount) + " 点穿透格挡的爆炸伤害。";
        case PowerId::Reanimate:
            return "【能力】每回合开始时召唤奥斯蒂 +" + std::to_string(amount) + " 并获得 " + std::to_string(amount) + " 点格挡。";
        case PowerId::ChildOfStars:
            return "【能力】每消耗 1 颗星辰时，获得 " + std::to_string(amount) + " 点格挡。";
        case PowerId::SeekingEdge:
            return "【能力】君主之刃攻击变为全体目标且耗能减少 1 点。";
        case PowerId::Haunt:
            return "【能力】每当你打出【魂魄】时，对所有敌人造成 " + std::to_string(amount) + " 点伤害。";
        case PowerId::LichForm:
            return "【能力】每回合开始时给予所有敌人 " + std::to_string(amount) + " 层厄运并召唤奥斯蒂 +4。";
        case PowerId::Furnace:
            return "【能力】每回合开始时锻造 " + std::to_string(amount) + " 点君主之刃伤害。";
        case PowerId::Genesis:
            return "【能力】每回合开始时获得 " + std::to_string(amount) + " 颗星辰。";
        case PowerId::NextTurnStars:
            return "下回合开始时获得 " + std::to_string(amount) + " 颗星辰。";
        case PowerId::SadisticNature:
            return "【能力】每当你对敌人施加负面效果时，对其造成 " + std::to_string(amount) + " 点伤害。";
        case PowerId::StarEmperor:
            return "【能力】每回合开始时获得 1 颗星辰、抽 1 张牌并获得 " + std::to_string(amount) + " 点格挡。";
        case PowerId::Tank:
            return "【联机能力】队友受到攻击伤害时分摊一半伤害至自身。";
        case PowerId::BeaconOfHope:
            return "【联机能力】每次自身获得格挡时，使其他存活队友获得一半格挡。";
        case PowerId::Flanking:
            return "【联机减益】被其他队友标记夹击，本回合来自其他玩家的攻击伤害提高 50%。";
        case PowerId::PlatedArmor:
            return "每回合结束获得 " + std::to_string(amount) + " 点格挡；受到未被格挡的攻击伤害时层数减 1。";
        case PowerId::Curiosity:
            return "每当你打出一张能力牌时，敌人获得 " + std::to_string(amount) + " 点力量。";
        case PowerId::TimeWarp:
            return "再打出 " + std::to_string(amount) + " 张牌后将强制结束你的回合，且敌人获得 2 点力量。";
        case PowerId::Unawakened:
            return "首次生命归零时不会死亡，而是回复满血并清除减益进入第二阶段！";
        case PowerId::Fading:
            return "将在 " + std::to_string(amount) + " 回合后自行消逝死亡。";
        case PowerId::Explosive:
            return "将在 " + std::to_string(amount) + " 回合后引爆，对玩家造成 30 点伤害。";
        case PowerId::Hex:
            return "【减益】每当你打出一张非攻击牌时，将 " + std::to_string(amount) + " 张【晕眩】洗入抽牌堆。";
        case PowerId::Intangible:
            return "受到的所有伤害与生命流失降低为 1 点（剩余 " + std::to_string(amount) + " 回合）。";
        case PowerId::Count:
            break;
    }
    return "特殊战斗状态。";
}

/*
    describeMonsterIntent 计算怪物意图并生成展示信息。
    -monster   要查看的怪物。
    -player    用于计算或展示的玩家数据。
*/
MonsterIntentSummary StatusInspector::describeMonsterIntent(const Monster& monster, const Player& player) {
    const auto& in = monster.intent;
    MonsterIntentSummary res;
    res.moveTitle = in.moveName.empty() ? "未知行动" : in.moveName;

    std::vector<std::string> parts;
    if (in.baseDamage > 0 && in.hitCount > 0) {
        const int dmg = DamageCalculator::computeMonsterAttackDamage(in.baseDamage, monster, player);
        if (in.hitCount > 1) {
            parts.push_back("造成 " + std::to_string(dmg) + " x " + std::to_string(in.hitCount) +
                            " 点伤害（共 " + std::to_string(dmg * in.hitCount) + " 点）");
        } else {
            parts.push_back("造成 " + std::to_string(dmg) + " 点伤害");
        }
    }
    if (in.blockGain > 0) {
        parts.push_back(in.blockAllMonsters
                            ? ("全体敌方获得 " + std::to_string(in.blockGain) + " 点格挡")
                            : ("自身获得 " + std::to_string(in.blockGain) + " 点格挡"));
    }
    if (in.healAllies > 0) {
        parts.push_back("为全体敌方回复 " + std::to_string(in.healAllies) + " 点生命");
    }
    if (in.buffAmount != 0) {
        if (in.buffAllMonsters ||
            (monster.defId == "kin_follower" && in.moveId == 2) ||
            (monster.defId == "kin_priest" && in.moveId == 4)) {
            parts.push_back("全体敌方获得 " + std::to_string(in.buffAmount) + " 层【" + powerNameCn(in.buffPower) + "】");
        } else {
            parts.push_back("自身获得 " + std::to_string(in.buffAmount) + " 层【" + powerNameCn(in.buffPower) + "】");
        }
    }
    if (in.debuffAmount != 0) {
        if (monster.defId == "lagavulin" && in.moveId == 2) {
            parts.push_back("使你失去 1 点力量与 1 点敏捷");
        } else if (monster.defId == "the_guardian" && in.moveId == 3) {
            parts.push_back("给予你 2 层【虚弱】与 2 层【易伤】");
        } else {
            parts.push_back("给予你 " + std::to_string(std::abs(in.debuffAmount)) + " 层【" +
                            powerNameCn(in.debuffPower) + "】");
        }
    }
    if (!in.statusCardId.empty() && in.statusCount > 0) {
        parts.push_back("向你弃牌堆放入 " + std::to_string(in.statusCount) + " 张【" +
                        statusCardDisplayName(in.statusCardId) + "】");
    }

    if (monster.defId == "the_guardian" && monster.defensiveMode && in.moveId == 11) {
        parts.push_back("攻击后解除防御模式并重开【模式切换】");
    }
    if (in.type == IntentType::Sleep) {
        parts.push_back(monster.defId == "ceremonial_beast"
                            ? "破防眩晕中，本回合跳过行动（下回合将施放耳鸣咆哮）"
                            : "沉睡中，本回合不行动（受未格挡攻击将惊醒）");
    } else if (monster.defId == "waterfall_giant" && in.moveId == 4) {
        parts.push_back("自身回复 15 点生命并继续蓄积蒸汽压力");
    } else if (parts.empty()) {
        if (monster.defId == "slime_boss" && in.moveId == 2) {
            parts.push_back("蓄力准备：下回合将发动高额伤害攻击");
        } else if (monster.defId == "hexaghost" && in.moveId == 1) {
            parts.push_back("激活鬼火：下回合将根据你当前生命值发动 6 连击");
        } else if (monster.defId == "waterfall_giant" && in.moveId == 1) {
            parts.push_back("锅炉预热蓄压中，下回合起将按循环施放蒸汽招式");
        } else {
            parts.push_back("准备特殊招式");
        }
    }

    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) res.detailText += "；";
        res.detailText += parts[i];
    }
    return res;
}

/*
    inspectPlayer 汇总玩家的状态提示信息。
    -player   用于计算或展示的玩家数据。
*/
CombatantTooltipData StatusInspector::inspectPlayer(const Player& player) {
    CombatantTooltipData data;
    data.isMonster = false;
    data.headerTitle = player.name();
    data.hpBlockLine = "生命 " + std::to_string(player.hp()) + "/" + std::to_string(player.maxHp()) +
                       (player.block() > 0 ? ("   格挡 " + std::to_string(player.block())) : "");
    if (player.ostyMaxHp > 0 || player.characterClass == CharacterClass::Necrobinder) {
        data.hpBlockLine += "   奥斯蒂 " + std::to_string(player.ostyHp) + "/" + std::to_string(player.ostyMaxHp);
    }
    if (player.stars > 0 || player.characterClass == CharacterClass::Regent) {
        data.hpBlockLine += "   星辰 " + std::to_string(player.stars);
    }
    if (player.forgeBonus > 0) {
        data.hpBlockLine += "   锻造+" + std::to_string(player.forgeBonus);
    }
    collectPowerLists(player.powers(), true, player, data.buffsAndPowers, data.debuffs);
    return data;
}

/*
    inspectMonster 汇总怪物的状态提示信息。
    -monster   要查看的怪物。
    -player    用于计算或展示的玩家数据。
*/
CombatantTooltipData StatusInspector::inspectMonster(const Monster& monster, const Player& player) {
    CombatantTooltipData data;
    data.isMonster = true;
    data.headerTitle = monster.name() + monsterTierTag(monster.tier);
    data.hpBlockLine = "生命 " + std::to_string(monster.hp()) + "/" + std::to_string(monster.maxHp()) +
                       (monster.block() > 0 ? ("   格挡 " + std::to_string(monster.block())) : "");
    data.intent = describeMonsterIntent(monster, player);
    collectPowerLists(monster.powers(), false, player, data.buffsAndPowers, data.debuffs);

    if ((monster.defId == "slime_boss" || monster.defId == "acid_slime_l" || monster.defId == "spike_slime_l") &&
        !monster.splitTriggered) {
        const int threshold = monster.maxHp() / 2;
        StatusEntry splitInfo;
        splitInfo.id = PowerId::ModeShift;
        splitInfo.iconKey = "power_mode_shift";
        splitInfo.name = "分裂特性";
        splitInfo.amount = threshold;
        splitInfo.isDebuff = false;
        splitInfo.showAmount = false;
        splitInfo.description = "生命降至 " + std::to_string(threshold) + " 或以下时将分裂为两只较小史莱姆。";
        data.buffsAndPowers.push_back(std::move(splitInfo));
    }
    return data;
}

} // namespace spire
