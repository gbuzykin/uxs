#include "uxs/guid.h"

#include <atomic>
#include <mutex>
#include <random>

using namespace uxs;

namespace {

class spin_mutex {
 public:
    void lock() {
        while (flag_.test_and_set(std::memory_order_acquire)) {}
    }
    void unlock() { flag_.clear(std::memory_order_release); }

 private:
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
};

struct random_generator {
    std::default_random_engine generator;
    std::uniform_int_distribution<std::uint64_t> distribution;

    explicit random_generator(std::seed_seq& seed)
        : generator(seed), distribution(0, std::numeric_limits<std::uint64_t>::max()) {}

    std::uint64_t operator()() { return distribution(generator); }

    static guid::data64_t generate() {
        static bool is_initialized = false;
        static UXS_CONSTINIT spin_mutex lock;
        alignas(std::alignment_of<random_generator>::value) static std::uint8_t v[sizeof(random_generator)];

        std::lock_guard<spin_mutex> lk(lock);

        if (!is_initialized) {
            static_assert(std::is_trivially_destructible<random_generator>::value,
                          "random_generator must be trivially destructible");
            std::random_device rd;
            std::seed_seq seed{rd(), rd(), rd(), rd(), rd()};
            ::new (&v) random_generator(seed);
            is_initialized = true;
        }

        auto& generator = *reinterpret_cast<random_generator*>(&v);
        return {generator(), generator()};
    }
};

}  // namespace

guid guid::generate() {
    guid id(random_generator::generate());

    // set version: must be 0b0100xxxxxxxxxxxx
    id.layout.w[1] = (id.layout.w[1] & 0x0fff) | 0x4000;
    // set variant: must be 0b10xxxxxx
    id.layout.b[0] = (id.layout.b[0] & 0x3f) | 0x80;

    return id;
}
