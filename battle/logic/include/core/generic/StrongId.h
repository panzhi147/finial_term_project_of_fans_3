#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

namespace spire {

/**
 * @brief Phantom-typed strong identifier wrapper preventing accidental ID mixing at compile time.
 *
 * Different Tag types produce distinct C++ types (e.g. CardInstanceId vs MonsterInstanceId)
 * with zero runtime overhead over the underlying integer type.
 */
template <typename Tag, typename ValueType = std::uint32_t>
class StrongId {
public:
    using value_type = ValueType;
    using tag_type = Tag;

    constexpr StrongId() noexcept : value_(0) {}
    constexpr explicit StrongId(ValueType value) noexcept : value_(value) {}

    static constexpr StrongId invalid() noexcept { return StrongId(0); }

    constexpr bool isValid() const noexcept { return value_ != 0; }
    constexpr explicit operator bool() const noexcept { return isValid(); }
    constexpr ValueType value() const noexcept { return value_; }

    constexpr bool operator==(const StrongId& other) const noexcept { return value_ == other.value_; }
    constexpr bool operator!=(const StrongId& other) const noexcept { return value_ != other.value_; }
    constexpr bool operator<(const StrongId& other) const noexcept { return value_ < other.value_; }
    constexpr bool operator<=(const StrongId& other) const noexcept { return value_ <= other.value_; }
    constexpr bool operator>(const StrongId& other) const noexcept { return value_ > other.value_; }
    constexpr bool operator>=(const StrongId& other) const noexcept { return value_ >= other.value_; }

private:
    ValueType value_;
};

template <typename Tag, typename ValueType = std::uint32_t>
class IdGenerator {
public:
    using id_type = StrongId<Tag, ValueType>;

    explicit IdGenerator(ValueType startFrom = 1) noexcept : next_(startFrom == 0 ? 1 : startFrom) {}

    id_type next() noexcept {
        if (next_ == 0) {
            ++next_;
        }
        return id_type(next_++);
    }

    ValueType peekNext() const noexcept { return next_; }
    void reset(ValueType startFrom = 1) noexcept { next_ = (startFrom == 0 ? 1 : startFrom); }

private:
    ValueType next_;
};

} // namespace spire

namespace std {
template <typename Tag, typename ValueType>
struct hash<spire::StrongId<Tag, ValueType>> {
    std::size_t operator()(const spire::StrongId<Tag, ValueType>& id) const noexcept {
        return std::hash<ValueType>{}(id.value());
    }
};
} // namespace std
