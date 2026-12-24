#include "fixture.hpp"
#include "spire/battle/content_loader.hpp"

namespace test {
TEST(OPEN01, "构造后直接进入第一轮", "status view finished options", "检查首轮推进、快照复制和行动角色列表。") {
    Fixture f;
    auto s = f.open();
    f.first().hp = 1;
    EQ("服务状态", S::AwaitAction, s.status());
    EQ("是否结束", false, s.finished());
    EQ("轮次", 1, s.view().round);
    EQ("角色数", 1, s.view().party.size());
    EQ("快照副本中的生命", 20, actor(s).hp);
    EQ("能量", 3, actor(s).energy);
    EQ("开局手牌实例", (Ids{301,302,303,304,305}), sorted(ids(actor(s).hand)));
    EQ("可行动角色", Ids{11}, s.view().readyActors);
    EQ("可结束行动", true, option(s, K::EndTurn, 0).has_value());
    EQ("敌方意图目标", 11, enemy(s).intentTarget);
    EQ("敌方意图数值", 8, enemy(s).intentValue);
}

TEST(OPEN02, "等待输入时显式推进应保持稳定", "run status view pollEvents", "检查 run() 是否跳过等待点或重复发出开场事件。") {
    Fixture f;
    auto s = f.open();
    s.pollEvents();
    const auto before = visible(s);
    EQ("等待点", S::AwaitAction, s.run());
    unchanged("无输入时的视图", before, visible(s));
    EQ("无输入新增事件数", 0, s.pollEvents().size());
}

TEST(OPEN03, "角色持有的遗物在视图中可见", "view", "检查 refreshView() 是否把角色的遗物定义 ID 写入 BattleActorView::relics。") {
    Fixture f;
    f.first().relics = {{7, 0}};
    auto s = f.open();
    EQ("遗物数量", 1, actor(s).relics.size());
    EQ("遗物定义编号", 7, actor(s).relics.at(0));
}

TEST(OPEN04, "实际数据表能创建一场可行动的战斗", "view status options", "检查 data 目录、ironclad 预设与遭遇 1。这是项目内容的冒烟测试。") {
    Fixture f;
    std::unordered_map<std::string, CharacterPreset> characters;
    std::string error;
    if (!ContentLoader::loadFromDirectory("data", f.content, characters, &error))
        EQ("内容加载", "成功", "失败 " + error);
    EQ("ironclad 预设", 1, characters.count("ironclad"));
    f.snapshot = ContentLoader::buildSnapshotFromPreset(characters.at("ironclad"), 11);
    auto s = f.open();
    EQ("首个稳定点", S::AwaitAction, s.status());
    EQ("队伍人数", 1, s.view().party.size());
    EQ("初始手牌数量", 5, actor(s).hand.size());
    EQ("存在可用动作", true, !s.options(11).empty());
}

TEST(ACT01, "拖动、完整校验与选项查询均不扣费", "checkCard check options view pollEvents", "检查只读方法和合法动作生成，不能清空已有事件。") {
    Fixture f;
    auto s = f.open();
    auto control = f.open();
    const auto before = visible(s);
    RESULT("拿起 301", R::None, s.checkCard(11,301));
    RESULT("指向敌人", R::None, s.check(play(301,enemy(s).id)));
    const auto opt = option(s,K::PlayCard,301);
    EQ("包含可用的 301", true, opt.has_value());
    EQ("费用", 1, opt->cost);
    EQ("卡牌定义", 1, opt->defId);
    EQ("需要目标", true, opt->needsTarget);
    EQ("候选目标", Ids{enemy(s).id}, opt->targets);
    unchanged("查询前后的可见状态", before, visible(s));
    unchanged("未取事件与对照组", eventLog(control.pollEvents()), eventLog(s.pollEvents()));
}

TEST(ACT02, "选择同名牌中的第二张，只结算一次", "submit view pile check", "检查是否按实例 uid 移牌；重复提交已离手的牌必须拒绝。") {
    Fixture f;
    auto s = f.open();
    const auto req = play(302,enemy(s).id);
    RESULT("首次提交", R::None, s.submit(req));
    EQ("敌人生命 12 − 8", 4, enemy(s).hp);
    EQ("支付 1 点能量", 2, actor(s).energy);
    EQ("剩余手牌", (Ids{301,303,304,305}), sorted(ids(actor(s).hand)));
    EQ("弃牌实例", Ids{302}, ids(s.pile(11,P::Discard)));
    rejected(s, req, R::ItemNotFound);
}

TEST(ACT03, "A03 · 8 点攻击穿过 3 点格挡", "submit view pile", "通过正常回合让敌人获得格挡，检查格挡和生命是否各结算一次。") {
    Fixture f;
    f.noDamage();
    auto s = f.open();
    RESULT("结束第一轮，敌人获得 3 点格挡", R::None, s.submit(end()));
    RESULT("使用费用为 2 的技能", R::None, s.submit(play(304)));
    EQ("攻击前能量", 1, actor(s).energy);
    EQ("攻击前格挡", 3, enemy(s).block);
    EQ("攻击前生命", 12, enemy(s).hp);
    const auto discarded = actor(s).discardPileCount;
    RESULT("打出 301", R::None, s.submit(play(301,enemy(s).id)));
    EQ("攻击后生命 12 − (8 − 3)", 7, enemy(s).hp);
    EQ("攻击后格挡", 0, enemy(s).block);
    EQ("攻击后能量", 0, actor(s).energy);
    EQ("剩余手牌实例", (Ids{302,303,305}), sorted(ids(actor(s).hand)));
    EQ("弃牌数量", discarded + 1, actor(s).discardPileCount);
    EQ("弃牌堆完整顺序", (Ids{304,301}), ids(s.pile(11,P::Discard)));
}

TEST(ACT04, "无目标技能、抵挡伤害与新回合", "options check submit view", "检查 Self 类型的目标规则、敌方伤害和新一轮资源。") {
    Fixture f;
    auto s = f.open();
    const auto opt = option(s,K::PlayCard,303);
    EQ("可用技能", true, opt.has_value());
    EQ("无须指定目标", false, opt->needsTarget);
    EQ("候选目标数", 0, opt->targets.size());
    EQ("防御牌格挡预览", 5, hand(s,303).previewBlock);
    EQ("防御牌没有伤害预览", -1, hand(s,303).previewDamage);
    RESULT("自我防御", R::None, s.check(play(303)));
    RESULT("打出防御", R::None, s.submit(play(303)));
    EQ("获得格挡", 5, actor(s).block);
    RESULT("结束行动", R::None, s.submit(end()));
    EQ("新回合生命 20 − (8 − 5)", 17, actor(s).hp);
    EQ("轮次", 2, s.view().round);
    EQ("新回合能量", 3, actor(s).energy);
    EQ("新回合格挡", 0, actor(s).block);
}

TEST(ACT05, "全体攻击影响每个存活敌人", "check submit view", "检查 AllEnemies 在未显式指定目标时是否逐个结算。") {
    Fixture f;
    f.pairEnemies();
    f.first().deck.at(0).defId = 6;
    auto s = f.open();
    RESULT("全体攻击校验", R::None, s.check(play(301)));
    RESULT("全体攻击", R::None, s.submit(play(301)));
    EQ("第一名敌人生命", 10, enemy(s).hp);
    EQ("第二名敌人生命", 10, enemy(s,1).hp);
}

TEST(ACT06, "所有可选请求都能通过完整校验", "options check checkCard", "按 kind、actor 和 itemUid 匹配，确认费用不足的牌没有被列出。") {
    Fixture f;
    f.pairEnemies();
    auto s = f.open();
    Ids listed;
    for (const auto& o : s.options(11)) {
        EQ("发起者", 11, o.actor);
        if (o.kind == K::PlayCard) {
            listed.push_back(o.itemUid);
            RESULT("拿起已列出的手牌", R::None, s.checkCard(o.actor,o.itemUid));
        }
        if (o.needsTarget) {
            EQ("两个敌人均可选", sorted({enemy(s).id,enemy(s,1).id}), sorted(o.targets));
            for (auto t : o.targets)
                RESULT("逐目标复核", R::None, s.check({o.kind,o.actor,o.itemUid,t}));
        } else {
            RESULT("无目标复核", R::None, s.check({o.kind,o.actor,o.itemUid,kNoEntity}));
        }
    }
    EQ("可用手牌", (Ids{301,302,303,304}), sorted(listed));
}

TEST(ACT07, "抽牌技能重洗并抽回此前打出的牌", "submit view pile", "抽牌堆已空，弃牌堆里只有 303。当前结算中的 301 不应被自己抽回。") {
    Fixture f;
    f.first().deck.at(0).defId = 7;
    auto s = f.open();
    RESULT("先打出防御", R::None, s.submit(play(303)));
    EQ("重洗前弃牌", Ids{303}, ids(s.pile(11,P::Discard)));
    RESULT("打出无目标抽牌技能", R::None, s.submit(play(301)));
    EQ("抽回 303", (Ids{302,303,304,305}), sorted(ids(actor(s).hand)));
    EQ("抽牌堆剩余", 0, actor(s).drawPileCount);
    EQ("重洗后弃牌", Ids{301}, ids(s.pile(11,P::Discard)));
}

TEST(REJ01, "不存在的敌人不能成为目标", "check submit view pollEvents", "校验和提交均应返回 InvalidTarget，不应产生副作用。") {
    Fixture f;
    auto s = f.open();
    rejected(s, play(301,enemy(s).id == 99 ? 98 : 99), R::InvalidTarget);
}
TEST(REJ02, "敌方单体攻击不能省略目标", "checkCard check submit", "拖拽前校验可以通过，提交时必须选择敌人。") {
    Fixture f;
    auto s = f.open();
    RESULT("拖拽前检查", R::None, s.checkCard(11,301));
    rejected(s, play(301), R::InvalidTarget);
}
TEST(REJ03, "目标已经倒地时拒绝旧请求", "options check submit", "确认目标列表在击杀后更新，不能重复攻击已死亡单位。") {
    Fixture f;
    f.pairEnemies();
    f.hp(8);
    auto s = f.open();
    const auto killed = enemy(s).id;
    RESULT("击杀第一名敌人", R::None, s.submit(play(301,killed)));
    EQ("仍有存活敌人", S::AwaitAction, s.status());
    const auto opt = option(s,K::PlayCard,302);
    EQ("第二张牌可用", true, opt.has_value());
    Ids alive;
    for (const auto& e : s.view().enemies) if (e.alive) alive.push_back(e.id);
    EQ("存活敌人数", 1, alive.size());
    EQ("只剩一个合法目标", alive, opt->targets);
    rejected(s,play(302,killed),R::InvalidTarget);
}
TEST(REJ04, "能量不足时禁止出牌", "checkCard options check submit", "费用 4，能量 3，检查能量判断与选项过滤。") {
    Fixture f;
    auto s = f.open();
    RESULT("拖动 305", R::NotEnoughEnergy, s.checkCard(11,305));
    EQ("列入可用动作", false, option(s,K::PlayCard,305).has_value());
    rejected(s,play(305,enemy(s).id),R::NotEnoughEnergy);
}
TEST(REJ05, "不存在的角色没有可用动作", "options check submit", "先检查 actor 是否属于参战队伍。") {
    Fixture f;
    auto s = f.open();
    EQ("未知角色选项数", 0, s.options(999).size());
    rejected(s,end(999),R::ActorNotFound);
}
TEST(REJ06, "禁止将定义编号当作手牌实例编号", "checkCard check submit", "defId=1 对应多张牌，提交必须提供实际手牌 uid。") {
    Fixture f;
    auto s = f.open();
    RESULT("拿起定义编号 1", R::ItemNotFound, s.checkCard(11,1));
    rejected(s,play(1,enemy(s).id),R::ItemNotFound);
}

TEST(REJ07, "拒绝非法请求不会抹掉待播放事件", "check submit pollEvents", "保留开场事件，用同种子的空操作战斗作对照。") {
    Fixture f;
    auto control = f.open();
    auto s = f.open();
    const auto expected = control.pollEvents();
    EQ("对照组中有开场事件", 1, count(expected,E::BattleStarted));
    RESULT("校验", R::InvalidTarget, s.check(play(301)));
    RESULT("提交", R::InvalidTarget, s.submit(play(301)));
    unchanged("拒绝后保留事件队列", eventLog(expected), eventLog(s.pollEvents()));
}

TEST(COST01, "升级费用为负时沿用基础费用", "view options submit", "检查 upgradedCost < 0 的回退逻辑，负费用不能使角色获得能量。") {
    Fixture f;
    f.first().deck.at(0).upgraded = true;
    f.attack().upgradedCost = -1;
    auto s = f.open();
    EQ("升级后显示费用", 1, hand(s,301).cost);
    const auto opt = option(s,K::PlayCard,301);
    EQ("可用选项", true, opt.has_value());
    EQ("升级后选项费用", 1, opt->cost);
    RESULT("提交升级牌", R::None, s.submit(play(301,enemy(s).id)));
    EQ("剩余能量", 2, actor(s).energy);
}
TEST(COST02, "临时费用修正同时影响手牌与操作选项", "view options", "检查 CardInstance::costDelta 是否参与视图和选项费用计算。") {
    Fixture f;
    f.first().deck.at(0).costDelta = 1;
    auto s = f.open();
    EQ("基础 1 + 临时 1", 2, hand(s,301).cost);
    const auto opt = option(s,K::PlayCard,301);
    EQ("可用选项", true, opt.has_value());
    EQ("动作费用", 2, opt->cost);
}
TEST(COST03, "实际扣费包含实例的费用修正", "submit view", "检查执行路径是否只读取 CardDef::cost，忽略了实例修正。") {
    Fixture f;
    f.first().deck.at(0).costDelta = 1;
    auto s = f.open();
    RESULT("打出临时增费牌", R::None, s.submit(play(301,enemy(s).id)));
    EQ("剩余能量 3 − 2", 1, actor(s).energy);
}
TEST(COST04, "临时增费后不可再选中超费牌", "checkCard options check submit", "统一费用计算，确保查询与提交都拒绝超费实例。") {
    Fixture f;
    f.first().deck.at(0).costDelta = 3;
    auto s = f.open();
    RESULT("4 费牌拖动检查", R::NotEnoughEnergy, s.checkCard(11,301));
    EQ("可用动作中出现超费牌", false, option(s,K::PlayCard,301).has_value());
    rejected(s,play(301,enemy(s).id),R::NotEnoughEnergy);
}
TEST(COST05, "升级牌使用独立的升级效果列表", "submit view", "检查 CardDef::upgradedEffects 非空时是否覆盖基础效果。") {
    Fixture f;
    f.first().deck.at(0).upgraded = true;
    f.attack().upgradedEffects = {{1,10,10}};
    auto s = f.open();
    RESULT("打出升级牌", R::None, s.submit(play(301,enemy(s).id)));
    EQ("敌人生命 12 − 10", 2, enemy(s).hp);
}
} // namespace test
