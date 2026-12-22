#pragma once
#include "battle_renderer.hpp"
#include <deque>

namespace spire::render {
// 每场战斗各建一个。生命周期短于 BattleRenderer，不保存服务引用。
class Playback final {
  public:
    explicit Playback(BattleRenderer& output) : out(output) {}
    Playback(const Playback&) = delete;
    Playback& operator=(const Playback&) = delete;
    ~Playback();
    // true 为正在演出，false 为最新视图已显示。由宿主转发给 B-I、R-L。
    std::function<void(bool)> onPlaying;
    float speed = 1.f, volume = .55f;
    // Match::sync 已经取走服务事件，使用此入口传递快照及 takeEvents() 的结果。
    void tick(const battle::BattleView& view, const std::vector<battle::BattleEvent>& batch, float dt,
              bool skip = false);
    bool playing() const { return !events.empty(); }
    void tick(battle::BattleService& service, float dt, bool skip = false);

  private:
    BattleRenderer& out;
    std::deque<battle::BattleEvent> events;
    bool started = false;
    float elapsed = 0, duration = 0;
    Node *label = nullptr, *piece = nullptr, *figure = nullptr;
    Vec2 from, to, origin;
    unsigned char opacity = 255;
    void begin(const battle::BattleEvent&);
    void animate(float t);
    void clear();
};
} // namespace spire::render
