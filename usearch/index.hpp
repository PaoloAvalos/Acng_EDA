/**
 *  @file       index.hpp
 *  @author     Ash Vardanian
 *  @brief      Single-header Vector Search engine.
 *  @date       April 26, 2023
 */
#ifndef UNUM_USEARCH_HPP
#define UNUM_USEARCH_HPP

#define USEARCH_VERSION_MAJOR 2
#define USEARCH_VERSION_MINOR 24
#define USEARCH_VERSION_PATCH 0

// Inferring C++ version
// https://stackoverflow.com/a/61552074
#if ((defined(_MSVC_LANG) && _MSVC_LANG >= 201703L) || __cplusplus >= 201703L)
#define USEARCH_DEFINED_CPP17
#endif
#if ((defined(_MSVC_LANG) && _MSVC_LANG >= 202002L) || __cplusplus >= 202002L)
#define USEARCH_DEFINED_CPP20
#endif

// Inferring target OS: Windows, MacOS, or Linux
#if defined(WIN32) || defined(_WIN32) || defined(__WIN32__) || defined(__NT__)
#define USEARCH_DEFINED_WINDOWS
#elif defined(__APPLE__) && defined(__MACH__)
#define USEARCH_DEFINED_APPLE
#elif defined(__linux__)
#define USEARCH_DEFINED_LINUX
#if defined(__ANDROID_API__)
#define USEARCH_DEFINED_ANDROID
#endif
#endif

// Inferring the compiler: Clang vs GCC
#if defined(__clang__)
#define USEARCH_DEFINED_CLANG
#elif defined(__GNUC__)
#define USEARCH_DEFINED_GCC
#endif

// The `#pragma region` and `#pragma endregion` are not supported by GCC 12 and older.
// But they are supported by GCC 13, all recent Clang versions, and MSVC.
#if defined(__GNUC__) && ((__GNUC__ > 13) || (__GNUC__ == 13 && __GNUC_MINOR__ >= 0))
#define USEARCH_USE_PRAGMA_REGION
#elif defined(__clang__) || defined(_MSC_VER)
#define USEARCH_USE_PRAGMA_REGION
#endif

// Inferring hardware architecture: x86 vs Arm
#if defined(__x86_64__)
#define USEARCH_DEFINED_X86
#elif defined(__aarch64__)
#define USEARCH_DEFINED_ARM
#endif

// Inferring hardware bitness: 32 vs 64
// Using compiler predefined macros for is technically safer than including `<cstdint>` and
// using the commonly advised `UINTPTR_MAX` trick, as that constant is optional in standard C/C++.
// https://stackoverflow.com/a/5273354
// https://en.cppreference.com/w/cpp/types/integer.html
#if defined(_WIN64) || defined(__LP64__) || defined(__x86_64__) || defined(__aarch64__) || defined(__powerpc64__)
#define USEARCH_64BIT_ENV
#else
#define USEARCH_32BIT_ENV
#endif

#if !defined(USEARCH_USE_OPENMP)
#define USEARCH_USE_OPENMP 0
#endif

// OS-specific includes
#if defined(USEARCH_DEFINED_WINDOWS)
#define _USE_MATH_DEFINES
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <sys/stat.h> // `fstat` for file size
#undef NOMINMAX
#undef _USE_MATH_DEFINES
#else
#include <fcntl.h>    // `fallocate`
#include <stdlib.h>   // `posix_memalign`
#include <sys/mman.h> // `mmap`
#include <sys/stat.h> // `fstat` for file size
#include <unistd.h>   // `open`, `close`
#endif

// STL includes
#include <algorithm> // `std::sort_heap`
#include <atomic>    // `std::atomic`
#include <bitset>    // `std::bitset`
#include <climits>   // `CHAR_BIT`
#include <cmath>     // `std::sqrt`
#include <cstring>   // `std::memset`
#include <iterator>  // `std::reverse_iterator`
#include <mutex>     // `std::unique_lock` - replacement candidate
#include <random>    // `std::default_random_engine` - replacement candidate
#include <stdexcept> // `std::runtime_exception`
#include <thread>    // `std::thread`
#include <utility>   // `std::pair`
#include <vector>

// Helper macros for concatenation and stringification
#define usearch_concat_helper_m(a, b) a##b
#define usearch_concat_m(a, b) usearch_concat_helper_m(a, b)
#define usearch_stringify_helper_m(x) #x
#define usearch_stringify_m(x) usearch_stringify_helper_m(x)

// Prefetching
#if defined(USEARCH_DEFINED_GCC)
// https://gcc.gnu.org/onlinedocs/gcc/Other-Builtins.html
// Zero means we are only going to read from that memory.
// Three means high temporal locality and suggests to keep
// the data in all layers of cache.
#define usearch_prefetch_m(ptr) __builtin_prefetch((void *)(ptr), 0, 3)
#elif defined(USEARCH_DEFINED_X86)
#define usearch_prefetch_m(ptr) _mm_prefetch((void *)(ptr), _MM_HINT_T0)
#else
#define usearch_prefetch_m(ptr)
#endif

// Function profiling
#if defined(usearch_defined_x86)
#define usearch_profiled_m __attribute__((noinline))
#define usearch_profile_name_m(name)                                                                              \
    __asm__ volatile(".globl " usearch_stringify_m(usearch_concat_m(name, __COUNTER__)) "\n" usearch_stringify_m( \
        usearch_concat_m(name, __COUNTER__)) ":")
#elif defined(usearch_defined_arm)
#define usearch_profiled_m __attribute__((noinline))
#define usearch_profile_name_m(name)                                                                               \
    __asm__ volatile(".global " usearch_stringify_m(usearch_concat_m(name, __COUNTER__)) "\n" usearch_stringify_m( \
        usearch_concat_m(name, __COUNTER__)) ":")
#else
#define usearch_profiled_m
#define usearch_profile_name_m(name)
#endif

// Alignment
#if defined(USEARCH_DEFINED_WINDOWS)
#define usearch_pack_m
#define usearch_align_m __declspec(align(64))
#else
#define usearch_pack_m __attribute__((packed))
#define usearch_align_m __attribute__((aligned(64)))
#endif

// Debugging
#if defined(NDEBUG)
#define usearch_assert_m(must_be_true, message)
#define usearch_noexcept_m noexcept
#else
#define usearch_assert_m(must_be_true, message) \
    if (!(must_be_true))                        \
    {                                           \
        usearch_raise_runtime_error(message);   \
    }
#define usearch_noexcept_m
#endif

extern "C"
{
    /// @brief  Helper function to simplify debugging - trace just one symbol - `usearch_raise_runtime_error`.
    ///         Assuming the `extern C` block, the name won't be mangled.
    inline static void usearch_raise_runtime_error(char const *message)
    {
        // On Windows we compile with `/EHc` flag, which specifies that functions
        // with C linkage do not throw C++ exceptions.
#if !defined(__cpp_exceptions) || defined(USEARCH_DEFINED_WINDOWS)
        std::terminate();
#else
        throw std::runtime_error(message);
#endif
    }
}

namespace unum
{
    namespace usearch
    {

        using byte_t = char;

        template <std::size_t multiple_ak>
        std::size_t divide_round_up(std::size_t num) noexcept
        {
            return (num + multiple_ak - 1) / multiple_ak;
        }

        inline std::size_t divide_round_up(std::size_t num, std::size_t denominator) noexcept
        {
            return (num + denominator - 1) / denominator;
        }

        inline std::size_t ceil2(std::size_t v) noexcept
        {
            v--;
            v |= v >> 1;
            v |= v >> 2;
            v |= v >> 4;
            v |= v >> 8;
            v |= v >> 16;
#ifdef USEARCH_64BIT_ENV
            v |= v >> 32;
#endif
            v++;
            return v;
        }

        /// @brief  Simply dereferencing misaligned pointers can be dangerous.
        template <typename at>
        void misaligned_store(void *ptr, at v) noexcept
        {
            static_assert(!std::is_reference<at>::value, "Can't store a reference");
            std::memcpy(ptr, &v, sizeof(at));
        }

        /// @brief  Simply dereferencing misaligned pointers can be dangerous.
        template <typename at>
        at misaligned_load(void const *ptr) noexcept
        {
            static_assert(!std::is_reference<at>::value, "Can't load a reference");
            at v;
            std::memcpy(&v, ptr, sizeof(at));
            return v;
        }

        /// @brief  The `std::exchange` alternative for C++11.
        template <typename at, typename other_at = at>
        at exchange(at &obj, other_at &&new_value)
        {
            at old_value = std::move(obj);
            obj = std::forward<other_at>(new_value);
            return old_value;
        }

#if defined(USEARCH_DEFINED_CPP20)

        template <typename at>
        void destroy_at(at *obj) { std::destroy_at(obj); }
        template <typename at>
        void construct_at(at *obj) { std::construct_at(obj); }

#else

        /// @brief  The `std::destroy_at` alternative for C++11.
        template <typename at, typename sfinae_at = at>
        typename std::enable_if<std::is_pod<sfinae_at>::value>::type destroy_at(at *) {}
        template <typename at, typename sfinae_at = at>
        typename std::enable_if<!std::is_pod<sfinae_at>::value>::type destroy_at(at *obj)
        {
            obj->~sfinae_at();
        }

        /// @brief  The `std::construct_at` alternative for C++11.
        template <typename at, typename sfinae_at = at>
        typename std::enable_if<std::is_pod<sfinae_at>::value>::type construct_at(at *) {}
        template <typename at, typename sfinae_at = at>
        typename std::enable_if<!std::is_pod<sfinae_at>::value>::type construct_at(at *obj)
        {
            new (obj) at();
        }

#endif

        /**
         *  @brief  A reference to a misaligned memory location with a specific type.
         *          It is needed to avoid Undefined Behavior when dereferencing addresses
         *          indivisible by `sizeof(at)`.
         */
        template <typename at>
        class misaligned_ref_gt
        {
            using element_t = at;
            using mutable_t = typename std::remove_const<element_t>::type;
            byte_t *ptr_;

        public:
            misaligned_ref_gt(byte_t *ptr) noexcept : ptr_(ptr) {}
            operator mutable_t() const noexcept { return misaligned_load<mutable_t>(ptr_); }
            misaligned_ref_gt &operator=(mutable_t const &v) noexcept
            {
                misaligned_store<mutable_t>(ptr_, v);
                return *this;
            }

            void reset(byte_t *ptr) noexcept { ptr_ = ptr; }
            byte_t *ptr() const noexcept { return ptr_; }
        };

        /**
         *  @brief  A pointer to a misaligned memory location with a specific type.
         *          It is needed to avoid Undefined Behavior when dereferencing addresses
         *          indivisible by `sizeof(at)`.
         */
        template <typename at>
        class misaligned_ptr_gt
        {
            using element_t = at;
            using mutable_t = typename std::remove_const<element_t>::type;
            byte_t *ptr_;

