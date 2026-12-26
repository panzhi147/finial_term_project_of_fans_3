#include "core/model/MonsterAI.h"
#include "core/model/CombatEngine.h"
#include "core/model/ContentDatabase.h"
#include "core/model/DeveloperApi.h"
#include <algorithm>
#include <unordered_map>

namespace spire {

namespace {

MonsterIntent makeAttack(int id, const char* name, int dmg, int hits = 1) {
    MonsterIntent in;
    in.moveId = id;
    in.moveName = name;
    in.type = IntentType::Attack;
    in.baseDamage = dmg;
    in.hitCount = hits;
    return in;
}

MonsterIntent makeDefend(int id, const char* name, int block) {
    MonsterIntent in;
    in.moveId = id;
    in.moveName = name;
    in.type = IntentType::Defend;
    in.blockGain = block;
    return in;
}

class JawWormAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        if (self.turnCount == 0) {
            return makeAttack(1, "啃咬", 11);
        }
        const int r = rng.nextInt(0, 99);
        int move = 1;
        if (r < 25) move = 1;
        else if (r < 55) move = 2;
        else move = 3;

        if (move == 1 && self.lastMove(1)) move = 2;
        if (move == 3 && self.lastMove(3)) move = 2;
        if (move == 2 && self.lastMoves(2, 2)) move = 3;

        if (move == 1) return makeAttack(1, "啃咬", 11);
        if (move == 2) {
            MonsterIntent in = makeAttack(2, "猛撞", 7);
            in.type = IntentType::AttackDefend;
            in.blockGain = 5;
            return in;
        }
        MonsterIntent in;
        in.moveId = 3;
        in.moveName = "咆哮";
        in.type = IntentType::DefendBuff;
        in.blockGain = 6;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 3;
        return in;
    }
};

class CultistAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "黑暗仪式";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Ritual;
            in.buffAmount = 3;
            return in;
        }
        return makeAttack(2, "黑暗打击", 6);
    }
};

class LouseAI final : public IMonsterAI {
public:
    explicit LouseAI(bool isGreen) : green_(isGreen) {}

    void onCombatStart(Monster& self, CombatEngine&, RngStream& rng) const override {
        self.aiPhase = rng.nextInt(5, 7); // Fixed bite base damage for this louse
        self.powers().set(PowerId::CurlUp, rng.nextInt(3, 7));
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        const int dmg = (self.aiPhase > 0) ? self.aiPhase : 6;
        bool useSpecial = rng.chance(0.25);
        if (self.lastMoves(1, 2)) useSpecial = true;
        if (self.lastMoves(2, 2)) useSpecial = false;

        if (!useSpecial) {
            return makeAttack(1, "噬咬", dmg);
        }
        if (green_) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "吐网";
            in.type = IntentType::Debuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 2;
            return in;
        }
        MonsterIntent in;
        in.moveId = 2;
        in.moveName = "生长";
        in.type = IntentType::Buff;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 3;
        return in;
    }

private:
    bool green_;
};

class RedLouseAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& s, CombatEngine& e, RngStream& r) const override { LouseAI(false).onCombatStart(s, e, r); }
    MonsterIntent rollNextMove(Monster& s, const Player& p, RngStream& r) const override { return LouseAI(false).rollNextMove(s, p, r); }
};

class GreenLouseAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& s, CombatEngine& e, RngStream& r) const override { LouseAI(true).onCombatStart(s, e, r); }
    MonsterIntent rollNextMove(Monster& s, const Player& p, RngStream& r) const override { return LouseAI(true).rollNextMove(s, p, r); }
};

class AcidSlimeAI final : public IMonsterAI {
public:
    explicit AcidSlimeAI(bool large) : large_(large) {}

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        const int r = rng.nextInt(0, 99);
        int move = (r < 35) ? 1 : ((r < 70) ? 2 : 3);
        if (move == 2 && self.lastMove(2)) move = 1;
        if (move == 3 && self.lastMoves(3, 2)) move = 1;

        if (move == 1) {
            MonsterIntent in = makeAttack(1, "腐蚀唾液", large_ ? 11 : 7);
            in.type = IntentType::AttackDebuff;
            in.statusCardId = "slimed";
            in.statusCount = large_ ? 2 : 1;
            return in;
        }
        if (move == 2) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "舔舐";
            in.type = IntentType::Debuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = large_ ? 2 : 1;
            return in;
        }
        return makeAttack(3, "冲撞", large_ ? 16 : 10);
    }

private:
    bool large_;
};

class AcidSlimeMAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& s, const Player& p, RngStream& r) const override { return AcidSlimeAI(false).rollNextMove(s, p, r); }
};
class AcidSlimeLAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& s, const Player& p, RngStream& r) const override { return AcidSlimeAI(true).rollNextMove(s, p, r); }
};

class SpikeSlimeAI final : public IMonsterAI {
public:
    explicit SpikeSlimeAI(bool large) : large_(large) {}

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        int move = rng.chance(0.35) ? 1 : 2;
        if (move == 1 && self.lastMoves(1, 2)) move = 2;
        if (move == 2 && self.lastMoves(2, 2)) move = 1;

        if (move == 1) {
            MonsterIntent in = makeAttack(1, "火焰撞击", large_ ? 16 : 8);
            in.type = IntentType::AttackDebuff;
            in.statusCardId = "slimed";
            in.statusCount = large_ ? 2 : 1;
            return in;
        }
        MonsterIntent in;
        in.moveId = 2;
        in.moveName = "粘液舔舐";
        in.type = IntentType::Debuff;
        in.debuffPower = PowerId::Frail;
        in.debuffAmount = large_ ? 2 : 1;
        return in;
    }

private:
    bool large_;
};

class SpikeSlimeMAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& s, const Player& p, RngStream& r) const override { return SpikeSlimeAI(false).rollNextMove(s, p, r); }
};
class SpikeSlimeLAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& s, const Player& p, RngStream& r) const override { return SpikeSlimeAI(true).rollNextMove(s, p, r); }
};

class FungiBeastAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::SporeCloud, 2);
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        bool grow = rng.chance(0.4);
        if (self.lastMoves(1, 2)) grow = true;
        if (self.lastMove(2)) grow = false;
        if (grow) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "孢子生长";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 3;
            return in;
        }
        return makeAttack(1, "啮咬", 6);
    }
};

class LooterAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount < 2) {
            return makeAttack(1, "抢劫", 10);
        }
        if (self.turnCount % 2 == 0) {
            MonsterIntent in = makeAttack(2, "突刺", 12);
            in.type = IntentType::AttackDefend;
            in.blockGain = 6;
            return in;
        }
        MonsterIntent in;
        in.moveId = 3;
        in.moveName = "烟雾弹";
        in.type = IntentType::Defend;
        in.blockGain = 6;
        return in;
    }
};

class GremlinNobAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        if (self.turnCount == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "怒吼";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Enrage;
            in.buffAmount = 2;
            return in;
        }
        bool skullBash = rng.chance(0.35);
        if (self.lastMoves(2, 2)) skullBash = true;
        if (self.lastMove(3)) skullBash = false;
        if (skullBash) {
            MonsterIntent in = makeAttack(3, "碎颅击", 6);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Vulnerable;
            in.debuffAmount = 2;
            return in;
        }
        return makeAttack(2, "冲锋猛击", 14);
    }
};

class LagavulinAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.asleep = true;
        self.powers().set(PowerId::Sleeping, 1);
        self.powers().set(PowerId::Metallicize, 8);
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.asleep && self.turnCount < 3) {
            MonsterIntent in;
            in.moveId = 0;
            in.moveName = "沉睡中";
            in.type = IntentType::Sleep;
            return in;
        }
        // Wake up automatically on turn 3+ if still asleep
        if (self.asleep) {
            self.asleep = false;
            self.powers().remove(PowerId::Sleeping);
            self.aiPhase = 0;
        }
        // Awake loop: Attack 18 -> Attack 18 -> Siphon Soul
        const int phase = self.aiPhase % 3;
        self.aiPhase += 1;
        if (phase < 2) {
            return makeAttack(1, "重爪斩击", 18);
        }
        MonsterIntent in;
        in.moveId = 2;
        in.moveName = "灵魂虹吸";
        in.type = IntentType::StrongDebuff;
        in.debuffPower = PowerId::Strength; // Special-handled in CombatActions to apply -1 Str & -1 Dex
        in.debuffAmount = -1;
        return in;
    }
};

class SentryAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Artifact, 1);
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const bool boltTurn = ((self.turnCount + self.slotIndex) % 2 == 0);
        if (boltTurn) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "干扰脉冲";
            in.type = IntentType::Debuff;
            in.statusCardId = "dazed";
            in.statusCount = 2;
            return in;
        }
        return makeAttack(2, "能量光束", 9);
    }
};

class SlimeBossAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int phase = self.turnCount % 3;
        if (phase == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "黏液喷吐";
            in.type = IntentType::Debuff;
            in.statusCardId = "slimed";
            in.statusCount = 3;
            return in;
        }
        if (phase == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "蓄力准备";
            in.type = IntentType::Unknown;
            return in;
        }
        return makeAttack(3, "泰山压顶", 35);
    }
};

class GuardianAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.modeShiftBase = 30;
        self.modeShiftRemaining = 30;
        self.defensiveMode = false;
        self.powers().set(PowerId::ModeShift, self.modeShiftRemaining);
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.defensiveMode) {
            const int sub = self.aiPhase++;
            if (sub == 0) {
                MonsterIntent in = makeAttack(10, "滚石重碾", 9);
                in.type = IntentType::Attack;
                return in;
            }
            // Twin Slam exits defensive mode next
            MonsterIntent in = makeAttack(11, "双重重击", 8, 2);
            in.type = IntentType::AttackBuff;
            return in;
        }
        const int phase = self.aiPhase % 4;
        self.aiPhase += 1;
        if (phase == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "充能护盾";
            in.type = IntentType::Defend;
            in.blockGain = 9;
            return in;
        }
        if (phase == 1) {
            return makeAttack(2, "猛烈重击", 32);
        }
        if (phase == 2) {
            MonsterIntent in;
            in.moveId = 3;
            in.moveName = "蒸汽喷射";
            in.type = IntentType::StrongDebuff;
            in.debuffPower = PowerId::Vulnerable; // Special: applies Weak 2 + Vulnerable 2
            in.debuffAmount = 2;
            return in;
        }
        return makeAttack(4, "旋风重斩", 5, 4);
    }
};

class HexaghostAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player& player, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "激活鬼火";
            in.type = IntentType::Unknown;
            return in;
        }
        if (self.turnCount == 1) {
            // Divider: deals (playerHp / 12 + 1) x 6!
            const int perHit = std::max(1, player.hp() / 12) + 1;
            return makeAttack(2, "六火分身", perHit, 6);
        }
        const int cycle = (self.turnCount - 2) % 7;
        switch (cycle) {
            case 0:
            case 2:
            case 5: {
                MonsterIntent in = makeAttack(3, "鬼火灼烧", 6);
                in.type = IntentType::AttackDebuff;
                in.statusCardId = "burn";
                in.statusCount = 1;
                return in;
            }
            case 1:
            case 4:
                return makeAttack(4, "幽冥突袭", 5, 2);
            case 3: {
                MonsterIntent in;
                in.moveId = 5;
                in.moveName = "狱炎增幅";
                in.type = IntentType::DefendBuff;
                in.blockGain = 12;
                in.buffPower = PowerId::Strength;
                in.buffAmount = 2;
                return in;
            }
            default: {
                MonsterIntent in = makeAttack(6, "炼狱焚灭", 2, 6);
                in.type = IntentType::AttackDebuff;
                in.statusCardId = "burn";
                in.statusCount = 3;
                return in;
            }
        }
    }
};

class VineShamblerAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        bool entangle = rng.chance(0.45);
        if (self.lastMove(2)) entangle = false;
        if (self.lastMoves(1, 2)) entangle = true;
        if (entangle) {
            MonsterIntent in = makeAttack(2, "藤蔓缠绕", 6);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 1;
            return in;
        }
        return makeAttack(1, "荆棘鞭笞", 10);
    }
};

class FogmogAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        if (self.turnCount == 0 || (rng.chance(0.4) && !self.lastMove(2))) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "迷雾潜行";
            in.type = IntentType::DefendBuff;
            in.blockGain = 7;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 2;
            return in;
        }
        MonsterIntent in = makeAttack(1, "毒瘴鸣叫", 8);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Vulnerable;
        in.debuffAmount = 1;
        return in;
    }
};

class MawlerAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        const int r = rng.nextInt(0, 99);
        int move = (r < 45) ? 1 : ((r < 80) ? 2 : 3);
        if (move == 3 && self.lastMove(3)) move = 1;
        if (move == 1 && self.lastMoves(1, 2)) move = 2;
        if (move == 1) return makeAttack(1, "血盆裂咬", 13);
        if (move == 2) return makeAttack(2, "双爪撕裂", 5, 2);
        MonsterIntent in;
        in.moveId = 3;
        in.moveName = "野性咆哮";
        in.type = IntentType::Buff;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 3;
        return in;
    }
};

class CrabSpiderAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::CurlUp, 5);
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            MonsterIntent in = makeAttack(1, "双钳突刺", 9);
            in.type = IntentType::AttackDefend;
            in.blockGain = 5;
            return in;
        }
        MonsterIntent in;
        in.moveId = 2;
        in.moveName = "酸液丝网";
        in.type = IntentType::Debuff;
        in.debuffPower = PowerId::Frail;
        in.debuffAmount = 1;
        in.statusCardId = "slimed";
        in.statusCount = 1;
        return in;
    }
};

class SeapunkAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        bool guard = (self.turnCount % 3 == 1) || (rng.chance(0.35) && !self.lastMove(2));
        if (guard) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "藤壶护壳";
            in.type = IntentType::DefendBuff;
            in.blockGain = 9;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 2;
            return in;
        }
        return makeAttack(1, "锈铁斩击", 11);
    }
};

class ByrdonisAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "苍穹嘶鸣";
            in.type = IntentType::DefendBuff;
            in.blockGain = 10;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 2;
            return in;
        }
        const int phase = (self.turnCount - 1) % 3;
        if (phase < 2) {
            return makeAttack(2, "狂风爪击", 5, 3);
        }
        MonsterIntent in = makeAttack(3, "翼击震荡", 14);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Weak;
        in.debuffAmount = 2;
        return in;
    }
};

class CoralSwarmAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Thorns, 3);
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 3 == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "珊瑚钙化";
            in.type = IntentType::DefendBuff;
            in.blockGain = 12;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 2;
            return in;
        }
        return makeAttack(1, "礁岩乱刺", 4, 3);
    }
};

class KinFollowerAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int phase = (self.turnCount + self.slotIndex) % 3;
        if (phase == 0) {
            return makeAttack(1, "快斩", 8);
        }
        if (phase == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "力量之舞";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 2;
            return in;
        }
        return makeAttack(3, "回旋刃", 4, 2);
    }
};

class CeremonialBeastAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.aiPhase = 0;
        self.powers().set(PowerId::Plow, 1);
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.aiPhase == 100) {
            MonsterIntent in;
            in.moveId = 99;
            in.moveName = "破防眩晕";
            in.type = IntentType::Sleep;
            return in;
        }
        if (self.aiPhase == 101) {
            self.aiPhase = 102;
            MonsterIntent in = makeAttack(3, "耳鸣咆哮", 8);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Ringing;
            in.debuffAmount = 1;
            return in;
        }
        if (self.aiPhase >= 102) {
            const int sub = (self.aiPhase - 102) % 2;
            self.aiPhase += 1;
            if (sub == 0) {
                MonsterIntent in = makeAttack(4, "狂暴践踏", 16);
                in.type = IntentType::AttackBuff;
                in.buffPower = PowerId::Strength;
                in.buffAmount = 3;
                return in;
            }
            return makeAttack(5, "连环顶撞", 10, 2);
        }
        // Phase 1 (Plow active): escalating charge attacks
        MonsterIntent in = makeAttack(1, "破阵冲锋", 14);
        in.type = IntentType::AttackBuff;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 2;
        return in;
    }
};

class KinPriestAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int phase = self.turnCount % 4;
        if (phase == 0) {
            MonsterIntent in = makeAttack(1, "脆弱法球", 7);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Frail;
            in.debuffAmount = 2;
            return in;
        }
        if (phase == 1) {
            MonsterIntent in = makeAttack(2, "虚弱法球", 7);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 2;
            return in;
        }
        if (phase == 2) {
            return makeAttack(3, "灵魂射线", 4, 3);
        }
        MonsterIntent in;
        in.moveId = 4;
        in.moveName = "黑暗祭礼";
        in.type = IntentType::Buff;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 2;
        return in;
    }
};

class WaterfallGiantAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "蓄压待发";
            in.type = IntentType::Unknown;
            return in;
        }
        const int cycle = (self.turnCount - 1) % 4;
        if (cycle == 0) {
            MonsterIntent in = makeAttack(2, "蒸汽冲击", 10);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 1;
            in.buffPower = PowerId::SteamEruption;
            in.buffAmount = 4;
            return in;
        }
        if (cycle == 1) {
            MonsterIntent in = makeAttack(3, "重浪碾压", 18);
            in.type = IntentType::AttackBuff;
            in.buffPower = PowerId::SteamEruption;
            in.buffAmount = 4;
            return in;
        }
        if (cycle == 2) {
            MonsterIntent in;
            in.moveId = 4;
            in.moveName = "蒸汽疗愈";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::SteamEruption;
            in.buffAmount = 4;
            return in;
        }
        MonsterIntent in = makeAttack(5, "沸腾震击", 12 + self.aiPhase * 5);
        in.type = IntentType::AttackBuff;
        in.buffPower = PowerId::SteamEruption;
        in.buffAmount = 4;
        return in;
    }
};

class BlueSlaverAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        const bool rake = (rng.nextInt(0, 99) < 40 && !self.lastMove(2)) || self.lastMoves(1, 2);
        if (rake) {
            MonsterIntent in = makeAttack(2, "阴险扫击", 7);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 1;
            return in;
        }
        return makeAttack(1, "铁叉穿刺", 12);
    }
};

class RedSlaverAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            return makeAttack(1, "凶狠穿刺", 13);
        }
        if (self.turnCount % 2 == 1) {
            MonsterIntent in = makeAttack(2, "捕网缠绕", 6);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Frail;
            in.debuffAmount = 1;
            in.statusCardId = "dazed";
            in.statusCount = 1;
            return in;
        }
        MonsterIntent in = makeAttack(3, "带刺鞭笞", 8);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Vulnerable;
        in.debuffAmount = 1;
        return in;
    }
};

class MadGremlinAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Enrage, 1);
    }
    MonsterIntent rollNextMove(Monster&, const Player&, RngStream&) const override {
        return makeAttack(1, "狂躁抓击", 5);
    }
};

class SneakyGremlinAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster&, const Player&, RngStream&) const override {
        return makeAttack(1, "卑劣背刺", 9);
    }
};

class ShieldGremlinAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            return makeDefend(1, "护盾掩护", 8);
        }
        MonsterIntent in = makeAttack(2, "盾牌猛击", 6);
        in.type = IntentType::AttackDefend;
        in.blockGain = 5;
        return in;
    }
};

class GremlinWizardAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 3 != 2) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "吟唱蓄力";
            in.type = IntentType::Unknown;
            return in;
        }
        return makeAttack(2, "终极魔爆", 24);
    }
};

class SnappingJaxfruitAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            return makeAttack(1, "荆棘噬咬", 11);
        }
        MonsterIntent in = makeAttack(2, "毒孢喷溅", 7);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Weak;
        in.debuffAmount = 1;
        in.statusCardId = "slimed";
        in.statusCount = 1;
        return in;
    }
};

class ShrinkerBeetleAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::CurlUp, 5);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            return makeAttack(1, "巨角撞击", 12);
        }
        MonsterIntent in;
        in.moveId = 2;
        in.moveName = "萎缩光环";
        in.type = IntentType::DefendBuff;
        in.blockGain = 6;
        in.debuffPower = PowerId::Weak;
        in.debuffAmount = 2;
        return in;
    }
};

class CubexConstructAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Artifact, 1);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            MonsterIntent in = makeAttack(1, "几何光束", 9);
            in.statusCardId = "dazed";
            in.statusCount = 1;
            return in;
        }
        MonsterIntent in;
        in.moveId = 2;
        in.moveName = "矩阵护壁";
        in.type = IntentType::DefendBuff;
        in.blockGain = 9;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 2;
        return in;
    }
};

class FossilStalkerAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            return makeAttack(1, "碎骨连抓", 4, 2);
        }
        MonsterIntent in = makeAttack(2, "深海幽嚎", 8);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Frail;
        in.debuffAmount = 1;
        return in;
    }
};

class BygoneEffigyAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Artifact, 2);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int cyc = self.turnCount % 3;
        if (cyc == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "古像复苏";
            in.type = IntentType::DefendBuff;
            in.blockGain = 8;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 3;
            return in;
        }
        if (cyc == 1) {
            return makeAttack(2, "玄岩重砸", 17);
        }
        MonsterIntent in = makeAttack(3, "石化凝视", 11);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Weak;
        in.debuffAmount = 2;
        return in;
    }
};

class TerrorEelAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int cyc = self.turnCount % 3;
        if (cyc == 0) {
            MonsterIntent in = makeAttack(1, "深渊缠绕", 7);
            in.type = IntentType::AttackDefend;
            in.blockGain = 8;
            in.statusCardId = "dazed";
            in.statusCount = 1;
            return in;
        }
        if (cyc == 1) {
            return makeAttack(2, "雷霆三连击", 5, 3);
        }
        MonsterIntent in = makeAttack(3, "漩涡重击", 15);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Vulnerable;
        in.debuffAmount = 2;
        return in;
    }
};

// ============================================================
// Act 2 Normal / Elite / Boss AI (The City)
// ============================================================

class ByrdAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        const int r = rng.nextInt(0, 99);
        if (r < 45 && !self.lastMoves(1, 2)) {
            return makeAttack(1, "连环啄击", 1, 5);
        }
        if (r < 75 && !self.lastMove(2)) {
            return makeAttack(2, "俯冲扑击", 12);
        }
        MonsterIntent in;
        in.moveId = 3;
        in.moveName = "鸣啼振翼";
        in.type = IntentType::Buff;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 1;
        return in;
    }
};

class ChosenAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            return makeAttack(1, "猛扑", 18);
        }
        if (self.turnCount == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "妖术降临";
            in.type = IntentType::StrongDebuff;
            in.debuffPower = PowerId::Hex;
            in.debuffAmount = 1;
            return in;
        }
        if (self.turnCount % 2 == 0) {
            MonsterIntent in = makeAttack(3, "虚弱强袭", 12);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 2;
            return in;
        }
        return makeAttack(4, "重锤痛击", 21);
    }
};

class ShelledParasiteAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::PlatedArmor, 14);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in = makeAttack(1, "吸吮重击", 10);
            in.type = IntentType::AttackDefend;
            in.blockGain = 6;
            return in;
        }
        if (self.turnCount % 2 == 1) {
            MonsterIntent in = makeAttack(2, "碎壳重落", 18);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Frail;
            in.debuffAmount = 2;
            return in;
        }
        return makeAttack(3, "连击噬咬", 6, 2);
    }
};

class SphericGuardianAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Barricade, 1);
        self.powers().set(PowerId::Artifact, 3);
        self.gainBlock(40);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            return makeDefend(1, "激活矩阵", 25);
        }
        if (self.turnCount == 1) {
            MonsterIntent in = makeAttack(2, "脆化射线", 10);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Frail;
            in.debuffAmount = 5;
            return in;
        }
        if (self.turnCount % 2 == 0) {
            MonsterIntent in = makeAttack(3, "硬化撞击", 10);
            in.type = IntentType::AttackDefend;
            in.blockGain = 15;
            return in;
        }
        return makeAttack(4, "连环重击", 10, 2);
    }
};

class SnakePlantAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 3 == 2) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "致衰孢子";
            in.type = IntentType::Debuff;
            in.debuffPower = PowerId::Frail;
            in.debuffAmount = 2;
            return in;
        }
        return makeAttack(1, "三连抽打", 7, 3);
    }
};

class CenturionAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 3 == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "圆盾掩护";
            in.type = IntentType::Defend;
            in.blockGain = 15;
            in.blockAllMonsters = true;
            return in;
        }
        if (self.turnCount % 3 == 2) {
            return makeAttack(3, "三段劈砍", 6, 3);
        }
        return makeAttack(1, "重劈", 14);
    }
};

class MysticAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int cyc = self.turnCount % 3;
        if (cyc == 0) {
            MonsterIntent in = makeAttack(1, "虚弱诅咒击", 8);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 2;
            return in;
        }
        if (cyc == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "群疗圣光";
            in.type = IntentType::Buff;
            in.healAllies = 16;
            return in;
        }
        MonsterIntent in;
        in.moveId = 3;
        in.moveName = "群体赐福";
        in.type = IntentType::Buff;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 2;
        in.buffAllMonsters = true;
        return in;
    }
};

class SneckoAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int cyc = self.turnCount % 3;
        if (cyc == 0) {
            MonsterIntent in = makeAttack(1, "困惑扫尾", 10);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Vulnerable;
            in.debuffAmount = 2;
            return in;
        }
        if (cyc == 1) {
            return makeAttack(2, "巨蛇噬咬", 16);
        }
        MonsterIntent in = makeAttack(3, "眩晕凝视", 8);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Weak;
        in.debuffAmount = 2;
        in.statusCardId = "dazed";
        in.statusCount = 1;
        return in;
    }
};

class GremlinLeaderAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int cyc = self.turnCount % 3;
        if (cyc == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "振奋号令";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 3;
            in.buffAllMonsters = true;
            in.blockGain = 6;
            in.blockAllMonsters = true;
            return in;
        }
        if (cyc == 1) {
            return makeAttack(2, "三重刺击", 6, 3);
        }
        MonsterIntent in;
        in.moveId = 3;
        in.moveName = "号召小弟";
        in.type = IntentType::DefendBuff;
        in.blockGain = 10;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 2;
        return in;
    }
};

class BookOfStabbingAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 4 == 2) {
            return makeAttack(2, "重页猛击", 21);
        }
        const int hits = std::min(6, 2 + self.turnCount);
        return makeAttack(1, "千刀连刺", 6, hits);
    }
};

class TaskmasterAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster&, const Player&, RngStream&) const override {
        MonsterIntent in = makeAttack(1, "严厉鞭笞", 7);
        in.type = IntentType::AttackDebuff;
        in.statusCardId = "wound";
        in.statusCount = 1;
        return in;
    }
};

class BronzeOrbAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 3 == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "护主屏障";
            in.type = IntentType::Defend;
            in.blockGain = 12;
            in.blockAllMonsters = true;
            return in;
        }
        return makeAttack(1, "光束射击", 8);
    }
};

class BronzeAutomatonAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Artifact, 3);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "部署铜球阵列";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 3;
            return in;
        }
        const int cyc = (self.turnCount - 1) % 5;
        if (cyc == 0 || cyc == 2) return makeAttack(2, "连锤重击", 7, 2);
        if (cyc == 1 || cyc == 3) {
            MonsterIntent in;
            in.moveId = 3;
            in.moveName = "能量护盾";
            in.type = IntentType::DefendBuff;
            in.blockGain = 9;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 3;
            return in;
        }
        return makeAttack(4, "毁灭超光束", 45);
    }
};

class TheChampAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.aiPhase == 0 && self.hp() * 2 <= self.maxHp()) {
            self.aiPhase = 1;
            MonsterIntent in;
            in.moveId = 10;
            in.moveName = "王者之怒";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 6;
            return in;
        }
        const int cyc = self.turnCount % 4;
        if (cyc == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "防御姿态";
            in.type = IntentType::DefendBuff;
            in.blockGain = 15;
            in.buffPower = PowerId::Metallicize;
            in.buffAmount = 5;
            return in;
        }
        if (cyc == 1) return makeAttack(2, "重劈", 16);
        if (cyc == 2) {
            MonsterIntent in = makeAttack(3, "挑衅斩击", 12);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Vulnerable;
            in.debuffAmount = 2;
            return in;
        }
        if (self.aiPhase >= 1) return makeAttack(4, "终结处刑", 10, 2);
        MonsterIntent in;
        in.moveId = 5;
        in.moveName = "炫耀威吓";
        in.type = IntentType::Buff;
        in.buffPower = PowerId::Strength;
        in.buffAmount = 3;
        return in;
    }
};

class TorchHeadAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster&, const Player&, RngStream&) const override {
        return makeAttack(1, "冥火冲撞", 7);
    }
};

class TheCollectorAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "召唤火炬头";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 2;
            return in;
        }
        if (self.turnCount % 4 == 3) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "终极收藏诅咒";
            in.type = IntentType::StrongDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 3;
            return in;
        }
        if (self.turnCount % 2 == 1) {
            MonsterIntent in;
            in.moveId = 3;
            in.moveName = "统御加护";
            in.type = IntentType::DefendBuff;
            in.blockGain = 15;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 3;
            in.buffAllMonsters = true;
            return in;
        }
        return makeAttack(4, "火球轰击", 18);
    }
};

// ============================================================
// Act 3 Normal / Elite / Boss AI (The Beyond)
// ============================================================

class OrbWalkerAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Ritual, 3);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            MonsterIntent in = makeAttack(1, "灼烧光束", 10);
            in.type = IntentType::AttackDebuff;
            in.statusCardId = "burn";
            in.statusCount = 1;
            return in;
        }
        return makeAttack(2, "重爪撕裂", 15);
    }
};

class SpikerAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Thorns, 3);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "尖刺增殖";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Thorns;
            in.buffAmount = 2;
            return in;
        }
        return makeAttack(1, "尖刺突刺", 7);
    }
};

class RepulsorAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "眩晕脉冲";
            in.type = IntentType::Debuff;
            in.statusCardId = "dazed";
            in.statusCount = 2;
            return in;
        }
        return makeAttack(2, "斥力撞击", 11);
    }
};

class ExploderAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Explosive, 3);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.powers().get(PowerId::Explosive) <= 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "临界自爆";
            in.type = IntentType::Unknown;
            return in;
        }
        return makeAttack(1, "冲撞", 9);
    }
};

class WrithingMassAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        const int r = (self.turnCount == 0) ? 0 : rng.nextInt(0, 3);
        if (r == 0) return makeAttack(1, "三连触手拍击", 7, 3);
        if (r == 1) {
            MonsterIntent in = makeAttack(2, "蠕动硬击", 15);
            in.type = IntentType::AttackDefend;
            in.blockGain = 15;
            return in;
        }
        if (r == 2) {
            MonsterIntent in = makeAttack(3, "虚弱缠绕", 10);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 2;
            return in;
        }
        return makeAttack(4, "毁灭重砸", 32);
    }
};

class DarklingAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        const int cyc = self.turnCount % 3;
        if (cyc == 0) return makeAttack(1, "连环啮咬", 8, 2);
        if (cyc == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "暗影加固";
            in.type = IntentType::DefendBuff;
            in.blockGain = 12;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 2;
            return in;
        }
        return makeAttack(3, "深暗猛击", 14);
    }
};

class TransientAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Fading, 5);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        return makeAttack(1, "虚无崩击", 30 + self.turnCount * 10);
    }
};

class GiantHeadAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount < 3) {
            MonsterIntent in = makeAttack(1, "倒数凝视", 13);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 1;
            return in;
        }
        return makeAttack(2, "时间终至", 30 + (self.turnCount - 3) * 5);
    }
};

class NemesisAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 1) {
            self.powers().set(PowerId::Intangible, 1);
        }
        const int cyc = self.turnCount % 3;
        if (cyc == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "幽冥灼烧";
            in.type = IntentType::Debuff;
            in.statusCardId = "burn";
            in.statusCount = 3;
            return in;
        }
        if (cyc == 1) return makeAttack(2, "死神三连斩", 6, 3);
        return makeAttack(3, "灵魂镰刃", 45);
    }
};

class DaggerMinionAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in = makeAttack(1, "毒刃刺击", 9);
            in.type = IntentType::AttackDebuff;
            in.statusCardId = "wound";
            in.statusCount = 1;
            return in;
        }
        return makeAttack(2, "飞刃绝杀", 25);
    }
};

class ReptomancerAI final : public IMonsterAI {
public:
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "唤刃秘术";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 2;
            return in;
        }
        if (self.turnCount % 2 == 1) {
            MonsterIntent in = makeAttack(2, "毒牙双噬", 13, 2);
            in.type = IntentType::AttackDebuff;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 1;
            return in;
        }
        return makeAttack(3, "蛇影重砍", 30);
    }
};

class AwakenedOneAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Curiosity, 1);
        self.powers().set(PowerId::Unawakened, 1);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.aiPhase == 0) {
            if (self.turnCount % 3 == 2) return makeAttack(2, "灵魂四连刺", 6, 4);
            return makeAttack(1, "利爪斩击", 20);
        }
        const int cyc = self.turnCount % 3;
        if (cyc == 0) return makeAttack(3, "黑暗回响", 40);
        if (cyc == 1) {
            MonsterIntent in = makeAttack(4, "污泥吐息", 18);
            in.type = IntentType::AttackDebuff;
            in.statusCardId = "void";
            in.statusCount = 0;
            return in;
        }
        return makeAttack(5, "狂乱三连抓", 10, 3);
    }
};

class TimeEaterAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::TimeWarp, 12);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.aiPhase == 0 && self.hp() * 2 <= self.maxHp()) {
            self.aiPhase = 1;
            MonsterIntent in;
            in.moveId = 4;
            in.moveName = "时光倒流";
            in.type = IntentType::DefendBuff;
            in.blockGain = 32;
            in.healAllies = 0;
            return in;
        }
        const int cyc = self.turnCount % 3;
        if (cyc == 0) return makeAttack(1, "时钟三连击", 7, 3);
        if (cyc == 1) {
            MonsterIntent in;
            in.moveId = 2;
            in.moveName = "时光涟漪";
            in.type = IntentType::Defend;
            in.blockGain = 20;
            in.debuffPower = PowerId::Weak;
            in.debuffAmount = 1;
            return in;
        }
        MonsterIntent in = makeAttack(3, "碎时重锤", 26);
        in.type = IntentType::AttackDebuff;
        in.debuffPower = PowerId::Frail;
        in.debuffAmount = 1;
        return in;
    }
};

class DonuAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Artifact, 2);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            MonsterIntent in;
            in.moveId = 1;
            in.moveName = "力量圆环";
            in.type = IntentType::Buff;
            in.buffPower = PowerId::Strength;
            in.buffAmount = 3;
            in.buffAllMonsters = true;
            return in;
        }
        return makeAttack(2, "双星光束", 10, 2);
    }
};

class DecaAI final : public IMonsterAI {
public:
    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        self.powers().set(PowerId::Artifact, 2);
    }
    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream&) const override {
        if (self.turnCount % 2 == 0) {
            MonsterIntent in = makeAttack(1, "菱形爆裂", 10, 2);
            in.type = IntentType::AttackDebuff;
            in.statusCardId = "dazed";
            in.statusCount = 2;
            return in;
        }
        MonsterIntent in;
        in.moveId = 2;
        in.moveName = "方阵壁垒";
        in.type = IntentType::DefendBuff;
        in.blockGain = 16;
        in.blockAllMonsters = true;
        in.buffPower = PowerId::PlatedArmor;
        in.buffAmount = 3;
        return in;
    }
};

// ============================================================
// Creator Declarative JSON AI + Custom C++ AI Map
// ============================================================

class DeclarativeMonsterAI final : public IMonsterAI {
public:
    explicit DeclarativeMonsterAI(const MonsterDef& def) : def_(def) {}

    void onCombatStart(Monster& self, CombatEngine&, RngStream&) const override {
        for (const auto& sp : def_.startPowers) {
            PowerId pid{};
            if (DeveloperApi::parsePowerId(sp.power, pid)) {
                self.powers().set(pid, sp.amount);
            }
        }
    }

    MonsterIntent rollNextMove(Monster& self, const Player&, RngStream& rng) const override {
        if (def_.moves.empty()) {
            return makeAttack(1, "攻击", 8);
        }
        const MonsterMoveSpec* chosen = &def_.moves[0];
        if (def_.aiMode == "weighted" && def_.moves.size() > 1) {
            std::vector<const MonsterMoveSpec*> eligible;
            int totalW = 0;
            for (const auto& mv : def_.moves) {
                if (!self.lastMoves(mv.moveId, std::max(1, mv.maxConsecutive))) {
                    eligible.push_back(&mv);
                    totalW += std::max(1, mv.weight);
                }
            }
            if (eligible.empty()) {
                for (const auto& mv : def_.moves) {
                    eligible.push_back(&mv);
                    totalW += std::max(1, mv.weight);
                }
            }
            int roll = rng.nextInt(0, std::max(1, totalW) - 1);
            for (const MonsterMoveSpec* mv : eligible) {
                const int w = std::max(1, mv->weight);
                if (roll < w) {
                    chosen = mv;
                    break;
                }
                roll -= w;
            }
        } else {
            chosen = &def_.moves[static_cast<std::size_t>(self.turnCount) % def_.moves.size()];
        }

        MonsterIntent in;
        in.moveId = chosen->moveId;
        in.moveName = chosen->name;
        in.type = chosen->intent;
        in.baseDamage = chosen->damage;
        in.hitCount = (chosen->damage > 0) ? std::max(1, chosen->hits) : 0;
        in.blockGain = chosen->block;
        if (!chosen->debuffPower.empty() && chosen->debuffAmount != 0) {
            DeveloperApi::parsePowerId(chosen->debuffPower, in.debuffPower);
            in.debuffAmount = chosen->debuffAmount;
        }
        if (!chosen->buffPower.empty() && chosen->buffAmount != 0) {
            DeveloperApi::parsePowerId(chosen->buffPower, in.buffPower);
            in.buffAmount = chosen->buffAmount;
        }
        in.statusCardId = chosen->statusCardId;
        in.statusCount = chosen->statusCount;
        in.healAllies = chosen->healAllies;
        in.buffAllMonsters = chosen->buffAllMonsters;
        in.blockAllMonsters = chosen->blockAllMonsters;
        return in;
    }

private:
    MonsterDef def_;
};

std::unordered_map<std::string, std::function<std::unique_ptr<IMonsterAI>()>>& customAIMap() {
    static std::unordered_map<std::string, std::function<std::unique_ptr<IMonsterAI>()>> m;
    return m;
}

