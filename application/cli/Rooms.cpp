#include "application/cli/Console.h"
#include "core/model/ContentDatabase.h"
#include "run/logic/core/model/EventModel.h"
#include "run/logic/core/model/ShopModel.h"
#include <algorithm>

namespace spire::cli {
namespace {
using std::cout;
using std::string;
using std::to_string;
using Type = CoopCommandType;

void require(bool ok, const string& reason) {
    if (!ok) throw std::runtime_error(reason);
}

template<class T>
int indexOf(const string& token, const std::vector<T>& list) {
    return number(token, static_cast<int>(list.size())) - 1;
}

string relicName(const string& id) {
    const auto* def = ContentDatabase::instance().findRelic(id);
    return def ? def->name : id;
}

string potionName(const string& id) {
    const auto* def = ContentDatabase::instance().findPotion(id);
    return def ? def->name : id;
}

bool full(const Player& p) {
    return static_cast<int>(p.potions.size()) >= p.maxPotionSlots;
}

string cardInfo(const CardInstance& card) {
    string text = card.displayName() + " 费用 " + (card.isXCost() ? "X" : to_string(card.cost()));
    if (card.starCost() > 0) text += " 辉星 " + to_string(card.starCost());
    return text;
}

string nodeText(const MapNode& n) {
    return "#" + to_string(n.id.value()) + " 第" + to_string(n.floor) + "层 " + roomTypeNameCn(n.type);
}

void showMap(RunState& run, bool all) {
    const auto& map = run.map();
    const auto current = run.currentNodeId();
    const auto* here = map.findNode(current);
    const auto next = map.reachableNextNodes(current);
    cout << actNameCn(run.currentAct()) << " 第" << run.currentFloor() << "层 当前节点 "
         << (here ? nodeText(*here) : "起点") << '\n';
    if (all) {
        for (const auto& n : map.nodes) {
            cout << nodeText(n) << " 第" << n.col + 1 << "列 " << (n.visited ? "已访问" : "未访问");
            if (n.id == current) cout << " [当前]";
            if (std::find(next.begin(), next.end(), n.id) != next.end()) cout << " [可达]";
            cout << " 后继";
            if (n.nextNodes.empty()) cout << " 无";
            for (auto id : n.nextNodes) cout << " #" << id.value();
            cout << '\n';
        }
        return;
    }
    cout << "可达节点\n";
    for (size_t i = 0; i < next.size(); ++i)
        if (const auto* n = map.findNode(next[i])) cout << i + 1 << ". " << nodeText(*n) << '\n';
    if (run.isMultiplayer()) {
        const auto& votes = run.mapVote().votes();
        for (const auto* p : run.partyPlayers()) {
            const auto it = votes.find(p->uid.value());
            const auto* target = it == votes.end() ? nullptr : map.findNode(it->second);
            cout << p->name() << (p->uid == run.localPlayerId() ? "（你）" : "")
                 << " → " << (target ? nodeText(*target) : "未投票") << '\n';
        }
    }
    cout << "map <编号> | map all" << (run.isMultiplayer() ? " | map cancel" : "") << '\n';
}

string cardAction(const EventChoiceDef& choice) {
    const auto op = choice.effect.substr(0, choice.effect.find(':'));
    if (op == "upgrade_card") return "升级";
    if (op == "transform_card") return "蜕变";
    if (op == "remove_card" || op == "pay_gold_remove") return "移除";
    return {};
}

void showEvent(const RunState& run) {
    const auto* ev = run.activeEvent();
    const auto pid = run.localPlayerId();
    const bool done = run.hasPlayerResolvedEvent(pid);
    const bool neow = run.phase() == RunPhase::NeowBlessing;
    if (ev) {
        cout << ev->title << '\n' << ev->body << '\n';
        for (size_t i = 0; i < ev->choices.size(); ++i) {
            const auto& ch = ev->choices[i];
            const auto action = cardAction(ch);
            cout << i + 1 << ". " << ch.label;
            if (!action.empty()) cout << "（需指定牌组编号）";
            if (done) cout << " 不可再选";
            else if (!EventModel::isChoiceAvailable(run, ch)) cout << " 不可选，金币不足";
            else if (action == "升级" && std::none_of(run.localDeck().begin(), run.localDeck().end(),
                     [](const CardInstance& c) { return c.canUpgrade(); })) cout << " 无可升级卡牌";
            else if (!action.empty() && run.localDeck().empty()) cout << " 无可选卡牌";
            else cout << " 可选";
            cout << '\n';
        }
    } else cout << "事件数据缺失\n";
    if (done) cout << (neow ? "已选祝福 " : "已抉择 ") << run.eventSummaryForPlayer(pid) << '\n';
    else cout << "选择中 " << (neow ? "blessing" : "event") << " <选项编号> [牌组编号] | deck\n";
}

void showRewards(const RunState& run) {
    const auto& rw = run.localRewards();
    const auto pid = run.localPlayerId();
    auto state = [&](int kind) { return run.hasClaimedReward(pid, kind) ? " 已领取" : " 可领取"; };
    if (rw.gold > 0) cout << "金币 " << rw.gold << state(0) << "  reward gold\n";
    if (!rw.relicId.empty()) cout << "遗物 " << relicName(rw.relicId) << state(1) << "  reward relic\n";
    if (run.phase() == RunPhase::TreasureRoom) return;
    if (!rw.extraRelicId.empty())
        cout << "额外遗物 " << relicName(rw.extraRelicId) << state(2) << "  reward extra-relic\n";
    if (!rw.potionId.empty()) {
        cout << "药水 " << potionName(rw.potionId)
             << (!run.hasClaimedReward(pid, 3) && full(run.localPlayer()) ? " 药水栏已满" : state(3))
             << "  reward potion\n";
    }
    if (rw.cardChoices.empty()) return;
    const bool claimed = run.hasClaimedReward(pid, 4);
    cout << "卡牌任选一张" << (claimed ? " 已领取" : "  reward card <编号>") << '\n';
    for (size_t i = 0; i < rw.cardChoices.size(); ++i) {
        const auto& c = rw.cardChoices[i];
        cout << i + 1 << ". " << cardInfo(c)
             << (!claimed && run.canReceiveOfferedCard(pid, c.defId) ? " 可领取" : " 不可领取") << '\n';
    }
}

void showShop(const RunState& run) {
    const auto& shop = run.localShop();
    const auto& p = run.localPlayer();
    auto item = [&](size_t i, const string& name, const auto& entry, bool allowed) {
        cout << i + 1 << ". " << name << " " << entry.price << " 金币 "
             << (entry.sold ? "已售" : allowed && p.gold >= entry.price ? "可购买" : "不可购买") << '\n';
    };
    cout << "卡牌  shop card <编号>\n";
    for (size_t i = 0; i < shop.cards.size(); ++i) {
        const auto& e = shop.cards[i];
        item(i, cardInfo(e.card) + (e.onSale ? " 特价" : ""), e, run.canReceiveOfferedCard(p.uid, e.card.defId));
    }
    cout << "遗物  shop relic <编号>\n";
    for (size_t i = 0; i < shop.relics.size(); ++i)
        item(i, relicName(shop.relics[i].relicId), shop.relics[i], true);
    cout << "药水  shop potion <编号>\n";
    for (size_t i = 0; i < shop.potions.size(); ++i)
        item(i, potionName(shop.potions[i].potionId), shop.potions[i], !full(p));
    cout << "删牌 " << ShopModel::currentRemovalCostForPlayer(run, p.uid) << " 金币 "
         << (shop.removalUsedThisShop ? "已使用" : "未使用  shop remove <牌组编号> | deck") << '\n';
}

void showTreasure(RunState& run) {
    if (!run.isMultiplayer()) {
        if (!run.isTreasureOpened()) {
            cout << "宝箱尚未开启  open\n";
            return;
        }
        cout << "宝箱已开启\n";
    } else {
        const auto& draft = run.treasureDraft();
        const auto& pool = draft.offeredRelics();
        cout << "共享遗物池  treasure relic <编号>\n";
        for (size_t i = 0; i < pool.size(); ++i) {
            const auto* relic = ContentDatabase::instance().findRelic(pool[i]);
            const auto owner = draft.ownerOfSlot(static_cast<int>(i));
            cout << i + 1 << ". " << relicName(pool[i]) << " ";
            if (!owner.isValid()) cout << "可选";
            else if (owner == run.localPlayerId()) cout << "你已选定";
            else if (const auto* p = run.findPlayerById(owner)) cout << "已被" << p->name() << "选走";
            else cout << "已被选走";
            if (relic) cout << " " << relic->desc;
            cout << '\n';
        }
    }
    showRewards(run);
}

string progress(RunState& run, PlayerId id) {
    if (run.isPlayerRoomReady(id)) return "已准备";
    switch (run.phase()) {
        case RunPhase::RestSite: return run.hasPlayerTakenRestAction(id) ? "已休整" : "休整中";
        case RunPhase::EventRoom: return run.hasPlayerResolvedEvent(id) ? "已抉择" : "选择中";
        case RunPhase::NeowBlessing: return run.hasPlayerResolvedEvent(id) ? "已选" : "选择中";
        case RunPhase::TreasureRoom: return run.treasureDraft().hasPlayerClaimed(id) ? "已选遗物" : "选择中";
        case RunPhase::ShopScreen: return "逛店";
        default: return "领取中";
    }
}

string proceedError(RunState& run) {
    const auto pid = run.localPlayerId();
    switch (run.phase()) {
        case RunPhase::NeowBlessing:
            if (!run.hasPlayerResolvedEvent(pid)) return "请先选择祝福";
            break;
        case RunPhase::EventRoom:
            if (!run.hasPlayerResolvedEvent(pid)) return "请先完成事件抉择";
            break;
        case RunPhase::RestSite:
            if (!run.hasPlayerTakenRestAction(pid)) return "请先进行休整";
            break;
        case RunPhase::TreasureRoom:
            if (run.isMultiplayer()) {
                if (!run.treasureDraft().hasPlayerClaimed(pid)) return "请先选择一件遗物";
            } else if (!run.isTreasureOpened()) return "请先用 open 开启宝箱";
            break;
        case RunPhase::ShopScreen:
        case RunPhase::PostCombatReward:
            break;
        default: return "当前阶段无法准备前进";
    }
    return {};
}
} // namespace

void Console::showRoom() {
    const auto& r = run();
    const auto& p = r.localPlayer();
    cout << "生命 " << p.hp() << "/" << p.maxHp() << " 金币 " << p.gold << " 牌组 " << r.localDeck().size()
         << " 遗物 " << p.relics.size() << " 药水 " << p.potions.size() << "/" << p.maxPotionSlots << '\n';
    switch (r.phase()) {
        case RunPhase::MapScreen:
            showMap(run(), false);
            party();
            return;
        case RunPhase::NeowBlessing:
        case RunPhase::EventRoom:
            showEvent(r);
            break;
        case RunPhase::PostCombatReward:
            cout << "战斗奖励\n";
            showRewards(r);
            break;
        case RunPhase::ShopScreen: showShop(r); break;
        case RunPhase::TreasureRoom: showTreasure(run()); break;
        case RunPhase::RestSite:
            cout << "休息可回复 " << r.restHealAmountForPlayer(p.uid) << " 点生命 "
                 << (r.hasPlayerTakenRestAction(p.uid) ? "已行动 " : "未行动 ")
                 << (r.isPlayerRoomReady(p.uid) ? "已准备" : "未准备") << '\n';
            if (r.hasPlayerTakenRestAction(p.uid)) cout << r.restSummaryForPlayer(p.uid) << '\n';
            else cout << "rest heal | rest smith <牌组编号> | deck"
                      << (r.isMultiplayer() ? " | rest mend <队友代码>" : "") << '\n';
            break;
        default: return;
    }
    if (r.isMultiplayer()) {
        int i = 0;
        for (const auto* member : r.partyPlayers()) {
            cout << "a" << ++i << " " << member->name() << (member->uid == p.uid ? "（你）" : "")
                 << " " << progress(run(), member->uid);
            if (r.phase() == RunPhase::RestSite) {
                cout << " " << member->hp() << "/" << member->maxHp();
                if (member->uid != p.uid && member->isAlive() && !r.hasPlayerTakenRestAction(p.uid))
                    cout << " 可治疗";
            }
            cout << '\n';
        }
    }
    if (r.isPlayerRoomReady(p.uid)) cout << "unready 取消准备\n";
    else if (proceedError(run()).empty())
        cout << (r.isMultiplayer() ? "continue 准备前进\n" : "continue 继续前进\n");
}

namespace {
void sendAction(Console& console, GameCommand cmd, string tag, string detail) {
    const auto& r = console.run();
    cmd.actorId = r.localPlayerId();
    const string who = r.localPlayer().name();
    console.submit(cmd);
    if (r.isMultiplayer()) {
        journal::write("【" + tag + "】" + who + " 提交 " + detail);
        return;
    }
    if (cmd.type == Type::VoteEventChoice) detail += "；结果：" + r.eventSummaryForPlayer(cmd.actorId);
    if (cmd.type == Type::RestHeal || cmd.type == Type::RestSmith)
        detail += "；" + r.restSummaryForPlayer(cmd.actorId);
    journal::write("【" + tag + "】" + who + " " + detail);
    if (cmd.type == Type::EnterMapNode) {
        if (const auto* n = r.map().findNode(r.currentNodeId())) journal::write("【进入房间】" + nodeText(*n));
    }
    cout << detail << '\n';
}

void chooseCard(Console& console, GameCommand cmd, const string& token, const string& action,
                const string& tag, string detail) {
    const auto& r = console.run();
    const auto& deck = r.localDeck();
    const auto& card = deck[indexOf(token, deck)];
    cmd.cardUid = card.uid;
    const auto name = card.displayName();
    detail += "【" + name + "】";
    if (action == "移除") return sendAction(console, cmd, tag, detail);
    if (action == "升级") require(card.canUpgrade(), "该卡牌无法升级");
    // A network refresh can replace the entire deck while the prompt is open.
    console.confirm(action + "卡牌：" + name, "确认" + action + "此卡牌【" + name + "】？(y/n)",
        [&console, cmd, action, name, tag, detail, phase = r.phase(), node = r.currentNodeId(),
         pid = r.localPlayerId(), eventId = r.activeEventId()] {
            const auto& current = console.run();
            require(current.phase() == phase && current.currentNodeId() == node && current.localPlayerId() == pid
                    && current.activeEventId() == eventId, "房间已改变，请重新选择");
            const auto* chosen = current.findPlayerDeckCard(pid, cmd.cardUid);
            require(chosen && chosen->displayName() == name, "卡牌已改变，请重新选择");
            if (action == "升级") require(chosen->canUpgrade(), "该卡牌无法升级");
            if (phase == RunPhase::RestSite) {
                require(!current.hasPlayerTakenRestAction(pid), "你已执行过休整操作");
            } else {
                require(!current.hasPlayerResolvedEvent(pid), "你已完成抉择");
                const auto* ev = current.activeEvent();
                require(ev && std::any_of(ev->choices.begin(), ev->choices.end(), [&](const auto& ch) {
                    return ch.id == cmd.choiceId && cardAction(ch) == action && EventModel::isChoiceAvailable(current, ch);
                }), "该选项已不可用");
            }
            sendAction(console, cmd, tag, detail);
        });
}

void shopAction(Console& console, const Args& args) {
    require(args.size() == 3, "用法：shop card|relic|potion|remove <编号>");
    const auto& r = console.run();
    const auto& shop = r.localShop();
    const auto& p = r.localPlayer();
    GameCommand cmd;
    cmd.type = Type::ShopAction;
    if (args[1] == "remove") {
        require(!shop.removalUsedThisShop, "本店已使用过删牌服务");
        const int price = ShopModel::currentRemovalCostForPlayer(r, p.uid);
        require(p.gold >= price, "金币不足");
        cmd.choiceId = "remove_card";
        return chooseCard(console, cmd, args[2], "移除", "商店", "花费 " + to_string(price) + " 金币移除卡牌");
    }
    auto select = [&](const auto& items) -> const auto& {
        cmd.slotIndex = indexOf(args[2], items);
        const auto& item = items[cmd.slotIndex];
        require(!item.sold, "商品已售");
        require(p.gold >= item.price, "金币不足");
        return item;
    };
    string item;
    if (args[1] == "card") {
        const auto& e = select(shop.cards);
        require(r.canReceiveOfferedCard(p.uid, e.card.defId), "该职业无法购买这张卡牌");
        item = "卡牌：" + e.card.displayName() + "（" + to_string(e.price) + " 金币）";
    } else if (args[1] == "relic") {
        const auto& e = select(shop.relics);
        item = "遗物：" + relicName(e.relicId) + "（" + to_string(e.price) + " 金币）";
    } else if (args[1] == "potion") {
        const auto& e = select(shop.potions);
        require(!full(p), "药水栏已满，请先丢弃药水");
        item = "药水：" + potionName(e.potionId) + "（" + to_string(e.price) + " 金币）";
    } else throw std::runtime_error("未知的商店操作");
    cmd.choiceId = "buy_" + args[1];
    sendAction(console, cmd, "商店", "购买" + item);
}

void rewardAction(Console& console, const Args& args) {
    const auto& r = console.run();
    const auto& rw = r.localRewards();
    const auto pid = r.localPlayerId();
    const bool chest = r.phase() == RunPhase::TreasureRoom;
    require(!chest || r.isMultiplayer() || r.isTreasureOpened(), "请先用 open 开启宝箱");
    const auto& kind = args[1];
    require(!chest || kind == "gold" || (kind == "relic" && !r.isMultiplayer()), "该宝箱没有此项个人奖励");
    require(args.size() == 2 || (kind == "card" && args.size() == 3), "奖励命令参数过多");
    GameCommand cmd;
    cmd.type = Type::ClaimReward;
    cmd.choiceId = kind;
    string detail;
    auto check = [&](int id, bool present) {
        require(present, "没有此项奖励");
        require(!r.hasClaimedReward(pid, id), "该奖励已领取");
    };
    if (kind == "gold") {
        check(0, rw.gold > 0);
        detail = "金币 +" + to_string(rw.gold);
    } else if (kind == "relic") {
        check(1, !rw.relicId.empty());
        detail = "遗物：" + relicName(rw.relicId);
    } else if (kind == "extra-relic") {
        check(2, !rw.extraRelicId.empty());
        cmd.choiceId = "extra_relic";
        detail = "额外遗物：" + relicName(rw.extraRelicId);
    } else if (kind == "potion") {
        check(3, !rw.potionId.empty());
        require(!full(r.localPlayer()), "药水栏已满，请先丢弃药水");
        detail = "药水：" + potionName(rw.potionId);
    } else if (kind == "card") {
        if (args.size() == 2) return journal::view("查看卡牌奖励");
        check(4, !rw.cardChoices.empty());
        cmd.slotIndex = indexOf(args[2], rw.cardChoices);
        const auto& card = rw.cardChoices[cmd.slotIndex];
        require(r.canReceiveOfferedCard(pid, card.defId), "该职业无法领取这张卡牌");
        detail = "卡牌：" + card.displayName();
    } else throw std::runtime_error("未知的奖励类型");
    sendAction(console, cmd, "领取奖励", detail);
}
} // namespace

void Console::room(const Args& args) {
    require(!args.empty(), "请输入房间命令");
    const auto& r = run();
    const auto phase = r.phase();
    const auto pid = r.localPlayerId();
    const bool coop = r.isMultiplayer();
    const bool neow = phase == RunPhase::NeowBlessing;
    const bool chest = phase == RunPhase::TreasureRoom;
    const auto& op = args.front();
    GameCommand cmd;
    if (phase == RunPhase::MapScreen && op == "map") {
        if (args.size() == 1) return journal::view("查看地图");
        require(args.size() == 2, "用法：map <编号>、map all 或 map cancel");
        if (args[1] == "all") {
            journal::view("查看地图全貌");
            return showMap(run(), true);
        }
        const auto& votes = run().mapVote().votes();
        const auto mine = votes.find(pid.value());
        cmd.type = coop ? Type::VoteMapNode : Type::EnterMapNode;
        if (args[1] == "cancel") {
            require(coop, "仅联机可取消投票");
            require(mine != votes.end(), "你尚未投票");
        } else {
            const auto next = r.map().reachableNextNodes(r.currentNodeId());
            const auto id = next[indexOf(args[1], next)];
            const auto* n = r.map().findNode(id);
            require(n != nullptr, "该节点不可达");
            if (!coop || mine == votes.end() || mine->second != id) {
                cmd.mapNodeId = id;
                return sendAction(*this, cmd, "地图", (coop ? "投票：" : "选择节点：") + nodeText(*n));
            }
        }
        cmd.mapNodeId = MapNodeId::invalid();
        return sendAction(*this, cmd, "地图", "取消投票");
    }
    if (op == "continue" || op == "unready") {
        require(args.size() == 1, "该命令不接受参数");
        const auto error = proceedError(run());
        require(error.empty(), error);
        cmd.type = Type::RoomReady;
        cmd.readyFlag = op == "continue";
        if (!cmd.readyFlag) {
            require(coop, "仅联机可取消准备");
            require(r.isPlayerRoomReady(pid), "你还未准备");
            return sendAction(*this, cmd, "取消准备", "取消准备");
        }
        require(!r.isPlayerRoomReady(pid), "你已准备");
        const string action = coop ? "准备前进" : "继续前进";
        return sendAction(*this, cmd, action, action);
    }
    if ((neow && op == "blessing") || (phase == RunPhase::EventRoom && op == "event")) {
        if (!neow && args.size() == 1) return journal::view("查看事件");
        require(args.size() == 2 || args.size() == 3, "用法：" + op + " <选项编号> [牌组编号]");
        require(!r.hasPlayerResolvedEvent(pid), "你已完成抉择");
        const auto* ev = r.activeEvent();
        require(ev != nullptr, "事件数据缺失");
        const auto& ch = ev->choices[indexOf(args[1], ev->choices)];
        require(EventModel::isChoiceAvailable(r, ch), "金币不足，无法选择该项");
        cmd.type = neow ? Type::CompleteNeow : Type::VoteEventChoice;
        cmd.choiceId = ch.id;
        const string tag = neow ? "涅奥" : "事件";
        const string detail = (neow ? "选择祝福：" : "选择选项：") + ch.label;
        const auto action = cardAction(ch);
        if (!action.empty()) {
            require(args.size() == 3, "请用 deck 查看牌组并提供要" + action + "的牌组编号");
            return chooseCard(*this, cmd, args[2], action, tag, detail);
        }
        require(args.size() == 2, "此选项无需指定卡牌");
        return sendAction(*this, cmd, tag, detail);
    }
    if (op == "reward" && (phase == RunPhase::PostCombatReward || chest)) {
        if (args.size() == 1) return journal::view("查看奖励");
        return rewardAction(*this, args);
    }
    if (phase == RunPhase::ShopScreen && op == "shop") {
        if (args.size() == 1) return journal::view("查看商店");
        return shopAction(*this, args);
    }
    if (phase == RunPhase::RestSite && op == "rest") {
        if (args.size() == 1) return journal::view("查看休息状态");
        require(!r.hasPlayerTakenRestAction(pid), "你已执行过休整操作");
        if (args[1] == "heal" && args.size() == 2) {
            cmd.type = Type::RestHeal;
            return sendAction(*this, cmd, "休息", "休息回复 " + to_string(r.restHealAmountForPlayer(pid)) + " 点生命");
        }
        if (args[1] == "smith" && args.size() == 3) {
            cmd.type = Type::RestSmith;
            return chooseCard(*this, cmd, args[2], "升级", "休息", "锻造升级：");
        }
        if (args[1] == "mend" && args.size() == 3) {
            require(coop, "仅联机可治疗队友");
            require(args[2].size() > 1 && args[2][0] == 'a', "请使用 a1、a2 等队友代码");
            const auto team = r.partyPlayers();
            const auto* target = team[indexOf(args[2].substr(1), team)];
            require(target && target->uid != pid && target->isAlive(), "不能治疗自己或倒地队友");
            cmd.type = Type::RestMendAlly;
            cmd.targetAlly = target->uid;
            return sendAction(*this, cmd, "休息", "治疗队友：" + target->name());
        }
        throw std::runtime_error("用法：rest heal、rest smith <牌组编号> 或 rest mend <队友代码>");
    }
    if (chest && op == "open") {
        require(args.size() == 1, "open 不接受参数");
        require(!coop, "联机请直接选择共享遗物");
        require(!r.isTreasureOpened(), "宝箱已开启");
        run().setTreasureOpened(true);
        journal::write("【宝箱】" + r.localPlayer().name() + " 开启宝箱");
        cout << "已开启宝箱\n";
        return;
    }
    if (chest && op == "treasure") {
        if (args.size() == 1) return journal::view("查看宝箱");
        require(coop, "单人请开箱后使用 reward 领奖");
        require(args.size() == 3 && args[1] == "relic", "用法：treasure relic <编号>");
        const auto& draft = run().treasureDraft();
        require(!draft.hasPlayerClaimed(pid), "你已选定遗物，无法更改");
        cmd.type = Type::TreasurePickRelic;
        cmd.slotIndex = indexOf(args[2], draft.offeredRelics());
        require(!draft.ownerOfSlot(cmd.slotIndex).isValid(), "该遗物已被其他队友选走");
        return sendAction(*this, cmd, "宝箱", "选择遗物：" + relicName(draft.offeredRelics()[cmd.slotIndex]));
    }
    throw std::runtime_error("当前阶段不支持此命令");
}
} // namespace spire::cli
