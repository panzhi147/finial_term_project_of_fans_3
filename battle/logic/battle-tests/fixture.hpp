#pragma once

#include "support.hpp"

namespace test {
// 对照项目早期数据表。1=伤害，2=格挡，3=状态，4=抽牌。
// 显式指定遭遇和数值，不依赖抽到哪张牌，也不假设敌人的运行时 ID。
struct Fixture {
    ContentRegistry content;
    EffectLibrary effects;
    BattleConfig config;
    BattleSnapshot snapshot;

    static CardDef card(CardId id, int cost, TargetType target, EffectSpec effect) {
        CardDef c;
        c.id = id;
        c.key = "test.card." + std::to_string(id);
        c.cost = c.upgradedCost = cost;
        c.target = target;
        c.type = effect.tag == 1 ? CardType::Attack : CardType::Skill;
        c.effects = {effect};
        return c;
    }
    static PlayerSnapshot player(EntityId id, std::uint32_t first) {
        PlayerSnapshot p;
        p.id = id;
        p.hp = p.maxHp = 20;
        p.deck = {{first, 1}, {first + 1, 1}, {first + 2, 2},
                  {first + 3, 3}, {first + 4, 4}};
        return p;
    }
    Fixture() {
        config.seed = seed;
        config.encounter = 1;
        snapshot.party.push_back(player(11, 301));
        content.cards = {
            card(1, 1, TargetType::SingleEnemy, {1, 8, 8}),
            card(2, 1, TargetType::Self,        {2, 5, 5}),
            card(3, 2, TargetType::Self,        {2, 1, 1}),
            card(4, 4, TargetType::SingleEnemy, {1, 1, 1}),
            card(5, 1, TargetType::SingleAlly,  {2, 4, 4}),
            card(6, 1, TargetType::AllEnemies,  {1, 2, 2}),
            card(7, 1, TargetType::None,        {4, 1, 1}),
            card(8, 1, TargetType::SingleEnemy, {3, 2, 2, 3}),
        };
        PotionDef potion;
        potion.id = 9;
        potion.key = "test.potion.fire";
        potion.target = TargetType::SingleEnemy;
        potion.effects = {{1, 4, 4}};
        content.potions.push_back(potion);
        RelicDef relic;
        relic.id = 7;
        relic.key = "test.relic";
        content.relics.push_back(relic);
        StatusDef status;
        status.id = 3;
        status.key = "test.vulnerable";
        status.debuff = true;
        content.statuses.push_back(status);
        EnemyMoveDef move;
        move.id = 21;
        move.key = "test.move";
        move.effects = {{1, 8, 8}};
        content.enemyMoves.push_back(move);
        EnemyDef enemy;
        enemy.id = 1;
        enemy.key = "test.enemy";
        enemy.minHp = enemy.maxHp = 12;
        enemy.pattern = {21};
        content.enemies.push_back(enemy);
        EncounterDef encounter;
        encounter.id = config.encounter;
        encounter.enemies = {1};
        content.encounters.push_back(encounter);
    }
    PlayerSnapshot& first() { return snapshot.party.at(0); }
    CardDef& attack() { return content.cards.at(0); }
    void coop() { snapshot.party.push_back(player(12, 401)); }
    void pairEnemies() { content.encounters.at(0).enemies.push_back(1); }
    void hp(int n) { content.enemies.at(0).minHp = content.enemies.at(0).maxHp = n; }
    void potions() { first().potions = {{9, false}, {9, false}, {9, true}}; }
    void noDamage() { content.enemyMoves.at(0).effects = {{2, 3, 3}}; }
    void bigDeck() {
        first().deck.clear();
        for (std::uint32_t i = 0; i < 16; ++i)
            first().deck.push_back({70001 + i, CardId(1 + i % 2), (i / 2) % 2 != 0, 1});
    }
    // Fixture 的生命周期必须长于返回的服务；不允许临时 Fixture 创建悬空引用。
    BattleService open() const & { return BattleService(snapshot, config, content, effects); }
    BattleService open() const && = delete;
};
} // namespace test
