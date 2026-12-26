#pragma once

#include "spire/battle/battle_service_api.hpp"
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace test {
using namespace spire::battle;
using S = ServiceStatus;
using R = RejectReason;
using K = ActionKind;
using E = BattleEventType;
using P = PileType;
using Events = std::vector<BattleEvent>;
using Cards = std::vector<BattleCardView>;
using Ids = std::vector<std::uint32_t>;

static_assert(!std::is_copy_constructible_v<BattleService>);
static_assert(!std::is_copy_assignable_v<BattleService>);
// 编译阶段也要检查调用方依赖的参数、返回值和 const 约定。允许增加重载或 noexcept。
#define SIGNATURE(METHOD, RETURN_TYPE, PARAMETERS) \
    static_assert(std::is_member_function_pointer_v<decltype(static_cast< \
        RETURN_TYPE (BattleService::*) PARAMETERS>(&BattleService::METHOD))>)
SIGNATURE(run, S, ());
SIGNATURE(status, S, () const);
SIGNATURE(view, const BattleView&, () const);
SIGNATURE(pile, Cards, (EntityId, P) const);
SIGNATURE(options, std::vector<ActionOption>, (EntityId) const);
SIGNATURE(check, IntentResult, (const IntentRequest&) const);
SIGNATURE(checkCard, IntentResult, (EntityId, std::uint32_t) const);
SIGNATURE(checkPotion, IntentResult, (EntityId, std::uint32_t) const);
SIGNATURE(submit, IntentResult, (const IntentRequest&));
SIGNATURE(pendingChoice, std::optional<ChoicePrompt>, () const);
SIGNATURE(submitChoice, IntentResult, (std::uint32_t, EntityId, const std::vector<EntityId>&));
SIGNATURE(pollEvents, Events, ());
SIGNATURE(finished, bool, () const);
SIGNATURE(outcome, const BattleOutcome&, () const);
#undef SIGNATURE

struct Case {
    const char *id, *title, *api, *hint;
    void (*run)();
};
inline std::vector<Case>& cases() {
    static std::vector<Case> list;
    return list;
}

#define TEST(ID, TITLE, API, HINT) \
    static void ID(); \
    static const int reg_##ID = (cases().push_back({#ID, TITLE, API, HINT, ID}), 0); \
    static void ID()

inline std::uint64_t seed = 42;
struct Stop { bool skipped; };
inline int checks = 0;

inline std::string show(bool b) { return b ? "true" : "false"; }
inline std::string show(S status) {
    switch (status) {
        case S::AwaitAction: return "AwaitAction";
        case S::AwaitChoice: return "AwaitChoice";
        case S::Finished: return "Finished";
    }
    return "unknown";
}
inline std::string show(R reason) {
    switch (reason) {
#define REASON(NAME) case R::NAME: return #NAME
        REASON(None); REASON(BattleFinished); REASON(ActorNotFound); REASON(ActorDead);
        REASON(ActorEndedTurn); REASON(ItemNotFound); REASON(NotEnoughEnergy);
        REASON(ForbiddenByRule); REASON(InvalidTarget); REASON(PotionConsumed);
        REASON(ChoiceMismatch); REASON(WrongPhase);
#undef REASON
    }
    return "unknown";
}
inline std::string show(const IntentResult& r) {
    return std::string(r.accepted ? "接受 / " : "拒绝 / ") + show(r.reason);
}
inline std::string show(const Ids& v) {
    std::string s = "[";
    for (auto n : v) {
        if (s.size() > 1) s += ", ";
        s += std::to_string(n);
    }
    return s + "]";
}
template<class T> std::string show(const T& val) {
    std::ostringstream s;
    s << val;
    return s.str();
}
inline std::string clean(std::string s) {
    for (auto& c : s) if (c == '\t' || c == '\r' || c == '\n') c = ' ';
    return s;
}
inline void compare(const std::string& field, std::string expected, std::string actual,
                    const char* file, int line) {
    ++checks;
    bool ok = expected == actual;
    std::string path(file);
    auto pos = path.find_last_of("/\\");
    std::cout << "CHECK\t" << clean(field) << '\t' << clean(expected) << '\t'
              << clean(actual) << '\t' << path.substr(pos + 1) << ':' << line << std::endl;
    if (!ok) throw Stop{false};
}
#define EQ(FIELD, EXPECT, ACTUAL) \
    compare((FIELD), show((EXPECT)), show((ACTUAL)), __FILE__, __LINE__)
#define RESULT(FIELD, EXPECT, ACTUAL) \
    EQ(FIELD, (IntentResult{(EXPECT) == R::None, (EXPECT)}), ACTUAL)
[[noreturn]] inline void skip(const std::string& reason) {
    std::cout << "SKIP\t" << clean(reason) << std::endl;
    throw Stop{true};
}

inline IntentRequest play(std::uint32_t uid, EntityId target = kNoEntity, EntityId actor = 11) {
    return {K::PlayCard, actor, uid, target};
}
inline IntentRequest end(EntityId actor = 11) { return {K::EndTurn, actor, 0, kNoEntity}; }
inline IntentRequest drink(std::uint32_t slot, EntityId target) {
    return {K::UsePotion, 11, slot, target};
}
inline const BattleActorView& actor(const BattleService& s, EntityId id = 11) {
    for (const auto& a : s.view().party) if (a.id == id) return a;
    EQ("缺少角色", id, "未找到");
    throw Stop{false};
}
inline const BattleEnemyView& enemy(const BattleService& s, std::size_t index = 0) {
    if (index >= s.view().enemies.size()) EQ("缺少敌人槽位", index, "未找到");
    return s.view().enemies.at(index);
}
inline const BattleCardView& hand(const BattleService& s, std::uint32_t uid) {
    for (const auto& c : actor(s).hand) if (c.uid == uid) return c;
    EQ("应在手牌中的实例 uid", uid, "未找到");
    throw Stop{false};
}
inline std::optional<ActionOption> option(const BattleService& s, K kind, std::uint32_t item,
                                           EntityId id = 11) {
    for (const auto& o : s.options(id))
        if (o.kind == kind && o.itemUid == item && o.actor == id) return o;
    return std::nullopt;
}
inline Ids ids(const Cards& cards) {
    Ids v;
    for (const auto& c : cards) v.push_back(c.uid);
    return v;
}
inline Ids sorted(Ids v) { std::sort(v.begin(), v.end()); return v; }
inline int count(const Events& events, E type) {
    return static_cast<int>(std::count_if(events.begin(), events.end(),
                         [type](const auto& e){ return e.type == type; }));
}
inline BattleEvent one(const Events& events, E type, const std::string& name) {
    EQ(name + " 事件数", 1, count(events, type));
    return *std::find_if(events.begin(), events.end(), [type](const auto& e){return e.type == type;});
}

// 序列化观察值用于逐步对照。由实际调用取值，不依赖私有状态或对象地址。
inline std::string eventLog(const Events& events) {
    std::ostringstream o;
    for (const auto& e : events)
        o << int(e.type) << ',' << e.source << ',' << e.target << ',' << e.amount
          << ',' << e.payload << ',' << e.toPlayer << ';';
    return o.str();
}
inline std::string visible(const BattleService& s) {
    std::ostringstream o;
    const auto cards = [&](const Cards& pile) {
        o << '[';
        for (const auto& c : pile)
            o << c.uid << ',' << c.defId << ',' << c.upgraded << ',' << c.cost << ','
              << int(c.type) << ',' << int(c.target) << ',' << c.previewDamage << ','
              << c.previewBlock << ',' << c.nameKey << ';';
        o << ']';
    };
    const auto common = [&](const auto& a) {
        o << '/' << a.id << ',' << a.hp << ',' << a.maxHp << ',' << a.block << ',' << a.alive;
        for (const auto& st : a.statuses) o << " s" << st.id << ',' << st.stacks << ',' << st.nameKey;
    };
    const auto& v = s.view();
    o << show(s.status()) << ',' << s.finished() << ',' << v.round << show(v.readyActors);
    for (const auto& a : v.party) {
        common(a);
        o << " energy=" << a.energy << ',' << a.endedTurn << ',' << a.drawPileCount << ','
          << a.discardPileCount << ',' << a.exhaustPileCount;
        for (auto relic : a.relics) o << " r" << relic;
        for (const auto& p : a.potions)
            o << " p" << p.slot << ',' << p.defId << ',' << p.consumed << ',' << p.nameKey;
        cards(a.hand);
        for (auto type : {P::Draw, P::Discard, P::Exhaust}) cards(s.pile(a.id, type));
    }
    for (const auto& e : v.enemies) {
        common(e);
        o << " enemy=" << e.defId << ',' << e.intentMove << ',' << e.intentTarget << ',' << e.intentValue;
    }
    if (const auto prompt = s.pendingChoice()) {
        o << " choice=" << prompt->requestId << ',' << prompt->actor << ',' << prompt->promptKey
          << ',' << prompt->minPick << ',' << prompt->maxPick;
        for (const auto& p : prompt->options) o << ' ' << p.id << ',' << p.labelKey;
    }
    if (s.finished()) {
        const auto& r = s.outcome();
        o << " outcome=" << r.victory << ',' << r.stats.cardsPlayed << ',' << r.stats.rounds
          << ',' << r.stats.damageTaken << ',' << r.stats.damageDealt << ',' << r.finalSeed;
        for (const auto& d : r.deltas)
            o << " delta=" << int(d.kind) << ',' << d.owner << ',' << d.a << ',' << d.b
              << ',' << d.card.uid << ',' << d.card.defId << ',' << d.card.upgraded << ',' << int(d.card.costDelta);
    }
    return o.str();
}
inline void unchanged(const std::string& label, const std::string& before, const std::string& after) {
    if (before == after) {
        EQ(label, "一致", "一致");
        return;
    }
    const auto pos = std::mismatch(before.begin(), before.end(), after.begin(), after.end()).first - before.begin();
    const auto start = pos > 14 ? pos - 14 : 0;
    EQ(label + " · 首个差异附近", before.substr(start, 90), after.substr(start, 90));
}
inline void rejected(BattleService& s, const IntentRequest& req, R reason) {
    s.pollEvents();
    const auto before = visible(s);
    RESULT("check", reason, s.check(req));
    RESULT("submit", reason, s.submit(req));
    unchanged("拒绝前后的战斗状态与牌堆", before, visible(s));
    EQ("拒绝后新增事件数", 0, s.pollEvents().size());
}
} // namespace test
