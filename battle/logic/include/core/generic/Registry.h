#pragma once

#include <functional>
#include <memory>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace spire {

/**
 * @brief Generic polymorphic factory registry mapping Key -> Factory(Args...) -> std::unique_ptr<Base>.
 */
template <typename Key, typename Base, typename... Args>
class GenericRegistry {
public:
    using key_type = Key;
    using base_type = Base;
    using factory_type = std::function<std::unique_ptr<Base>(Args...)>;

    bool registerFactory(const Key& key, factory_type factory) {
        auto [it, inserted] = factories_.emplace(key, std::move(factory));
        if (!inserted) {
            it->second = std::move(factory);
        }
        return inserted;
    }

    template <typename Derived>
    bool registerType(const Key& key) {
        static_assert(std::is_base_of_v<Base, Derived>, "Derived must inherit from Base");
        static_assert(std::is_constructible_v<Derived, Args...>, "Derived must be constructible with Args...");
        return registerFactory(key, [](Args... args) -> std::unique_ptr<Base> {
            return std::make_unique<Derived>(std::forward<Args>(args)...);
        });
    }

    bool contains(const Key& key) const {
        return factories_.find(key) != factories_.end();
    }

    std::unique_ptr<Base> create(const Key& key, Args... args) const {
        auto it = factories_.find(key);
        if (it == factories_.end() || !it->second) {
            return nullptr;
        }
        return it->second(std::forward<Args>(args)...);
    }

    std::vector<Key> keys() const {
        std::vector<Key> out;
        out.reserve(factories_.size());
        for (const auto& kv : factories_) {
            out.push_back(kv.first);
        }
        return out;
    }

    std::size_t size() const noexcept { return factories_.size(); }
    void clear() { factories_.clear(); }

private:
    std::unordered_map<Key, factory_type> factories_;
};

/**
 * @brief Optional CRTP helper for static/self-registration into a GenericRegistry.
 */
template <typename RegistryT, typename Derived>
struct AutoRegistrar {
    explicit AutoRegistrar(RegistryT& registry, const typename RegistryT::key_type& key) {
        registry.template registerType<Derived>(key);
    }
};

} // namespace spire
