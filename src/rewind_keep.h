// What the engine and a game keep of a scene outside the game's memory, for rewind to put back with it: how wide its
// picture is drawn, which of its sprites go where. A file with such state names it once, after its definitions:
//
//   mp_rewind::Keep keep(picture_widest, picture_sides, zooms);
//
// Not for what is set and read within a frame, or only tells one frame's tiles from the last one's: a rewind lands
// between frames, and the frame after it draws the scene new.

#pragma once

#include <atomic>
#include <cstddef>
#include <cstring>
#include <memory>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace mp_rewind {
    class Kept {
    public:
        // A copy of what is there now, and back to one.
        virtual std::shared_ptr<const void> copy() const = 0;
        virtual void put_back(const void* copy) = 0;

        static std::vector<Kept*>& all() {
            static std::vector<Kept*> list;
            return list;
        }

    protected:
        Kept() { all().push_back(this); }
        ~Kept() = default;
        Kept(const Kept&) = delete;
    };

    // One variable: plain data (an array of it too), a container, or an atomic. A copy is shared with the one before
    // it while the variable stays the same, as most do for most of a history.
    template <typename T>
    class KeptOne final : public Kept {
    public:
        explicit KeptOne(T& kept) : kept(kept) {}

        std::shared_ptr<const void> copy() const override {
            if (last == nullptr || !same(*last)) {
                last = take();
            }
            return last;
        }

        void put_back(const void* copy) override {
            const Copy& from = *static_cast<const Copy*>(copy);
            if constexpr (atomic) {
                kept.store(from.value);
            } else if constexpr (plain) {
                std::memcpy(&kept, from.at, sizeof(T));
            } else {
                kept = from.value;
            }
        }

    private:
        template <typename U> struct IsAtomic : std::false_type {};
        template <typename U> struct IsAtomic<std::atomic<U>> : std::true_type {
            using Value = U;
        };
        static constexpr bool atomic = IsAtomic<T>::value;
        static constexpr bool plain = !atomic && std::is_trivially_copyable_v<T>;

        struct Bytes {
            unsigned char at[sizeof(T)];
        };
        template <typename U> struct Whole {
            U value;
        };
        static auto copy_type() {
            if constexpr (atomic) {
                return std::type_identity<Whole<typename IsAtomic<T>::Value>>();
            } else if constexpr (plain) {
                return std::type_identity<Bytes>();
            } else {
                return std::type_identity<Whole<T>>();
            }
        }
        using Copy = typename decltype(copy_type())::type;

        std::shared_ptr<const Copy> take() const {
            if constexpr (atomic) {
                return std::make_shared<const Copy>(Copy{ kept.load() });
            } else if constexpr (plain) {
                std::shared_ptr<Copy> bytes = std::make_shared<Copy>();
                std::memcpy(bytes->at, &kept, sizeof(T));
                return bytes;
            } else {
                return std::make_shared<const Copy>(Copy{ kept });
            }
        }

        // Whether the variable is as `then`; a container whose elements are no plain data counts as changed.
        bool same(const Copy& then) const {
            if constexpr (atomic) {
                return kept.load() == then.value;
            } else if constexpr (plain) {
                return std::memcmp(&kept, then.at, sizeof(T)) == 0;
            } else if constexpr (std::ranges::contiguous_range<const T>) {
                using Each = std::ranges::range_value_t<const T>;
                const size_t size = std::ranges::size(kept);
                if constexpr (std::is_trivially_copyable_v<Each>) {
                    return size == std::ranges::size(then.value) && (size == 0 ||
                        std::memcmp(std::ranges::data(kept), std::ranges::data(then.value), size * sizeof(Each)) == 0);
                } else {
                    return size == 0 && std::ranges::size(then.value) == 0;
                }
            } else {
                return false;
            }
        }

        T& kept;
        mutable std::shared_ptr<const Copy> last;
    };

    template <typename... T>
    class Keep {
    public:
        explicit Keep(T&... each) : kept(each...) {}

    private:
        std::tuple<KeptOne<T>...> kept;
    };
}
