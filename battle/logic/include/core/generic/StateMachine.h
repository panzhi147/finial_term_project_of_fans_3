#pragma once

#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace spire {

/**
 * @brief Interface for states managed by GenericStateMachine.
 */
template <typename Context, typename StateEnum>
class IState {
public:
    virtual ~IState() = default;
    virtual StateEnum stateId() const noexcept = 0;
    virtual void onEnter(Context& /*ctx*/) {}
    virtual void onUpdate(Context& /*ctx*/, float /*dt*/) {}
    virtual void onExit(Context& /*ctx*/) {}
    virtual bool canTransitionTo(const Context& /*ctx*/, StateEnum /*next*/) const { return true; }
};

/**
 * @brief Lambda-backed state adapter avoiding boilerplate subclasses for simple states.
 */
template <typename Context, typename StateEnum>
class LambdaState final : public IState<Context, StateEnum> {
public:
    using EnterFn = std::function<void(Context&)>;
    using UpdateFn = std::function<void(Context&, float)>;
    using ExitFn = std::function<void(Context&)>;
    using GuardFn = std::function<bool(const Context&, StateEnum)>;

    LambdaState(StateEnum id,
                EnterFn onEnterFn = nullptr,
                UpdateFn onUpdateFn = nullptr,
                ExitFn onExitFn = nullptr,
                GuardFn guardFn = nullptr)
        : id_(id),
          onEnter_(std::move(onEnterFn)),
          onUpdate_(std::move(onUpdateFn)),
          onExit_(std::move(onExitFn)),
          guard_(std::move(guardFn)) {}

    StateEnum stateId() const noexcept override { return id_; }

    void onEnter(Context& ctx) override {
        if (onEnter_) onEnter_(ctx);
    }

    void onUpdate(Context& ctx, float dt) override {
        if (onUpdate_) onUpdate_(ctx, dt);
    }

    void onExit(Context& ctx) override {
        if (onExit_) onExit_(ctx);
    }

    bool canTransitionTo(const Context& ctx, StateEnum next) const override {
        return guard_ ? guard_(ctx, next) : true;
    }

private:
    StateEnum id_;
    EnterFn onEnter_;
    UpdateFn onUpdate_;
    ExitFn onExit_;
    GuardFn guard_;
};

/**
 * @brief Generic Finite State Machine parameterized by Context and StateEnum.
 */
template <typename Context, typename StateEnum>
class GenericStateMachine {
public:
    using StatePtr = std::unique_ptr<IState<Context, StateEnum>>;
    using TransitionCallback = std::function<void(StateEnum from, StateEnum to)>;

    explicit GenericStateMachine(Context& ctx, StateEnum initialPlaceholder = StateEnum{})
        : ctx_(ctx), currentState_(initialPlaceholder) {}

    void registerState(StatePtr state) {
        if (!state) return;
        const StateEnum id = state->stateId();
        states_[id] = std::move(state);
    }

    template <typename StateT, typename... Args>
    void emplaceState(Args&&... args) {
        registerState(std::make_unique<StateT>(std::forward<Args>(args)...));
    }

    void registerLambdaState(StateEnum id,
                             typename LambdaState<Context, StateEnum>::EnterFn onEnterFn = nullptr,
                             typename LambdaState<Context, StateEnum>::UpdateFn onUpdateFn = nullptr,
                             typename LambdaState<Context, StateEnum>::ExitFn onExitFn = nullptr,
                             typename LambdaState<Context, StateEnum>::GuardFn guardFn = nullptr) {
        registerState(std::make_unique<LambdaState<Context, StateEnum>>(
            id, std::move(onEnterFn), std::move(onUpdateFn), std::move(onExitFn), std::move(guardFn)));
    }

    void setTransitionCallback(TransitionCallback cb) {
        onTransition_ = std::move(cb);
    }

    bool start(StateEnum initial) {
        auto it = states_.find(initial);
        if (it == states_.end()) {
            return false;
        }
        started_ = true;
        currentState_ = initial;
        history_.clear();
        history_.push_back(initial);
        it->second->onEnter(ctx_);
        return true;
    }

    bool transitionTo(StateEnum next) {
        auto nextIt = states_.find(next);
        if (nextIt == states_.end()) {
            return false;
        }
        if (!started_) {
            return start(next);
        }
        auto curIt = states_.find(currentState_);
        if (curIt != states_.end() && !curIt->second->canTransitionTo(ctx_, next)) {
            return false;
        }
        const StateEnum prev = currentState_;
        if (curIt != states_.end()) {
            curIt->second->onExit(ctx_);
        }
        currentState_ = next;
        history_.push_back(next);
        if (onTransition_) {
            onTransition_(prev, next);
        }
        nextIt->second->onEnter(ctx_);
        return true;
    }

    void update(float dt) {
        if (!started_) return;
        auto it = states_.find(currentState_);
        if (it != states_.end()) {
            it->second->onUpdate(ctx_, dt);
        }
    }

    StateEnum currentState() const noexcept { return currentState_; }
    void forceState(StateEnum s) noexcept {
        started_ = true;
        currentState_ = s;
    }
    bool isStarted() const noexcept { return started_; }
    const std::vector<StateEnum>& history() const noexcept { return history_; }

private:
    Context& ctx_;
    StateEnum currentState_;
    bool started_ = false;
    std::unordered_map<StateEnum, StatePtr> states_;
    std::vector<StateEnum> history_;
    TransitionCallback onTransition_;
};

} // namespace spire
