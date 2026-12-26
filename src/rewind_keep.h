// What the engine and a game keep of a scene outside the game's memory, for rewind to put back with it: how wide its
// picture is drawn, which of its sprites go where. A file with such state names it once, after its definitions:
//
//   mp_rewind::Keep keep(picture_widest, picture_sides, zooms);
//
// Not for what is set and read within a frame, or only tells one frame's tiles from the last one's: a rewind lands
// between frames, and the frame after it draws the scene new.

#pragma once

#include <cstring>
#include <memory>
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

    // One variable, a container or plain data (an array of it too).
    template <typename T>
    class KeptOne final : public Kept {
    public:
        explicit KeptOne(T& kept) : kept(kept) {}

        std::shared_ptr<const void> copy() const override {
            if constexpr (std::is_trivially_copyable_v<T>) {
                std::shared_ptr<Bytes> bytes = std::make_shared<Bytes>();
                std::memcpy(bytes->at, &kept, sizeof(T));
                return bytes;
            } else {
                return std::make_shared<const T>(kept);
            }
        }

        void put_back(const void* copy) override {
            if constexpr (std::is_trivially_copyable_v<T>) {
                std::memcpy(&kept, static_cast<const Bytes*>(copy)->at, sizeof(T));
            } else {
                kept = *static_cast<const T*>(copy);
            }
        }

    private:
        struct Bytes {
            unsigned char at[sizeof(T)];
        };
        T& kept;
    };

    template <typename... T>
    class Keep {
    public:
        explicit Keep(T&... each) : kept(each...) {}

    private:
        std::tuple<KeptOne<T>...> kept;
    };
}
