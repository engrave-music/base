#pragma once

#include "loia/array.h"
#include "loia/str_view.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

template <usize N>
struct FixedStr {
    char data[N + 1]{};

    constexpr FixedStr() noexcept = default;

    constexpr FixedStr(const char (&lit)[N + 1]) noexcept {
        for (usize i = 0; i < N; ++i) {
            data[i] = lit[i];
        }
        data[N] = '\0';
    }

    constexpr explicit FixedStr(StrView sv) noexcept {
        const usize count = sv.size() < N ? sv.size() : N;
        for (usize i = 0; i < count; ++i) {
            data[i] = sv[i];
        }
        data[count] = '\0';
    }

    [[nodiscard]] static constexpr usize size() noexcept { return N; }

    [[nodiscard]] static constexpr bool empty() noexcept { return N == 0; }

    [[nodiscard]] constexpr const char *c_str() const noexcept { return data; }

    [[nodiscard]] constexpr StrView view() const noexcept { return StrView(data, N); }

    [[nodiscard]] constexpr operator StrView() const noexcept { return view(); }

    [[nodiscard]] constexpr char operator[](usize i) const noexcept { return data[i]; }

    [[nodiscard]] constexpr const char *begin() const noexcept { return data; }

    [[nodiscard]] constexpr const char *end() const noexcept { return data + N; }

    friend constexpr bool operator==(const FixedStr &, const FixedStr &) noexcept = default;
};

template <usize N>
FixedStr(const char (&)[N]) -> FixedStr<N - 1>;