        public:
            using iterator_category = std::random_access_iterator_tag;
            using value_type = element_t;
            using difference_type = std::ptrdiff_t;
            using pointer = misaligned_ptr_gt<element_t>;
            using reference = misaligned_ref_gt<element_t>;

            misaligned_ptr_gt(byte_t *ptr) noexcept : ptr_(ptr) {}

            reference operator*() const noexcept { return {ptr_}; }
            reference operator[](std::size_t i) noexcept { return reference(ptr_ + i * sizeof(element_t)); }
            value_type operator[](std::size_t i) const noexcept
            {
                return misaligned_load<element_t>(ptr_ + i * sizeof(element_t));
            }

            misaligned_ptr_gt &operator++() noexcept
            {
                ptr_ += sizeof(element_t);
                return *this;
            }
            misaligned_ptr_gt &operator--() noexcept
            {
                ptr_ -= sizeof(element_t);
                return *this;
            }
            misaligned_ptr_gt operator++(int) noexcept
            {
                misaligned_ptr_gt tmp = *this;
                ++(*this);
                return tmp;
            }
            misaligned_ptr_gt operator--(int) noexcept
            {
                misaligned_ptr_gt tmp = *this;
                --(*this);
                return tmp;
            }
            misaligned_ptr_gt operator+(difference_type d) const noexcept
            {
                return misaligned_ptr_gt(ptr_ + d * sizeof(element_t));
            }
            misaligned_ptr_gt operator-(difference_type d) const noexcept
            {
                return misaligned_ptr_gt(ptr_ - d * sizeof(element_t));
            }
            difference_type operator-(const misaligned_ptr_gt &other) const noexcept
            {
                return (ptr_ - other.ptr_) / sizeof(element_t);
            }

            misaligned_ptr_gt &operator+=(difference_type d) noexcept
            {
                ptr_ += d * sizeof(element_t);
                return *this;
            }
            misaligned_ptr_gt &operator-=(difference_type d) noexcept
            {
                ptr_ -= d * sizeof(element_t);
                return *this;
            }

            bool operator==(misaligned_ptr_gt const &other) const noexcept { return ptr_ == other.ptr_; }
            bool operator!=(misaligned_ptr_gt const &other) const noexcept { return ptr_ != other.ptr_; }
            bool operator<(misaligned_ptr_gt const &other) const noexcept { return ptr_ < other.ptr_; }
            bool operator<=(misaligned_ptr_gt const &other) const noexcept { return ptr_ <= other.ptr_; }
            bool operator>(misaligned_ptr_gt const &other) const noexcept { return ptr_ > other.ptr_; }
            bool operator>=(misaligned_ptr_gt const &other) const noexcept { return ptr_ >= other.ptr_; }
        };

        /**
         *  @brief  Non-owning memory range view, similar to `std::span`, but for C++11.
         */
        template <typename scalar_at>
        class span_gt
        {
            scalar_at *data_;
            std::size_t size_;

        public:
            span_gt() noexcept : data_(nullptr), size_(0u) {}
            span_gt(scalar_at *begin, scalar_at *end) noexcept : data_(begin), size_(end - begin) {}
            span_gt(scalar_at *begin, std::size_t size) noexcept : data_(begin), size_(size) {}
            scalar_at *data() const noexcept { return data_; }
            std::size_t size() const noexcept { return size_; }
            scalar_at *begin() const noexcept { return data_; }
            scalar_at *end() const noexcept { return data_ + size_; }
            operator scalar_at *() const noexcept { return data(); }
        };

        /**
         *  @brief  Similar to `std::vector`, but doesn't support dynamic resizing.
         *          On the bright side, this can't throw exceptions.
         */
        template <typename scalar_at, typename allocator_at = std::allocator<scalar_at>>
        class buffer_gt
        {
            scalar_at *data_;
            std::size_t size_;

        public:
            buffer_gt() noexcept : data_(nullptr), size_(0u) {}
            buffer_gt(std::size_t size) noexcept : data_(allocator_at{}.allocate(size)), size_(data_ ? size : 0u)
            {
                if (!std::is_trivially_default_constructible<scalar_at>::value)
                    for (std::size_t i = 0; i != size_; ++i)
                        construct_at(data_ + i);
            }
            ~buffer_gt() noexcept { reset(); }
            void reset() noexcept
            {
                if (!std::is_trivially_destructible<scalar_at>::value)
                    for (std::size_t i = 0; i != size_; ++i)
                        unum::usearch::destroy_at(data_ + i); //< Facing some symbol visibility/ambiguity issues
                allocator_at{}.deallocate(data_, size_);
                data_ = nullptr;
                size_ = 0;
            }
            scalar_at *data() const noexcept { return data_; }
            std::size_t size() const noexcept { return size_; }
            scalar_at *begin() const noexcept { return data_; }
            scalar_at *end() const noexcept { return data_ + size_; }
            operator scalar_at *() const noexcept { return data(); }
            scalar_at &operator[](std::size_t i) noexcept { return data_[i]; }
            scalar_at const &operator[](std::size_t i) const noexcept { return data_[i]; }
            explicit operator bool() const noexcept { return data_; }
            scalar_at *release() noexcept
            {
                size_ = 0;
                return exchange(data_, nullptr);
            }

            buffer_gt(buffer_gt const &) = delete;
            buffer_gt &operator=(buffer_gt const &) = delete;

            buffer_gt(buffer_gt &&other) noexcept : data_(exchange(other.data_, nullptr)), size_(exchange(other.size_, 0)) {}
            buffer_gt &operator=(buffer_gt &&other) noexcept
            {
                std::swap(data_, other.data_);
                std::swap(size_, other.size_);
                return *this;
            }
        };

        /**
         *  @brief  A lightweight error class for handling error messages,
         *          which are expected to be allocated in static memory.
         */
        class error_t
        {
            char const *message_{};

        public:
            error_t() noexcept : message_(nullptr) {}
            error_t(char const *message) noexcept : message_(message) {}
            error_t &operator=(char const *message) noexcept
            {
                message_ = message;
                return *this;
            }

            error_t(error_t const &) = delete;
            error_t &operator=(error_t const &) = delete;
            error_t(error_t &&other) noexcept : message_(exchange(other.message_, nullptr)) {}
            error_t &operator=(error_t &&other) noexcept
            {
                std::swap(message_, other.message_);
                return *this;
            }

            /// @brief Checks if there was an error.
            explicit operator bool() const noexcept { return message_ != nullptr; }

            /// @brief Returns the error message.
            char const *what() const noexcept { return message_; }

            /// @brief Releases the error message, meaning the caller takes ownership.
            char const *release() noexcept { return exchange(message_, nullptr); }

#if defined(__cpp_exceptions) || defined(__EXCEPTIONS)
            /// @brief Destructor raises an exception if an error was recorded.
            ~error_t() noexcept(false)
            {
#if defined(USEARCH_DEFINED_CPP17)
                if (message_ && std::uncaught_exceptions() == 0)
#else
                if (message_ && std::uncaught_exception() == 0)
#endif
                    raise();
            }

            /// @brief Throws an exception using to be caught by `try` / `catch`.
            void raise() noexcept(false)
            {
                if (message_)
                    throw std::runtime_error(exchange(message_, nullptr));
            }
#else
            /// @brief Destructor terminates if an error was recorded.
            ~error_t() noexcept { raise(); }

            /// @brief Terminates if an error was recorded.
            void raise() noexcept
            {
                if (message_)
                    std::terminate();
            }
#endif
        };

        /**
         *  @brief  Similar to `std::expected` in C++23, wraps a statement evaluation result,
         *          or an error. It's used to avoid raising exception, and gracefully propagate
         *          the error.
         *
         *  @tparam result_at The type of the expected result.
         */
        template <typename result_at>
        struct expected_gt
        {
            result_at result;
            error_t error;

            operator result_at &() &
            {
                error.raise();
                return result;
            }
            operator result_at &&() &&
            {
                error.raise();
                return std::move(result);
            }
            result_at const &operator*() const noexcept { return result; }
            explicit operator bool() const noexcept { return !error; }
            expected_gt failed(error_t message) noexcept
            {
                error = std::move(message);
                return std::move(*this);
            }
        };





#if defined(USEARCH_DEFINED_WINDOWS)
#pragma pack(push, 1) // Pack struct elements on 1-byte alignment
#endif

        /**
         *  @brief  Five-byte integer type to address node clouds with over 4B entries.
         *
         *  40 bits is enough to address a @b Trillion entries potentially colocated on 1 machine.
         *  At roughly 5 bytes * 20 neighbors + 100 bytes per entry, this translates to 200 TB of data,
         *  which is similar to a single-server capacity of modern NVME arrays.
         */
        class usearch_pack_m uint40_t
        {
            unsigned char octets[5];

            inline uint40_t &broadcast(unsigned char c)
            {
                std::memset(octets, c, 5);
                return *this;
            }

        public:
            inline uint40_t() noexcept { broadcast(0); }
            inline uint40_t(std::uint32_t n) noexcept
            {
                std::memcpy(&octets, &n, 4);
                octets[4] = 0;
            }

#ifdef USEARCH_64BIT_ENV
            inline uint40_t(std::uint64_t n) noexcept { std::memcpy(octets, &n, 5); }
#endif

            uint40_t(uint40_t &&) = default;
            uint40_t(uint40_t const &) = default;
            uint40_t &operator=(uint40_t &&) = default;
            uint40_t &operator=(uint40_t const &) = default;

#if defined(USEARCH_DEFINED_CLANG) && defined(USEARCH_DEFINED_APPLE)
            inline uint40_t(std::size_t n) noexcept
            {
#ifdef USEARCH_64BIT_ENV
                std::memcpy(octets, &n, 5);
#else
                std::memcpy(octets, &n, 4);
                octets[4] = 0;
#endif // USEARCH_64BIT_ENV
            }
#endif // USEARCH_DEFINED_CLANG && USEARCH_DEFINED_APPLE

            inline operator std::size_t() const noexcept
            {
                std::size_t result = 0;
#ifdef USEARCH_64BIT_ENV
                std::memcpy(&result, octets, 5);
#else
                std::memcpy(&result, octets, 4);
#endif
                return result;
            }

            inline static uint40_t max() noexcept { return uint40_t{}.broadcast(0xFF); }
            inline static uint40_t min() noexcept { return uint40_t{}.broadcast(0); }

            inline bool operator==(uint40_t const &other) const noexcept { return std::memcmp(octets, other.octets, 5) == 0; }
            inline bool operator!=(uint40_t const &other) const noexcept { return !(*this == other); }
            inline bool operator>(uint40_t const &other) const noexcept { return other < *this; }
            inline bool operator<=(uint40_t const &other) const noexcept { return !(*this > other); }
            inline bool operator>=(uint40_t const &other) const noexcept { return !(*this < other); }
            inline bool operator<(uint40_t const &other) const noexcept
            {
                for (int i = 0; i < 5; ++i)
                {
                    if (octets[4 - i] < other.octets[4 - i])
                        return true;
                    if (octets[4 - i] > other.octets[4 - i])
                        return false;
                }
                return false;
            }
        };

#if defined(USEARCH_DEFINED_WINDOWS)
#pragma pack(pop) // Reset alignment to default
#endif