GenericRegistry<std::string, IMonsterAI> buildMonsterAIRegistry() {
    GenericRegistry<std::string, IMonsterAI> reg;
    reg.registerType<JawWormAI>("jaw_worm");
    reg.registerType<CultistAI>("cultist");
    reg.registerType<RedLouseAI>("red_louse");
    reg.registerType<GreenLouseAI>("green_louse");
    reg.registerType<AcidSlimeMAI>("acid_slime_m");
    reg.registerType<AcidSlimeLAI>("acid_slime_l");
    reg.registerType<SpikeSlimeMAI>("spike_slime_m");
    reg.registerType<SpikeSlimeLAI>("spike_slime_l");
    reg.registerType<FungiBeastAI>("fungi_beast");
    reg.registerType<LooterAI>("looter");
    reg.registerType<GremlinNobAI>("gremlin_nob");
    reg.registerType<LagavulinAI>("lagavulin");
    reg.registerType<SentryAI>("sentry");
    reg.registerType<SlimeBossAI>("slime_boss");
    reg.registerType<GuardianAI>("the_guardian");
    reg.registerType<HexaghostAI>("hexaghost");
    // Slay the Spire 2 Act 1 Overgrowth & Underdocks
    reg.registerType<VineShamblerAI>("vine_shambler");
    reg.registerType<FogmogAI>("fogmog");
    reg.registerType<MawlerAI>("mawler");
    reg.registerType<CrabSpiderAI>("crab_spider");
    reg.registerType<SeapunkAI>("seapunk");
    reg.registerType<ByrdonisAI>("byrdonis");
    reg.registerType<CoralSwarmAI>("coral_swarm");
    reg.registerType<KinFollowerAI>("kin_follower");
    reg.registerType<CeremonialBeastAI>("ceremonial_beast");
    reg.registerType<KinPriestAI>("kin_priest");
    reg.registerType<WaterfallGiantAI>("waterfall_giant");
    // Classic Slavers / Gremlins + Expanded STS2 Monsters & Elites
    reg.registerType<BlueSlaverAI>("blue_slaver");
    reg.registerType<RedSlaverAI>("red_slaver");
    reg.registerType<MadGremlinAI>("mad_gremlin");
    reg.registerType<SneakyGremlinAI>("sneaky_gremlin");
    reg.registerType<ShieldGremlinAI>("shield_gremlin");
    reg.registerType<GremlinWizardAI>("gremlin_wizard");
    reg.registerType<SnappingJaxfruitAI>("snapping_jaxfruit");
    reg.registerType<ShrinkerBeetleAI>("shrinker_beetle");
    reg.registerType<CubexConstructAI>("cubex_construct");
    reg.registerType<FossilStalkerAI>("fossil_stalker");
    reg.registerType<BygoneEffigyAI>("bygone_effigy");
    reg.registerType<TerrorEelAI>("terror_eel");
    // Act 2: The City
    reg.registerType<ByrdAI>("byrd");
    reg.registerType<ChosenAI>("chosen");
    reg.registerType<ShelledParasiteAI>("shelled_parasite");
    reg.registerType<SphericGuardianAI>("spheric_guardian");
    reg.registerType<SnakePlantAI>("snake_plant");
    reg.registerType<CenturionAI>("centurion");
    reg.registerType<MysticAI>("mystic");
    reg.registerType<SneckoAI>("snecko");
    reg.registerType<GremlinLeaderAI>("gremlin_leader");
    reg.registerType<BookOfStabbingAI>("book_of_stabbing");
    reg.registerType<TaskmasterAI>("taskmaster");
    reg.registerType<BronzeOrbAI>("bronze_orb");
    reg.registerType<BronzeAutomatonAI>("bronze_automaton");
    reg.registerType<TheChampAI>("the_champ");
    reg.registerType<TorchHeadAI>("torch_head");
    reg.registerType<TheCollectorAI>("the_collector");
    // Act 3: The Beyond
    reg.registerType<OrbWalkerAI>("orb_walker");
    reg.registerType<SpikerAI>("spiker");
    reg.registerType<RepulsorAI>("repulsor");
    reg.registerType<ExploderAI>("exploder");
    reg.registerType<WrithingMassAI>("writhing_mass");
    reg.registerType<DarklingAI>("darkling");
    reg.registerType<TransientAI>("transient");
    reg.registerType<GiantHeadAI>("giant_head");
    reg.registerType<NemesisAI>("nemesis");
    reg.registerType<DaggerMinionAI>("dagger_minion");
    reg.registerType<ReptomancerAI>("reptomancer");
    reg.registerType<AwakenedOneAI>("awakened_one");
    reg.registerType<TimeEaterAI>("time_eater");
    reg.registerType<DonuAI>("donu");
    reg.registerType<DecaAI>("deca");
    return reg;
}

std::unique_ptr<IMonsterAI> resolveAI(const std::string& monsterId) {
    auto& custom = customAIMap();
    auto cit = custom.find(monsterId);
    if (cit != custom.end() && cit->second) {
        return cit->second();
    }
    const auto* def = ContentDatabase::instance().findMonster(monsterId);
    if (def && !def->moves.empty() && def->aiMode != "builtin") {
        return std::make_unique<DeclarativeMonsterAI>(*def);
    }
    return MonsterAIRegistry::registry().create(monsterId);
}

} // namespace

const GenericRegistry<std::string, IMonsterAI>& MonsterAIRegistry::registry() {
    static const GenericRegistry<std::string, IMonsterAI> reg = buildMonsterAIRegistry();
    return reg;
}

void MonsterAIRegistry::registerCustomAI(const std::string& monsterId,
                                         std::function<std::unique_ptr<IMonsterAI>()> factory) {
    customAIMap()[monsterId] = std::move(factory);
}

void MonsterAIRegistry::unregisterCustomAI(const std::string& monsterId) {
    customAIMap().erase(monsterId);
}

void MonsterAIRegistry::clearCustomAIs() {
    customAIMap().clear();
}

void MonsterAIRegistry::initMonster(Monster& monster, CombatEngine& engine, RngStream& rng) {
    auto ai = resolveAI(monster.defId);
    if (ai) {
        ai->onCombatStart(monster, engine, rng);
    }
    // Apply declarative startPowers even if AI is builtin or fallback (for modded stats on base monsters)
    const auto* def = ContentDatabase::instance().findMonster(monster.defId);
    if (def && (def->moves.empty() || def->aiMode == "builtin")) {
        for (const auto& sp : def->startPowers) {
            PowerId pid{};
            if (DeveloperApi::parsePowerId(sp.power, pid)) {
                monster.powers().set(pid, sp.amount);
            }
        }
    }
}

void MonsterAIRegistry::rollIntent(Monster& monster, const Player& player, RngStream& rng) {
    auto ai = resolveAI(monster.defId);
    if (ai) {
        monster.intent = ai->rollNextMove(monster, player, rng);
    } else {
        monster.intent = makeAttack(1, "攻击", 6);
    }
}

} // namespace spire
