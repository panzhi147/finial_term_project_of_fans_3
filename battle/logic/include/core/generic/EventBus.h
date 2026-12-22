#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace spire {

/**
 * @brief Lightweight RTTI-free compile-time/static type ID generator per domain tag.
 */
template <typename DomainTag>
class TypeId {
public:
    template <typename T>
    static std::uint32_t id() noexcept {
        static const std::uint32_t value = counter()++;
        return value;
    }

private:
    static std::uint32_t& counter() noexcept {
        static std::uint32_t seq = 1;
        return seq;
    }
};

/**
 * @brief Strongly-typed publish/subscribe EventBus with RAII ScopedSubscription and deferred queue.
 */
class TypedEventBus {
public:
    using SubscriptionToken = std::uint64_t;

    class ScopedSubscription {
    public:
        ScopedSubscription() noexcept = default;
        ScopedSubscription(TypedEventBus* bus, std::uint32_t typeId, SubscriptionToken token) noexcept
            : bus_(bus), typeId_(typeId), token_(token) {}

        ScopedSubscription(const ScopedSubscription&) = delete;
        ScopedSubscription& operator=(const ScopedSubscription&) = delete;

        ScopedSubscription(ScopedSubscription&& other) noexcept
            : bus_(other.bus_), typeId_(other.typeId_), token_(other.token_) {
            other.bus_ = nullptr;
            other.token_ = 0;
        }

        ScopedSubscription& operator=(ScopedSubscription&& other) noexcept {
            if (this != &other) {
                reset();
                bus_ = other.bus_;
                typeId_ = other.typeId_;
                token_ = other.token_;
                other.bus_ = nullptr;
                other.token_ = 0;
            }
            return *this;
        }

        ~ScopedSubscription() { reset(); }

        void reset() noexcept {
            if (bus_ && token_ != 0) {
                bus_->unsubscribe(typeId_, token_);
            }
            bus_ = nullptr;
            typeId_ = 0;
            token_ = 0;
        }

        explicit operator bool() const noexcept { return bus_ != nullptr && token_ != 0; }

    private:
        TypedEventBus* bus_ = nullptr;
        std::uint32_t typeId_ = 0;
        SubscriptionToken token_ = 0;
    };

    TypedEventBus() = default;
    ~TypedEventBus() = default;

    TypedEventBus(const TypedEventBus&) = delete;
    TypedEventBus& operator=(const TypedEventBus&) = delete;

    template <typename EventT, typename Handler>
    [[nodiscard]] ScopedSubscription subscribe(Handler&& handler) {
        using CleanEvent = std::decay_t<EventT>;
        const std::uint32_t tid = TypeId<TypedEventBus>::id<CleanEvent>();
        const SubscriptionToken token = nextToken_++;
        auto fn = std::function<void(const CleanEvent&)>(std::forward<Handler>(handler));
        subscribers_[tid].push_back(SubscriberEntry{
            token,
            false,
            [fn = std::move(fn)](const void* payload) {
                fn(*static_cast<const CleanEvent*>(payload));
            }
        });
        return ScopedSubscription(this, tid, token);
    }

    template <typename EventT>
    void publish(const EventT& event) {
        using CleanEvent = std::decay_t<EventT>;
        const std::uint32_t tid = TypeId<TypedEventBus>::id<CleanEvent>();
        auto it = subscribers_.find(tid);
        if (it == subscribers_.end()) {
            return;
        }
        ++dispatchDepth_;
        // Iterate by index so newly added handlers or unsubscriptions during dispatch remain memory-safe.
        auto& list = it->second;
        const std::size_t initialCount = list.size();
        for (std::size_t i = 0; i < initialCount && i < list.size(); ++i) {
            if (!list[i].removed && list[i].callback) {
                list[i].callback(&event);
            }
        }
        --dispatchDepth_;
        if (dispatchDepth_ == 0) {
            compactSubscribers();
        }
    }

    template <typename EventT>
    void queue(EventT event) {
        queuedEvents_.push_back([this, ev = std::move(event)]() {
            this->publish(ev);
        });
    }

    void dispatchQueued() {
        // Move out so handlers can queue follow-up events cleanly.
        while (!queuedEvents_.empty()) {
            auto batch = std::move(queuedEvents_);
            queuedEvents_.clear();
            for (auto& fn : batch) {
                fn();
            }
        }
    }

    void clear() {
        subscribers_.clear();
        queuedEvents_.clear();
        dirtyTypes_.clear();
    }

private:
    struct SubscriberEntry {
        SubscriptionToken token = 0;
        bool removed = false;
        std::function<void(const void*)> callback;
    };

    void unsubscribe(std::uint32_t typeId, SubscriptionToken token) {
        auto it = subscribers_.find(typeId);
        if (it == subscribers_.end()) {
            return;
        }
        auto& list = it->second;
        if (dispatchDepth_ > 0) {
            for (auto& entry : list) {
                if (entry.token == token) {
                    entry.removed = true;
                    dirtyTypes_.push_back(typeId);
                    break;
                }
            }
        } else {
            list.erase(
                std::remove_if(list.begin(), list.end(),
                               [token](const SubscriberEntry& e) { return e.token == token; }),
                list.end());
        }
    }

    void compactSubscribers() {
        if (dirtyTypes_.empty()) {
            return;
        }
        for (std::uint32_t tid : dirtyTypes_) {
            auto it = subscribers_.find(tid);
            if (it != subscribers_.end()) {
                auto& list = it->second;
                list.erase(
                    std::remove_if(list.begin(), list.end(),
                                   [](const SubscriberEntry& e) { return e.removed; }),
                    list.end());
            }
        }
        dirtyTypes_.clear();
    }

    std::unordered_map<std::uint32_t, std::vector<SubscriberEntry>> subscribers_;
    std::vector<std::function<void()>> queuedEvents_;
    std::vector<std::uint32_t> dirtyTypes_;
    SubscriptionToken nextToken_ = 1;
    int dispatchDepth_ = 0;
};

} // namespace spire
