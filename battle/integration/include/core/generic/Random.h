#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

namespace spire {

/**
 * @brief Deterministic Xoshiro256** PRNG stream seeded via SplitMix64.
 */
class RngStream {
public:
    RngStream() noexcept : RngStream(0x5EED123456789ABCULL) {}
    explicit RngStream(std::uint64_t seed) noexcept {
        reseed(seed);
    }

    void reseed(std::uint64_t seed) noexcept {
        std::uint64_t z = seed + 0x9E3779B97F4A7C15ULL;
        for (int i = 0; i < 4; ++i) {
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            state_[i] = z ^ (z >> 31);
            z += 0x9E3779B97F4A7C15ULL;
        }
        calls_ = 0;
    }

    std::uint64_t nextU64() noexcept {
        const std::uint64_t result = rotl(state_[1] * 5ULL, 7) * 9ULL;
        const std::uint64_t t = state_[1] << 17;
        state_[2] ^= state_[0];
        state_[3] ^= state_[1];
        state_[1] ^= state_[2];
        state_[0] ^= state_[3];
        state_[2] ^= t;
        state_[3] = rotl(state_[3], 45);
        ++calls_;
        return result;
    }

    // Inclusive integer range [minVal, maxVal].
    int nextInt(int minVal, int maxVal) noexcept {
        if (minVal >= maxVal) return minVal;
        const std::uint64_t span = static_cast<std::uint64_t>(maxVal - minVal) + 1ULL;
        return minVal + static_cast<int>(nextU64() % span);
    }

    // Double in [0.0, 1.0).
    double nextDouble() noexcept {
        return static_cast<double>(nextU64() >> 11) * (1.0 / 9007199254740992.0);
    }

    float nextFloat(float minVal = 0.0f, float maxVal = 1.0f) noexcept {
        return minVal + static_cast<float>(nextDouble()) * (maxVal - minVal);
    }

    bool chance(double probability) noexcept {
        return nextDouble() < probability;
    }

    template <typename Container>
    void shuffle(Container& c) noexcept {
        if (c.size() <= 1) return;
        for (std::size_t i = c.size() - 1; i > 0; --i) {
            const std::size_t j = static_cast<std::size_t>(nextU64() % (i + 1));
            std::swap(c[i], c[j]);
        }
    }

    template <typename T>
    const T& pickOne(const std::vector<T>& items) noexcept {
        const std::size_t idx = static_cast<std::size_t>(nextU64() % items.size());
        return items[idx];
    }

    template <typename T, typename WeightFn>
    const T* pickWeighted(const std::vector<T>& items, WeightFn&& weightOf) noexcept {
        if (items.empty()) return nullptr;
        double total = 0.0;
        for (const auto& item : items) {
            const double w = static_cast<double>(weightOf(item));
            if (w > 0.0) total += w;
        }
        if (total <= 0.0) {
            return &items[0];
        }
        double roll = nextDouble() * total;
        for (const auto& item : items) {
            const double w = static_cast<double>(weightOf(item));
            if (w <= 0.0) continue;
            if (roll < w) {
                return &item;
            }
            roll -= w;
        }
        return &items.back();
    }

    std::uint64_t callCount() const noexcept { return calls_; }
    const std::array<std::uint64_t, 4>& rawState() const noexcept { return state_; }
    void setRawState(const std::array<std::uint64_t, 4>& st, std::uint64_t calls) noexcept {
        state_ = st;
        calls_ = calls;
    }

private:
    static constexpr std::uint64_t rotl(std::uint64_t x, int k) noexcept {
        return (x << k) | (x >> (64 - k));
    }

    std::array<std::uint64_t, 4> state_{};
    std::uint64_t calls_ = 0;
};

enum class RngChannel : std::size_t {
    Map = 0,
    Monster,
    Card,
    Relic,
    Potion,
    Shop,
    Event,
    Shuffle,
    CombatAI,
    Count
};

/**
 * @brief Scoped deterministic RNG managing independent named streams per subsystem.
 */
class ScopedRng {
public:
    explicit ScopedRng(std::uint64_t masterSeed = 20261208ULL) noexcept {
        reseed(masterSeed);
    }

    void reseed(std::uint64_t masterSeed) noexcept {
        masterSeed_ = masterSeed;
        for (std::size_t i = 0; i < streams_.size(); ++i) {
            const std::uint64_t salt = 0x9E3779B97F4A7C15ULL * (i + 1ULL);
            streams_[i].reseed(masterSeed ^ salt);
        }
    }

    RngStream& stream(RngChannel ch) noexcept {
        return streams_[static_cast<std::size_t>(ch)];
    }

    const RngStream& stream(RngChannel ch) const noexcept {
        return streams_[static_cast<std::size_t>(ch)];
    }

    std::uint64_t masterSeed() const noexcept { return masterSeed_; }

private:
    std::uint64_t masterSeed_ = 0;
    std::array<RngStream, static_cast<std::size_t>(RngChannel::Count)> streams_{};
};

class SeedCodec {
public:
    static bool parseSeedString(const std::string& raw, std::uint64_t& outSeed) noexcept {
        std::size_t a = 0;
        std::size_t b = raw.size();
        while (a < b && std::isspace(static_cast<unsigned char>(raw[a]))) ++a;
        while (b > a && std::isspace(static_cast<unsigned char>(raw[b - 1]))) --b;
        if (a >= b) return false;

        const std::string s = raw.substr(a, b - a);
        bool allDigits = !s.empty();
        for (char ch : s) {
            if (!std::isdigit(static_cast<unsigned char>(ch))) {
                allDigits = false;
                break;
            }
        }
        if (allDigits && s.size() <= 19) {
            std::uint64_t val = 0;
            bool ok = true;
            for (char ch : s) {
                const std::uint64_t d = static_cast<std::uint64_t>(ch - '0');
                if (val > (UINT64_MAX - d) / 10ULL) {
                    ok = false;
                    break;
                }
                val = val * 10ULL + d;
            }
            if (ok) {
                outSeed = val;
                return true;
            }
        }

        // Deterministic case-insensitive FNV-1a 64-bit hash mapped to 32-bit positive range
        std::uint64_t h = 14695981039346656037ULL;
        for (char ch : s) {
            const unsigned char uc = static_cast<unsigned char>(std::toupper(static_cast<unsigned char>(ch)));
            h ^= static_cast<std::uint64_t>(uc);
            h *= 1099511628211ULL;
        }
        h &= 0xFFFFFFFFULL;
        outSeed = (h == 0ULL) ? 1ULL : h;
        return true;
    }
};

} // namespace spire