        static_assert(sizeof(uint40_t) == 5, "uint40_t must be exactly 5 bytes");

        /**
         *  @brief  Reflection-helper to get the default "unused" value for a given type.
         *          Needed to initialize hash-sets and bit-sets.
         */
        template <typename element_at>
        struct default_free_value_gt
        {
            template <typename sfinae_element_at = element_at,
                      typename std::enable_if<std::is_integral<sfinae_element_at>::value>::type * = nullptr>
            static sfinae_element_at value() noexcept
            {
                return (std::numeric_limits<element_at>::max)();
            }
            template <typename sfinae_element_at = element_at,
                      typename std::enable_if<!std::is_integral<sfinae_element_at>::value>::type * = nullptr>
            static sfinae_element_at value() noexcept
            {
                return element_at();
            }
        };

        template <>
        struct default_free_value_gt<uint40_t>
        {
            static uint40_t value() noexcept { return (uint40_t::max)(); }
        };

        template <typename element_at>
        element_at default_free_value() { return default_free_value_gt<element_at>::value(); }

        /**
         *  @brief  Adapter to allow definining arbitrary hash functions for keys and slots.
         *          It's added, as overloading `std::hash` is not recommended by the standard.
         */
        template <typename element_at>
        struct hash_gt
        {
            std::size_t operator()(element_at const &element) const noexcept { return std::hash<element_at>{}(element); }
        };

        /**
         *  @brief  SplitMix64 finalizer, used to scatter integer keys before masking.
         *
         *  On libstdc++ and libc++ `std::hash` is the identity for integers. Our open-addressing
         *  tables mask that hash into a power-of-2 slot count and probe linearly until an @b empty
         *  slot, so consecutive keys land in adjacent slots and merge into one contiguous run.
         *  Both insertions and lookups then scan that run end-to-end, which is quadratic overall:
         *  a dense ascending key range collapses insertion throughput by three orders of magnitude.
         *  Mixing costs ~20ns per key and is dwarfed by the graph traversal in `add`.
         */
        template <>
        struct hash_gt<std::uint64_t>
        {
            std::size_t operator()(std::uint64_t const &element) const noexcept
            {
                std::uint64_t x = element;
                x = (x ^ (x >> 30u)) * 0xBF58476D1CE4E5B9ULL;
                x = (x ^ (x >> 27u)) * 0x94D049BB133111EBULL;
                return static_cast<std::size_t>(x ^ (x >> 31u));
            }
        };

        template <>
        struct hash_gt<std::int64_t>
        {
            std::size_t operator()(std::int64_t const &element) const noexcept
            {
                return hash_gt<std::uint64_t>{}(static_cast<std::uint64_t>(element));
            }
        };

        template <>
        struct hash_gt<uint40_t>
        {
            std::size_t operator()(uint40_t const &element) const noexcept { return std::hash<std::size_t>{}(element); }
        };


        /**
         *  @brief  Basic single-threaded @b ring class, used for all kinds of task queues.
         */
        template <typename element_at, typename allocator_at = std::allocator<element_at>> //
        class ring_gt
        {
        public:
            using element_t = element_at;
            using allocator_t = allocator_at;

            static_assert(std::is_trivially_destructible<element_t>(), "This ring is designed for trivial structs");
            static_assert(std::is_trivially_copy_constructible<element_t>(), "This ring is designed for trivial structs");

            using value_type = element_t;

        private:
            element_t *elements_{};
            std::size_t capacity_{};
            std::size_t head_{};
            std::size_t tail_{};
            bool empty_{true};
            allocator_t allocator_{};

        public:
            explicit ring_gt(allocator_t const &alloc = allocator_t()) noexcept : allocator_(alloc) {}

            ring_gt(ring_gt const &) = delete;
            ring_gt &operator=(ring_gt const &) = delete;

            ring_gt(ring_gt &&other) noexcept { swap(other); }
            ring_gt &operator=(ring_gt &&other) noexcept
            {
                swap(other);
                return *this;
            }

            void swap(ring_gt &other) noexcept
            {
                std::swap(elements_, other.elements_);
                std::swap(capacity_, other.capacity_);
                std::swap(head_, other.head_);
                std::swap(tail_, other.tail_);
                std::swap(empty_, other.empty_);
                std::swap(allocator_, other.allocator_);
            }

            ~ring_gt() noexcept { reset(); }

            bool empty() const noexcept { return empty_; }
            size_t capacity() const noexcept { return capacity_; }
            size_t size() const noexcept
            {
                if (empty_)
                    return 0;
                else if (head_ > tail_)
                    return head_ - tail_;
                else
                    return capacity_ - (tail_ - head_);
            }

            void clear() noexcept
            {
                head_ = 0;
                tail_ = 0;
                empty_ = true;
            }

            void reset() noexcept
            {
                if (elements_)
                    allocator_.deallocate(elements_, capacity_);
                elements_ = nullptr;
                capacity_ = 0;
                head_ = 0;
                tail_ = 0;
                empty_ = true;
            }

            bool reserve(std::size_t n) noexcept
            {
                if (n < size())
                    return false; // prevent data loss
                if (n <= capacity())
                    return true;
                n = (std::max<std::size_t>)(ceil2(n), 64u);
                element_t *elements = allocator_.allocate(n);
                if (!elements)
                    return false;

                std::size_t i = 0;
                while (try_pop(elements[i]))
                    i++;

                reset();
                elements_ = elements;
                capacity_ = n;
                head_ = i;
                tail_ = 0;
                empty_ = (i == 0);
                return true;
            }

            void push(element_t const &value) usearch_noexcept_m
            {
                usearch_assert_m(capacity() > 0, "Ring buffer is not initialized");
                usearch_assert_m(size() < capacity(), "Ring buffer is full");
                elements_[head_] = value;
                head_ = (head_ + 1) % capacity_;
                empty_ = false;
            }

            bool try_push(element_t const &value) noexcept
            {
                if (head_ == tail_ && !empty_)
                    return false; // `elements_` is full

                return push(value);
                return true;
            }

            bool try_pop(element_t &value) noexcept
            {
                if (empty_)
                    return false;

                value = std::move(elements_[tail_]);
                tail_ = (tail_ + 1) % capacity_;
                empty_ = head_ == tail_;
                return true;
            }

            element_t const &operator[](std::size_t i) const noexcept { return elements_[(tail_ + i) % capacity_]; }
        };


        /// @brief Hyper-parameter controlling the quality of search.
        /// Defaults to 16 in FAISS and 10 in hnswlib.
        /// > It is called `ef` in the paper.
        constexpr std::size_t default_expansion_search() { return 64; }

        constexpr std::size_t default_allocator_entry_bytes() { return 64; }

        struct index_config_t
        {
            inline index_config_t() = default;
            inline error_t validate() noexcept { return {}; }
            inline bool is_valid() const noexcept { return true; }
        };

        /**
         *  @brief  Growth settings for the index container.
         *          Includes the upper bound for `::members` capacity,
         *          and the number of read/write threads expected to work with the index.
         */
        struct index_limits_t
        {
            /// @brief Maximum number of entries in the index.
            std::size_t members = 0;
            /// @brief Max number of threads simultaneously updating entries.
            std::size_t threads_add = std::thread::hardware_concurrency();
            /// @brief Max number of threads simultaneously searching entries.
            std::size_t threads_search = std::thread::hardware_concurrency();

            inline index_limits_t(std::size_t n, std::size_t t) noexcept : members(n), threads_add(t), threads_search(t) {}
            inline index_limits_t(std::size_t n = 0) noexcept : index_limits_t(n, std::thread::hardware_concurrency()) {}
            /// @brief Returns the upper limit for the number of threads.
            inline std::size_t threads() const noexcept { return (std::max)(threads_add, threads_search); }
            /// @brief Returns the concurrency-level of the index - the minimum of thread counts.
            inline std::size_t concurrency() const noexcept { return (std::min)(threads_add, threads_search); }
        };

        struct index_update_config_t
        {
            /// @brief Optional thread identifier for multi-threaded construction.
            std::size_t thread = 0;
        };

        struct index_search_config_t
        {
            /// @brief Hyper-parameter controlling the quality of search.
            /// Defaults to 16 in FAISS and 10 in hnswlib.
            /// > It is called `ef` in the paper.
            std::size_t expansion = default_expansion_search();

            /// @brief Optional thread identifier for multi-threaded construction.
            std::size_t thread = 0;

            /// @brief Brute-forces exhaustive search over all entries in the index.
            bool exact = false;
        };


        struct index_copy_config_t
        {
        };


        /// @brief  C++17 and newer version deprecate the `std::result_of`
        template <typename metric_at, typename... args_at>
        using return_type_gt =
#if defined(USEARCH_DEFINED_CPP17)
            typename std::invoke_result<metric_at, args_at...>::type;
#else
            typename std::result_of<metric_at(args_at...)>::type;
#endif

        /**
         *  @brief  An example of what a USearch-compatible ad-hoc filter would look like.
         *
         *  A similar function object can be passed to search queries to further filter entries
         *  on their auxiliary properties, such as some categorical keys stored in an external DBMS.
         */
        struct dummy_predicate_t
        {
            template <typename member_at>
            constexpr bool operator()(member_at &&) const noexcept { return true; }
        };

        /**
         *  @brief  An example of what a USearch-compatible ad-hoc operation on in-flight entries.
         *
         *  This kind of callbacks is used when the engine is being updated and you want to patch
         *  the entries, while their are still under locks - limiting concurrent access and providing
         *  consistency.
         */
        struct dummy_callback_t
        {
            template <typename member_at>
            void operator()(member_at &&) const noexcept {}
        };

        /**
         *  @brief  An example of what a USearch-compatible progress-bar should look like.
         *
         *  This is particularly helpful when handling long-running tasks, like serialization,
         *  saving, and loading from disk, or index-level joins.
         *  The reporter checks return value to continue or stop the process, `false` means need to stop.
         */
        struct dummy_progress_t
        {
            inline bool operator()(std::size_t /*processed*/, std::size_t /*total*/) const noexcept { return true; }
        };


        /**
         *  @brief  An example of what a USearch-compatible executor (thread-pool) should look like.
         *
         *  It's expected to have `parallel(callback)` API to schedule one task per thread;
         *  an identical `fixed(count, callback)` and `dynamic(count, callback)` overloads that also accepts
         *  the number of tasks, and somehow schedules them between threads; as well as `size()` to
         *  determine the number of available threads.
         */
        struct dummy_executor_t
        {
            dummy_executor_t() noexcept {}
            std::size_t size() const noexcept { return 1; }

            template <typename thread_aware_function_at>
            void fixed(std::size_t tasks, thread_aware_function_at &&thread_aware_function) noexcept
            {
                for (std::size_t task_idx = 0; task_idx != tasks; ++task_idx)
                    thread_aware_function(0, task_idx);
            }