namespace reflect {

using loia::FixedStr;

// Compiler-specific aggregate reflection backend isolated in detail so P2996
// can replace it without changing any caller-facing API.
namespace detail {

template <class T, int = (static_cast<void>(T{}), 0)>
consteval bool test_constexpr_default_init(int) noexcept {
    return true;
}

template <class T>
consteval bool test_constexpr_default_init(...) noexcept {
    return false;
}

template <class T>
inline constexpr bool is_constexpr_default_init_v = test_constexpr_default_init<T>(0);

template <class T>
inline constexpr T exemplar{};

template <class T>
consteval usize compute_field_count() noexcept {
    return static_cast<usize>(__builtin_structured_binding_size(T));
}

template <auto Ptr>
consteval const char *raw_member_name() noexcept {
    return __PRETTY_FUNCTION__;
}

struct ParsedMemberName {
    bool ok = false;
    usize start = 0;
    usize len = 0;
};

consteval bool is_ident_start(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

consteval bool is_ident_char(char c) noexcept { return is_ident_start(c) || (c >= '0' && c <= '9'); }

consteval ParsedMemberName parse_pretty_member_name(StrView raw) noexcept {
    const Optional<usize> end_opt = raw.rfind(']');
    if (!end_opt || *end_opt == 0) return {};
    const usize end = *end_opt;

    usize delim = end;
    while (delim > 0) {
        const char c = raw[delim - 1];
        if (c == '.' || c == '>' || c == ':') {
            break;
        }
        --delim;
    }
    if (delim == 0 || delim >= end) return {};

    const usize start = delim;
    const usize len = end - start;
    if (len == 0 || !is_ident_start(raw[start])) return {};
    for (usize i = 1; i < len; ++i) {
        if (!is_ident_char(raw[start + i])) return {};
    }
    return ParsedMemberName{true, start, len};
}

template <class Owner, class Member>
constexpr decltype(auto) forward_member(Member &m) noexcept {
    if constexpr (is_lvalue_reference_v<Owner>) {
        return (m);
    } else {
        return loia::move(m);
    }
}

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++26-extensions"
#endif

template <class T>
auto probe_reflectable_members(T &obj) {
    if constexpr (compute_field_count<T>() == 0) {
        return true_type{};
    } else {
        [[maybe_unused]] auto &[... fields] = obj;
        constexpr bool no_refs = (!is_reference_v<decltype(fields)> && ...);
        constexpr bool all_addressable = (requires { __builtin_addressof(fields); } && ...);
        return bool_constant<no_refs && all_addressable>{};
    }
}

template <class T>
inline constexpr bool reflectable_members_v = decltype(probe_reflectable_members(declval<T &>()))::value;

template <class T, usize I>
consteval StrView field_name_raw() noexcept {
    const auto &[... fields] = exemplar<T>;
    return StrView(raw_member_name<__builtin_addressof(fields...[I])>());
}

template <class T, usize I>
consteval auto make_field_name_fixed() noexcept {
    constexpr StrView raw = field_name_raw<T, I>();
    constexpr ParsedMemberName parsed = parse_pretty_member_name(raw);
    static_assert(parsed.ok, "loia::reflect: unexpected __PRETTY_FUNCTION__ format for aggregate member name");
    return FixedStr<parsed.len>(raw.substr(parsed.start, parsed.len));
}

template <class T, usize I>
inline constexpr auto field_name_storage = make_field_name_fixed<T, I>();

template <class T, usize... Is>
consteval Array<StrView, sizeof...(Is)> make_field_names_array(IndexSeq<Is...>) noexcept {
    if constexpr (sizeof...(Is) == 0) {
        return Array<StrView, 0>{};
    } else {
        return Array<StrView, sizeof...(Is)>{{field_name_storage<T, Is>.view()...}};
    }
}

template <class T>
inline constexpr Array<StrView, compute_field_count<T>()> field_names_storage =
    make_field_names_array<T>(MakeIndexSeq<compute_field_count<T>()>{});

template <class T, usize I>
auto field_type_probe(T &obj) {
    auto &[... fields] = obj;
    return type_identity<decltype(fields...[I])>{};
}

template <class T, usize I>
using field_type_t = typename decltype(field_type_probe<T, I>(declval<T &>()))::type;

template <usize I, class T>
constexpr decltype(auto) get_field_impl(T &&obj) noexcept {
    auto &&[... fields] = obj;
    return forward_member<T>(fields...[I]);
}

template <class T, class F>
constexpr decltype(auto) visit_fields_impl(T &&obj, F &&fn) {
    using Raw = remove_cvref_t<T>;
    if constexpr (compute_field_count<Raw>() == 0) {
        return loia::forward<F>(fn)();
    } else {
        auto &&[... fields] = obj;
        return loia::forward<F>(fn)(forward_member<T>(fields)...);
    }
}

template <class T, class F, usize... Is>
constexpr void for_each_field_indexed(T &&obj, F &&fn, IndexSeq<Is...>) {
    using Raw = remove_cvref_t<T>;
    if constexpr (sizeof...(Is) > 0) {
        auto &&[... fields] = obj;
        (static_cast<void>(fn(integral_constant<usize, Is>{}, field_name_storage<Raw, Is>.view(), forward_member<T>(fields...[Is]))), ...);
    }
}

template <class T, class M, usize... Is>
consteval usize field_index_of_impl(M T::*mp, IndexSeq<Is...>) noexcept {
    if constexpr (sizeof...(Is) == 0) {
        return 0;
    } else {
        const auto &[... fields] = exemplar<T>;
        const M *target = __builtin_addressof(exemplar<T>.*mp);
        usize found = sizeof...(Is);
        (([&]() {
             if constexpr (SameAs<remove_cv_t<decltype(fields...[Is])>, remove_cv_t<M>>) {
                 if (__builtin_addressof(fields...[Is]) == target) {
                     found = Is;
                 }
             }
         })(),
         ...);
        return found;
    }
}

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

} // namespace detail

template <class T>
concept AggregateClass = is_class_v<remove_cvref_t<T>> && !is_union_v<remove_cvref_t<T>> && __is_aggregate(remove_cvref_t<T>) &&
                         requires { __builtin_structured_binding_size(remove_cvref_t<T>); };

template <class T>
concept ReflectableAggregate = AggregateClass<T> && detail::reflectable_members_v<remove_cvref_t<T>>;

template <class T>
concept ConstexprExemplar = ReflectableAggregate<T> && detail::is_constexpr_default_init_v<remove_cvref_t<T>>;

template <class T>
    requires ReflectableAggregate<T>
inline constexpr usize field_count = detail::compute_field_count<remove_cvref_t<T>>();

template <class T, usize I>
    requires(ReflectableAggregate<T> && I < field_count<T>)
using field_type_t = detail::field_type_t<remove_cvref_t<T>, I>;

template <class T, usize I>
    requires(ConstexprExemplar<T> && I < field_count<T>)
[[nodiscard]] constexpr StrView field_name() noexcept {
    return detail::field_name_storage<remove_cvref_t<T>, I>.view();
}

template <class T>
    requires ConstexprExemplar<T>
[[nodiscard]] constexpr const Array<StrView, field_count<T>> &field_names() noexcept {
    return detail::field_names_storage<remove_cvref_t<T>>;
}

template <usize I, class T>
    requires(ReflectableAggregate<T> && I < field_count<T>)
[[nodiscard]] constexpr decltype(auto) get_field(T &&obj) noexcept {
    return detail::get_field_impl<I>(loia::forward<T>(obj));
}

template <class T, class F>
    requires ReflectableAggregate<T>
constexpr decltype(auto) visit_fields(T &&obj, F &&fn) {
    return detail::visit_fields_impl(loia::forward<T>(obj), loia::forward<F>(fn));
}

template <class T, class F>
    requires ConstexprExemplar<T>
constexpr void for_each_field(T &&obj, F &&fn) {
    detail::for_each_field_indexed(loia::forward<T>(obj), loia::forward<F>(fn), MakeIndexSeq<field_count<remove_cvref_t<T>>>{});
}

template <class T, class M>
    requires ConstexprExemplar<T>
[[nodiscard]] consteval usize field_index_of(M T::*mp) noexcept {
    return detail::field_index_of_impl<remove_cvref_t<T>>(mp, MakeIndexSeq<field_count<remove_cvref_t<T>>>{});
}

namespace detail {

struct CalibrationProbe {
    int alpha;
    double beta_2;
};

struct EmptyProbe {};

static_assert(ConstexprExemplar<CalibrationProbe>);
static_assert(field_count<CalibrationProbe> == 2);
static_assert(field_name<CalibrationProbe, 0>() == "alpha");
static_assert(field_name<CalibrationProbe, 1>() == "beta_2");
static_assert(field_names<CalibrationProbe>()[0] == "alpha");
static_assert(field_names<CalibrationProbe>()[1] == "beta_2");
static_assert(SameAs<loia::reflect::field_type_t<CalibrationProbe, 0>, int>);
static_assert(SameAs<loia::reflect::field_type_t<CalibrationProbe, 1>, double>);
static_assert(field_index_of(&CalibrationProbe::alpha) == 0);
static_assert(field_index_of(&CalibrationProbe::beta_2) == 1);

static_assert(ConstexprExemplar<EmptyProbe>);
static_assert(field_count<EmptyProbe> == 0);
static_assert(field_names<EmptyProbe>().empty());

} // namespace detail

} // namespace reflect

} // namespace loia
