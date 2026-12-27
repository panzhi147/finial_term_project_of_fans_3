#include "Console.h"
#include "core/model/GameEvents.h"
#include <spire/battle/network_id.hpp>
#include <algorithm>
#include <sstream>

namespace spire::cli {
namespace {
namespace b = spire::battle;
using Id = b::EntityId;
using Target = b::TargetType;
using Action = b::ActionKind;
using std::string;
using std::to_string;
using std::cout;
using std::runtime_error;

void require(bool ok, const string& message) {
    if (!ok) throw runtime_error(message);
}
string reason(b::IntentResult result) {
    using R = b::RejectReason;
    switch (result.reason) {
    case R::BattleFinished: return "战斗已结束";
    case R::ActorNotFound: return "找不到当前玩家";
    case R::ActorDead: return "玩家已倒地";
    case R::ActorEndedTurn: return "已经结束回合";
    case R::ItemNotFound: return "卡牌或药水不存在";
    case R::NotEnoughEnergy: return "能量不足";
    case R::ForbiddenByRule: return "当前规则禁止此操作";
    case R::InvalidTarget: return "目标无效或已倒地";
    case R::PotionConsumed: return "药水已消耗";
    case R::ChoiceMismatch: return "选择与当前请求不匹配";
    case R::WrongPhase: return "请先完成当前选择";
    default: return "操作被拒绝";
    }
}
void check(b::IntentResult result) { if (!result.accepted) throw runtime_error(reason(result)); }
const char* targetName(Target t) {
    switch (t) {
    case Target::Self: return "自身";
    case Target::SingleEnemy: return "单个敌人";
    case Target::SingleAlly: return "单个队员";
    case Target::RandomEnemy: return "随机敌人";
    case Target::AllEnemies: return "全体敌人";
    case Target::AllAllies: return "全体队员";
    default: return "无目标";
    }
}
string cardTitle(const RunState& run, const b::BattleCardView& c) {
    return run.catalog().card(c.defId).name + (c.upgraded ? "+" : "");
}
string cost(const b::BattleCardView& c) {
    string s = c.xCost ? "X" : c.cost < 0 ? "—" : to_string(c.cost);
    if (c.starCost) s += " 辉星" + to_string(c.starCost);
    return "费用" + s;
}
string effect(const RunState& run, const b::BattleCardView& c) {
    string s;
    if (c.previewDamage >= 0) s += " 预计伤害" + to_string(c.previewDamage);
    if (c.previewBlock >= 0) s += " 预计格挡" + to_string(c.previewBlock);
    if (auto* card = run.combat()->findCardInHand(run.localPlayerId(), CardInstanceId(c.uid)))
        s += " " + card->formatDescription(c.previewDamage, c.previewBlock);
    return s;
}
const b::BattleActorView& local(const RunState& run) {
    for (const auto& p : run.battleService()->view().party)
        if (p.id == run.localPlayerId().value()) return p;
    throw runtime_error("本地玩家不在战斗队伍中");
}
// Keep the two target domains separate even when native numeric IDs coincide.
using Targets = std::vector<std::pair<string, Id>>;
Targets targets(const b::BattleService& service, b::IntentRequest req, Target type) {
    Targets out;
    auto add = [&](const auto& units, const char* prefix) {
        for (size_t i = 0; i < units.size(); ++i) {
            req.target = units[i].id;
            if (service.check(req).accepted) out.emplace_back(prefix + to_string(i+1), req.target);
        }
    };
    if (type == Target::SingleEnemy) add(service.view().enemies, "e");
    else if (type == Target::SingleAlly) add(service.view().party, "a");
    else if (service.check(req).accepted) out.emplace_back("", b::kNoEntity);
    return out;
}
void availability(const b::BattleService& service, b::IntentRequest req, Target type,
                  b::IntentResult result, bool stars = false) {
    cout << " 目标" << targetName(type);
    if (!result.accepted) {
        cout << " 不可用（" << (stars && result.reason == b::RejectReason::ForbiddenByRule ? "辉星不足" : reason(result)) << "）";
        return;
    }
    auto legal = targets(service, req, type);
    if (legal.empty()) cout << " 不可用（无合法目标）";
    else cout << (req.kind == Action::PlayCard ? " 可打出" : " 可用");
    for (const auto& t : legal) if (!t.first.empty()) cout << ' ' << t.first;
}
void hand(const RunState& run) {
    const auto& p = local(run);
    auto& service = *run.battleService();
    cout << "手牌（" << p.hand.size() << "）\n";
    int i = 0;
    for (const auto& c : p.hand) {
        cout << ++i << ". " << cardTitle(run,c) << ' ' << cost(c) << ' ';
        switch (c.type) {
        case b::CardType::Attack: cout << "攻击"; break;
        case b::CardType::Skill: cout << "技能"; break;
        case b::CardType::Power: cout << "能力"; break;
        case b::CardType::Status: cout << "状态"; break;
        case b::CardType::Curse: cout << "诅咒"; break;
        }
        availability(service, {Action::PlayCard,p.id,c.uid},c.target,service.checkCard(p.id,c.uid),c.starCost>p.stars);
        cout << effect(run,c) << '\n';
    }
}
string itemName(const string& id, bool potion) {
    auto& db = ContentDatabase::instance();
    if (potion) { if (auto* def = db.findPotion(id)) return def->name; }
    else if (auto* def = db.findRelic(id)) return def->name;
    return id;
}
string unit(const RunState& run, const b::BattleView& v, Id id, bool ally) {
    if (!id) return "系统";
    if (ally) {
        for (size_t i=0; i<v.party.size(); ++i) if (v.party[i].id == id) {
            auto* p = run.findPlayerById(PlayerId(id));
            return "a" + to_string(i+1) + " " + (p ? p->name() : "队员") + (id == run.localPlayerId().value() ? "（你）" : "");
        }
    } else {
        for (size_t i=0; i<v.enemies.size(); ++i) if (v.enemies[i].id == id)
            return "e" + to_string(i+1) + " " + run.catalog().enemy(v.enemies[i].defId).name;
    }
    return ally ? "队员" : "敌人";
}
void board(std::ostream& out, const RunState& run, const b::BattleView& v, bool ended) {
    auto health = [&](const auto& u) {
        out << " HP " << u.hp << '/' << u.maxHp << " 格挡" << u.block << (u.alive ? " 存活" : " 倒地") << " 状态";
        if (u.statuses.empty()) out << "无";
        for (const auto& s : u.statuses) out << ' ' << powerNameCn(static_cast<PowerId>(s.id-1)) << "×" << s.stacks;
    };
    for (const auto& p : v.party) {
        out << unit(run,v,p.id,true);
        if (auto* who = run.findPlayerById(PlayerId(p.id))) out << ' ' << heroName(who->characterClass);
        health(p);
        if (!ended && p.alive) {
            out << (p.endedTurn ? " 已结束回合" : " 未结束回合");
            if (run.combat()->hasPendingCardChoice(PlayerId(p.id))) out << " 正在选择";
        }
        out << '\n';
    }
    for (const auto& e : v.enemies) {
        out << unit(run,v,e.id,false);
        health(e);
        if (!ended && e.alive) {
            out << " 意图 " << e.intentName << (e.intentHits ? " 攻击" : e.intentBlock ? " 防御" : " 技能")
                << " 预计伤害" << e.intentValue << "×" << e.intentHits << " 格挡" << e.intentBlock << " 目标";
            if (e.intentTargets.empty()) out << "无指定队员";
            for (Id id : e.intentTargets) out << ' ' << unit(run,v,id,true);
        }
        out << '\n';
    }
}
string choiceName(const RunState& run, const b::ChoiceOption& option) {
    auto* slot = run.combat()->slotFor(run.localPlayerId());
    if (slot) for (const auto& c : slot->pendingChoice.candidates)
        if (c.uid.value() == option.id) return c.displayName();
    return option.labelKey;
}
void showChoice(const RunState& run, const b::ChoicePrompt& q, const Args& selected) {
    cout << q.promptKey << "（最少" << q.minPick << "，最多" << q.maxPick << "）\n";
    int i=0;
    for (const auto& o : q.options) cout << ++i << ". " << choiceName(run,o) << '\n';
    cout << "已选";
    if (selected.empty()) cout << " 无";
    for (const auto& n : selected) cout << ' ' << n << '.' << choiceName(run,q.options[number(n,static_cast<int>(q.options.size()))-1]);
    cout << "\nchoice <编号...> | choice clear | choice confirm" << (q.minPick ? "" : " | choice skip") << '\n';
}
} // namespace

void Console::showBattle() {
    auto* service = run_.battleService();
    require(service && run_.combat(), "当前不在战斗中");
    const auto& p = local(run_);
    cout << "战斗 第" << service->view().round << "回合\n";
    board(cout,run_,service->view(),false);
    if (run_.isMultiplayer() && (p.endedTurn || !p.alive)) cout << "等待队友行动\n";
    cout << "能量" << p.energy << '/' << p.maxEnergy << " 辉星" << p.stars << " 锻造加成" << p.forgeBonus;
    if (p.ostyMaxHp) cout << " 奥斯提 HP " << p.ostyHp << '/' << p.ostyMaxHp;
    cout << " 金币" << run_.localPlayer().gold << "\n抽牌堆" << p.drawPileCount << " 弃牌堆" << p.discardPileCount << " 消耗堆" << p.exhaustPileCount << '\n';
    hand(run_);
    cout << "遗物";
    int i=0;
    for (auto id : p.relics) cout << ' ' << ++i << '.' << run_.catalog().relic(id).name;
    if (!i) cout << " 无";
    cout << "\n药水";
    const auto& inventory = run_.localPlayer().potions;
    bool any = false;
    for (size_t j=0; j<inventory.size(); ++j) {
        const auto& id = inventory[j].defId;
        if (id.empty()) continue;
        any = true;
        auto slot = static_cast<uint32_t>(j);
        const auto& def = run_.catalog().potion(run_.catalog().potionId(id));
        cout << "\n" << j+1 << ". " << def.name;
        availability(*service,{Action::UsePotion,p.id,slot},def.target,service->checkPotion(p.id,slot));
    }
    cout << (any ? "\n" : " 无\n");
    if (auto q = service->pendingChoice(); q && q->actor == p.id) showChoice(run_,*q,selected);
}

namespace {
void choose(Console& cli, const Args& args) {
    auto& run = cli.run();
    auto& service = *run.battleService();
    auto q = service.pendingChoice();
    require(q && q->actor == run.localPlayerId().value(), "当前没有需要你回答的选择");
    if (args.size() == 1) {
        journal::view("查看卡牌选择");
        showChoice(run,*q,cli.selected);
        return;
    }
    bool clear = args[1] == "clear", skip = args[1] == "skip", confirm = args[1] == "confirm";
    if (clear || skip || confirm) require(args.size()==2,"选择操作不接受额外参数");
    if (clear) {
        cli.selected.clear();
        journal::write("清空卡牌选择；");
        cout << "已清空选择\n";
        return;
    }
    require(!skip || q->minPick==0,"本次选择不可跳过");
    Args indices;
    if (confirm) indices=cli.selected;
    else if (!skip) indices.assign(args.begin()+1,args.end());
    require(static_cast<int>(indices.size())<=q->maxPick,"超过最多选择数");
    std::vector<Id> picks;
    string names;
    for (auto& token : indices) {
        const int n=number(token,static_cast<int>(q->options.size()));
        token=to_string(n);
        const auto& opt=q->options[n-1];
        require(std::find(picks.begin(),picks.end(),opt.id)==picks.end(),"不能重复选择同一张牌");
        picks.push_back(opt.id);
        if (!names.empty()) names += "、";
        names += choiceName(run,opt);
    }
    if (!confirm && !skip) {
        cli.selected=indices;
        journal::write("选择卡牌："+names+"；");
        cout << "已选择 " << names << "，输入 choice confirm 提交\n";
        return;
    }
    require(static_cast<int>(picks.size())>=q->minPick,"未达到最少选择数");
    check(service.submitChoice(q->requestId,q->actor,picks));
    cli.selected.clear();
    journal::write(skip ? "跳过卡牌选择；" : "确认卡牌选择："+names+"；");
    cout << (run.isMultiplayer() ? "已提交选择，等待房主确认" : skip ? "已跳过选择" : "已确认选择") << '\n';
}
void piles(const RunState& run, const Args& args) {
    using P=b::PileType;
    require(args.size()<=2,"用法 piles [draw|discard|exhaust]");
    bool found=false;
    auto show=[&](P type, const string& key, const string& title) {
        if (args.size()==2 && args[1]!=key) return;
        found=true;
        auto cards=run.battleService()->pile(run.localPlayerId().value(),type);
        journal::view("查看牌堆："+title);
        cout << title << "（" << cards.size() << "）\n";
        int i=0;
        for (const auto& c : cards) cout << ++i << ". " << cardTitle(run,c) << ' ' << cost(c) << '\n';
    };
    show(P::Draw,"draw","抽牌堆");
    show(P::Discard,"discard","弃牌堆");
    show(P::Exhaust,"exhaust","消耗堆");
    require(found,"牌堆应为 draw、discard 或 exhaust");
}
string summary(const Console& cli, const b::BattleView& v, const string& result) {
    const auto& run=cli.run();
    const auto& stats=cli.record;
    std::ostringstream out;
    out << "战斗摘要 " << result << " 第" << v.round << "回合 随机种子 " << run.rng().masterSeed() << '\n';
    board(out,run,v,!stats.active);
    out << "对敌伤害" << stats.dealt << " 我方受伤" << stats.taken << " 双方获得格挡" << stats.block
        << " 治疗" << stats.healing << " 状态变化" << stats.changes << "次 敌人行动" << stats.actions << "次\n本地出牌（" << stats.played.size() << "）";
    for (const auto& s : stats.played) out << ' ' << s;
    out << "\n本地奖励";
    if (run.phase()==RunPhase::PostCombatReward) {
        const auto& r=run.localRewards();
        out << " 金币" << r.gold;
        for (const auto& id : {r.relicId,r.extraRelicId}) if (!id.empty()) out << ' ' << itemName(id,false);
        if (!r.potionId.empty()) out << ' ' << itemName(r.potionId,true);
        for (const auto& c : r.cardChoices) out << ' ' << c.displayName();
    } else out << (stats.active ? " 未结算" : " 无");
    out << "\n本地牌组（" << run.localDeck().size() << "）";
    for (const auto& c : run.localDeck()) out << ' ' << c.displayName();
    out << "\n本地遗物";
    for (const auto& r : run.localPlayer().relics) out << ' ' << itemName(r.defId,false);
    out << "\n本地药水";
    for (const auto& p : run.localPlayer().potions) if (!p.defId.empty()) out << ' ' << itemName(p.defId,true);
    return out.str()+"\n";
}
} // namespace

void Console::battle(const Args& args) {
    const auto& cmd=args.at(0);
    auto* service=run_.battleService();
    const bool live=run_.phase()==RunPhase::InCombat && service && run_.combat();
    if (cmd=="summary" || cmd=="battlelog") {
        require(args.size()==1,"此命令不接受参数");
        require(live || !lastSummary.empty(),"没有可查看的战斗记录");
        if (cmd=="summary") {
            journal::view("查看战斗摘要");
            cout << (live ? summary(*this,service->view(),"进行中") : lastSummary);
        } else {
            journal::view("查看战斗记录");
            for (const auto& line : battleHistory) cout << line << '\n';
        }
        return;
    }
    require(live,"当前不在战斗中");
    const auto& p=local(run_);
    if (cmd=="hand") {
        require(args.size()==1,"用法 hand");
        journal::view("查看手牌");
        return hand(run_);
    }
    if (cmd=="piles") return piles(run_,args);
    if (cmd=="choice") return choose(*this,args);
    if (cmd=="end") {
        require(args.size()==1,"用法 end");
        require(!run_.combat()->isPlayerTurnForcedEnded(run_.localPlayerId()),"时间扭曲强制结束，无法取消");
        const auto actor=p.id;
        string action=p.endedTurn ? "取消结束回合" : "结束回合";
        check(service->submit({Action::EndTurn,p.id}));
        journal::write("【"+action+"】玩家"+to_string(actor));
        cout << (run_.isMultiplayer() ? "已提交，等待房主确认 " : "已执行 ") << action << '\n';
        return;
    }
    bool potion=cmd=="potion" || cmd=="discard-potion", preview=cmd=="preview";
    require(potion || preview || cmd=="play","当前战斗命令无效");
    require(args.size()==2 || (args.size()==3 && cmd!="discard-potion"),"请输入编号，并按需指定一个目标");
    b::IntentRequest req{potion ? Action::UsePotion : Action::PlayCard,p.id};
    Target type;
    string name;
    if (potion) {
        const auto& items=run_.localPlayer().potions;
        int slot=number(args[1],static_cast<int>(items.size()))-1;
        const auto& id=items[slot].defId;
        require(!id.empty(),"药水已消耗");
        const auto& def=run_.catalog().potion(run_.catalog().potionId(id));
        name=def.name;
        if (cmd=="discard-potion") {
            GameCommand discard;
            discard.type=CoopCommandType::DiscardPotion;
            discard.actorId=run_.localPlayerId();
            discard.slotIndex=slot;
            submit(discard);
            if (!run_.isMultiplayer()) service->run();
            journal::write("丢弃药水："+name+"；");
            return;
        }
        req.itemUid=slot;
        type=def.target;
        check(service->checkPotion(p.id,slot));
    } else {
        const auto& c=p.hand[number(args[1],static_cast<int>(p.hand.size()))-1];
        req.itemUid=c.uid;
        name=cardTitle(run_,c);
        type=c.target;
        auto valid=service->checkCard(p.id,c.uid);
        require(valid.reason!=b::RejectReason::ForbiddenByRule || c.starCost<=p.stars,"辉星不足");
        check(valid);
    }
    auto legal=targets(*service,req,type);
    if (args.size()==3) {
        legal.erase(std::remove_if(legal.begin(),legal.end(),[&](const auto& t){return t.first!=args[2];}),legal.end());
    }
    require(!legal.empty(),"目标无效，请检查目标代码及存活状态");
    for (const auto& target : legal) {
        require(preview || args.size()==3 || target.first.empty(),"请指定目标代码");
        req.target=target.second;
        string label=name;
        if (req.target) label+=" → "+unit(run_,service->view(),req.target,type==Target::SingleAlly);
        if (preview) {
            auto c=service->previewCard(p.id,req.itemUid,req.target);
            require(c.has_value(),"当前无法预览此牌");
            journal::view("预览卡牌："+label);
            cout << label << effect(run_,*c) << '\n';
            continue;
        }
        check(service->submit(req));
        journal::write(string(potion ? "【选中药水】" : "【选中卡牌】")+name);
        if (potion && req.target) journal::write("【药水目标】"+label);
        cout << (run_.isMultiplayer() ? "已提交，等待房主确认 " : potion ? "已使用 " : "已打出 ") << label << '\n';
        return;
    }
}

namespace {
using E = b::BattleEventType;
using N = NetVisualEventKind;

void emitLine(Console& cli, const string& publicLine, const string& privateDetail = {}, bool mine = false, bool logged = false) {
    // History can be queried long after the engine has been released. Filter before caching.
    const string line=mine ? publicLine+privateDetail : publicLine;
    if (!logged && !cli.run().isMultiplayer()) journal::write("【战斗事件】"+publicLine+privateDetail);
    cli.battleHistory.push_back(line);
    cout << line << '\n';

}
void eventLine(Console& cli, const b::BattleView& v, const b::BattleEvent& e) {
    const auto& run=cli.run();
    auto& stats=cli.record;
    auto who=[&](Id id,bool player){return unit(run,v,id,player);};
    const auto me=run.localPlayerId().value();
    const auto target=who(e.target,e.toPlayer);
    const auto amount=to_string(e.amount);
    auto card=[&]() -> string {return e.payload ? run.catalog().card(e.payload).name : "卡牌";};
    switch (e.type) {
    case E::BattleStarted: break;
    case E::CardPlayed: {
        auto known=cli.cardNames.find(e.cardUid);
        string play=known==cli.cardNames.end()?card():known->second;
        if (e.target && !e.toPlayer) play+=" → "+target;
        if (e.source==me) stats.played.push_back(play);
        // In co-op the send only queues a request. Log execution on the authoritative event.
        if (auto* actor=run.findPlayerById(PlayerId(e.source)))
            journal::write("【打出卡牌】"+actor->name()+" "+play);
        emitLine(cli,who(e.source,true)+" 打出 "+play,{},false,true);
        break;
    }
    case E::CardDrawn:
    case E::CardDiscarded:
    case E::CardExhausted: {
        const Id owner=e.source ? e.source : e.target;
        const char* verb=e.type==E::CardDrawn ? " 抽牌" : e.type==E::CardDiscarded ? " 弃牌" : " 消耗卡牌";
        emitLine(cli,who(owner,true)+verb," "+card(),owner==me);
        break;
    }
    case E::DeckShuffled: emitLine(cli,target+" 洗牌"," "+amount+"张",e.target==me); break;
    case E::PotionUsed:
        if (auto* actor=run.findPlayerById(PlayerId(e.source)); actor && e.payload)
            journal::write("【使用药水】"+actor->name()+" "+run.catalog().potion(e.payload).name);
        emitLine(cli,who(e.source,true)+" 使用药水",e.payload ? " "+run.catalog().potion(e.payload).name : "",e.source==me,true);
        break;
    case E::Damage:
        (e.toPlayer ? stats.taken : stats.dealt)+=e.amount;
        emitLine(cli,who(e.source,!e.toPlayer)+" → "+target+" 伤害"+amount+" 格挡抵消"+to_string(e.blocked));
        break;
    case E::Heal: stats.healing+=e.amount; emitLine(cli,target+" 治疗"+amount); break;
    case E::BlockGain: stats.block+=e.amount; emitLine(cli,target+" 获得格挡"+amount); break;
    case E::BlockCleared: emitLine(cli,target+" 格挡清零"); break;
    case E::StatusApplied: {
        ++stats.changes;
        const auto power=static_cast<PowerId>(int(e.payload)-(run.isMultiplayer()?0:1));
        emitLine(cli,target+" "+powerNameCn(power)+(e.amount>0?" +":" ")+amount);
        break;
    }
    case E::Death: emitLine(cli,target+(e.toPlayer ? " 倒地" : " 死亡")); break;
    case E::EnemyActed: ++stats.actions; emitLine(cli,who(e.source,false)+" 行动"); break;
    case E::RoundStarted: emitLine(cli,"第"+amount+"回合开始"); break;
    case E::PlayerTurnEnded: emitLine(cli,"玩家回合结束"); break;
    case E::BattleEnded: emitLine(cli,e.amount ? "战斗结束，胜利" : "战斗结束，失败"); break;
    }
}
void extraLine(Console& cli, const b::BattleView& v, const NetVisualEvent& n) {
    const auto& run=cli.run();
    const auto player=unit(run,v,n.playerId.value(),true);
    switch (n.kind) {
    case N::MonsterSpawned: {
        auto id=n.targetMonster.value();
        if (run.isMultiplayer()) id=b::toggleNetworkMonsterId(id);
        emitLine(cli,"召唤 "+unit(run,v,id,false));
        break;
    }
    case N::RelicTriggered: emitLine(cli,player+" 触发遗物"," "+itemName(n.strA,false),n.playerId==run.localPlayerId()); break;
    case N::PlayerRevived: emitLine(cli,player+" 复活 HP "+to_string(n.intA)); break;
    case N::PlayerTurnReady: emitLine(cli,player+(n.boolA ? " 已结束回合" : " 取消结束回合")); break;
    case N::CardChoiceRequested: emitLine(cli,player+" 正在选择"); break;
    case N::CardChoiceResolved: emitLine(cli,player+" 已选择"); break;
    default: break;
    }
}
// A terminal co-op snapshot has already released CombatEngine. The service retains
// its preceding view, and the last visual batch carries changes to enemy state.
void finalNetworkView(const RunState& run, b::BattleView& v, const std::vector<NetVisualEvent>& batch) {
    for (auto& p : v.party) if (auto* player=run.findPlayerById(PlayerId(p.id))) {
        p.hp=player->hp(); p.maxHp=player->maxHp(); p.alive=player->isAlive(); p.block=player->block();
        p.statuses.clear();
        for (const auto& entry : player->powers().entries()) if (entry.second.amount)
            p.statuses.push_back({static_cast<b::StatusId>(int(entry.first)+1),entry.second.amount,{}});
    }
    for (const auto& n : batch) {
        if (n.kind==N::TurnChanged && n.boolA && n.intA>0) v.round=n.intA;
        for (auto& e : v.enemies) if (e.id==b::toggleNetworkMonsterId(n.targetMonster.value())) {
            switch (n.kind) {
            case N::MonsterDied: e.hp=0; e.alive=false; break;
            case N::DamageDealt:
                e.hp=(std::max)(0,e.hp-n.intA); e.block=(std::max)(0,e.block-n.intB); e.alive=e.hp>0; break;
            case N::Healed: e.hp=(std::min)(e.maxHp,e.hp+n.intA); e.alive=e.hp>0; break;
            case N::BlockGained: e.block=n.intB; break;
            case N::BlockCleared: e.block=0; break;
            case N::PowerChanged: {
                auto id=static_cast<b::StatusId>(n.intA+1);
                auto& list=e.statuses;
                list.erase(std::remove_if(list.begin(),list.end(),[&](const auto& s){return s.id==id;}),list.end());
                if (n.intB) list.push_back({id,n.intB,{}});
                break;
            }
            default: break;
            }
        }
    }
}
} // namespace

void Console::updateBattle() {
    // Capture the single-player notifications which have no BattleEvent equivalent.
    if (battleSubscriptions.empty()) {
        battleSubscriptions.push_back(run_.bus().subscribe<RelicTriggeredEvent>([this](const auto& e){
            if (run_.isMultiplayer()) return;
            auto& n=extraBattleEvents.emplace_back();
            n.kind=N::RelicTriggered; n.playerId=e.playerId; n.strA=e.relicId;
        }));
        battleSubscriptions.push_back(run_.bus().subscribe<MonsterSpawnedEvent>([this](const auto& e){
            if (run_.isMultiplayer()) return;
            auto& n=extraBattleEvents.emplace_back();
            n.kind=N::MonsterSpawned; n.targetMonster=e.monsterUid;
        }));
    }
    auto* service=run_.battleService();
    bool live=run_.phase()==RunPhase::InCombat;
    bool settled=run_.phase()==RunPhase::PostCombatReward || run_.phase()==RunPhase::Victory || run_.phase()==RunPhase::Defeat;
    if (!service || (!live && !(settled && record.active && service->finished()))) {
        record.active=false;
        selected.clear();
        extraBattleEvents.clear();
        if (!settled) { battleHistory.clear(); lastSummary.clear(); }
        return;
    }
    if (!record.active || battleHistory.empty()) {
        cardNames.clear();
        record={};
        record.active=true;
        selected.clear(); battleHistory.clear(); lastSummary.clear();
        emitLine(*this,"战斗开始");
    }
    auto q=service->pendingChoice();
    if (!q || q->requestId!=record.request) selected.clear();
    record.request=q ? q->requestId : 0;
    const auto& view=service->view();
    for (const auto& player:view.party)
        for (const auto& c:player.hand) cardNames[c.uid]=cardTitle(run_,c);
    auto batch=drainCoopVisualEvents();
    if (run_.isMultiplayer()) {
        for (const auto& n : batch) {
            extraLine(*this,view,n);
            // The service maps revival to healing. Preserve the distinct public event.
            if (n.kind==N::PlayerRevived) continue;
            run_.appendNetworkEvents({n});
            for (const auto& e : service->pollEvents()) eventLine(*this,view,e);
        }
    }
    for (const auto& e : service->pollEvents()) eventLine(*this,view,e);
    for (const auto& n : extraBattleEvents) extraLine(*this,view,n);
    extraBattleEvents.clear();
    if (!service->finished()) return;
    const bool won=service->outcome().victory;
    b::BattleView finalView=view;
    record.active=false;
    selected.clear();
    if (run_.isMultiplayer()) finalNetworkView(run_,finalView,batch);
    else run_.finishCombat(won);
    lastSummary=summary(*this,finalView,won ? "胜利" : "失败");
    cout << lastSummary;
    journal::write("【战斗摘要】"+lastSummary);
    if (run_.isMultiplayer()) {
        // Keep private inventories out of the text cached for console replay.
        const RunState& state=run_;
        for (const auto* member : state.partyPlayers()) {
            std::ostringstream details;
            details << "【队员结算】" << member->name() << " 金币" << member->gold << " 牌组";
            for (const auto& c : state.deckForPlayer(member->uid)) details << ' ' << c.displayName();
            details << " 遗物";
            for (const auto& r : member->relics) details << ' ' << itemName(r.defId,false);
            details << " 药水";
            for (const auto& p : member->potions) if (!p.defId.empty()) details << ' ' << itemName(p.defId,true);
            if (state.phase()==RunPhase::PostCombatReward) {
                const auto& reward=state.pendingRewardsForPlayer(member->uid);
                details << " 奖励 金币" << reward.gold;
                for (const auto& id : {reward.relicId,reward.extraRelicId}) if (!id.empty()) details << ' ' << itemName(id,false);
                if (!reward.potionId.empty()) details << ' ' << itemName(reward.potionId,true);
                for (const auto& c : reward.cardChoices) details << ' ' << c.displayName();
            }
            journal::write(details.str());
        }
    }
}
} // namespace spire::cli