            template <typename thread_aware_function_at>
            void dynamic(std::size_t tasks, thread_aware_function_at &&thread_aware_function) noexcept
            {
                for (std::size_t task_idx = 0; task_idx != tasks; ++task_idx)
                    if (!thread_aware_function(0, task_idx))
                        break;
            }

            template <typename thread_aware_function_at>
            void parallel(thread_aware_function_at &&thread_aware_function) noexcept
            {
                thread_aware_function(0);
            }
        };


        /**
         *  @brief  Checks if the provided object has a dummy type, emulating an interface,
         *          but performing no real computation.
         */
        template <typename object_at>
        static constexpr bool is_dummy()
        {
            using object_t = typename std::remove_all_extents<object_at>::type;
            return std::is_same<typename std::decay<object_t>::type, dummy_predicate_t>::value || //
                   std::is_same<typename std::decay<object_t>::type, dummy_callback_t>::value ||  //
                   std::is_same<typename std::decay<object_t>::type, dummy_progress_t>::value ||  //
                   std::is_same<typename std::decay<object_t>::type, dummy_executor_t>::value;
        }

        template <typename, typename at>
        struct has_reset_gt
        {
            static_assert(std::integral_constant<at, false>::value, "Second template parameter needs to be of function type.");
        };

        template <typename check_at, typename return_at, typename... args_at>
        struct has_reset_gt<check_at, return_at(args_at...)>
        {
        private:
            template <typename at>
            static constexpr auto check(at *) ->
                typename std::is_same<decltype(std::declval<at>().reset(std::declval<args_at>()...)), return_at>::type;
            template <typename>
            static constexpr std::false_type check(...);

            typedef decltype(check<check_at>(0)) type;

        public:
            static constexpr bool value = type::value;
        };

        /**
         *  @brief  Checks if a certain class has a member function called `reset`.
         */
        template <typename at>
        constexpr bool has_reset() { return has_reset_gt<at, void()>::value; }

        struct serialization_result_t
        {
            error_t error;

            explicit operator bool() const noexcept { return !error; }
            serialization_result_t failed(error_t message) noexcept
            {
                error = std::move(message);
                return std::move(*this);
            }
        };

        /**
         *  @brief Smart-pointer wrapping the LibC @b `FILE` for binary file @b outputs.
         *
         * This class raises no exceptions and corresponds errors through `serialization_result_t`.
         * The class automatically closes the file when the object is destroyed.
         */
        class output_file_t
        {
            char const *path_ = nullptr;
            std::FILE *file_ = nullptr;

        public:
            output_file_t(char const *path) noexcept : path_(path) {}
            ~output_file_t() noexcept { close(); }
            output_file_t(output_file_t &&other) noexcept
                : path_(exchange(other.path_, nullptr)), file_(exchange(other.file_, nullptr)) {}
            output_file_t &operator=(output_file_t &&other) noexcept
            {
                std::swap(path_, other.path_);
                std::swap(file_, other.file_);
                return *this;
            }
            serialization_result_t open_if_not() noexcept
            {
                serialization_result_t result;
                if (!file_)
                    file_ = std::fopen(path_, "wb");
                if (!file_)
                    return result.failed(std::strerror(errno));
                return result;
            }
            serialization_result_t write(void const *begin, std::size_t length) noexcept
            {
                serialization_result_t result;
                std::size_t written = std::fwrite(begin, length, 1, file_);
                if (length && !written)
                    return result.failed(std::strerror(errno));
                return result;
            }
            void close() noexcept
            {
                if (file_)
                    std::fclose(exchange(file_, nullptr));
            }
        };

        /**
         *  @brief  Smart-pointer wrapping the LibC @b `FILE` for binary files @b inputs.
         *
         * This class raises no exceptions and corresponds errors through `serialization_result_t`.
         * The class automatically closes the file when the object is destroyed.
         */
        class input_file_t
        {
            char const *path_ = nullptr;
            std::FILE *file_ = nullptr;

        public:
            input_file_t(char const *path) noexcept : path_(path) {}
            ~input_file_t() noexcept { close(); }
            input_file_t(input_file_t &&other) noexcept
                : path_(exchange(other.path_, nullptr)), file_(exchange(other.file_, nullptr)) {}
            input_file_t &operator=(input_file_t &&other) noexcept
            {
                std::swap(path_, other.path_);
                std::swap(file_, other.file_);
                return *this;
            }

            serialization_result_t open_if_not() noexcept
            {
                serialization_result_t result;
                if (!file_)
                    file_ = std::fopen(path_, "rb");
                if (!file_)
                    return result.failed(std::strerror(errno));
                return result;
            }
            serialization_result_t read(void *begin, std::size_t length) noexcept
            {
                serialization_result_t result;
                std::size_t read = std::fread(begin, length, 1, file_);
                if (length && !read)
                {
                    bool reached_eof = std::feof(file_);
                    return result.failed(reached_eof ? "End of file reached!" : std::strerror(errno));
                }
                return result;
            }
            void close() noexcept
            {
                if (file_)
                    std::fclose(exchange(file_, nullptr));
            }

            explicit operator bool() const noexcept { return file_; }
            bool seek_to(std::size_t progress) noexcept
            {
                return std::fseek(file_, static_cast<long>(progress), SEEK_SET) == 0;
            }
            bool seek_to_end() noexcept { return std::fseek(file_, 0L, SEEK_END) == 0; }
            bool infer_progress(std::size_t &progress) noexcept
            {
                long int result = std::ftell(file_);
                if (result == -1L)
                    return false;
                progress = static_cast<std::size_t>(result);
                return true;
            }
        };

        /**
         *  @brief  Represents a memory-mapped file or a pre-allocated anonymous memory region.
         *
         *  This class provides a convenient way to memory-map a file and access its contents as a block of
         *  memory. The class handles platform-specific memory-mapping operations on Windows, Linux, and MacOS.
         *  The class automatically closes the file when the object is destroyed.
         */
        class memory_mapped_file_t
        {
            char const *path_{}; /**< The path to the file to be memory-mapped. */
            void *ptr_{};        /**< A pointer to the memory-mapping. */
            size_t length_{};    /**< The length of the memory-mapped file in bytes. */

#if defined(USEARCH_DEFINED_WINDOWS)
            HANDLE file_handle_{};    /**< The file handle on Windows. */
            HANDLE mapping_handle_{}; /**< The mapping handle on Windows. */
#else
            int file_descriptor_{}; /**< The file descriptor on Linux and MacOS. */
#endif

        public:
            explicit operator bool() const noexcept { return ptr_ != nullptr; }
            byte_t *data() noexcept { return reinterpret_cast<byte_t *>(ptr_); }
            byte_t const *data() const noexcept { return reinterpret_cast<byte_t const *>(ptr_); }
            std::size_t size() const noexcept { return static_cast<std::size_t>(length_); }

            memory_mapped_file_t() noexcept {}
            memory_mapped_file_t(char const *path) noexcept : path_(path) {}
            ~memory_mapped_file_t() noexcept { close(); }
            memory_mapped_file_t(memory_mapped_file_t &&other) noexcept
                : path_(exchange(other.path_, nullptr)), ptr_(exchange(other.ptr_, nullptr)),
                  length_(exchange(other.length_, 0)),
#if defined(USEARCH_DEFINED_WINDOWS)
                  file_handle_(exchange(other.file_handle_, nullptr)), mapping_handle_(exchange(other.mapping_handle_, nullptr))
#else
                  file_descriptor_(exchange(other.file_descriptor_, 0))
#endif
            {
            }

            memory_mapped_file_t(memory_mapped_file_t const &) = delete;
            memory_mapped_file_t &operator=(memory_mapped_file_t const &) = delete;

            memory_mapped_file_t(byte_t *data, std::size_t length) noexcept : ptr_(data), length_(length) {}

            memory_mapped_file_t &operator=(memory_mapped_file_t &&other) noexcept
            {
                std::swap(path_, other.path_);
                std::swap(ptr_, other.ptr_);
                std::swap(length_, other.length_);
#if defined(USEARCH_DEFINED_WINDOWS)
                std::swap(file_handle_, other.file_handle_);
                std::swap(mapping_handle_, other.mapping_handle_);
#else
                std::swap(file_descriptor_, other.file_descriptor_);
#endif
                return *this;
            }

            serialization_result_t open_if_not() noexcept
            {
                serialization_result_t result;
                if (!path_ || ptr_)
                    return result;

#if defined(USEARCH_DEFINED_WINDOWS)

                HANDLE file_handle =
                    CreateFileA(path_, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
                if (file_handle == INVALID_HANDLE_VALUE)
                    return result.failed("Opening file failed!");

                std::size_t file_length = GetFileSize(file_handle, 0);
                HANDLE mapping_handle = CreateFileMapping(file_handle, 0, PAGE_READONLY, 0, 0, 0);
                if (mapping_handle == 0)
                {
                    CloseHandle(file_handle);
                    return result.failed("Mapping file failed!");
                }

                byte_t *file = (byte_t *)MapViewOfFile(mapping_handle, FILE_MAP_READ, 0, 0, file_length);
                if (file == 0)
                {
                    CloseHandle(mapping_handle);
                    CloseHandle(file_handle);
                    return result.failed("View the map failed!");
                }
                file_handle_ = file_handle;
                mapping_handle_ = mapping_handle;
                ptr_ = file;
                length_ = file_length;
#else

#if defined(USEARCH_DEFINED_LINUX)
                int descriptor = open(path_, O_RDONLY | O_NOATIME);
#else
                int descriptor = open(path_, O_RDONLY);
#endif
                if (descriptor < 0)
                    return result.failed(std::strerror(errno));

                // Estimate the file size
                struct stat file_stat;
                int fstat_status = fstat(descriptor, &file_stat);
                if (fstat_status < 0)
                {
                    ::close(descriptor);
                    return result.failed(std::strerror(errno));
                }

                // Map the entire file
                byte_t *file = (byte_t *)mmap(NULL, file_stat.st_size, PROT_READ, MAP_SHARED, descriptor, 0);
                if (file == MAP_FAILED)
                {
                    ::close(descriptor);
                    return result.failed(std::strerror(errno));
                }
                file_descriptor_ = descriptor;
                ptr_ = file;
                length_ = file_stat.st_size;
#endif // Platform specific code
                return result;
            }

            void close() noexcept
            {
                if (!path_)
                {
                    ptr_ = nullptr;
                    length_ = 0;
                    return;
                }
#if defined(USEARCH_DEFINED_WINDOWS)
                UnmapViewOfFile(ptr_);
                CloseHandle(mapping_handle_);
                CloseHandle(file_handle_);
                mapping_handle_ = nullptr;
                file_handle_ = nullptr;
#else
                munmap(ptr_, length_);
                ::close(file_descriptor_);
                file_descriptor_ = 0;
#endif
                ptr_ = nullptr;
                length_ = 0;
            }
        };


