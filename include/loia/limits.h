#pragma once

#include "loia/traits.h"
#include "loia/types.h"

namespace loia {

template <class T>
struct Limits {
    static constexpr bool is_specialized = false;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = false;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = 0;
};

template <class T>
struct Limits<const T> : Limits<T> {};

template <class T>
struct Limits<volatile T> : Limits<T> {};

template <class T>
struct Limits<const volatile T> : Limits<T> {};

template <>
struct Limits<bool> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = 1;

    [[nodiscard]] static constexpr bool min() noexcept { return false; }

    [[nodiscard]] static constexpr bool max() noexcept { return true; }

    [[nodiscard]] static constexpr bool lowest() noexcept { return false; }

    [[nodiscard]] static constexpr bool epsilon() noexcept { return false; }

    [[nodiscard]] static constexpr bool infinity() noexcept { return false; }

    [[nodiscard]] static constexpr bool quiet_nan() noexcept { return false; }
};

template <>
struct Limits<char> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = (static_cast<char>(-1) < static_cast<char>(0));
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = is_signed ? (__CHAR_BIT__ - 1) : __CHAR_BIT__;

    [[nodiscard]] static constexpr char min() noexcept { return is_signed ? static_cast<char>(-__SCHAR_MAX__ - 1) : static_cast<char>(0); }

    [[nodiscard]] static constexpr char max() noexcept {
        return is_signed ? static_cast<char>(__SCHAR_MAX__) : static_cast<char>(static_cast<unsigned char>(~0u));
    }

    [[nodiscard]] static constexpr char lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr char epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr char infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr char quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<signed char> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = __CHAR_BIT__ - 1;

    [[nodiscard]] static constexpr signed char min() noexcept { return static_cast<signed char>(-__SCHAR_MAX__ - 1); }

    [[nodiscard]] static constexpr signed char max() noexcept { return static_cast<signed char>(__SCHAR_MAX__); }

    [[nodiscard]] static constexpr signed char lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr signed char epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr signed char infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr signed char quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<unsigned char> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = __CHAR_BIT__;

    [[nodiscard]] static constexpr unsigned char min() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned char max() noexcept { return static_cast<unsigned char>(~0u); }

    [[nodiscard]] static constexpr unsigned char lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned char epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned char infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned char quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<char8_t> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(char8_t) * __CHAR_BIT__);

    [[nodiscard]] static constexpr char8_t min() noexcept { return 0; }

    [[nodiscard]] static constexpr char8_t max() noexcept { return static_cast<char8_t>(~0u); }

    [[nodiscard]] static constexpr char8_t lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr char8_t epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr char8_t infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr char8_t quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<char16_t> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(char16_t) * __CHAR_BIT__);

    [[nodiscard]] static constexpr char16_t min() noexcept { return 0; }

    [[nodiscard]] static constexpr char16_t max() noexcept { return static_cast<char16_t>(~0u); }

    [[nodiscard]] static constexpr char16_t lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr char16_t epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr char16_t infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr char16_t quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<char32_t> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(char32_t) * __CHAR_BIT__);

    [[nodiscard]] static constexpr char32_t min() noexcept { return 0; }

    [[nodiscard]] static constexpr char32_t max() noexcept { return static_cast<char32_t>(~0u); }

    [[nodiscard]] static constexpr char32_t lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr char32_t epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr char32_t infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr char32_t quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<wchar_t> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = (static_cast<wchar_t>(-1) < static_cast<wchar_t>(0));
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(wchar_t) * __CHAR_BIT__ - (is_signed ? 1 : 0));

    [[nodiscard]] static constexpr wchar_t min() noexcept { return static_cast<wchar_t>(__WCHAR_MIN__); }

    [[nodiscard]] static constexpr wchar_t max() noexcept { return static_cast<wchar_t>(__WCHAR_MAX__); }

    [[nodiscard]] static constexpr wchar_t lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr wchar_t epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr wchar_t infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr wchar_t quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<short> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(short) * __CHAR_BIT__ - 1);

    [[nodiscard]] static constexpr short min() noexcept { return static_cast<short>(-__SHRT_MAX__ - 1); }

    [[nodiscard]] static constexpr short max() noexcept { return static_cast<short>(__SHRT_MAX__); }

    [[nodiscard]] static constexpr short lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr short epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr short infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr short quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<unsigned short> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(unsigned short) * __CHAR_BIT__);

    [[nodiscard]] static constexpr unsigned short min() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned short max() noexcept { return static_cast<unsigned short>(~0u); }

    [[nodiscard]] static constexpr unsigned short lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned short epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned short infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned short quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<int> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(int) * __CHAR_BIT__ - 1);

    [[nodiscard]] static constexpr int min() noexcept { return -__INT_MAX__ - 1; }

    [[nodiscard]] static constexpr int max() noexcept { return __INT_MAX__; }

    [[nodiscard]] static constexpr int lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr int epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr int infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr int quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<unsigned int> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(unsigned int) * __CHAR_BIT__);

    [[nodiscard]] static constexpr unsigned int min() noexcept { return 0u; }

    [[nodiscard]] static constexpr unsigned int max() noexcept { return ~0u; }

    [[nodiscard]] static constexpr unsigned int lowest() noexcept { return 0u; }

    [[nodiscard]] static constexpr unsigned int epsilon() noexcept { return 0u; }

    [[nodiscard]] static constexpr unsigned int infinity() noexcept { return 0u; }

    [[nodiscard]] static constexpr unsigned int quiet_nan() noexcept { return 0u; }
};

