#pragma once
#include <cstddef>
#include <cstdint>

namespace byte_emu::obf {

constexpr std::uint32_t fnv1a32(const char* s, std::uint32_t h = 0x811C9DC5u) {
    return (*s == '\0') ? h : fnv1a32(s + 1, (h ^ static_cast<std::uint8_t>(*s)) * 0x01000193u);
}

constexpr std::uint32_t seed_from_build() {
    constexpr const char* kFile = __FILE__;
    constexpr const char* kTime = __TIME__;
    constexpr const char* kDate = __DATE__;
    return fnv1a32(kFile) ^ fnv1a32(kTime) ^ fnv1a32(kDate);
}

constexpr std::uint32_t splitmix(std::uint32_t x) {
    x = (x ^ (x >> 16)) * 0x85ebca6bu;
    x = (x ^ (x >> 13)) * 0xc2b2ae35u;
    return x ^ (x >> 16);
}

template <typename CharT, std::size_t N, std::uint32_t K>
class EncStr {
    CharT storage_[N];

    static constexpr CharT mask(std::size_t i) {
        auto m = splitmix(K + static_cast<std::uint32_t>(i) * 0x9E3779B1u);
        return static_cast<CharT>((m >> ((i & 3) * 8)) & 0xFFu);
    }

public:
    constexpr EncStr(const CharT (&src)[N]) : storage_{} {
        for (std::size_t i = 0; i < N; ++i) {
            storage_[i] = static_cast<CharT>(src[i] ^ mask(i));
        }
    }

    void decrypt_into(CharT* out) const {
        for (std::size_t i = 0; i < N; ++i) {
            out[i] = static_cast<CharT>(storage_[i] ^ mask(i));
        }
    }

    constexpr std::size_t size() const noexcept { return N; }
};

template <typename CharT, std::size_t N>
struct StackStr {
    CharT buf[N];
    const CharT* c_str() const { return buf; }
    operator const CharT*() const { return buf; }
};

#if defined(_MSC_VER)
#define OBF_NOINLINE __declspec(noinline)
#else
#define OBF_NOINLINE __attribute__((noinline))
#endif

template <typename T>
OBF_NOINLINE T mba_add(T a, T b) {
    volatile T va = a, vb = b;
    T r = (va ^ vb) + ((va & vb) << 1);
    return r;
}

template <typename T>
OBF_NOINLINE T mba_sub(T a, T b) {
    volatile T va = a, vb = b;
    T r = (va ^ ~vb) + ((~va | vb) << 1) + static_cast<T>(2);
    return r;
}

template <typename T>
OBF_NOINLINE T mba_xor(T a, T b) {
    volatile T va = a, vb = b;
    T r = (va | vb) - (va & vb);
    return r;
}

template <typename T>
OBF_NOINLINE T mba_or(T a, T b) {
    volatile T va = a, vb = b;
    T r = (va & vb) + (va ^ vb);
    return r;
}

template <typename T>
OBF_NOINLINE T mba_and(T a, T b) {
    volatile T va = a, vb = b;
    T r = (va + vb) - (va | vb);
    return r;
}

template <typename T>
OBF_NOINLINE bool mba_eq(T a, T b) {
    volatile T va = a, vb = b;
    bool r = !((va - vb) | (vb - va));
    return r;
}

} // namespace byte_emu::obf

#define OBF_KEY_LINE_(line) \
    (::byte_emu::obf::splitmix(::byte_emu::obf::seed_from_build() ^ (static_cast<std::uint32_t>(line) * 0x9E3779B1u)))

#define OBF(s) \
    ([]() -> const char* { \
        static constexpr ::byte_emu::obf::EncStr<char, sizeof(s), OBF_KEY_LINE_(__LINE__)> enc_(s); \
        thread_local ::byte_emu::obf::StackStr<char, sizeof(s)> buf_; \
        enc_.decrypt_into(buf_.buf); \
        return buf_.buf; \
    }())

#define OBF_W(s) \
    ([]() -> const wchar_t* { \
        static constexpr ::byte_emu::obf::EncStr<wchar_t, sizeof(s) / sizeof(wchar_t), OBF_KEY_LINE_(__LINE__)> enc_(s); \
        thread_local ::byte_emu::obf::StackStr<wchar_t, sizeof(s) / sizeof(wchar_t)> buf_; \
        enc_.decrypt_into(buf_.buf); \
        return buf_.buf; \
    }())

#define MBA_ADD(a, b) (::byte_emu::obf::mba_add((a), (b)))
#define MBA_SUB(a, b) (::byte_emu::obf::mba_sub((a), (b)))
#define MBA_XOR(a, b) (::byte_emu::obf::mba_xor((a), (b)))
#define MBA_OR(a, b)  (::byte_emu::obf::mba_or((a), (b)))
#define MBA_AND(a, b) (::byte_emu::obf::mba_and((a), (b)))
#define MBA_EQ(a, b)  (::byte_emu::obf::mba_eq((a), (b)))