        using default_key_t = std::uint64_t;
        using default_slot_t = std::uint32_t;
        using default_distance_t = float;

        template <typename key_at = default_key_t>
        struct member_gt
        {
            key_at key;
            std::size_t slot;
        };

        template <typename key_at>
        inline std::size_t get_slot(member_gt<key_at> const &m) noexcept { return m.slot; }
        template <typename key_at>
        inline key_at get_key(member_gt<key_at> const &m) noexcept { return m.key; }

        template <typename key_at = default_key_t>
        struct member_cref_gt
        {
            misaligned_ref_gt<key_at const> key;
            std::size_t slot;
        };

        template <typename key_at>
        inline std::size_t get_slot(member_cref_gt<key_at> const &m) noexcept { return m.slot; }
        template <typename key_at>
        inline key_at get_key(member_cref_gt<key_at> const &m) noexcept { return m.key; }

        template <typename key_at = default_key_t>
        struct member_ref_gt
        {
            misaligned_ref_gt<key_at> key;
            std::size_t slot;

            inline operator member_cref_gt<key_at>() const noexcept { return {key.ptr(), slot}; }
        };

        template <typename key_at>
        inline std::size_t get_slot(member_ref_gt<key_at> const &m) noexcept { return m.slot; }
        template <typename key_at>
        inline key_at get_key(member_ref_gt<key_at> const &m) noexcept { return m.key; }



        struct index_acng_header_t
        {
            std::uint64_t size = 0;
            std::uint64_t entry_slot = 0;
            std::uint64_t M = 0;
        };

        struct index_acng_config_t
        {
            int K = 40;
            int M = 32;
            int L = 100;
            int C = 500;
            double alfa_0 = 0.9;
            double alfa_max = 1.6;
            double alfa_incremento = 0.05;
            double torque = 0.0;
            double rho = 0.5;
            double delta = 0.001;
            std::uint64_t semilla = 0;
        };

        struct index_acng_build_result_t
        {
            error_t error{};

            explicit operator bool() const noexcept { return !error; }
            index_acng_build_result_t failed(error_t message) noexcept
            {
                error = std::move(message);
                return std::move(*this);
            }
        };


        struct Contexto
        {
            std::vector<std::uint32_t> marca;
            std::uint32_t epoca = 0;
            std::size_t dist_contadas = 0;
            std::size_t pisados = 0;
        };

        struct Candidato
        {
            int id;
            float dist;
            bool explorado;
            bool operator<(const Candidato &messi) const
            {
                return dist < messi.dist;
            }
        };

        struct TablaDistancias
        {
            std::vector<float> valor;
            std::vector<std::uint32_t> sello;
            std::uint32_t epoca = 0;
        };

        inline bool revisar_repetidos(const std::vector<Candidato> &lista, int id)
        {
            for (int z = 0; z < lista.size(); z++)
            {
                if (lista[z].id == id)
                {
                    return true;
                }
            }
            return false;
        }

        inline int updateNN(std::vector<Candidato> &B, const Candidato &p)
        {
            if (p.dist >= B[B.size() - 1].dist)
            {
                return 0;
            }
            for (int j = 0; j < B.size(); j++)
            {
                if (B[j].id == p.id)
                {
                    return 0;
                }
            }

            int izquierda = 0;
            int derecha = B.size();
            while (izquierda < derecha)
            {
                int medio = (izquierda + derecha) / 2;
                if (B[medio].dist <= p.dist)
                {
                    izquierda = medio + 1;
                }
                else
                {
                    derecha = medio;
                }
            }
            int posicion = izquierda;
            B.insert(B.begin() + posicion, p);
            B.pop_back();
            return 1;
        }

        template <typename F>
        void forpa_Threads(int n, int hilos, F funcion)
        {
            std::atomic<std::uint32_t> siguiente(0);
            std::vector<std::thread> trabajadores;
            for (int h = 0; h < hilos; h++)
            {
                trabajadores.push_back(std::thread([&, h]()
                                                   {
            while (true) {
                int inicio = siguiente.fetch_add(64);
                if (inicio >= n) {
                    break;
                }
                int fin = inicio + 64;
                if (fin > n) {
                    fin = n;
                }
                for (int i = inicio; i < fin; i++) {
                    funcion(i, h);
                }
            } }));
            }
            for (int h = 0; h < hilos; h++)
            {
                trabajadores[h].join();
            }
        }

        inline int insertar_ordenado(std::vector<Candidato> &Q, Candidato &c, int L)
        {
            if (Q.size() >= L && c.dist >= Q[Q.size() - 1].dist)
            {
                return -1;
            }
            int izquierda = 0;
            int derecha = Q.size();
            while (izquierda < derecha)
            {
                int medio = (izquierda + derecha) / 2;
                if (Q[medio].dist < c.dist)
                {
                    izquierda = medio + 1;
                }
                else
                {
                    derecha = medio;
                }
            }
            Q.insert(Q.begin() + izquierda, c);
            if (Q.size() > L)
            {
                Q.pop_back();
            }
            return izquierda;
        }

        template <typename distance_at = default_distance_t,              //
                  typename key_at = default_key_t,                        //
                  typename compressed_slot_at = default_slot_t,           //
                  typename dynamic_allocator_at = std::allocator<byte_t>, //
                  typename tape_allocator_at = dynamic_allocator_at>      //
        class index_acng_gt
        {
        public:
            using distance_t = distance_at;
            using vector_key_t = key_at;
            using key_t = vector_key_t;
            using compressed_slot_t = compressed_slot_at;
            using dynamic_allocator_t = dynamic_allocator_at;
            using tape_allocator_t = tape_allocator_at;

            using member_cref_t = member_cref_gt<vector_key_t>;
            using member_ref_t = member_ref_gt<vector_key_t>;

            template <typename ref_at, typename index_at>
            class member_iterator_gt
            {
                using ref_t = ref_at;
                using index_t = index_at;

                friend class index_acng_gt;
                member_iterator_gt() noexcept {}
                member_iterator_gt(index_t *index, compressed_slot_t slot) noexcept : index_(index), slot_(slot) {}

                index_t *index_{};
                compressed_slot_t slot_{};

            public:
                using iterator_category = std::random_access_iterator_tag;
                using value_type = ref_t;
                using difference_type = std::ptrdiff_t;
                using pointer = void;
                using reference = ref_t;

                reference operator*() const noexcept { return ref_t{index_->key_ptr_(slot_), slot_}; }
                vector_key_t key() const noexcept { return index_->keys_[slot_]; }

                friend inline compressed_slot_t get_slot(member_iterator_gt const &it) noexcept { return it.slot_; }
                friend inline vector_key_t get_key(member_iterator_gt const &it) noexcept { return it.key(); }