template <>
struct Limits<long> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(long) * __CHAR_BIT__ - 1);

    [[nodiscard]] static constexpr long min() noexcept { return -__LONG_MAX__ - 1L; }

    [[nodiscard]] static constexpr long max() noexcept { return __LONG_MAX__; }

    [[nodiscard]] static constexpr long lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr long epsilon() noexcept { return 0L; }

    [[nodiscard]] static constexpr long infinity() noexcept { return 0L; }

    [[nodiscard]] static constexpr long quiet_nan() noexcept { return 0L; }
};

template <>
struct Limits<unsigned long> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(unsigned long) * __CHAR_BIT__);

    [[nodiscard]] static constexpr unsigned long min() noexcept { return 0UL; }

    [[nodiscard]] static constexpr unsigned long max() noexcept { return ~0UL; }

    [[nodiscard]] static constexpr unsigned long lowest() noexcept { return 0UL; }

    [[nodiscard]] static constexpr unsigned long epsilon() noexcept { return 0UL; }

    [[nodiscard]] static constexpr unsigned long infinity() noexcept { return 0UL; }

    [[nodiscard]] static constexpr unsigned long quiet_nan() noexcept { return 0UL; }
};

template <>
struct Limits<long long> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(long long) * __CHAR_BIT__ - 1);

    [[nodiscard]] static constexpr long long min() noexcept { return -__LONG_LONG_MAX__ - 1LL; }

    [[nodiscard]] static constexpr long long max() noexcept { return __LONG_LONG_MAX__; }

    [[nodiscard]] static constexpr long long lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr long long epsilon() noexcept { return 0LL; }

    [[nodiscard]] static constexpr long long infinity() noexcept { return 0LL; }

    [[nodiscard]] static constexpr long long quiet_nan() noexcept { return 0LL; }
};

template <>
struct Limits<unsigned long long> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(unsigned long long) * __CHAR_BIT__);

    [[nodiscard]] static constexpr unsigned long long min() noexcept { return 0ULL; }

    [[nodiscard]] static constexpr unsigned long long max() noexcept { return ~0ULL; }

    [[nodiscard]] static constexpr unsigned long long lowest() noexcept { return 0ULL; }

    [[nodiscard]] static constexpr unsigned long long epsilon() noexcept { return 0ULL; }

    [[nodiscard]] static constexpr unsigned long long infinity() noexcept { return 0ULL; }

    [[nodiscard]] static constexpr unsigned long long quiet_nan() noexcept { return 0ULL; }
};

template <>
struct Limits<f32> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = false;
    static constexpr bool is_iec559 = true;
    static constexpr int digits = __FLT_MANT_DIG__;

    [[nodiscard]] static constexpr f32 min() noexcept { return __FLT_MIN__; }

    [[nodiscard]] static constexpr f32 max() noexcept { return __FLT_MAX__; }

    [[nodiscard]] static constexpr f32 lowest() noexcept { return -__FLT_MAX__; }

    [[nodiscard]] static constexpr f32 epsilon() noexcept { return __FLT_EPSILON__; }

    [[nodiscard]] static constexpr f32 infinity() noexcept { return __builtin_huge_valf(); }

    [[nodiscard]] static constexpr f32 quiet_nan() noexcept { return __builtin_nanf(""); }
};

template <>
struct Limits<f64> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = false;
    static constexpr bool is_iec559 = true;
    static constexpr int digits = __DBL_MANT_DIG__;

    [[nodiscard]] static constexpr f64 min() noexcept { return __DBL_MIN__; }

    [[nodiscard]] static constexpr f64 max() noexcept { return __DBL_MAX__; }

    [[nodiscard]] static constexpr f64 lowest() noexcept { return -__DBL_MAX__; }

    [[nodiscard]] static constexpr f64 epsilon() noexcept { return __DBL_EPSILON__; }

    [[nodiscard]] static constexpr f64 infinity() noexcept { return __builtin_huge_val(); }

    [[nodiscard]] static constexpr f64 quiet_nan() noexcept { return __builtin_nan(""); }
};

template <>
struct Limits<long double> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = false;
    static constexpr bool is_iec559 = true;
    static constexpr int digits = __LDBL_MANT_DIG__;

    [[nodiscard]] static constexpr long double min() noexcept { return __LDBL_MIN__; }

    [[nodiscard]] static constexpr long double max() noexcept { return __LDBL_MAX__; }

    [[nodiscard]] static constexpr long double lowest() noexcept { return -__LDBL_MAX__; }

    [[nodiscard]] static constexpr long double epsilon() noexcept { return __LDBL_EPSILON__; }

    [[nodiscard]] static constexpr long double infinity() noexcept { return __builtin_huge_vall(); }

    [[nodiscard]] static constexpr long double quiet_nan() noexcept { return __builtin_nanl(""); }
};

template <class T>
    requires(Limits<T>::is_integer)
[[nodiscard]] constexpr T min_value() noexcept {
    return Limits<T>::min();
}

template <class T>
    requires(Limits<T>::is_iec559)
[[nodiscard]] constexpr T min_positive() noexcept {
    return Limits<T>::min();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T max_value() noexcept {
    return Limits<T>::max();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T lowest_value() noexcept {
    return Limits<T>::lowest();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T epsilon() noexcept {
    return Limits<T>::epsilon();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T infinity() noexcept {
    return Limits<T>::infinity();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T quiet_nan() noexcept {
    return Limits<T>::quiet_nan();
}

} // namespace loia
