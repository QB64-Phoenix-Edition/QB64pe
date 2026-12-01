#pragma once

#include <array>
#include <atomic>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <type_traits>
#include <utility>

/// @brief A fixed-capacity, lock-free single-producer single-consumer ring buffer.
/// @tparam T Element type. Must be trivially copyable if OverwriteOnFull is true.
/// @tparam Capacity Must be a power of two and >= 2.
/// @tparam OverwriteOnFull
///   false: Push fails when the buffer is full. Head is owned by the producer and tail by
///          the consumer. Peek functions return pointers into the buffer.
///   true:  Push discards the oldest element when full.
template <typename T, std::size_t Capacity, bool OverwriteOnFull = false> class RingBuffer {
    static_assert(Capacity >= 2, "Capacity must be >= 2");
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");
    static_assert(!OverwriteOnFull || std::is_trivially_copyable_v<T>, "OverwriteOnFull requires trivially copyable T");

    static constexpr std::size_t Mask = Capacity - 1;

    // GCC (and Clang, which also defines __GNUC__) warn that this constant is ABI-unstable.
#if defined(__cpp_lib_hardware_interference_size) && !defined(__GNUC__)
    static constexpr std::size_t CacheLineSize = std::hardware_destructive_interference_size;
#else
    static constexpr std::size_t CacheLineSize = 64;
#endif

    struct alignas(CacheLineSize) AtomicIndex {
        std::atomic<std::size_t> value{0};
    };

    using SlotWord = std::conditional_t<sizeof(T) % sizeof(std::size_t) == 0, std::size_t,
                                        std::conditional_t<sizeof(T) % sizeof(std::uint32_t) == 0, std::uint32_t,
                                                           std::conditional_t<sizeof(T) % sizeof(std::uint16_t) == 0, std::uint16_t, unsigned char>>>;

    static constexpr std::size_t WordsPerSlot = sizeof(T) / sizeof(SlotWord);
    using WordArray = std::array<SlotWord, WordsPerSlot>;

    struct alignas(std::atomic_ref<SlotWord>::required_alignment) AtomicSlot {
        SlotWord words[WordsPerSlot]{};
    };

    static_assert(!OverwriteOnFull || std::atomic_ref<SlotWord>::is_always_lock_free, "Slot word type must be lock-free");
    static_assert(!OverwriteOnFull || sizeof(WordArray) == sizeof(T), "Unexpected padding in WordArray");

    using Storage = std::conditional_t<OverwriteOnFull, AtomicSlot, T>;

  public:
    RingBuffer() : buffer(std::make_unique<Storage[]>(Capacity)) {}

    RingBuffer(const RingBuffer &) = delete;
    RingBuffer &operator=(const RingBuffer &) = delete;
    RingBuffer(RingBuffer &&) = delete;
    RingBuffer &operator=(RingBuffer &&) = delete;

    [[nodiscard]]
    static constexpr std::size_t GetCapacity() noexcept {
        return Capacity;
    }

    template <typename U>
    [[nodiscard("`Push` can fail when `OverwriteOnFull` is false — check the return value")]]
    bool Push(U &&value) noexcept(std::is_nothrow_assignable_v<T &, U &&>)
    requires(!OverwriteOnFull)
    {
        const auto headIndex = head.value.load(std::memory_order_relaxed);
        const auto tailIndex = tail.value.load(std::memory_order_acquire);

        if (headIndex - tailIndex == Capacity) {
            return false;
        }

        buffer[ToSlot(headIndex)] = std::forward<U>(value);
        head.value.store(headIndex + 1, std::memory_order_release);
        return true;
    }

    template <typename U>
    bool Push(U &&value) noexcept(std::is_nothrow_constructible_v<T, U &&>)
    requires(OverwriteOnFull && std::constructible_from<T, U &&>)
    {
        const T item(std::forward<U>(value));

        const auto headIndex = head.value.load(std::memory_order_relaxed);
        auto tailIndex = tail.value.load(std::memory_order_acquire);

        if (headIndex - tailIndex == Capacity) {
            if (tail.value.compare_exchange_strong(tailIndex, tailIndex + 1, std::memory_order_acq_rel, std::memory_order_acquire)) {
                std::atomic_thread_fence(std::memory_order_release);
            }
        }

        StoreWords(buffer[ToSlot(headIndex)], item);
        head.value.store(headIndex + 1, std::memory_order_release);
        return true;
    }

    template <typename U>
    [[nodiscard("`TryPush` can fail if the buffer is full — check the return value")]]
    bool TryPush(U &&value) noexcept(std::is_nothrow_constructible_v<T, U &&>)
    requires(OverwriteOnFull && std::constructible_from<T, U &&>)
    {
        const T item(std::forward<U>(value));

        const auto headIndex = head.value.load(std::memory_order_relaxed);
        const auto tailIndex = tail.value.load(std::memory_order_acquire);

        if (headIndex - tailIndex == Capacity) {
            return false;
        }

        StoreWords(buffer[ToSlot(headIndex)], item);
        head.value.store(headIndex + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]]
    bool Pop(T &out) noexcept(std::is_nothrow_move_assignable_v<T>)
    requires(!OverwriteOnFull)
    {
        const auto tailIndex = tail.value.load(std::memory_order_relaxed);

        if (tailIndex == head.value.load(std::memory_order_acquire)) {
            return false;
        }

        out = std::move(buffer[ToSlot(tailIndex)]);
        tail.value.store(tailIndex + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]]
    bool Pop(T &out) noexcept
    requires(OverwriteOnFull)
    {
        auto tailIndex = tail.value.load(std::memory_order_acquire);

        for (;;) {
            const auto headIndex = head.value.load(std::memory_order_acquire);
            if (tailIndex == headIndex) {
                return false;
            }

            const WordArray words = LoadWords(buffer[ToSlot(tailIndex)]);

            if (tail.value.compare_exchange_weak(tailIndex, tailIndex + 1, std::memory_order_release, std::memory_order_acquire)) {
                out = std::bit_cast<T>(words);
                return true;
            }
        }
    }

    [[nodiscard]]
    const T *PeekFront() const noexcept
    requires(!OverwriteOnFull)
    {
        const auto tailIndex = tail.value.load(std::memory_order_relaxed);
        if (tailIndex == head.value.load(std::memory_order_acquire)) {
            return nullptr;
        }
        return &buffer[ToSlot(tailIndex)];
    }

    [[nodiscard]]
    T *PeekFront() noexcept
    requires(!OverwriteOnFull)
    {
        const auto tailIndex = tail.value.load(std::memory_order_relaxed);
        if (tailIndex == head.value.load(std::memory_order_acquire)) {
            return nullptr;
        }
        return &buffer[ToSlot(tailIndex)];
    }

    [[nodiscard]]
    std::optional<T> PeekFront() const noexcept
    requires(OverwriteOnFull)
    {
        for (;;) {
            const auto tailIndex = tail.value.load(std::memory_order_acquire);
            const auto headIndex = head.value.load(std::memory_order_acquire);
            if (tailIndex == headIndex) {
                return std::nullopt;
            }

            const WordArray words = LoadWords(buffer[ToSlot(tailIndex)]);

            std::atomic_thread_fence(std::memory_order_acquire);
            if (tail.value.load(std::memory_order_relaxed) == tailIndex) {
                return std::bit_cast<T>(words);
            }
        }
    }

    [[nodiscard]]
    const T *PeekBack() const noexcept
    requires(!OverwriteOnFull)
    {
        const auto headIndex = head.value.load(std::memory_order_acquire);
        if (headIndex == tail.value.load(std::memory_order_relaxed)) {
            return nullptr;
        }
        return &buffer[ToSlot(headIndex - 1)];
    }

    [[nodiscard]]
    T *PeekBack() noexcept
    requires(!OverwriteOnFull)
    {
        const auto headIndex = head.value.load(std::memory_order_acquire);
        if (headIndex == tail.value.load(std::memory_order_relaxed)) {
            return nullptr;
        }
        return &buffer[ToSlot(headIndex - 1)];
    }

    [[nodiscard]]
    std::optional<T> PeekBack() const noexcept
    requires(OverwriteOnFull)
    {
        for (;;) {
            const auto tailIndex = tail.value.load(std::memory_order_acquire);
            const auto headIndex = head.value.load(std::memory_order_acquire);
            if (tailIndex == headIndex) {
                return std::nullopt;
            }

            const WordArray words = LoadWords(buffer[ToSlot(headIndex - 1)]);

            std::atomic_thread_fence(std::memory_order_acquire);
            if (tail.value.load(std::memory_order_relaxed) == tailIndex) {
                return std::bit_cast<T>(words);
            }
        }
    }

    void Clear() noexcept {
        const auto headIndex = head.value.load(std::memory_order_acquire);

        if constexpr (OverwriteOnFull) {
            using Diff = std::make_signed_t<std::size_t>;
            auto tailIndex = tail.value.load(std::memory_order_relaxed);
            while (static_cast<Diff>(headIndex - tailIndex) > 0 &&
                   !tail.value.compare_exchange_weak(tailIndex, headIndex, std::memory_order_release, std::memory_order_relaxed)) {
            }
        } else {
            tail.value.store(headIndex, std::memory_order_release);
        }
    }

    [[nodiscard]]
    std::size_t GetSize() const noexcept {
        const auto tailIndex = tail.value.load(std::memory_order_acquire);
        const auto headIndex = head.value.load(std::memory_order_acquire);
        const auto size = headIndex - tailIndex;

        return size > Capacity ? Capacity : size;
    }

    [[nodiscard]]
    bool IsEmpty() const noexcept {
        return GetSize() == 0;
    }

    [[nodiscard]]
    bool IsFull() const noexcept {
        return GetSize() == Capacity;
    }

  private:
    static constexpr std::size_t ToSlot(std::size_t index) noexcept {
        return index & Mask;
    }

    static void StoreWords(AtomicSlot &slot, const T &value) noexcept {
        WordArray words;
        std::memcpy(words.data(), std::addressof(value), sizeof(T));
        for (std::size_t i = 0; i < WordsPerSlot; ++i) {
            std::atomic_ref<SlotWord>(slot.words[i]).store(words[i], std::memory_order_relaxed);
        }
    }

    static WordArray LoadWords(AtomicSlot &slot) noexcept {
        WordArray words;
        for (std::size_t i = 0; i < WordsPerSlot; ++i) {
            words[i] = std::atomic_ref<SlotWord>(slot.words[i]).load(std::memory_order_relaxed);
        }
        return words;
    }

    AtomicIndex head;
    AtomicIndex tail;

    std::unique_ptr<Storage[]> buffer;
};