                // clang-format off
        member_iterator_gt operator++(int) noexcept { member_iterator_gt old(index_, slot_); ++(*this); return old; }
        member_iterator_gt operator--(int) noexcept { member_iterator_gt old(index_, slot_); --(*this); return old; }
        member_iterator_gt operator+(difference_type d) noexcept { return member_iterator_gt(index_, static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) + d)); }
        member_iterator_gt operator-(difference_type d) noexcept { return member_iterator_gt(index_, static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) - d)); }
        member_iterator_gt& operator++() noexcept { slot_ = static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) + 1); return *this; }
        member_iterator_gt& operator--() noexcept { slot_ = static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) - 1); return *this; }
        member_iterator_gt& operator+=(difference_type d) noexcept { slot_ = static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) + d); return *this; }
        member_iterator_gt& operator-=(difference_type d) noexcept { slot_ = static_cast<compressed_slot_t>(static_cast<std::size_t>(slot_) - d); return *this; }
        bool operator==(member_iterator_gt const& other) const noexcept { return index_ == other.index_ && slot_ == other.slot_; }
        bool operator!=(member_iterator_gt const& other) const noexcept { return index_ != other.index_ || slot_ != other.slot_; }
                // clang-format on
            };

            using member_iterator_t = member_iterator_gt<member_ref_t, index_acng_gt>;
            using member_citerator_t = member_iterator_gt<member_cref_t, index_acng_gt const>;

            using value_type = vector_key_t;
            using allocator_type = dynamic_allocator_t;
            using size_type = std::size_t;
            using difference_type = std::ptrdiff_t;
            using reference = member_ref_t;
            using const_reference = member_cref_t;
            using iterator = member_iterator_t;
            using const_iterator = member_citerator_t;

            using byte_t = typename dynamic_allocator_t::value_type;

            struct add_result_t
            {
                error_t error{};
                std::size_t new_size{};
                std::size_t visited_members{};
                std::size_t computed_distances{};
                std::size_t computed_distances_in_refines{};
                std::size_t computed_distances_in_reverse_refines{};
                compressed_slot_t slot{};

                explicit operator bool() const noexcept { return !error; }
                add_result_t failed(error_t message) noexcept
                {
                    error = std::move(message);
                    return std::move(*this);
                }
            };

            struct match_t
            {
                member_cref_t member;
                distance_t distance;

                inline match_t() noexcept : member({nullptr, 0}), distance((std::numeric_limits<distance_t>::max)()) {}
                inline match_t(member_cref_t member, distance_t distance) noexcept : member(member), distance(distance) {}
                inline match_t(match_t &&other) noexcept
                    : member({other.member.key.ptr(), other.member.slot}), distance(other.distance) {}
                inline match_t(match_t const &other) noexcept
                    : member({other.member.key.ptr(), other.member.slot}), distance(other.distance) {}
                inline match_t &operator=(match_t const &other) noexcept
                {
                    member.key.reset(other.member.key.ptr());
                    member.slot = other.member.slot;
                    distance = other.distance;
                    return *this;
                }
                inline match_t &operator=(match_t &&other) noexcept
                {
                    member.key.reset(other.member.key.ptr());
                    member.slot = other.member.slot;
                    distance = other.distance;
                    return *this;
                }
            };

            class search_result_t
            {
            public:
                std::size_t count{};
                std::size_t visited_members{};
                std::size_t computed_distances{};
                std::size_t computed_distances_in_refines{};
                std::size_t computed_distances_in_reverse_refines{};
                error_t error{};
                std::vector<match_t> encontrados;

                inline search_result_t() noexcept {}
                inline search_result_t(search_result_t &&) = default;
                inline search_result_t &operator=(search_result_t &&) = default;

                explicit operator bool() const noexcept { return !error; }
                search_result_t failed(error_t message) noexcept
                {
                    error = std::move(message);
                    return std::move(*this);
                }

                inline operator std::size_t() const noexcept { return count; }
                inline std::size_t size() const noexcept { return count; }
                inline bool empty() const noexcept { return !count; }
                inline match_t operator[](std::size_t i) const noexcept { return at(i); }
                inline match_t at(std::size_t i) const noexcept { return encontrados[i]; }
                inline match_t front() const noexcept { return at(0); }
                inline match_t back() const noexcept { return at(count - 1); }
                inline bool contains(vector_key_t key) const noexcept
                {
                    for (std::size_t i = 0; i != count; ++i)
                        if (at(i).member.key == key)
                            return true;
                    return false;
                }
                inline std::size_t dump_to(vector_key_t *keys, distance_t *distances) const noexcept
                {
                    for (std::size_t i = 0; i != count; ++i)
                    {
                        keys[i] = encontrados[i].member.key;
                        distances[i] = encontrados[i].distance;
                    }
                    return count;
                }
                inline std::size_t dump_to(vector_key_t *keys) const noexcept
                {
                    for (std::size_t i = 0; i != count; ++i)
                        keys[i] = encontrados[i].member.key;
                    return count;
                }
                inline std::size_t dump_to(vector_key_t *keys, distance_t *distances, std::size_t capacity) const noexcept
                {
                    std::size_t i = 0;
                    std::size_t initialized_count = (std::min)(count, capacity);
                    for (; i != initialized_count; ++i)
                    {
                        keys[i] = encontrados[i].member.key;
                        distances[i] = encontrados[i].distance;
                    }
                    for (; i != capacity; ++i)
                    {
                        keys[i] = vector_key_t{};
                        distances[i] = (std::numeric_limits<distance_t>::max)();
                    }
                    return initialized_count;
                }
            };

            struct stats_t
            {
                std::size_t nodes{};
                std::size_t edges{};
                std::size_t max_edges{};
                std::size_t allocated_bytes{};
            };

        private:
            index_limits_t limits_{0, 0};
            dynamic_allocator_t dynamic_allocator_{};
            tape_allocator_t tape_allocator_{};

            std::vector<vector_key_t> keys_;
            std::vector<std::vector<int>> vecinos_;
            std::atomic<std::size_t> nodes_count_{0};
            int s_ = 0;
            std::size_t M_ = 0;
            bool ya_armado_ = false;
            bool raiz_ = true;
            double factor_ = 1.0;
            mutable std::vector<Contexto> contextazos_;
            memory_mapped_file_t viewed_file_{};

            byte_t *key_ptr_(std::size_t slot) const noexcept { return (byte_t *)(keys_.data() + slot); }
            member_cref_t at_const_(int slot) const noexcept
            {
                return member_cref_t{key_ptr_(static_cast<std::size_t>(slot)), static_cast<std::size_t>(slot)};
            }

        public:
            explicit index_acng_gt(index_config_t = {}, dynamic_allocator_t dynamic_allocator = {},
                                   tape_allocator_t tape_allocator = {}) noexcept(false)
                : dynamic_allocator_(std::move(dynamic_allocator)), tape_allocator_(std::move(tape_allocator)) {}

            ~index_acng_gt() noexcept { reset(); }

            index_acng_gt(index_acng_gt &&other) noexcept { swap(other); }
            index_acng_gt &operator=(index_acng_gt &&other) noexcept
            {
                swap(other);
                return *this;
            }

            void swap(index_acng_gt &other) noexcept
            {
                std::swap(limits_, other.limits_);
                std::swap(dynamic_allocator_, other.dynamic_allocator_);
                std::swap(tape_allocator_, other.tape_allocator_);
                std::swap(keys_, other.keys_);
                std::swap(vecinos_, other.vecinos_);
                std::size_t mio = nodes_count_.load();
                nodes_count_.store(other.nodes_count_.load());
                other.nodes_count_.store(mio);
                std::swap(s_, other.s_);
                std::swap(M_, other.M_);
                std::swap(ya_armado_, other.ya_armado_);
                std::swap(raiz_, other.raiz_);
                std::swap(factor_, other.factor_);
                std::swap(contextazos_, other.contextazos_);
                std::swap(viewed_file_, other.viewed_file_);
            }

            struct state_result_t
            {
                index_acng_gt index;
                error_t error;

                explicit operator bool() const noexcept { return !error; }
                state_result_t failed(error_t message) noexcept { return {std::move(index), std::move(message)}; }
                operator index_acng_gt &&() &&
                {
                    if (error)
                        usearch_raise_runtime_error(error.what());
                    return std::move(index);
                }
            };
            using copy_result_t = state_result_t;

            static state_result_t make(index_config_t config = {}, dynamic_allocator_t dynamic_allocator = {},
                                       tape_allocator_t tape_allocator = {}) noexcept
            {
                state_result_t result;
                result.error = config.validate();
                if (result.error)
                    return result;
                result.index = index_acng_gt(config, std::move(dynamic_allocator), std::move(tape_allocator));
                return result;
            }

            index_acng_gt fork() noexcept { return index_acng_gt{index_config_t{}, dynamic_allocator_}; }

            copy_result_t copy(index_copy_config_t = {}) const noexcept
            {
                copy_result_t result;
                index_acng_gt &other = result.index;
                other = index_acng_gt(index_config_t{}, dynamic_allocator_);
                if (!other.try_reserve(limits_))
                    return result.failed("Failed to reserve the contexts");
                other.keys_ = keys_;
                other.vecinos_ = vecinos_;
                other.nodes_count_.store(nodes_count_.load());
                other.s_ = s_;
                other.M_ = M_;
                other.ya_armado_ = ya_armado_;
                other.raiz_ = raiz_;
                other.factor_ = factor_;
                return result;
            }


            std::size_t capacity() const noexcept { return keys_.size(); }
            std::size_t size() const noexcept { return nodes_count_.load(); }
            index_limits_t const &limits() const noexcept { return limits_; }
            bool is_immutable() const noexcept { return bool(viewed_file_); }
            bool is_built() const noexcept { return ya_armado_; }
            std::size_t entry_slot() const noexcept { return static_cast<std::size_t>(s_); }
            explicit operator bool() const noexcept { return true; }

            dynamic_allocator_t const &dynamic_allocator() const noexcept { return dynamic_allocator_; }
            tape_allocator_t const &tape_allocator() const noexcept { return tape_allocator_; }

            member_citerator_t cbegin() const noexcept { return {this, static_cast<compressed_slot_t>(0u)}; }
            member_citerator_t cend() const noexcept { return {this, static_cast<compressed_slot_t>(size())}; }
            member_citerator_t begin() const noexcept { return {this, static_cast<compressed_slot_t>(0u)}; }
            member_citerator_t end() const noexcept { return {this, static_cast<compressed_slot_t>(size())}; }
            member_iterator_t begin() noexcept { return {this, static_cast<compressed_slot_t>(0u)}; }
            member_iterator_t end() noexcept { return {this, static_cast<compressed_slot_t>(size())}; }

            member_ref_t at(compressed_slot_t slot) noexcept { return {key_ptr_(slot), slot}; }
            member_cref_t at(compressed_slot_t slot) const noexcept { return {key_ptr_(slot), slot}; }
            member_iterator_t iterator_at(compressed_slot_t slot) noexcept { return {this, slot}; }
            member_citerator_t citerator_at(compressed_slot_t slot) const noexcept { return {this, slot}; }

            std::vector<int> const &neighbors(std::size_t slot) const noexcept { return vecinos_[slot]; }

            stats_t stats() const noexcept
            {
                stats_t result{};
                result.nodes = size();
                for (std::size_t i = 0; i != size(); ++i)
                    result.edges += vecinos_[i].size();
                result.max_edges = size() * M_;
                result.allocated_bytes = result.edges * sizeof(int) + size() * (sizeof(vector_key_t) + sizeof(std::vector<int>));
                return result;
            }

            std::size_t memory_usage(std::size_t allocator_entry_bytes = default_allocator_entry_bytes()) const noexcept
            {
                stats_t s = stats();
                std::size_t total = s.allocated_bytes + s.nodes * allocator_entry_bytes;
                for (std::size_t i = 0; i != contextazos_.size(); ++i)
                    total += contextazos_[i].marca.size() * sizeof(std::uint32_t);
                return total;
            }


            bool try_reserve(index_limits_t limits) noexcept
            {
                if (limits.members < size())
                    limits.members = size();
                if (limits.members > keys_.size())
                {
                    keys_.resize(limits.members);
                    vecinos_.resize(limits.members);
                }
                if (contextazos_.size() < limits.threads())
                    contextazos_.resize(limits.threads());
                limits_ = limits;
                return true;
            }
            bool reserve(index_limits_t limits) noexcept { return try_reserve(limits); }

            void clear() noexcept
            {
                for (std::size_t i = 0; i != vecinos_.size(); ++i)
                    vecinos_[i].clear();
                nodes_count_.store(0);
                s_ = 0;
                ya_armado_ = false;
            }

            void reset() noexcept
            {
                clear();
                keys_.clear();
                keys_.shrink_to_fit();
                vecinos_.clear();
                vecinos_.shrink_to_fit();
                contextazos_.clear();
                limits_ = index_limits_t{0, 0};
                viewed_file_ = memory_mapped_file_t{};
            }


            template <typename value_at, typename metric_at, typename callback_at = dummy_callback_t>
            add_result_t add(vector_key_t key, value_at &&, metric_at &&, index_update_config_t = {},
                             callback_at &&callback = callback_at{}) usearch_noexcept_m
            {
                add_result_t result;
                if (ya_armado_)
                    return result.failed("alpha-CNG: el indice ya fue construido; para agregar hay que reconstruir");
                std::size_t slot = nodes_count_.fetch_add(1);
                if (slot >= keys_.size())
                {
                    nodes_count_.fetch_sub(1);
                    return result.failed("Reserve capacity ahead of insertions!");
                }
                keys_[slot] = key;
                callback(at(static_cast<compressed_slot_t>(slot)));
                result.slot = static_cast<compressed_slot_t>(slot);
                result.new_size = slot + 1;
                return result;
            }


        private:
            template <typename metric_at>
            double distancia(metric_at &&metric, int a, int b)
            {
                return metric(at_const_(a), at_const_(b));
            }

            double distancia_real(double d)
            {
                if (raiz_ == true)
                {
                    if (d < 0)
                    {
                        d = 0;
                    }
                    return std::sqrt(factor_ * d);
                }
                return d;
            }

            template <typename metric_at>
            std::vector<std::vector<Candidato>> NNDescentFull(metric_at &&metric, int k, double rho, double delta,
                                                              std::mt19937 &gen, int hilos)
            {
                int n = size();

                std::uniform_int_distribution<int> randomazo(0, n - 1);

                std::vector<std::vector<Candidato>> B(n);
                std::vector<std::vector<int>> viejos(n);
                std::vector<std::vector<int>> nuevos(n);
                std::vector<std::vector<int>> viejos_prima(n);
                std::vector<std::vector<int>> nuevos_prima(n);

                std::vector<std::mutex> candados(n);

                std::vector<std::mt19937> generadores;
                for (int h = 0; h < hilos; h++)
                {
                    generadores.push_back(std::mt19937(gen()));
                }

                forpa_Threads(n, hilos, [&](int i, int h)
                              {
            std::uniform_int_distribution<int> randomazo_hilo(0, n - 1);
            B[i].reserve(k + 1);
            while (B[i].size() < k) {
                int temporal = randomazo_hilo(generadores[h]);
                if (temporal == i) {
                    continue;
                }
                if (revisar_repetidos(B[i], temporal) == true) {
                    continue;
                }
                B[i].push_back({temporal, (float)distancia(metric, i, temporal), true});
            }
            std::sort(B[i].begin(), B[i].end()); });

                int tope = (int)(rho * k);
                if (tope < 1)
                {
                    tope = 1;
                }

                int ronda = 0;

                while (true)
                {
                    ronda++;

                    forpa_Threads(n, hilos, [&](int i, int h)
                                  {
                viejos[i].clear();
                nuevos[i].clear();
                viejos_prima[i].clear();
                nuevos_prima[i].clear(); });

                    forpa_Threads(n, hilos, [&](int i, int h)
                                  {
                std::vector<int> temporal;
                for (int j = 0; j < B[i].size(); j++) {
                    if (B[i][j].explorado == false) {
                        viejos[i].push_back(B[i][j].id);
                    }
                    else {
                        temporal.push_back(j);
                    }
                }

                std::shuffle(temporal.begin(), temporal.end(), generadores[h]);
                int tempo2 = temporal.size();
                if (tempo2 > tope) {
                    tempo2 = tope;
                }

                for (int z = 0; z < tempo2; z++) {
                    nuevos[i].push_back(B[i][temporal[z]].id);
                    B[i][temporal[z]].explorado = false;
                } });

                    forpa_Threads(n, hilos, [&](int z, int h)
                                  {
                for (int j = 0; j < nuevos[z].size(); j++) {
                    int temp = nuevos[z][j];
                    candados[temp].lock();
                    nuevos_prima[temp].push_back(z);
                    candados[temp].unlock();
                }
                for (int j = 0; j < viejos[z].size(); j++) {
                    int temp = viejos[z][j];
                    candados[temp].lock();
                    viejos_prima[temp].push_back(z);
                    candados[temp].unlock();
                } });

                    std::vector<long long> contador_hilo(hilos, 0);
                    forpa_Threads(n, hilos, [&](int i, int h)
                                  {
                long long contador = 0;

                std::shuffle(viejos_prima[i].begin(), viejos_prima[i].end(), generadores[h]);
                for (int j = 0; j < viejos_prima[i].size() && j < tope; j++) {
                    viejos[i].push_back(viejos_prima[i][j]);
                }

                std::shuffle(nuevos_prima[i].begin(), nuevos_prima[i].end(), generadores[h]);
                for (int j = 0; j < nuevos_prima[i].size() && j < tope; j++) {
                    nuevos[i].push_back(nuevos_prima[i][j]);
                }

                for (int indice = 0; indice < nuevos[i].size(); indice++) {
                    for (int j = indice + 1; j < nuevos[i].size(); j++) {
                        int u1 = nuevos[i][indice];
                        int u2 = nuevos[i][j];
                        if (u1 == u2) {
                            continue;
                        }
                        float distancia_probar = distancia(metric, u1, u2);
                        if (distancia_probar < B[u1].back().dist) {
                            candados[u1].lock();
                            contador = contador + updateNN(B[u1], {u2, distancia_probar, true});
                            candados[u1].unlock();
                        }
                        if (distancia_probar < B[u2].back().dist) {
                            candados[u2].lock();
                            contador = contador + updateNN(B[u2], {u1, distancia_probar, true});
                            candados[u2].unlock();
                        }
                    }
                }

                for (int indice = 0; indice < nuevos[i].size(); indice++) {
                    for (int j = 0; j < viejos[i].size(); j++) {
                        int u1 = nuevos[i][indice];
                        int u2 = viejos[i][j];
                        if (u1 == u2) {
                            continue;
                        }
                        float distancia_probar = distancia(metric, u1, u2);
                        if (distancia_probar < B[u1].back().dist) {
                            candados[u1].lock();
                            contador = contador + updateNN(B[u1], {u2, distancia_probar, true});
                            candados[u1].unlock();
                        }
                        if (distancia_probar < B[u2].back().dist) {
                            candados[u2].lock();
                            contador = contador + updateNN(B[u2], {u1, distancia_probar, true});
                            candados[u2].unlock();
                        }
                    }
                }

                contador_hilo[h] = contador_hilo[h] + contador; });

                    long long contador = 0;
                    for (int h = 0; h < hilos; h++)
                    {
                        contador = contador + contador_hilo[h];
                    }

                    if (contador < delta * n * k)
                    {
                        return B;
                    }
                }
            }

            template <typename metric_at>
            std::vector<int> prunning(metric_at &&metric, int p, std::vector<Candidato> &V, double delta,
                                      double torque, int m, TablaDistancias &tabla)
            {
                int tam = V.size();
                std::vector<int> S;

                for (int i = 0; i < V.size(); i++)
                {
                    if (V[i].id == p)
                    {
                        continue;
                    }
                    double distancia1 = distancia_real(V[i].dist);

                    bool podado = false;
                    for (int j = 0; j < S.size(); j++)
                    {
                        int casilla = i * tam + S[j];
                        if (tabla.sello[casilla] != tabla.epoca)
                        {
                            tabla.valor[casilla] = (float)distancia_real(distancia(metric, V[i].id, V[S[j]].id));
                            tabla.sello[casilla] = tabla.epoca;
                        }
                        double distancia2 = tabla.valor[casilla];
                        if (distancia1 > delta * distancia2 + (delta + 1) * torque)
                        {
                            podado = true;
                            break;
                        }
                    }
                    if (podado == true)
                    {
                        continue;
                    }
                    else
                    {
                        S.push_back(i);
                        if (S.size() >= m)
                        {
                            break;
                        }
                    }
                }

                return S;
            }

            template <typename metric_at>
            std::vector<int> adaptive_prunning(metric_at &&metric, int p, std::vector<Candidato> V, int m, double alfa_0,
                                               double alfa_max, double alfa_incremento, double torque,
                                               TablaDistancias &tabla)
            {
                std::sort(V.begin(), V.end());

                int tam = V.size();
                if (tabla.valor.size() < tam * tam)
                {
                    tabla.valor.assign(tam * tam, 0.0f);
                    tabla.sello.assign(tam * tam, 0);
                    tabla.epoca = 0;
                }
                tabla.epoca++;

                double alfa = alfa_0;
                std::vector<int> S;

                while (S.size() < m / 2 && alfa <= alfa_max + 1e-9)
                {
                    S = prunning(metric, p, V, alfa, torque, m, tabla);
                    alfa = alfa + alfa_incremento;
                }

                std::vector<int> resultado;
                int limite = m;
                if (S.size() < m)
                {
                    limite = S.size();
                }
                for (int i = 0; i < limite; i++)
                {
                    resultado.push_back(V[S[i]].id);
                }

                return resultado;
            }

            template <typename metric_at, typename consulta_at>
            std::vector<Candidato> beam_search(metric_at &&metric, consulta_at &&consulta, int s, int L, int k, Contexto &contextinho) const
            {
                if (contextinho.marca.size() != size())
                {
                    contextinho.marca.assign(size(), 0);
                    contextinho.epoca = 0;
                }

                contextinho.epoca++;

                std::vector<Candidato> Q;
                Candidato temp;
                temp.id = s;
                contextinho.dist_contadas++;
                temp.dist = metric(consulta, at_const_(s));
                temp.explorado = false;
                Q.push_back(temp);
                contextinho.marca[s] = contextinho.epoca;

                int indice = 0;
                while (indice < Q.size())
                {
                    Q[indice].explorado = true;
                    int u = Q[indice].id;
                    int menor = Q.size();
                    contextinho.pisados++;

                    const std::vector<int> &vecinos = vecinos_[u];
                    for (int i = 0; i < vecinos.size(); i++)
                    {
                        int v = vecinos[i];
                        if (contextinho.marca[v] == contextinho.epoca)
                        {
                            continue;
                        }
                        contextinho.marca[v] = contextinho.epoca;
                        Candidato temp;
                        temp.id = v;
                        contextinho.dist_contadas++;
                        temp.dist = metric(consulta, at_const_(v));
                        temp.explorado = false;
                        int posicion = insertar_ordenado(Q, temp, L);
                        if (posicion != -1 && posicion < menor)
                        {
                            menor = posicion;
                        }
                    }

                    if (menor <= indice)
                    {
                        indice = menor;
                    }
                    else
                    {
                        indice++;
                    }
                    while (indice < Q.size() && Q[indice].explorado == true)
                    {
                        indice++;
                    }
                }

                if (Q.size() > k)
                {
                    Q.resize(k);
                }
                return Q;
            }

            template <typename metric_at, typename consulta_at>
            std::vector<Candidato> beam_search_visitados(metric_at &&metric, consulta_at &&consulta, int s, int L, int C, Contexto &contextinho)
            {
                if (contextinho.marca.size() != size())
                {
                    contextinho.marca.assign(size(), 0);
                    contextinho.epoca = 0;
                }

                contextinho.epoca++;

                std::vector<Candidato> Q;
                std::vector<Candidato> visitados;

                Candidato temp;
                temp.id = s;
                temp.dist = metric(consulta, at_const_(s));
                temp.explorado = false;
                Q.push_back(temp);
                visitados.push_back(temp);
                contextinho.marca[s] = contextinho.epoca;

                int indice = 0;
                while (indice < Q.size())
                {
                    Q[indice].explorado = true;
                    int u = Q[indice].id;
                    int menor = Q.size();

                    const std::vector<int> &vecinos = vecinos_[u];
                    for (int i = 0; i < vecinos.size(); i++)
                    {
                        int v = vecinos[i];
                        if (contextinho.marca[v] == contextinho.epoca)
                        {
                            continue;
                        }
                        contextinho.marca[v] = contextinho.epoca;
                        double dist_v = metric(consulta, at_const_(v));
                        Candidato temp;
                        temp.id = v;
                        temp.dist = dist_v;
                        temp.explorado = false;
                        visitados.push_back(temp);
                        int posicion = insertar_ordenado(Q, temp, L);
                        if (posicion != -1 && posicion < menor)
                        {
                            menor = posicion;
                        }
                    }

                    if (menor <= indice)
                    {
                        indice = menor;
                    }
                    else
                    {
                        indice++;
                    }
                    while (indice < Q.size() && Q[indice].explorado == true)
                    {
                        indice++;
                    }
                }

                if (visitados.size() > C)
                {
                    std::nth_element(visitados.begin(), visitados.begin() + C, visitados.end());
                    visitados.resize(C);
                }
                return visitados;
            }

            void esqueleto(std::vector<std::vector<Candidato>> &B)
            {
                int n = B.size();
                for (int i = 0; i < n; i++)
                {
                    for (int j = 0; j < B[i].size(); j++)
                    {
                        vecinos_[i].push_back(B[i][j].id);
                    }
                }
            }

            void dfs(int inicio, std::vector<bool> &alcanzado)
            {
                std::vector<int> pila;
                pila.push_back(inicio);
                alcanzado[inicio] = true;
                while (pila.size() > 0)
                {
                    int u = pila.back();
                    pila.pop_back();
                    std::vector<int> &vecinos = vecinos_[u];
                    for (int i = 0; i < vecinos.size(); i++)
                    {
                        int v = vecinos[i];
                        if (alcanzado[v] == true)
                        {
                            continue;
                        }
                        alcanzado[v] = true;
                        pila.push_back(v);
                    }
                }
            }

        public:
            template <typename metric_at>
            index_acng_build_result_t build(metric_at &&metric, byte_t const *centroide, index_acng_config_t const &config,
                                            bool raiz, double factor, std::size_t obreros)
            {
                index_acng_build_result_t result;
                int n = size();

                raiz_ = raiz;
                factor_ = factor;
                ya_armado_ = false;

                int K = config.K;
                int m = config.M;
                int L = config.L;
                int C = config.C;
                double alfa_0 = config.alfa_0;
                double alfa_max = config.alfa_max;
                double alfa_incremento = config.alfa_incremento;
                double torque = config.torque;
                int hilos = obreros;
                std::mt19937 gen(config.semilla != 0 ? (std::uint32_t)config.semilla : std::random_device{}());

                std::vector<std::vector<Candidato>> B = NNDescentFull(metric, K, config.rho, config.delta, gen, hilos);
                esqueleto(B);
                B.clear();

                std::uniform_int_distribution<int> aleatorio(0, n - 1);
                Contexto contextinho;
                std::vector<Candidato> resultado = beam_search(metric, centroide, aleatorio(gen), L, 1, contextinho);
                int s = resultado[0].id;

                fases_2_a_4(metric, config, s, hilos);
                return result;
            }

        private:
            template <typename metric_at>
            void fases_2_a_4(metric_at &&metric, index_acng_config_t const &config, int s, int hilos)
            {
                int n = size();
                int m = config.M;
                int L = config.L;
                int C = config.C;
                double alfa_0 = config.alfa_0;
                double alfa_max = config.alfa_max;
                double alfa_incremento = config.alfa_incremento;
                double torque = config.torque;
                Contexto contextinho;

                std::vector<std::vector<int>> N(n);
                std::vector<Contexto> contextinhos(hilos);
                std::vector<TablaDistancias> tablas(hilos);
                forpa_Threads(n, hilos, [&](int i, int h)
                              {
            std::vector<Candidato> V = beam_search_visitados(metric, at_const_(i), s, L, C, contextinhos[h]);
            N[i] = adaptive_prunning(metric, i, V, m, alfa_0, alfa_max, alfa_incremento, torque, tablas[h]); });

                std::vector<std::vector<int>> inversas(n);
                std::vector<std::mutex> candaditos(n);
                forpa_Threads(n, hilos, [&](int p, int h)
                              {
            for (int j = 0; j < N[p].size(); j++) {
                int u = N[p][j];
                candaditos[u].lock();
                inversas[u].push_back(p);
                candaditos[u].unlock();
            } });
                forpa_Threads(n, hilos, [&](int u, int h)
                              {
            for (int j = 0; j < inversas[u].size(); j++) {
                int p = inversas[u][j];
                bool repetido = false;
                for (int z = 0; z < N[u].size(); z++) {
                    if (N[u][z] == p) {
                        repetido = true;
                        break;
                    }
                }
                if (repetido == false) {
                    N[u].push_back(p);
                }
            } });
                inversas.clear();

                forpa_Threads(n, hilos, [&](int p, int h){
                    if (N[p].size() <= m) {
                        return;
                    }
                    std::vector<Candidato> V;
                    for (int j = 0; j < N[p].size(); j++) {
                        int u = N[p][j];
                        V.push_back({u, (float)distancia(metric, p, u), false});
                    }
                    N[p] = adaptive_prunning(metric, p, V, m, alfa_0, alfa_max, alfa_incremento, torque, tablas[h]); 
                });

                for (int i = 0; i < n; i++)
                {
                    vecinos_[i] = N[i];
                }
                N.clear();

                std::vector<bool> alcanzado(n, false);
                dfs(s, alcanzado);
                for (int r = 0; r < n; r++)
                {
                    if (alcanzado[r] == true)
                    {
                        continue;
                    }
                    std::vector<Candidato> resultado = beam_search(metric, at_const_(r), s, L, 1, contextinho);
                    int padre = resultado[0].id;
                    vecinos_[padre].push_back(r);
                    dfs(r, alcanzado);
                }

                s_ = s;
                M_ = config.M;
                ya_armado_ = true;
            }

        public:

            template <typename value_at, typename metric_at, typename predicate_at = dummy_predicate_t>
            search_result_t search(value_at &&query, std::size_t wanted, metric_at &&metric,
                                   index_search_config_t config = {},
                                   predicate_at &&predicate = predicate_at{}) const usearch_noexcept_m
            {
                search_result_t result;
                int n = size();
                if (n == 0 || wanted == 0)
                    return result;
                if (!ya_armado_)
                    return result.failed("alpha-CNG: hay que llamar a build() antes de buscar");
                if (config.thread >= contextazos_.size())
                    return result.failed("alpha-CNG: thread fuera de rango (reserve con mas hilos)");

                Contexto &contextinho = contextazos_[config.thread];
                contextinho.dist_contadas = 0;
                contextinho.pisados = 0;

                std::vector<Candidato> Q;
                if (config.exact)
                {
                    for (int v = 0; v < n; v++)
                    {
                        Candidato temp;
                        temp.id = v;
                        contextinho.dist_contadas++;
                        temp.dist = metric(query, at_const_(v));
                        temp.explorado = true;
                        Q.push_back(temp);
                    }
                    std::sort(Q.begin(), Q.end());
                }
                else
                {
                    int L = (std::max)(config.expansion, wanted);
                    Q = beam_search(metric, query, s_, L, L, contextinho);
                }

                for (int i = 0; i < Q.size() && result.encontrados.size() < wanted; i++)
                {
                    member_cref_t member = at_const_(Q[i].id);
                    if (!predicate(member))
                    {
                        continue;
                    }
                    result.encontrados.push_back(match_t(member, static_cast<distance_t>(Q[i].dist)));
                }
                result.count = result.encontrados.size();
                result.computed_distances = contextinho.dist_contadas;
                result.visited_members = contextinho.pisados;
                return result;
            }


            std::size_t serialized_length() const noexcept
            {
                std::size_t total = sizeof(index_acng_header_t) + size() * sizeof(vector_key_t);
                for (std::size_t i = 0; i != size(); ++i)
                    total += sizeof(std::uint32_t) + vecinos_[i].size() * sizeof(int);
                return total;
            }

            template <typename output_callback_at, typename progress_at = dummy_progress_t>
            serialization_result_t save_to_stream(output_callback_at &&output, progress_at &&progress = {}) const noexcept
            {
                serialization_result_t result;
                if (size() && !ya_armado_)
                    return result.failed("alpha-CNG: hay que llamar a build() antes de guardar");

                index_acng_header_t header;
                header.size = size();
                header.entry_slot = static_cast<std::uint64_t>(s_);
                header.M = M_;
                if (!output(&header, sizeof(header)))
                    return result.failed("Failed to serialize the header into stream");

                if (header.size && !output(keys_.data(), header.size * sizeof(vector_key_t)))
                    return result.failed("Failed to serialize into stream");

                for (std::size_t i = 0; i != header.size; ++i)
                {
                    std::uint32_t cuantos = static_cast<std::uint32_t>(vecinos_[i].size());
                    if (!output(&cuantos, sizeof(cuantos)))
                        return result.failed("Failed to serialize into stream");
                    if (cuantos && !output(vecinos_[i].data(), cuantos * sizeof(int)))
                        return result.failed("Failed to serialize into stream");
                    if (!progress(i + 1, header.size))
                        return result.failed("Terminated by user");
                }
                return {};
            }

            template <typename input_callback_at, typename progress_at = dummy_progress_t>
            serialization_result_t load_from_stream(input_callback_at &&input, progress_at &&progress = {}) noexcept
            {
                serialization_result_t result;
                index_limits_t old_limits = limits_;
                reset();

                index_acng_header_t header;
                if (!input(&header, sizeof(header)))
                    return result.failed("Failed to pull the header from the stream");

                M_ = header.M;
                old_limits.members = header.size;
                try_reserve(old_limits);

                if (header.size && !input(keys_.data(), header.size * sizeof(vector_key_t)))
                    return result.failed("Failed to pull keys from the stream");

                for (std::size_t i = 0; i != header.size; ++i)
                {
                    std::uint32_t cuantos = 0;
                    if (!input(&cuantos, sizeof(cuantos)))
                        return result.failed("Failed to pull neighbors from the stream");
                    vecinos_[i].resize(cuantos);
                    if (cuantos && !input(vecinos_[i].data(), cuantos * sizeof(int)))
                        return result.failed("Failed to pull neighbors from the stream");
                    if (!progress(i + 1, header.size))
                        return result.failed("Terminated by user");
                }

                nodes_count_.store(header.size);
                s_ = static_cast<int>(header.entry_slot);
                ya_armado_ = header.size > 0;
                return {};
            }

            template <typename progress_at = dummy_progress_t>
            serialization_result_t view(memory_mapped_file_t file, std::size_t offset = 0,
                                        progress_at &&progress = {}) noexcept
            {
                serialization_result_t result = file.open_if_not();
                if (!result)
                    return result;
                result = load_from_stream(
                    [&](void *buffer, std::size_t length)
                    {
                        if (offset + length > file.size())
                            return false;
                        std::memcpy(buffer, file.data() + offset, length);
                        offset += length;
                        return true;
                    },
                    std::forward<progress_at>(progress));
                if (!result)
                    return result;
                viewed_file_ = std::move(file);
                return result;
            }

            template <typename progress_at = dummy_progress_t>
            serialization_result_t save(char const *file_path, progress_at &&progress = {}) const noexcept
            {
                output_file_t file(file_path);
                serialization_result_t io_result = file.open_if_not();
                if (!io_result)
                    return io_result;
                serialization_result_t stream_result = save_to_stream(
                    [&](void const *buffer, std::size_t length)
                    {
                        io_result = file.write(buffer, length);
                        return !!io_result;
                    },
                    std::forward<progress_at>(progress));
                if (!stream_result)
                    return stream_result;
                return io_result;
            }

            template <typename progress_at = dummy_progress_t>
            serialization_result_t load(char const *file_path, progress_at &&progress = {}) noexcept
            {
                input_file_t file(file_path);
                serialization_result_t io_result = file.open_if_not();
                if (!io_result)
                    return io_result;
                serialization_result_t stream_result = load_from_stream(
                    [&](void *buffer, std::size_t length)
                    {
                        io_result = file.read(buffer, length);
                        return !!io_result;
                    },
                    std::forward<progress_at>(progress));
                if (!stream_result)
                    return stream_result;
                return io_result;
            }
        };

    } // namespace usearch
} // namespace unum

#endif