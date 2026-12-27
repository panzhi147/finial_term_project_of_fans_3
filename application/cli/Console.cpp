#include "Console.h"
#include "core/model/ContentDatabase.h"
#include "core/model/Potion.h"
#include "core/model/SaveManager.h"
#include <charconv>
#include <chrono>
#include <random>
#include <thread>
#include <map>

namespace spire::cli {
using std::cout;
using P = RunPhase;
namespace {
void require(bool ok, const char* message = "参数数量错误") {
    if (!ok) throw std::runtime_error(message);
}
bool result(P p) { return p == P::Victory || p == P::Defeat; }
const char* stage(P p) {
    static const char* names[] = {"标题 TITLE","涅奥祝福 NEOW","地图 MAP","战斗 BATTLE","奖励 REWARD",
        "休息 REST","商店 SHOP","宝箱 TREASURE","事件 EVENT","结算 RESULT","结算 RESULT"};
    return names[int(p)];
}
void help(P phase, bool lobby, bool coop, std::string topic = {}) {
    std::string commands = "help [命令] 帮助 | status 状态 | wait [秒] 等待 | quit / exit 关闭游戏";
    if (lobby) commands += "\nnet name 昵称 | net host [端口] [种子] 创建 | net join IP[:端口] 加入 | net cloud-host [服务器] [种子] | net cloud-join 服务器 房间号\nnet enter 选角 | net hero 职业 | net ready [on|off] 确认 | net start 开始 | net leave 离开 | net status 大厅";
    else if (phase == P::MainMenu) commands += "\nnew [职业] [种子] 新局 | continue 读档 | multiplayer 联机";
    else {
        commands += "\ndeck 牌组 | party 队伍 | relics 遗物 | potions 药水 | stats 统计 | seed 种子 | title 返回标题";
        if (coop) commands += " | net status 大厅 | net leave 离开";
        if (result(phase)) commands += coop ? " | result 结算" : " | result 结算 | again [职业] [种子] 重开";
        else {
            if (!coop) commands += " | save 保存";
            commands += " | abandon 放弃\npotion 编号 [目标] 使用 | discard-potion 编号 丢弃";
            if (phase==P::InCombat || phase==P::PostCombatReward) commands += " | battlelog 战斗记录 | summary 摘要";
            if (phase==P::InCombat) commands += "\nhand 手牌 | preview 编号 [目标] 预览 | play 编号 [目标] 出牌 | end 结束回合 | piles [draw|discard|exhaust] 牌堆\nchoice [编号...|clear|confirm|skip] 选牌、清空、确认或跳过";
            else if (phase==P::MapScreen) commands += "\nmap [编号|all|cancel] 选择节点、查看全貌或取消投票";
            else {
                if (phase==P::NeowBlessing) commands += "\nblessing 选项 [牌组编号] 选择祝福";
                if (phase==P::EventRoom) commands += "\nevent [选项 [牌组编号]] 事件";
                if (phase==P::RestSite) commands += "\nrest [heal|smith 编号|mend aN] 休息、锻造或治疗";
                if (phase==P::ShopScreen) commands += "\nshop [card|relic|potion|remove 编号] 购买或删牌";
                if (phase==P::TreasureRoom) commands += coop ? "\ntreasure relic 编号 选遗物 | reward gold 领金币" : "\ntreasure 查看 | open 开箱 | reward [gold|relic] 领取";
                if (phase==P::PostCombatReward) commands += "\nreward [gold|relic|extra-relic|potion|card [编号]] 领取奖励";
                if (coop || phase!=P::NeowBlessing) commands += " | continue 前进";
                if (coop) commands += " | unready 取消准备";
            }
        }
    }
    if (!topic.empty()) {
        bool found=false;
        for (size_t i=0; i<commands.size();) {
            auto end=commands.find_first_of("|\n",i);
            auto entry=commands.substr(i,end-i);
            if (entry.compare(0,topic.size()+1,topic+" ")==0 || (topic=="exit" && entry.find("/ exit ")!=std::string::npos)) {
                cout << entry << '\n';
                found=true;
            }
            if (end==std::string::npos) break;
            i=commands.find_first_not_of(" ",end+1);
        }
        require(found,"当前阶段没有此命令");
        return;
    }
    cout << "可用命令 " << commands << '\n';
}
}
uint64_t seed(const std::string& text) {
    if (text.empty()) return std::random_device{}();
    uint64_t value=0;
    auto end=text.data()+text.size();
    auto parsed=std::from_chars(text.data(),end,value);
    require(parsed.ptr==end && parsed.ec==std::errc{},"请输入有效的十进制整数");
    return value;
}
int number(const std::string& text,int maximum) {
    auto n=seed(text);
    require(!text.empty() && maximum>0 && n>=1 && n<=uint64_t(maximum),"编号或数值超出范围");
    return int(n);
}
CharacterClass hero(const std::string& name) {
    const char* keys[]={"ironclad","silent","necrobinder","regent"};
    for (int i=0;i<4;++i) if (name==keys[i] || name==std::to_string(i+1)) return CharacterClass(i);
    throw std::runtime_error("职业无效");
}
std::string heroName(CharacterClass c) { return characterNameCn(c); }
void Console::party() {
    int i=0;
    for (auto p : run_.partyPlayers()) {
        cout << "a" << ++i << ' ' << p->name() << (p->uid==run_.localPlayerId()?"（你）":"")
             << heroName(p->characterClass) << " 生命 " << p->hp() << '/' << p->maxHp()
             << (p->isAlive()?" 存活":" 倒地") << " 格挡 " << p->block();
        if (auto ce=run_.combat()) cout << (ce->isPlayerTurnReady(p->uid)?" 已结束回合":" 行动中");
        else cout << (run_.isPlayerRoomReady(p->uid)?" 已准备":" 未准备");
        for (const auto& kv:p->powers().entries()) cout << ' ' << powerNameCn(kv.first) << kv.second.amount;
        cout << '\n';
    }
}
void Console::deck() {
    int i=0;
    for (const auto& c:run_.localDeck()) {
        cout << ++i << ". " << c.displayName() << " 费用 " << (c.isXCost()?"X":std::to_string(c.cost()));
        if (c.starCost()) cout << " 辉星 " << c.starCost();
        if (c.def()) cout << ' ' << cardTypeNameCn(c.def()->type);
        cout << '\n';
    }
}
void Console::relics() {
    int i=0;
    cout << "遗物 " << run_.localPlayer().relics.size() << '\n';
    for (const auto& item:run_.localPlayer().relics) {
        auto d=ContentDatabase::instance().findRelic(item.defId);
        cout << ++i << ". " << (d?d->name+" "+d->desc:item.defId);
        if (item.counter>=0) cout << " 计数 " << item.counter;
        cout << '\n';
    }
}
void Console::potions() {
    int i=0;
    auto& p=run_.localPlayer();
    cout << "药水 " << p.potions.size() << '/' << p.maxPotionSlots << '\n';
    for (const auto& item:p.potions) {
        auto d=ContentDatabase::instance().findPotion(item.defId);
        bool usable=run_.phase()==P::InCombat ? run_.battleService()->checkPotion(p.uid.value(),i).accepted :
            !result(run_.phase()) && PotionExecutor::canUseOutsideCombat(item.defId);
        cout << ++i << ". " << (d?d->name+" "+d->desc:item.defId) << (usable?" 可用":" 不可用") << '\n';
    }
}
void Console::stats() {
    auto& s=run_.stats();
    cout << "击杀怪物 " << s.monstersSlain << " 精英 " << s.elitesSlain << " 累计伤害 " << s.totalDamageDealt + (run_.combat()?run_.combat()->totalDamageDealt():0)
         << " 出牌数 " << s.cardsPlayed << " 金币获取 " << s.goldEarned << " 随机种子 " << run_.rng().masterSeed() << '\n';
}
void Console::status() {
    auto phase=run_.phase();
    if (apply) { cout << question << '\n'; return; }
    if (inLobby) showLobby();
    else {
        cout << "【" << stage(phase) << "】";
        if (phase==P::MainMenu) {
            cout << "杀戮尖塔\n1 ironclad 铁甲战士（默认） 2 silent 静谧猎手 3 necrobinder 亡灵契约师 4 regent 星穹摄政王\n默认种子随机，"
                 << (hasSavedRun()?"存档 "+savedRunSummary():"无存档") << '\n';
        } else {
            cout << actNameCn(run_.currentAct()) << " 第" << run_.currentFloor() << "层 种子 " << run_.rng().masterSeed() << '\n';
            if (result(phase)) {
                cout << (phase==P::Victory?"胜利":(run_.isMultiplayer()?networkAbandoned_:abandoned)?"放弃":"失败") << " 金币 " << run_.localPlayer().gold << " 牌组数量 " << run_.localDeck().size() << '\n';
                party(); stats(); relics(); potions();
            } else if (phase==P::InCombat) showBattle();
            else showRoom();
        }
    }
    help(phase,inLobby,run_.isMultiplayer());
}
void Console::submit(GameCommand cmd) {
    if (run_.isMultiplayer()) {
        require(submitGameCommand(cmd),"联机提交失败");
        cout << "已提交，等待房主确认...\n";
    } else {
        cmd.actorId=run_.localPlayerId();
        std::string reason;
        if (!CommandDispatcher::apply(run_,cmd,&reason)) throw std::runtime_error(reason.empty()?"当前无法执行该操作":reason);
    }
}
void Console::changed() {
    updateBattle();
    if (run_.isMultiplayer() || run_.phase()==P::MainMenu) return;
    journal::snapshot(run_);
    if (result(run_.phase())) {
        clearSavedRun();
        journal::finish(run_,abandoned);
    } else saveRun();
}
void Console::confirm(std::string action,std::string prompt,std::function<void()> callback) {
    pending=action;
    question=prompt;
    apply=std::move(callback);
    journal::write((action=="放弃游戏"?"":"选择")+action+"；");
}
void Console::execute(const Args& a) {
    const auto& op=a.front();
    auto n=a.size();
    auto phase=run_.phase();
    bool coop=run_.isMultiplayer();
    if (apply) {
        bool yes=op=="y" || op=="yes";
        require(n==1 && (yes || op=="no" || op=="n"),"请输入 y 或 n");
        auto callback=std::move(apply);
        apply={};
        journal::write((yes?"确认":"取消")+pending+"；");
        pending.clear();
        if (yes) { callback(); changed(); }
        return;
    }
    if (op=="quit" || op=="exit") { require(n==1); closing=true; return; }
    if (op=="help") {
        require(n<=2);
        help(phase,inLobby,coop,n==2?a[1]:"");
        return journal::view("帮助");
    }
    if (op=="status") { require(n==1); return journal::view("当前状态"); }
    if (op=="wait") {
        require(n<=2);
        int seconds=n==2?number(a[1],30):1;
        journal::view("等待 "+std::to_string(seconds)+" 秒");
        auto until=std::chrono::steady_clock::now()+std::chrono::seconds(seconds);
        do { poll(); std::this_thread::sleep_for(std::chrono::milliseconds(30)); }
        while (std::chrono::steady_clock::now()<until);
        return;
    }
    if (op=="net") return lobby(a);
    require(!inLobby,"请使用大厅命令");
    if (op=="multiplayer" && phase==P::MainMenu) {
        require(n==1);
        inLobby=true;
        abandoned=false;
        return journal::write("【联机】进入大厅");
    }
    if ((op=="new" && phase==P::MainMenu) || (op=="again" && result(phase) && !coop)) {
        require(n<=3);
        auto cls=n>1?hero(a[1]):op=="again"?run_.localPlayer().characterClass:CharacterClass::Ironclad;
        auto value=seed(n>2?a[2]:"");
        journal::write("选择角色："+heroName(cls)+"；");
        run_.startNewRun(value,cls);
        abandoned=false;
        journal::begin(run_);
        journal::write("【新局】开始新局："+heroName(cls)+"；种子："+std::to_string(value));
        return changed();
    }
    if (phase==P::MainMenu && op=="continue") {
        require(n==1);
        require(hasSavedRun() && restoreAdventure(),"无法读取存档");
        abandoned=false;
        journal::begin(run_,true);
        return changed();
    }
    require(phase!=P::MainMenu,"请先开始游戏");
    if (op=="title" || op=="save") {
        require(n==1);
        if (op=="save") require(!coop && !result(phase),"仅单人游戏进行中可以保存");
        if (!coop && isActiveRunPhase(phase)) {
            require(SaveManager::saveToFile(run_,saveFilePath()),"保存失败");
            journal::write("【存档】保存成功");
        }
        if (op=="title") {
            lobbyState.clear();
            port=kDefaultMultiplayerPort;
            journal::leave(coop?"联机离开":"保存并暂离");
            endNetworkSession();
            changed();
        }
        return;
    }
    static const std::map<std::string,std::string> queries={
        {"deck","查看牌组"},{"relics","查看遗物"},{"potions","查看药水"},{"stats","查看统计"},
        {"party","查看队伍"},{"seed","查看随机种子"},{"result","查看结算"}};
    if (auto it=queries.find(op);it!=queries.end()) {
        require(n==1);
        require(op!="result" || result(phase),"本局尚未结束");
        journal::view(it->second);
        if (op=="deck") deck();
        if (op=="party") party();
        if (op=="relics") relics();
        if (op=="potions") potions();
        if (op=="stats") stats();
        if (op=="seed") cout << "随机种子 " << run_.rng().masterSeed() << '\n';
        return;
    }
    if (op=="summary" || op=="battlelog") return battle(a);
    require(!result(phase),"本局已结束");
    if (op=="abandon") {
        require(n==1);
        require(run_.sessionMode()!=SessionMode::CoopClient,"只有房主能放弃全队冒险，个人退出请使用 net leave");
        return confirm("放弃游戏","确认放弃本局？(y/n)",[this]{
            GameCommand cmd;
            cmd.type=CoopCommandType::AbandonRun;
            submit(cmd);
            abandoned=true;
        });
    }
    if (phase==P::InCombat) {
        battle(a);
        if (op!="play" && op!="potion" && op!="discard-potion" && op!="end" &&
            !(op=="choice" && n==2 && (a[1]=="confirm" || a[1]=="skip"))) return;
    } else if (op=="potion" || op=="discard-potion") {
        require(n==2);
        GameCommand cmd;
        cmd.type=op=="potion"?CoopCommandType::UsePotion:CoopCommandType::DiscardPotion;
        auto& items=run_.localPlayer().potions;
        cmd.slotIndex=number(a[1],int(items.size()))-1;
        auto id=items[cmd.slotIndex].defId;
        auto d=ContentDatabase::instance().findPotion(id);
        submit(cmd);
        journal::write(std::string(op=="potion"?"使用药水：":"丢弃药水：")+(d?d->name:id)+"；");
    } else {
        room(a);
        if (apply || (n==1 && op!="continue" && op!="unready" && op!="open") ||
            (op=="map" && a[1]=="all") || (op=="reward" && n==2 && a[1]=="card")) return;
    }
    if (!coop) changed();
}
}
