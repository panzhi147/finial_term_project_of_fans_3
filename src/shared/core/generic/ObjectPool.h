#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace spire {

/**
 * @brief Generic reusable ObjectPool<T> returning RAII handles that recycle on destruction.
 */
template <typename T>
class ObjectPool {
public:
    struct Deleter {
        ObjectPool* pool = nullptr;
        void operator()(T* ptr) const noexcept {
            if (!ptr) return;
            if (pool) {
                pool->recycle(ptr);
            } else {
                delete ptr;
            }
        }
    };

    using PooledHandle = std::unique_ptr<T, Deleter>;

    explicit ObjectPool(std::size_t initialReserve = 0) {
        storage_.reserve(initialReserve);
        freeList_.reserve(initialReserve);
        for (std::size_t i = 0; i < initialReserve; ++i) {
            auto item = std::make_unique<T>();
            freeList_.push_back(item.get());
            storage_.push_back(std::move(item));
        }
    }

    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;

    template <typename ResetFn>
    void setResetHook(ResetFn&& hook) {
        resetHook_ = std::forward<ResetFn>(hook);
    }

    PooledHandle acquire() {
        T* obj = nullptr;
        if (!freeList_.empty()) {
            obj = freeList_.back();
            freeList_.pop_back();
            if (resetHook_) {
                resetHook_(*obj);
            }
        } else {
            auto item = std::make_unique<T>();
            obj = item.get();
            storage_.push_back(std::move(item));
        }
        return PooledHandle(obj, Deleter{this});
    }

    std::size_t totalAllocated() const noexcept { return storage_.size(); }
    std::size_t availableCount() const noexcept { return freeList_.size(); }
    std::size_t activeCount() const noexcept { return storage_.size() - freeList_.size(); }

private:
    void recycle(T* ptr) noexcept {
        freeList_.push_back(ptr);
    }

    std::vector<std::unique_ptr<T>> storage_;
    std::vector<T*> freeList_;
    std::function<void(T&)> resetHook_;
};

} // namespace spire
