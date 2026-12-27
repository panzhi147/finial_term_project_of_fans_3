#pragma once

#include <cstddef>
#include <deque>
#include <memory>
#include <string>
#include <utility>

namespace spire {

/**
 * @brief Base interface for queued actions in ActionPipeline.
 */
template <typename ContextT>
class IAction {
public:
    virtual ~IAction() = default;
    virtual const char* typeName() const noexcept = 0;
    virtual void execute(ContextT& ctx) = 0;
    virtual float visualDelay() const noexcept { return 0.12f; }
};

/**
 * @brief CRTP base class for concrete actions providing static typeName() reflection.
 */
template <typename Derived, typename ContextT>
class ActionBase : public IAction<ContextT> {
public:
    const char* typeName() const noexcept override {
        return Derived::StaticTypeName();
    }
};

/**
 * @brief Dual-ended action queue mirroring Slay the Spire's GameActionManager.
 *
 * - addToBottom() appends sequential follow-up actions to the tail.
 * - addToTop() prepends reactive trigger actions to the front (processed before remaining queue items).
 */
template <typename ContextT>
class ActionPipeline {
public:
    using ActionPtr = std::unique_ptr<IAction<ContextT>>;

    void addToBottom(ActionPtr action) {
        if (action) {
            queue_.push_back(std::move(action));
        }
    }

    void addToTop(ActionPtr action) {
        if (action) {
            queue_.push_front(std::move(action));
        }
    }

    template <typename ActionT, typename... Args>
    void emplaceBottom(Args&&... args) {
        addToBottom(std::make_unique<ActionT>(std::forward<Args>(args)...));
    }

    template <typename ActionT, typename... Args>
    void emplaceTop(Args&&... args) {
        addToTop(std::make_unique<ActionT>(std::forward<Args>(args)...));
    }

    bool stepOne(ContextT& ctx, float* outVisualDelay = nullptr, std::string* outActionName = nullptr) {
        if (queue_.empty()) {
            return false;
        }
        ActionPtr current = std::move(queue_.front());
        queue_.pop_front();
        if (outVisualDelay) {
            *outVisualDelay = current->visualDelay();
        }
        if (outActionName) {
            *outActionName = current->typeName();
        }
        current->execute(ctx);
        return true;
    }

    std::size_t runUntilIdle(ContextT& ctx, std::size_t maxSteps = 4096) {
        std::size_t count = 0;
        while (!queue_.empty() && count < maxSteps) {
            stepOne(ctx);
            ++count;
        }
        return count;
    }

    bool isIdle() const noexcept { return queue_.empty(); }
    std::size_t pendingCount() const noexcept { return queue_.size(); }
    void clear() { queue_.clear(); }

private:
    std::deque<ActionPtr> queue_;
};

} // namespace spire
