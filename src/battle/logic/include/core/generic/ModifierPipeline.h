#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace spire {

enum class ModifierStage : int {
    FlatAdd = 100,
    Multiply = 200,
    PostAdd = 300,
    ClampOverride = 400
};

/**
 * @brief Composable staged value-transformation pipeline.
 *
 * Modifiers are evaluated in ascending (stage, priority) order, with optional runtime
 * predicates on Ctx and an optional trace log for UI breakdowns or debugging.
 */
template <typename ValueT, typename ContextT>
class ModifierPipeline {
public:
    using Predicate = std::function<bool(const ContextT&)>;
    using Transform = std::function<ValueT(ValueT current, const ContextT&)>;

    struct Entry {
        std::string name;
        ModifierStage stage = ModifierStage::FlatAdd;
        int priority = 0;
        Predicate condition;
        Transform apply;
    };

    struct TraceStep {
        std::string name;
        ModifierStage stage;
        ValueT before{};
        ValueT after{};
    };

    ModifierPipeline& add(std::string name,
                          ModifierStage stage,
                          Transform transform,
                          Predicate condition = nullptr,
                          int priority = 0) {
        entries_.push_back(Entry{
            std::move(name),
            stage,
            priority,
            std::move(condition),
            std::move(transform)
        });
        sorted_ = false;
        return *this;
    }

    ModifierPipeline& addFlat(std::string name, ValueT delta, Predicate condition = nullptr, int priority = 0) {
        return add(
            std::move(name),
            ModifierStage::FlatAdd,
            [delta](ValueT cur, const ContextT&) { return cur + delta; },
            std::move(condition),
            priority);
    }

    ModifierPipeline& addMultiplier(std::string name, double factor, Predicate condition = nullptr, int priority = 0) {
        return add(
            std::move(name),
            ModifierStage::Multiply,
            [factor](ValueT cur, const ContextT&) { return static_cast<ValueT>(cur * factor); },
            std::move(condition),
            priority);
    }

    ValueT evaluate(ValueT baseValue, const ContextT& ctx, std::vector<TraceStep>* outTrace = nullptr) const {
        ensureSorted();
        ValueT current = baseValue;
        for (const auto& entry : entries_) {
            if (entry.condition && !entry.condition(ctx)) {
                continue;
            }
            const ValueT before = current;
            current = entry.apply(current, ctx);
            if (outTrace) {
                outTrace->push_back(TraceStep{entry.name, entry.stage, before, current});
            }
        }
        return current;
    }

    void clear() {
        entries_.clear();
        sorted_ = true;
    }

    std::size_t size() const noexcept { return entries_.size(); }

private:
    void ensureSorted() const {
        if (sorted_) return;
        std::stable_sort(entries_.begin(), entries_.end(), [](const Entry& a, const Entry& b) {
            if (static_cast<int>(a.stage) != static_cast<int>(b.stage)) {
                return static_cast<int>(a.stage) < static_cast<int>(b.stage);
            }
            return a.priority < b.priority;
        });
        sorted_ = true;
    }

    mutable std::vector<Entry> entries_;
    mutable bool sorted_ = true;
};

} // namespace spire
