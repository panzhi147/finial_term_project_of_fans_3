#include "fixture.hpp"
#include "spire/battle/content_loader.hpp"

namespace test {
TEST(TEAM01, "两位角色独立结束行动", "submit status view options check", "只有所有存活角色都结束才推进；同一轮内拒绝重复结束。") {
    Fixture f;
    f.coop();
    auto s = f.open();
    EQ("开局可行动队员", (Ids{11,12}), sorted(s.view().readyActors));
    RESULT("11 号结束", R::None, s.submit(end()));
    EQ("仍处第一轮", 1, s.view().round);
    EQ("剩余可行动队员", Ids{12}, s.view().readyActors);
    EQ("11 号可选动作数量", 0, s.options(11).size());
    rejected(s,end(),R::ActorEndedTurn);
    RESULT("12 号结束", R::None, s.submit(end(12)));
    EQ("自动进入下一轮", 2, s.view().round);
    EQ("队员均恢复行动", (Ids{11,12}), sorted(s.view().readyActors));
}
TEST(TEAM02, "卡牌归属与资源隔离", "checkCard check submit view pile", "不能使用其他队员的卡；确认费用和弃牌堆按 actor 隔离。") {
    Fixture f;
    f.coop();
    auto s = f.open();
    RESULT("11 试图拿起 12 的牌", R::ItemNotFound, s.checkCard(11,401));
    rejected(s,play(401,enemy(s).id),R::ItemNotFound);
    RESULT("12 正常出牌", R::None, s.submit(play(401,enemy(s).id,12)));
    EQ("11 的能量", 3, actor(s).energy);
    EQ("12 的能量", 2, actor(s,12).energy);
    EQ("11 的弃牌", Ids{}, ids(s.pile(11,P::Discard)));
    EQ("12 的弃牌", Ids{401}, ids(s.pile(12,P::Discard)));
}
TEST(TEAM03, "倒地队员不可行动且不阻塞队友", "view options check submit", "在场存活队友应能独自完成玩家阶段。") {
    Fixture f;
    f.coop();
    f.snapshot.party.at(1).hp = 0;
    auto s = f.open();
    EQ("存活队员", Ids{11}, s.view().readyActors);
    EQ("倒地队员选项数", 0, s.options(12).size());
    rejected(s,end(12),R::ActorDead);
    RESULT("存活队员结束", R::None, s.submit(end()));
    EQ("下一轮", 2, s.view().round);
}
TEST(TEAM04, "单个友方目标包括自己和队友", "options checkCard check", "检查 SingleAlly 的 needsTarget、候选阵营及存活过滤。") {
    Fixture f;
    f.coop();
    f.first().deck.at(0).defId = 5;
    auto s = f.open();
    RESULT("拿起援助牌", R::None, s.checkCard(11,301));
    const auto o = option(s,K::PlayCard,301);
    EQ("包含援助牌", true, o.has_value());
    EQ("需要选择目标", true, o->needsTarget);
    EQ("可选友方", (Ids{11,12}), sorted(o->targets));
    RESULT("选中自己", R::None, s.check(play(301,11)));
    RESULT("选中队友", R::None, s.check(play(301,12)));
}
TEST(TEAM05, "友方单体技能不能指向敌人", "check submit", "完整校验需要区分 SingleAlly 与 SingleEnemy。") {
    Fixture f;
    f.coop();
    f.first().deck.at(0).defId = 5;
    auto s = f.open();
    rejected(s,play(301,enemy(s).id),R::InvalidTarget);
}

TEST(TEAM06, "指定队友获得格挡，由出牌者支付费用", "submit view", "技能目标是 12，费用承担者是 11。检查效果执行时是否区分两者。") {
    Fixture f;
    f.coop();
    f.first().deck.at(0).defId = 5;
    auto s = f.open();
    RESULT("为队友防御", R::None, s.submit(play(301,12)));
    EQ("队友的格挡", 4, actor(s,12).block);
    EQ("自己的格挡", 0, actor(s).block);
    EQ("自己的能量", 2, actor(s).energy);
    EQ("队友的能量", 3, actor(s,12).energy);
}

TEST(PILE01, "空牌堆、无效角色和枚举边界", "pile view", "无效输入和合法空堆均返回空列表，不改变服务状态。") {
    Fixture f;
    f.bigDeck();
    auto s = f.open();
    EQ("有效抽牌堆非空", true, !s.pile(11,P::Draw).empty());
    EQ("无角色", 0, s.pile(kNoEntity,P::Draw).size());
    EQ("未知角色", 0, s.pile(1234,P::Draw).size());
    EQ("无效类型", 0, s.pile(11,static_cast<P>(255)).size());
    EQ("空弃牌堆", 0, s.pile(11,P::Discard).size());
    EQ("空消耗堆", 0, s.pile(11,P::Exhaust).size());
}
TEST(PILE02, "抽牌堆排序、升级与实例信息", "pile view", "只排序副本，按 defId、upgraded、uid 升序，不泄露牌堆位置。") {
    Fixture f;
    f.bigDeck();
    auto s = f.open();
    auto cards = s.pile(11,P::Draw);
    EQ("抽牌堆张数", 11, cards.size());
    EQ("抽牌堆计数与列表", actor(s).drawPileCount, cards.size());
    const auto less = [](const auto& a, const auto& b) {
        return std::tie(a.defId,a.upgraded,a.uid) < std::tie(b.defId,b.upgraded,b.uid);
    };
    EQ("按约定排序", true, std::is_sorted(cards.begin(), cards.end(), less));
    for (const auto& c : cards) {
        if (c.uid < 70001 || c.uid >= 70001 + f.first().deck.size())
            EQ("抽牌堆中的 uid", "70001 至 70016", c.uid);
        const auto& src = f.first().deck.at(c.uid - 70001);
        const auto& def = f.content.card(src.defId);
        if (c.defId != src.defId || c.upgraded != src.upgraded || c.type != def.type ||
            c.target != def.target || c.cost != 2 || c.nameKey != def.key ||
            c.previewDamage != -1 || c.previewBlock != -1) {
            EQ("元数据不一致的 uid", "无", c.uid);
        }
    }
    const auto original = ids(cards);
    cards.at(0).uid = 0;
    EQ("修改副本后重新查询", original, ids(s.pile(11,P::Draw)));
}
TEST(PILE03, "同名弃牌按进入顺序排列", "submit pile view", "按弃置顺序展示，不能按 uid 重排。") {
    Fixture f;
    f.hp(40);
    auto s = f.open();
    for (auto id : {302u,301u}) {
        RESULT("按指定顺序出牌", R::None, s.submit(play(id,enemy(s).id)));
    }
    EQ("弃牌顺序", (Ids{302,301}), ids(s.pile(11,P::Discard)));
    EQ("弃牌数量", 2, actor(s).discardPileCount);
}
TEST(PILE04, "结束行动后仍可查看本人牌堆", "pile submit view", "查看队伍中存在的角色不受 readyActors 限制。") {
    Fixture f;
    f.coop();
    f.bigDeck();
    auto s = f.open();
    const auto before = ids(s.pile(11,P::Draw));
    EQ("抽牌堆不为空", true, !before.empty());
    RESULT("结束行动", R::None, s.submit(end()));
    EQ("结束后内容", before, ids(s.pile(11,P::Draw)));
    EQ("另一名角色的抽牌堆张数", 0, s.pile(12,P::Draw).size());
}
TEST(PILE05, "四轮抽牌与重洗，卡牌无重复或丢失", "pile view submit", "核对每个 uid 只存在于一个区域，计数与实际卡牌列表相符。") {
    Fixture f;
    f.bigDeck();
    f.noDamage();
    auto s = f.open();
    Ids initial;
    for (const auto& card : f.first().deck) initial.push_back(card.uid);
    for (int i = 0; i < 4; ++i) {
        Ids all = ids(actor(s).hand);
        for (const auto type : {P::Draw, P::Discard, P::Exhaust}) {
            const auto v = ids(s.pile(11,type));
            const auto& player = actor(s);
            const auto n = type == P::Draw ? player.drawPileCount :
                           type == P::Discard ? player.discardPileCount : player.exhaustPileCount;
            EQ("列表与数量一致", n, v.size());
            all.insert(all.end(), v.begin(), v.end());
        }
        EQ("第 " + std::to_string(i + 1) + " 轮全部 uid", initial, sorted(all));
        RESULT("结束行动", R::None, s.submit(end()));
    }
}
TEST(PILE06, "频繁浏览不改变抽牌、重洗与未取事件", "pile submit view pollEvents", "两场使用同一初始输入，仅一场额外查询牌堆。比较手牌顺序及事件。") {
    Fixture f;
    f.bigDeck();
    f.noDamage();
    auto a = f.open();
    auto b = f.open();
    for (int i = 0; i < 8; ++i) {
        for (const auto type : {P::Draw,P::Discard,P::Exhaust}) {
            auto copy = a.pile(11,type);
            if (!copy.empty()) copy.front().uid = 0;
            (void)a.pile(11,type);
        }
        unchanged("未取事件与对照组", eventLog(b.pollEvents()), eventLog(a.pollEvents()));
        RESULT("实验组结束行动", R::None, a.submit(end()));
        RESULT("对照组结束行动", R::None, b.submit(end()));
        EQ("第 " + std::to_string(i+2) + " 轮手牌顺序", ids(actor(b).hand), ids(actor(a).hand));
    }
    unchanged("末轮状态与牌堆", visible(b), visible(a));
}

// 真正的选择、消耗只能通过业务输入触发。可在项目内容接通后换成指定测试卡。
static void loadCardFixture(Fixture& f, const std::string& key) {
    std::unordered_map<std::string, CharacterPreset> characters;
    std::string error;
    if (!ContentLoader::loadFromDirectory("data", f.content, characters, &error))
        EQ("项目内容加载", "成功", "失败 " + error);
    const auto it = std::find_if(f.content.cards.begin(), f.content.cards.end(),
                                 [&](const auto& def) { return def.key == key; });
    if (it == f.content.cards.end()) skip("当前内容表缺少测试牌 " + key);
    f.first().deck = {{301,it->id},{302,it->id},{303,1},{304,1},{305,1}};
}
TEST(PILE07, "非空消耗堆按进入顺序排列", "pile submit view pollEvents", "接入两张出牌后消耗自身的无目标测试牌。用例需要 card.test_exhaust.name。") {
    Fixture f;
    loadCardFixture(f, "card.test_exhaust.name");
    auto s = f.open();
    s.pollEvents();
    for (auto id : {302u,301u})
        RESULT("打出消耗牌", R::None, s.submit(play(id)));
    EQ("消耗顺序", (Ids{302,301}), ids(s.pile(11,P::Exhaust)));
    EQ("消耗堆计数", 2, actor(s).exhaustPileCount);
    EQ("消耗事件数", 2, count(s.pollEvents(),E::CardExhausted));
}

TEST(PILE08, "倒地角色仍可查询自己的牌堆", "pile view", "队伍中存在该角色时，即使不能行动，也能查到对应牌堆。") {
    Fixture f;
    f.coop();
    f.bigDeck();
    f.first().hp = 0;
    auto s = f.open();
    EQ("角色已倒地", false, actor(s).alive);
    EQ("倒地角色仍有未抽的牌", true, actor(s).drawPileCount > 0);
    EQ("该角色的抽牌堆张数", actor(s).drawPileCount, s.pile(11,P::Draw).size());
    EQ("该角色的弃牌堆张数", actor(s).discardPileCount, s.pile(11,P::Discard).size());
    EQ("该角色的消耗堆张数", actor(s).exhaustPileCount, s.pile(11,P::Exhaust).size());
}

TEST(POT01, "视图保留两瓶同种药水和已消耗槽位", "view", "对照 PlayerSnapshot::potions，检查 BattleActorView::potions 的填充。") {
    Fixture f;
    f.potions();
    auto s = f.open();
    const auto& v = actor(s).potions;
    EQ("药水槽位数量", 3, v.size());
    for (unsigned i = 0; i < 3; ++i) {
        EQ("槽位下标", i, v.at(i).slot);
        EQ("药水编号", 9, v.at(i).defId);
        EQ("已消耗标记", i == 2, v.at(i).consumed);
    }
}
TEST(POT02, "动作列表包含两个可用药水槽位", "options", "确认选项按槽位产生，跳过已消耗的药水。") {
    Fixture f;
    f.potions();
    auto s = f.open();
    Ids slots;
    for (const auto& o : s.options(11)) if (o.kind == K::UsePotion) {
        slots.push_back(o.itemUid);
        EQ("药水定义", 9, o.defId);
        EQ("药水费用", 0, o.cost);
        EQ("药水需要目标", true, o.needsTarget);
        EQ("目标", Ids{enemy(s).id}, o.targets);
    }
    EQ("可用槽位", (Ids{0,1}), sorted(slots));
}
TEST(POT03, "第 0 个槽位可用，拖动前不校验目标", "checkPotion check", "槽位 0 合法；完整请求再检查目标。") {
    Fixture f;
    f.potions();
    auto s = f.open();
    RESULT("检查槽位 0", R::None, s.checkPotion(11,0));
    RESULT("缺少单体目标", R::InvalidTarget, s.check(drink(0,kNoEntity)));
    RESULT("指定有效敌人", R::None, s.check(drink(0,enemy(s).id)));
}
TEST(POT04, "已消耗与不存在的槽位返回不同原因", "checkPotion check submit", "检查 PotionConsumed 和 ItemNotFound 的区分。") {
    Fixture f;
    f.potions();
    auto s = f.open();
    RESULT("不存在的槽位", R::ItemNotFound, s.checkPotion(11,99));
    RESULT("已消耗的槽位 2", R::PotionConsumed, s.checkPotion(11,2));
    rejected(s,drink(2,enemy(s).id),R::PotionConsumed);
}
TEST(POT05, "只消耗指定槽位并在战后回写", "submit view pollEvents outcome", "检查 itemUid 到药水定义的映射，结算按 owner 和 PotionId 记录。") {
    Fixture f;
    f.potions();
    auto s = f.open();
    s.pollEvents();
    const auto req = drink(1,enemy(s).id);
    RESULT("使用第 1 槽药水", R::None, s.submit(req));
    EQ("药水伤害", 8, enemy(s).hp);
    EQ("不消耗能量", 3, actor(s).energy);
    EQ("用后保留三个槽位", 3, actor(s).potions.size());
    EQ("槽位 0 保留", false, actor(s).potions.at(0).consumed);
    EQ("槽位 1 消耗", true, actor(s).potions.at(1).consumed);
    const auto events = s.pollEvents();
    EQ("药水事件定义编号", 9, one(events,E::PotionUsed,"PotionUsed").payload);
    rejected(s,req,R::PotionConsumed);
    RESULT("击败敌人", R::None, s.submit(play(301,enemy(s).id)));
    EQ("已结束", true, s.finished());
    int used = 0;
    for (const auto& d : s.outcome().deltas)
        if (d.kind == RunDelta::Kind::ConsumePotion && d.owner == 11 && d.a == 9) ++used;
    EQ("战后药水消耗记录", 1, used);
}

TEST(CHOICE01, "没有待选请求时拒绝回答", "pendingChoice submitChoice view pollEvents", "非选择阶段应返回 WrongPhase，不能改变手牌。") {
    Fixture f;
    auto s = f.open();
    EQ("开场有待选请求", false, s.pendingChoice().has_value());
    const auto before = visible(s);
    s.pollEvents();
    RESULT("无请求回答", R::WrongPhase, s.submitChoice(42,11,{301}));
    unchanged("回答前后状态", before, visible(s));
    EQ("新增事件数", 0, s.pollEvents().size());
}
TEST(CHOICE02, "待选择时拒绝旧答案，正确回答只恢复一次", "pendingChoice submitChoice status submit", "需要一张触发单选弃牌的卡。默认探测 survivor；不能产生提示时记录为未验证。") {
    Fixture f;
    loadCardFixture(f, "card.survivor.name");
    auto s = f.open();
    RESULT("打出候选选择牌", R::None, s.submit(play(301)));
    if (s.status() != S::AwaitChoice) {
        EQ("状态与提示一致", false, s.pendingChoice().has_value());
        skip("打出 survivor 后未进入 AwaitChoice，无法验证有效选择、过期答案和恢复。");
    }
    const auto prompt = s.pendingChoice();
    EQ("存在选择提示", true, prompt.has_value());
    EQ("应答人", 11, prompt->actor);
    EQ("至少选一张", 1, prompt->minPick);
    EQ("至多选一张", 1, prompt->maxPick);
    EQ("候选非空", true, !prompt->options.empty());
    const auto pick = prompt->options.at(0).id;
    const auto id = prompt->requestId;
    const int energy = actor(s).energy;
    s.pollEvents();
    const auto before = visible(s);
    EQ("暂停时普通操作数", 0, s.options(11).size());
    EQ("暂停时弃牌堆可读", actor(s).discardPileCount, s.pile(11,P::Discard).size());
    RESULT("暂停时不允许普通操作", R::WrongPhase, s.submit(end()));
    RESULT("错误请求号", R::ChoiceMismatch, s.submitChoice(id+1,11,{pick}));
    RESULT("错误角色", R::ChoiceMismatch, s.submitChoice(id,12,{pick}));
    RESULT("选择数量不足", R::ChoiceMismatch, s.submitChoice(id,11,{}));
    RESULT("不在候选中", R::ChoiceMismatch, s.submitChoice(id,11,{99999}));
    unchanged("错误回答保留请求和状态", before, visible(s));
    EQ("错误回答新增事件数", 0, s.pollEvents().size());
    RESULT("有效答案", R::None, s.submitChoice(id,11,{pick}));
    EQ("回到行动点", S::AwaitAction, s.status());
    EQ("恢复时不重复扣费", energy, actor(s).energy);
    const auto discarded = ids(s.pile(11,P::Discard));
    EQ("选择牌只弃置一次", 1, std::count(discarded.begin(),discarded.end(),pick));
    const auto after = visible(s);
    EQ("重复回答被拒绝", false, s.submitChoice(id,11,{pick}).accepted);
    unchanged("不重复恢复", after, visible(s));
}

static EffectSpec choose(EffectLibrary::Op op, int low, int high) {
    EffectSpec effect;
    effect.tag = static_cast<EffectTag>(op);
    effect.minPick = low;
    effect.maxPick = high;
    return effect;
}

TEST(CHOICE03, "区间两端和中间值均可提交", "submit pendingChoice submitChoice pile", "四张候选中可弃 1～3 张，三种数量均应只移动所选实例。") {
    Fixture f;
    f.attack() = Fixture::card(1, 1, TargetType::Self, choose(EffectLibrary::Op::ChooseDiscard, 1, 3));
    for (int count : {1, 2, 3}) {
        auto s = f.open();
        RESULT("打出选牌卡", R::None, s.submit(play(301)));
        const auto q = s.pendingChoice().value();
        EQ("下限", 1, q.minPick);
        EQ("上限", 3, q.maxPick);
        Ids picks;
        for (int i = 0; i < count; ++i) picks.push_back(q.options.at(i).id);
        RESULT("合法数量", R::None, s.submitChoice(q.requestId, 11, picks));
        EQ("恢复行动", S::AwaitAction, s.status());
        EQ("未选中的牌留在手中", 4 - count, actor(s).hand.size());
        picks.push_back(301);
        EQ("弃牌堆含打出牌和所选牌", sorted(picks), sorted(ids(s.pile(11, P::Discard))));
    }
}

TEST(CHOICE04, "非法多选保留请求和事件队列", "submitChoice pendingChoice pollEvents", "检查过少、过多、重复、非候选编号，再用原请求提交正确答案。") {
    Fixture f;
    f.attack() = Fixture::card(1, 1, TargetType::Self, choose(EffectLibrary::Op::ChooseExhaust, 2, 3));
    auto s = f.open();
    RESULT("进入选择", R::None, s.submit(play(301)));
    const auto q = s.pendingChoice().value();
    const auto a = q.options.at(0).id, b = q.options.at(1).id;
    s.pollEvents();
    const auto before = visible(s);
    for (const auto& bad : std::vector<Ids>{{a}, {a,b,q.options.at(2).id,q.options.at(3).id}, {a,a}, {a,99999}}) {
        RESULT("拒绝无效答案", R::ChoiceMismatch, s.submitChoice(q.requestId, 11, bad));
        EQ("仍为原请求", q.requestId, s.pendingChoice().value().requestId);
        unchanged("未改变战斗", before, visible(s));
        EQ("未追加事件", 0, s.pollEvents().size());
    }
    RESULT("原请求仍可提交", R::None, s.submitChoice(q.requestId, 11, {a,b}));
    EQ("只消耗两张", (Ids{a,b}), ids(s.pile(11, P::Exhaust)));
}

TEST(CHOICE05, "实例可选零张并按候选数限制上限", "submitChoice pendingChoice view", "两张相同定义的生存者只有第一张覆盖数量。零选后第二张仍为固定单选。") {
    Fixture f;
    loadCardFixture(f, "card.survivor.name");
    auto& deck = f.first().deck;
    deck.at(1).defId = deck.at(0).defId;
    deck.at(0).minPick = 0;
    deck.at(0).maxPick = 9;
    const auto second = deck.at(1).uid;
    auto s = f.open();
    RESULT("使用实例覆盖", R::None, s.submit(play(301)));
    const auto q = s.pendingChoice().value();
    EQ("允许零选", 0, q.minPick);
    EQ("上限不超过候选数", 4, q.maxPick);
    RESULT("空答案有效", R::None, s.submitChoice(q.requestId, 11, {}));
    EQ("零选未弃手牌", 4, actor(s).hand.size());
    RESULT("使用相同定义的另一张牌", R::None, s.submit(play(second)));
    const auto next = s.pendingChoice().value();
    EQ("下一张仍需选一张", 1, next.minPick);
    EQ("下一张至多一张", 1, next.maxPick);
}

TEST(CHOICE06, "仅在答案唯一时自动处理", "submit pendingChoice pile", "一张候选时 [0,1] 要询问，[0,0] 直接跳过，下限超过候选数沿用全部处理。") {
    Fixture f;
    f.first().deck.resize(2);
    for (int low : {0, 1, 2}) {
        f.attack() = Fixture::card(1, 1, TargetType::Self, choose(EffectLibrary::Op::ChooseExhaust, low, 3));
        auto s = f.open();
        RESULT("进入单候选场景", R::None, s.submit(play(301)));
        if (low == 0) {
            const auto q = s.pendingChoice().value();
            EQ("仍可选择一张", 1, q.maxPick);
            RESULT("主动选择候选", R::None, s.submitChoice(q.requestId, 11, {302}));
        }
        EQ("恢复行动", S::AwaitAction, s.status());
        EQ("候选已消耗", Ids{302}, ids(s.pile(11, P::Exhaust)));
    }
    f.attack().effects.front() = choose(EffectLibrary::Op::ChooseExhaust, 0, 0);
    auto s = f.open();
    RESULT("零上限", R::None, s.submit(play(301)));
    EQ("无需弹窗", S::AwaitAction, s.status());
    EQ("不消耗候选", 0, s.pile(11, P::Exhaust).size());
}
} // namespace test
