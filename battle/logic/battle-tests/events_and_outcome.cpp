#include "fixture.hpp"

namespace test {
TEST(EVENT01, "开场事件恰好一次，连续取事件会清空", "pollEvents run", "开场后立即读取；连续轮询不能重复返回已取事件。") {
    Fixture f;
    auto s = f.open();
    const auto before = visible(s);
    const auto events = s.pollEvents();
    EQ("BattleStarted 数量", 1, count(events,E::BattleStarted));
    EQ("第二次取事件", 0, s.pollEvents().size());
    unchanged("轮询前后的战斗视图", before, visible(s));
    EQ("等待状态", S::AwaitAction, s.run());
    EQ("重复开场事件", 0, count(s.pollEvents(),E::BattleStarted));
}
TEST(EVENT02, "一次普通出牌产生可定位的出牌事件", "submit pollEvents", "检查逻辑事件到 BattleEvent 的转换。payload 应使用 CardId 1。") {
    Fixture f;
    auto s = f.open();
    const auto target = enemy(s).id;
    s.pollEvents();
    RESULT("打出实例 301", R::None, s.submit(play(301,target)));
    const auto batch = s.pollEvents();
    const auto& evt = one(batch,E::CardPlayed,"CardPlayed");
    EQ("出牌者", 11, evt.source);
    EQ("卡牌定义编号", 1, evt.payload);
    EQ("再次取事件", 0, s.pollEvents().size());
}
TEST(EVENT03, "无格挡受击产生一条 8 点伤害事件", "submit pollEvents", "对照视图和事件，确认伤害数值、来源及目标阵营。") {
    Fixture f;
    auto s = f.open();
    const auto target = enemy(s).id;
    s.pollEvents();
    RESULT("出牌", R::None, s.submit(play(301,target)));
    const auto batch = s.pollEvents();
    const auto& evt = one(batch,E::Damage,"Damage");
    EQ("伤害量", 8, evt.amount);
    EQ("来源", 11, evt.source);
    EQ("目标", target, evt.target);
    EQ("目标是玩家", false, evt.toPlayer);
}
TEST(EVENT04, "新增格挡与下一轮清除格挡", "submit pollEvents view", "对照 BlockGain 和 BlockCleared，避免把回合初清空遗漏。") {
    Fixture f;
    f.noDamage();
    auto s = f.open();
    s.pollEvents();
    RESULT("使用防御", R::None, s.submit(play(303)));
    const auto first = s.pollEvents();
    const auto& block = one(first,E::BlockGain,"BlockGain");
    EQ("获得格挡者", 11, block.target);
    EQ("新增格挡", 5, block.amount);
    RESULT("敌人只防御，保留格挡直到下一轮", R::None, s.submit(end()));
    const auto second = s.pollEvents();
    EQ("清除格挡者", 11, one(second,E::BlockCleared,"BlockCleared").target);
    EQ("剩余格挡", 0, actor(s).block);
}
TEST(EVENT05, "重洗先于依赖它的五次抽牌", "submit pollEvents pile", "让五张手牌全部弃置，抽牌堆为空，检查重洗张数和后续每次抽牌。") {
    Fixture f;
    auto s = f.open();
    s.pollEvents();
    RESULT("结束玩家回合", R::None, s.submit(end()));
    const auto batch = s.pollEvents();
    const auto& shuffled = one(batch,E::DeckShuffled,"DeckShuffled");
    EQ("重洗角色", 11, shuffled.target);
    EQ("重洗张数", 5, shuffled.amount);
    EQ("每张抽牌各发一条事件", 5, count(batch,E::CardDrawn));
    bool seen = false;
    for (const auto& e : batch) {
        if (e.type == E::DeckShuffled) seen = true;
        if (e.type == E::CardDrawn) {
            EQ("抽牌前已重洗", true, seen);
            EQ("每条抽牌事件数量", 1, e.amount);
            EQ("抽牌角色", 11, e.target);
        }
    }
    EQ("弃牌堆已移空", 0, s.pile(11,P::Discard).size());
}
TEST(EVENT06, "两人都结束后才产生阶段切换事件", "submit pollEvents", "区分角色结束行动和整个玩家阶段结束，核对敌方行动与下一轮。") {
    Fixture f;
    f.coop();
    auto s = f.open();
    s.pollEvents();
    RESULT("11 结束", R::None, s.submit(end()));
    EQ("此时玩家阶段结束事件数", 0, count(s.pollEvents(), E::PlayerTurnEnded));
    RESULT("12 结束", R::None, s.submit(end(12)));
    const auto batch = s.pollEvents();
    EQ("PlayerTurnEnded 事件数", 1, count(batch,E::PlayerTurnEnded));
    EQ("EnemyActed 事件数", 1, count(batch,E::EnemyActed));
    EQ("RoundStarted 事件数", 1, count(batch,E::RoundStarted));
    Ids timeline;
    for (const auto& e : batch) {
        if (e.type == E::PlayerTurnEnded) timeline.push_back(1);
        if (e.type == E::EnemyActed) timeline.push_back(2);
        if (e.type == E::RoundStarted) timeline.push_back(3);
    }
    EQ("玩家结束 → 敌方行动 → 新一轮", (Ids{1,2,3}), timeline);
}
TEST(EVENT07, "单体状态效果更新视图并通知界面", "submit view pollEvents", "检查 tag 3 的状态执行、敌人状态列表与 StatusApplied 的转换。") {
    Fixture f;
    f.first().deck.at(0).defId = 8;
    auto s = f.open();
    const auto target = enemy(s).id;
    s.pollEvents();
    RESULT("施加两层状态 3", R::None, s.submit(play(301,target)));
    EQ("目标状态数量", 1, enemy(s).statuses.size());
    EQ("状态编号", 3, enemy(s).statuses.at(0).id);
    EQ("状态层数", 2, enemy(s).statuses.at(0).stacks);
    const auto events = s.pollEvents();
    const auto& e = one(events,E::StatusApplied,"StatusApplied");
    EQ("状态事件目标", target, e.target);
    EQ("状态事件编号", 3, e.payload);
    EQ("状态变化", 2, e.amount);
}
TEST(EVENT08, "击败唯一敌人只产生一次死亡和战斗结束事件", "submit finished pollEvents", "检查死亡及终局事件，并在 Finished 后允许读取最后一批事件。") {
    Fixture f;
    f.hp(8);
    auto s = f.open();
    const auto target = enemy(s).id;
    s.pollEvents();
    RESULT("致命攻击", R::None, s.submit(play(301,target)));
    EQ("正式结束", true, s.finished());
    const auto events = s.pollEvents();
    EQ("Death 事件的死亡单位", target, one(events,E::Death,"Death").target);
    EQ("BattleEnded 事件数", 1, count(events,E::BattleEnded));
    EQ("再次轮询数", 0, s.pollEvents().size());
}

TEST(EVENT09, "回合结束时逐张通知弃置的手牌", "submit pollEvents", "检查五张初始手牌的弃牌事件，包含两张定义编号相同的攻击牌。") {
    Fixture f;
    auto s = f.open();
    s.pollEvents();
    RESULT("结束玩家阶段", R::None, s.submit(end()));
    Ids discarded;
    for (const auto& event : s.pollEvents()) if (event.type == E::CardDiscarded) {
        EQ("弃牌角色", 11, event.target);
        discarded.push_back(event.payload);
    }
    EQ("弃置卡牌定义编号", (Ids{1,1,2,3,4}), sorted(discarded));
}

TEST(END01, "战斗胜利后仍可读，后续行动被拒绝", "status run options view pile finished outcome check submit", "核对结束稳定点、胜负、终局只读与重复输入。") {
    Fixture f;
    f.hp(5);
    auto s = f.open();
    const auto req = play(301,enemy(s).id);
    RESULT("击败敌人", R::None, s.submit(req));
    EQ("状态", S::Finished, s.status());
    EQ("战斗完成", true, s.finished());
    EQ("胜利", true, s.outcome().victory);
    EQ("过量伤害后生命", 0, enemy(s).hp);
    EQ("结束后可用动作", 0, s.options(11).size());
    EQ("终局弃牌可读", Ids{301}, ids(s.pile(11,P::Discard)));
    rejected(s,req,R::BattleFinished);
    const auto before = visible(s);
    EQ("终局再次推进", S::Finished, s.run());
    unchanged("终局状态与结果不变", before, visible(s));
    EQ("未重复产生事件", 0, s.pollEvents().size());
}
TEST(END02, "玩家全灭返回失败结果", "submit status finished outcome view", "由敌人造成致命伤害，在 Finished 后读取 outcome。") {
    Fixture f;
    f.first().hp = 5;
    auto s = f.open();
    RESULT("结束玩家阶段", R::None, s.submit(end()));
    EQ("状态", S::Finished, s.status());
    EQ("已结束", true, s.finished());
    EQ("胜利", false, s.outcome().victory);
    EQ("角色生命", 0, actor(s).hp);
    EQ("角色存活", false, actor(s).alive);
}
TEST(END03, "胜利统计记录本场的两张牌与 16 点伤害", "submit finished outcome", "检查结算前是否汇总 BattleStats，并拷贝到 BattleOutcome。") {
    Fixture f;
    f.hp(16);
    auto s = f.open();
    RESULT("第一次打 8", R::None, s.submit(play(301,enemy(s).id)));
    RESULT("第二次打 8", R::None, s.submit(play(302,enemy(s).id)));
    EQ("已经结束", true, s.finished());
    const auto& stats = s.outcome().stats;
    EQ("出牌总数", 2, stats.cardsPlayed);
    EQ("无格挡无溢出的总伤害", 16, stats.damageDealt);
}
TEST(END04, "失败时仍记录角色最终生命", "submit finished outcome", "查找 owner=11 的 Hp 变更，a 应是最终生命 0。") {
    Fixture f;
    f.first().hp = 8;
    auto s = f.open();
    RESULT("结束行动", R::None, s.submit(end()));
    EQ("已经结束", true, s.finished());
    std::optional<int> lastHp;
    for (const auto& d : s.outcome().deltas)
        if (d.kind == RunDelta::Kind::Hp && d.owner == 11) lastHp = d.a;
    EQ("存在 Hp 回写记录", true, lastHp.has_value());
    EQ("最终生命", 0, *lastHp);
}
TEST(END05, "战后完整轮数与承受伤害", "submit finished outcome", "先完成一整轮，再于第二轮击杀，确认统计没有把显示轮次当作完整轮数。") {
    Fixture f;
    f.hp(8);
    auto s = f.open();
    RESULT("先承受 8 点伤害", R::None, s.submit(end()));
    EQ("玩家生命", 12, actor(s).hp);
    RESULT("第二轮击杀", R::None, s.submit(play(301,enemy(s).id)));
    EQ("已经结束", true, s.finished());
    EQ("承受伤害", 8, s.outcome().stats.damageTaken);
    EQ("完整轮数", 1, s.outcome().stats.rounds);
}

TEST(END06, "中途放弃再开战，旧状态不会带入", "submit status view pile pollEvents", "未结束的服务直接析构，不读 outcome。用同一份初始输入重新开战。") {
    Fixture f;
    std::string initial, events;
    {
        auto s = f.open();
        initial = visible(s);
        events = eventLog(s.pollEvents());
        RESULT("出牌后中途离开", R::None, s.submit(play(301,enemy(s).id)));
        EQ("放弃前仍在战斗中", false, s.finished());
    }
    auto reopened = f.open();
    unchanged("重开状态", initial, visible(reopened));
    unchanged("重开事件", events, eventLog(reopened.pollEvents()));
}

TEST(REPLAY01, "同种子、相同请求逐步重演直至结算", "view pile submit status pollEvents outcome", "逐步比较两场服务的视图、事件与最终结果。内容正确性由独立用例检查。") {
    Fixture f;
    f.hp(24);
    for (std::uint32_t id = 306; id < 314; ++id) f.first().deck.push_back({id,1});
    auto a = f.open();
    auto b = f.open();
    auto compareBoth = [&](int step) {
        const auto tag = "第 " + std::to_string(step) + " 步";
        unchanged(tag + " 视图与结果", visible(a), visible(b));
        unchanged(tag + " 事件", eventLog(a.pollEvents()), eventLog(b.pollEvents()));
    };
    compareBoth(0);
    for (int i = 1; i <= 3; ++i) {
        const auto& cards = actor(a).hand;
        const auto it = std::find_if(cards.begin(), cards.end(), [](const auto& c){return c.defId == 1;});
        EQ("本轮有测试攻击牌", true, it != cards.end());
        const auto req = play(it->uid,enemy(a).id);
        RESULT("原场出牌", R::None, a.submit(req));
        RESULT("重演出牌", R::None, b.submit(req));
        compareBoth(2*i-1);
        if (i < 3) {
            RESULT("原场结束行动", R::None, a.submit(end()));
            RESULT("重演结束行动", R::None, b.submit(end()));
            compareBoth(2*i);
        }
    }
    EQ("重演终局", S::Finished, b.status());
    EQ("原场和重演均已结束", true, a.finished() && b.finished());
    EQ("重演获胜", true, b.outcome().victory);
}
} // namespace test
