#include "battle/rendering/playback.hpp"
#include "audio/include/AudioEngine.h"
#include <algorithm>
#include <cmath>

namespace spire::render {
using namespace battle;
using Type = BattleEventType;
using std::to_string;
Playback::~Playback() {
    clear();
    if (out.busy)
        out.lock(false);
}
void Playback::tick(BattleService& service, float dt, bool skip) {
    // 唯一消费点。外部每次场景更新只调用一次；跳过也要清空本帧的事件。
    auto batch = service.pollEvents();
    if (onBatch && !batch.empty()) onBatch(batch);
    tick(service.view(), batch, dt, skip);
}
void Playback::tick(const BattleView& view, const std::vector<BattleEvent>& batch, float dt, bool skip) {
    if (!started) {
        out.present(view);
        started = true;
    }
    bool wasPlaying = playing();
    events.insert(events.end(), batch.begin(), batch.end());
    if (!playing())
        return;
    if (!wasPlaying) {
        out.lock(true);
        if (onPlaying)
            onPlaying(true);
    }
    float budget = std::max(0.f, dt) * std::clamp(speed, .1f, 16.f);
    while (!skip && playing()) {
        if (duration == 0)
            begin(events.front());
        const float step = std::min(budget, duration - elapsed);
        elapsed += step;
        budget -= step;
        animate(std::min(1.f, elapsed / duration));
        if (elapsed + 1e-6f < duration)
            return;
        clear();
        events.pop_front();
        if (budget <= 0 && playing())
            return;
    }
    clear();
    events.clear();
    out.present(view);
    out.lock(false);
    // 允许宿主在收到完成信号之后切场。不要在此后访问服务或节点。
    auto notify = onPlaying;
    if (notify)
        notify(false);
}
void Playback::begin(const BattleEvent& event) {
    string title, sound = "chime";
    Color3B color = gold;
    auto id = event.target != kNoEntity ? event.target : event.source;
    auto& board = out.board;
    Vec2 point = board.units.count(id) ? center(board.units.at(id)) : Vec2(640, 427);
    if (board.figures.count(id)) {
        figure = board.figures.at(id);
        origin = figure->getPosition();
        opacity = figure->getOpacity();
        figure->retain();
    }
    string amount = to_string(event.amount);
    duration = .29f;
    Vec2 hand{640, 110};
    for (const auto& area : board.cards)
        if (area.id == event.cardUid)
            hand = center(area.bounds);
    auto fly = [&](Vec2 a, Vec2 b) {
        sound = "paper";
        duration = .18f;
        from = a;
        to = b;
        piece = group(out.effects);
        plate(piece, box(0, 0, 78, 100));
        auto path = out.style.cardArt(event.payload);
        if (!art(piece, path, box(0, 0, 68, 64)))
            art(piece, "ui/hud_deck", box(0, 0, 58, 60));
    };
    switch (event.type) {
    case Type::DeckShuffled:
        fly({1230, 47}, {49, 47});
        title = "重新洗牌 · " + amount + " 张";
        break;
    case Type::BlockCleared:
        title = "格挡清零";
        color = muted;
        break;
    case Type::CardDrawn:
        fly({49, 47}, hand);
        break;
    case Type::CardPlayed:
        fly(hand, {640, 378});
        break;
    case Type::CardDiscarded:
        fly(hand, {1230, 47});
        break;
    case Type::CardExhausted:
        fly(hand, {1142, 47});
        break;
    case Type::PotionUsed:
        title = out.style.tr("potion." + to_string(event.payload), "使用药水");
        for (const auto& area : board.potions)
            if (event.slot >= 0 && area.id == static_cast<unsigned>(event.slot))
                point = center(area.bounds) - Vec2(0, 90);
        art(out.effects, out.style.potion(event.payload), box(point.x, point.y, 70, 70));
        break;
    case Type::Damage:
        if (onShake && event.amount >= (event.toPlayer ? 8 : 10))
            onShake(out.field, event.toPlayer ? 7.f : 5.f);
        title = "−" + amount;
        if (event.blocked > 0)
            title += "  抵挡 " + to_string(event.blocked);
        color = coral;
        sound = "hit";
        duration = .38f;
        break;
    case Type::BlockGain:
        title = "格挡 +" + amount;
        color = muted;
        sound = "guard";
        break;
    case Type::Heal:
        title = "+" + amount;
        color = aqua;
        break;
    case Type::StatusApplied:
        title = out.style.tr("status." + to_string(event.payload), "状态") + " " + amount;
        break;
    case Type::Death:
        title = "倒地";
        duration = .46f;
        sound = "fall";
        break;
    case Type::EnemyActed:
        title = "敌方行动";
        sound = "paper";
        break;
    case Type::BattleStarted:
        title = "战斗开始";
        break;
    case Type::RoundStarted:
        title = "新回合";
        break;
    case Type::PlayerTurnEnded:
        title = "回合结束";
        sound = "paper";
        break;
    case Type::BattleEnded:
        title = "战斗结束";
        duration = .46f;
        break;
    }
    if (!title.empty()) {
        from = point + Vec2(0, 63);
        label = caption(out.effects, title, box(from.x, from.y, 295, 68),
                        event.type == Type::Damage ? 55 : 34, color);
    }
    if (volume > 0) {
#if COCOS2D_VERSION >= 0x00040000
        cocos2d::AudioEngine::play2d("sounds/" + sound + ".ogg", false,
                                     std::min(volume, 1.f));
#else
        cocos2d::experimental::AudioEngine::play2d("sounds/" + sound + ".ogg", false,
                                                   std::min(volume, 1.f));
#endif
    }
}
void Playback::animate(float t) {
    if (piece)
        piece->setPosition(from + (to - from) * t + Vec2(0, 62 * std::sin(3.14159f * t)));
    if (label) {
        label->setPosition(from + Vec2(0, 55 * t));
        label->setOpacity(static_cast<unsigned char>(255 * std::min(1.f, 3 * (1 - t))));
    }
    if (!figure)
        return;
    auto type = events.front().type;
    if (type == Type::Damage)
        figure->setPosition(origin + Vec2(std::sin(27 * t) * (1 - t) * 19, 0));
    if (type == Type::Death)
        figure->setOpacity(static_cast<unsigned char>(opacity * (1 - t)));
}
void Playback::clear() {
    if (figure) {
        figure->setPosition(origin);
        if (!events.empty() && events.front().type == Type::Death && elapsed >= duration)
            figure->setOpacity(0);
        else
            figure->setOpacity(opacity);
        figure->release();
        figure = nullptr;
    }
    out.effects->removeAllChildren();
    piece = nullptr;
    label = nullptr;
    elapsed = duration = 0;
}
} // namespace spire::render
