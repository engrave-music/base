#pragma once

#include "base/alloc.h"
#include "base/expected.h"
#include "base/fmt.h"
#include "base/optional.h"
#include "base/small_vec.h"
#include "base/str_view.h"
#include "base/string.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

// Strict RFC 3629 UTF-8 validation (rejects overlongs, UTF-16 surrogates, > U+10FFFF, and truncated sequences).
[[nodiscard]] bool is_valid_utf8(StrView text) noexcept;

// Replaces each maximal ill-formed UTF-8 subpart with a single U+FFFD ("\xEF\xBF\xBD").
[[nodiscard]] String repair_utf8(StrView text);

enum class JsonErrorCode : u8 {
    None = 0,
    UnexpectedEof,
    UnexpectedChar,
    TrailingContent,
    InvalidSyntax,
    InvalidString,
    InvalidEscape,
    InvalidSurrogate,
    InvalidUtf8,
    InvalidNumber,
    NumberOutOfRange,
    DepthExceeded,
    ExpectedNull,
    ExpectedBool,
    ExpectedNumber,
    ExpectedInt,
    ExpectedString,
    ExpectedArray,
    ExpectedObject,
    MissingKey,
    UnknownKey,
    ConstraintViolated,
};

[[nodiscard]] StrView json_error_code_name(JsonErrorCode code) noexcept;

struct JsonError {
    JsonErrorCode code = JsonErrorCode::None;
    usize offset = 0;
    // Non-owning diagnostic view; backing storage (typically a static literal) must outlive any consumer of this error.
    StrView detail{};

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return code != JsonErrorCode::None; }

    friend constexpr bool operator==(const JsonError &, const JsonError &) noexcept = default;
};

[[nodiscard]] String format_json_error(const JsonError &err, StrView input);

enum class JsonKind : u8 {
    Null = 0,
    Bool,
    Int,
    Uint,
    Double,
    String,
    Array,
    Object,
};

struct Json;
struct JsonArray;
struct JsonObject;

[[nodiscard]] bool json_equal(const Json &a, const Json &b, bool order_sensitive_objects = false) noexcept;

static_assert(sizeof(usize) == 8, "base::Json 32-byte layout requires a 64-bit platform");

struct JsonArray {
    using value_type = Json;
    using size_type = usize;
    using difference_type = isize;
    using reference = Json &;
    using const_reference = const Json &;
    using pointer = Json *;
    using const_pointer = const Json *;
    using iterator = Json *;
    using const_iterator = const Json *;

    JsonArray() noexcept = default;
    JsonArray(const JsonArray &other);

    JsonArray(JsonArray &&other) noexcept
        : data_(base::exchange(other.data_, nullptr)), size_(base::exchange(other.size_, 0)), cap_(base::exchange(other.cap_, 0)) {}

    JsonArray &operator=(JsonArray other) noexcept;
    ~JsonArray() noexcept;

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] usize size() const noexcept { return size_; }

    [[nodiscard]] usize capacity() const noexcept { return cap_; }

    void clear() noexcept;
    void reserve(usize n);

    [[nodiscard]] pointer data() noexcept { return data_; }

    [[nodiscard]] const_pointer data() const noexcept { return data_; }

    [[nodiscard]] iterator begin() noexcept { return data_; }

    [[nodiscard]] iterator end() noexcept;

    [[nodiscard]] const_iterator begin() const noexcept { return data_; }

    [[nodiscard]] const_iterator end() const noexcept;

    [[nodiscard]] const_iterator cbegin() const noexcept { return data_; }

    [[nodiscard]] const_iterator cend() const noexcept;

    [[nodiscard]] reference front() noexcept;
    [[nodiscard]] const_reference front() const noexcept;

    [[nodiscard]] reference back() noexcept;
    [[nodiscard]] const_reference back() const noexcept;

    [[nodiscard]] reference operator[](usize index) noexcept;
    [[nodiscard]] const_reference operator[](usize index) const noexcept;

    [[nodiscard]] pointer get(usize index) noexcept;
    [[nodiscard]] const_pointer get(usize index) const noexcept;

    void push_back(const Json &value);
    void push_back(Json &&value);

    template <class... Args>
        requires(is_constructible_v<Json, Args &&...>)
    reference emplace_back(Args &&...args);

    void pop_back() noexcept;

    void swap(JsonArray &other) noexcept {
        base::swap(data_, other.data_);
        base::swap(size_, other.size_);
        base::swap(cap_, other.cap_);
    }

    friend bool operator==(const JsonArray &lhs, const JsonArray &rhs) noexcept;

    friend bool operator!=(const JsonArray &lhs, const JsonArray &rhs) noexcept { return !(lhs == rhs); }

private:
    [[nodiscard]] static constexpr usize max_size() noexcept;
    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept;
    void reallocate_to(usize new_cap);

    Json *data_ = nullptr;
    usize size_ = 0;
    usize cap_ = 0;
};

inline void swap(JsonArray &a, JsonArray &b) noexcept { a.swap(b); }

static_assert(sizeof(JsonArray) == 24 && alignof(JsonArray) == 8, "base::JsonArray must be 24 bytes and 8-byte aligned");

template <>
struct IsTriviallyRelocatable<JsonArray> : true_type {};

// Sorted mode maintains strictly ascending, unique keys (binary search on lookup).
struct JsonObject {
    using value_type = Pair<String, Json>;
    using size_type = usize;
    using difference_type = isize;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = value_type *;
    using const_pointer = const value_type *;
    using iterator = value_type *;
    using const_iterator = const value_type *;

    JsonObject() noexcept = default;

    [[nodiscard]] static JsonObject unsorted() noexcept { return JsonObject(); }

    [[nodiscard]] static JsonObject sorted() noexcept {
        JsonObject obj;
        obj.cap_and_flags_ = kSortedFlag;
        return obj;
    }

    JsonObject(const JsonObject &other);

    JsonObject(JsonObject &&other) noexcept
        : data_(base::exchange(other.data_, nullptr)), size_(base::exchange(other.size_, 0)), cap_and_flags_(other.cap_and_flags_) {
        other.cap_and_flags_ &= kSortedFlag;
    }

    JsonObject &operator=(JsonObject other) noexcept;
    ~JsonObject() noexcept;

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] usize size() const noexcept { return size_; }

    [[nodiscard]] usize capacity() const noexcept { return cap_and_flags_ & kCapMask; }

    [[nodiscard]] bool is_sorted() const noexcept { return (cap_and_flags_ & kSortedFlag) != 0; }

    void clear() noexcept;
    void reserve(usize n);

    [[nodiscard]] pointer data() noexcept { return data_; }

    [[nodiscard]] const_pointer data() const noexcept { return data_; }

    [[nodiscard]] iterator begin() noexcept { return data_; }

    [[nodiscard]] iterator end() noexcept;

    [[nodiscard]] const_iterator begin() const noexcept { return data_; }

    [[nodiscard]] const_iterator end() const noexcept;

    [[nodiscard]] const_iterator cbegin() const noexcept { return data_; }

    [[nodiscard]] const_iterator cend() const noexcept;

    [[nodiscard]] iterator find(StrView key) noexcept;
    [[nodiscard]] const_iterator find(StrView key) const noexcept;

    [[nodiscard]] Json *find_value(StrView key) noexcept;
    [[nodiscard]] const Json *find_value(StrView key) const noexcept;

    [[nodiscard]] bool contains(StrView key) const noexcept;

    Json &operator[](StrView key);
    Json &insert_or_assign(StrView key, Json value);
    Json &set(StrView key, Json value);

    bool erase(StrView key) noexcept;

    // Appends without checking for duplicates and clears sorted state; call deduplicate() or sort_keys() to restore uniqueness.
    void push_back(String key, Json value);
    // Sorts keys in ascending order, resolving duplicates last-wins, and marks the object sorted (unique keys).
    void sort_keys();
    // Collapses duplicate keys in place (last value kept at the key's first-seen position).
    void deduplicate();

    void swap(JsonObject &other) noexcept {
        base::swap(data_, other.data_);
        base::swap(size_, other.size_);
        base::swap(cap_and_flags_, other.cap_and_flags_);
    }

    friend bool operator==(const JsonObject &lhs, const JsonObject &rhs) noexcept;

    friend bool operator!=(const JsonObject &lhs, const JsonObject &rhs) noexcept { return !(lhs == rhs); }

private:
    static constexpr usize kSortedFlag = static_cast<usize>(1) << 63;
    static constexpr usize kCapMask = ~kSortedFlag;

    [[nodiscard]] static constexpr usize max_size() noexcept;
    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept;
    void reallocate_to(usize new_cap);
    value_type *insert_at(usize idx, String key, Json value);

    value_type *data_ = nullptr;
    usize size_ = 0;
    usize cap_and_flags_ = 0;
};

inline void swap(JsonObject &a, JsonObject &b) noexcept { a.swap(b); }

static_assert(sizeof(JsonObject) == 24 && alignof(JsonObject) == 8, "base::JsonObject must be 24 bytes and 8-byte aligned");

template <>
struct IsTriviallyRelocatable<JsonObject> : true_type {};

struct Json {
    Json() noexcept = default;

    Json(nullptr_t) noexcept : kind_(JsonKind::Null) {}

    Json(char) = delete;
    Json(wchar_t) = delete;
    Json(char8_t) = delete;
    Json(char16_t) = delete;
    Json(char32_t) = delete;

    template <class T>
        requires SameAs<T, bool>
    Json(T v) noexcept : kind_(JsonKind::Bool) {
        storage_.b = v;
    }

    template <SignedIntegral T>
    Json(T v) noexcept : kind_(JsonKind::Int) {
        storage_.i = static_cast<i64>(v);
    }

    template <UnsignedIntegral T>
        requires(!SameAs<T, bool>)
    Json(T v) noexcept : kind_(JsonKind::Uint) {
        storage_.u = static_cast<u64>(v);
    }

    template <FloatingPoint T>
    Json(T v) noexcept : kind_(JsonKind::Double) {
        storage_.d = static_cast<f64>(v);
    }

    Json(String s) noexcept : kind_(JsonKind::String) { base::construct_at(&storage_.s, base::move(s)); }

    Json(StrView sv) : kind_(JsonKind::String) { base::construct_at(&storage_.s, sv); }

    Json(const char *s) {
        if (!s) {
            kind_ = JsonKind::Null;
        } else {
            kind_ = JsonKind::String;
            base::construct_at(&storage_.s, s);
        }
    }

    template <class S>
        requires(!SameAs<remove_cvref_t<S>, Json> && !SameAs<remove_cvref_t<S>, String> && !SameAs<remove_cvref_t<S>, StrView> &&
                 !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> && ConvertibleTo<const S &, StrView>)
    Json(const S &s) : kind_(JsonKind::String) {
        base::construct_at(&storage_.s, StrView(s));
    }

    Json(JsonArray arr) noexcept : kind_(JsonKind::Array) { base::construct_at(&storage_.arr, base::move(arr)); }

    Json(JsonObject obj) noexcept : kind_(JsonKind::Object) { base::construct_at(&storage_.obj, base::move(obj)); }

    Json(const Json &other);
    Json(Json &&other) noexcept;

    Json &operator=(Json other) noexcept {
        swap(other);
        return *this;
    }

    ~Json() noexcept;

    [[nodiscard]] static Json array() noexcept {
        Json j;
        j.kind_ = JsonKind::Array;
        base::construct_at(&j.storage_.arr);
        return j;
    }

    [[nodiscard]] static Json object() noexcept {
        Json j;
        j.kind_ = JsonKind::Object;
        base::construct_at(&j.storage_.obj);
        return j;
    }

    [[nodiscard]] static Json sorted_object() noexcept {
        Json j;
        j.kind_ = JsonKind::Object;
        base::construct_at(&j.storage_.obj, JsonObject::sorted());
        return j;
    }

    [[nodiscard]] JsonKind kind() const noexcept { return kind_; }

    [[nodiscard]] bool is_null() const noexcept { return kind_ == JsonKind::Null; }

    [[nodiscard]] bool is_bool() const noexcept { return kind_ == JsonKind::Bool; }

    [[nodiscard]] bool is_int() const noexcept { return kind_ == JsonKind::Int; }

    [[nodiscard]] bool is_uint() const noexcept { return kind_ == JsonKind::Uint; }

    [[nodiscard]] bool is_double() const noexcept { return kind_ == JsonKind::Double; }

    [[nodiscard]] bool is_number() const noexcept { return kind_ == JsonKind::Int || kind_ == JsonKind::Uint || kind_ == JsonKind::Double; }

    [[nodiscard]] bool is_string() const noexcept { return kind_ == JsonKind::String; }

    [[nodiscard]] bool is_array() const noexcept { return kind_ == JsonKind::Array; }

    [[nodiscard]] bool is_object() const noexcept { return kind_ == JsonKind::Object; }

    [[nodiscard]] bool is_sorted_object() const noexcept { return kind_ == JsonKind::Object && storage_.obj.is_sorted(); }

    [[nodiscard]] Optional<bool> try_bool() const noexcept { return kind_ == JsonKind::Bool ? Optional<bool>(storage_.b) : nullopt; }

    [[nodiscard]] Optional<i64> try_i64() const noexcept {
        if (kind_ == JsonKind::Int) return Optional<i64>(storage_.i);
        if (kind_ == JsonKind::Uint) {
            constexpr u64 kI64Max = static_cast<u64>(0x7FFFFFFFFFFFFFFFULL);
            return storage_.u <= kI64Max ? Optional<i64>(static_cast<i64>(storage_.u)) : nullopt;
        }
        if (kind_ == JsonKind::Double) {
            const f64 d = storage_.d;
            if (d >= -9223372036854775808.0 && d < 9223372036854775808.0) {
                const i64 iv = static_cast<i64>(d);
                if (static_cast<f64>(iv) == d) return Optional<i64>(iv);
            }
        }
        return nullopt;
    }

    [[nodiscard]] Optional<u64> try_u64() const noexcept {
        if (kind_ == JsonKind::Uint) return Optional<u64>(storage_.u);
        if (kind_ == JsonKind::Int) return storage_.i >= 0 ? Optional<u64>(static_cast<u64>(storage_.i)) : nullopt;
        if (kind_ == JsonKind::Double) {
            const f64 d = storage_.d;
            if (d >= 0.0 && d < 18446744073709551616.0) {
                const u64 uv = static_cast<u64>(d);
                if (static_cast<f64>(uv) == d) return Optional<u64>(uv);
            }
        }
        return nullopt;
    }

    [[nodiscard]] Optional<f64> try_f64() const noexcept {
        if (kind_ == JsonKind::Double) return Optional<f64>(storage_.d);
        if (kind_ == JsonKind::Int) return Optional<f64>(static_cast<f64>(storage_.i));
        if (kind_ == JsonKind::Uint) return Optional<f64>(static_cast<f64>(storage_.u));
        return nullopt;
    }

    [[nodiscard]] Optional<StrView> try_str() const noexcept {
        return kind_ == JsonKind::String ? Optional<StrView>(storage_.s.view()) : nullopt;
    }

    [[nodiscard]] String *try_string() noexcept { return kind_ == JsonKind::String ? &storage_.s : nullptr; }

    [[nodiscard]] const String *try_string() const noexcept { return kind_ == JsonKind::String ? &storage_.s : nullptr; }

    [[nodiscard]] JsonArray *try_array() noexcept { return kind_ == JsonKind::Array ? &storage_.arr : nullptr; }

    [[nodiscard]] const JsonArray *try_array() const noexcept { return kind_ == JsonKind::Array ? &storage_.arr : nullptr; }

    [[nodiscard]] JsonObject *try_object() noexcept { return kind_ == JsonKind::Object ? &storage_.obj : nullptr; }

    [[nodiscard]] const JsonObject *try_object() const noexcept { return kind_ == JsonKind::Object ? &storage_.obj : nullptr; }

    [[nodiscard]] bool bool_or(bool fallback = false) const noexcept { return kind_ == JsonKind::Bool ? storage_.b : fallback; }

    [[nodiscard]] i64 i64_or(i64 fallback = 0) const noexcept {
        if (const Optional<i64> v = try_i64()) return *v;
        return fallback;
    }

    [[nodiscard]] u64 u64_or(u64 fallback = 0) const noexcept {
        if (const Optional<u64> v = try_u64()) return *v;
        return fallback;
    }

    [[nodiscard]] f64 f64_or(f64 fallback = 0.0) const noexcept {
        if (const Optional<f64> v = try_f64()) return *v;
        return fallback;
    }

    [[nodiscard]] StrView str_or(StrView fallback = {}) const noexcept { return kind_ == JsonKind::String ? storage_.s.view() : fallback; }

    // Precondition: matching kind (or exact integer representability for as_i64/as_u64); asserts in debug builds.
    [[nodiscard]] bool as_bool() const noexcept {
        detail::debug_assert(kind_ == JsonKind::Bool);
        return storage_.b;
    }

    [[nodiscard]] i64 as_i64() const noexcept {
        detail::debug_assert(try_i64().has_value());
        if (kind_ == JsonKind::Int) return storage_.i;
        if (kind_ == JsonKind::Uint) return static_cast<i64>(storage_.u);
        return static_cast<i64>(storage_.d);
    }

    [[nodiscard]] u64 as_u64() const noexcept {
        detail::debug_assert(try_u64().has_value());
        if (kind_ == JsonKind::Uint) return storage_.u;
        if (kind_ == JsonKind::Int) return static_cast<u64>(storage_.i);
        return static_cast<u64>(storage_.d);
    }

    [[nodiscard]] f64 as_f64() const noexcept {
        detail::debug_assert(is_number());
        if (kind_ == JsonKind::Double) return storage_.d;
        if (kind_ == JsonKind::Int) return static_cast<f64>(storage_.i);
        return static_cast<f64>(storage_.u);
    }

    [[nodiscard]] StrView as_str() const noexcept {
        detail::debug_assert(kind_ == JsonKind::String);
        return storage_.s.view();
    }

    [[nodiscard]] String &as_string() noexcept {
        detail::debug_assert(kind_ == JsonKind::String);
        return storage_.s;
    }

    [[nodiscard]] const String &as_string() const noexcept {
        detail::debug_assert(kind_ == JsonKind::String);
        return storage_.s;
    }

    [[nodiscard]] JsonArray &as_array() noexcept {
        detail::debug_assert(kind_ == JsonKind::Array);
        return storage_.arr;
    }

    [[nodiscard]] const JsonArray &as_array() const noexcept {
        detail::debug_assert(kind_ == JsonKind::Array);
        return storage_.arr;
    }

    [[nodiscard]] JsonObject &as_object() noexcept {
        detail::debug_assert(kind_ == JsonKind::Object);
        return storage_.obj;
    }

    [[nodiscard]] const JsonObject &as_object() const noexcept {
        detail::debug_assert(kind_ == JsonKind::Object);
        return storage_.obj;
    }

    [[nodiscard]] Json *find(StrView key) noexcept;
    [[nodiscard]] const Json *find(StrView key) const noexcept;

    [[nodiscard]] bool contains(StrView key) const noexcept { return find(key) != nullptr; }

    // Requires is_object() (no Null auto-vivification); inserts key with Null value if absent.
    Json &operator[](StrView key);
    Json &set(StrView key, Json value);

    [[nodiscard]] Json &operator[](usize index) noexcept;
    [[nodiscard]] const Json &operator[](usize index) const noexcept;

    // Requires is_array() (no Null auto-vivification).
    void push_back(Json value);

    [[nodiscard]] usize size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

    void swap(Json &other) noexcept;

    friend bool operator==(const Json &lhs, const Json &rhs) noexcept { return json_equal(lhs, rhs, false); }

    friend bool operator!=(const Json &lhs, const Json &rhs) noexcept { return !json_equal(lhs, rhs, false); }

private:
    union Storage {
        bool b;
        i64 i;
        u64 u;
        f64 d;
        String s;
        JsonArray arr;
        JsonObject obj;

        Storage() noexcept : u(0) {}

        ~Storage() noexcept {}
    };

    void destroy() noexcept;
    void move_init_from(Json &&other) noexcept;

    JsonKind kind_ = JsonKind::Null;
    Storage storage_{};
};

inline void swap(Json &a, Json &b) noexcept { a.swap(b); }

static_assert(sizeof(Json) == 32 && alignof(Json) == 8, "base::Json must be 32 bytes and 8-byte aligned on 64-bit platforms");

template <>
struct IsTriviallyRelocatable<Json> : true_type {};

inline JsonArray &JsonArray::operator=(JsonArray other) noexcept {
    swap(other);
    return *this;
}

inline JsonArray::iterator JsonArray::end() noexcept { return data_ + size_; }

inline JsonArray::const_iterator JsonArray::end() const noexcept { return data_ + size_; }

inline JsonArray::const_iterator JsonArray::cend() const noexcept { return data_ + size_; }

inline JsonArray::reference JsonArray::front() noexcept {
    detail::debug_assert(size_ > 0);
    return data_[0];
}

inline JsonArray::const_reference JsonArray::front() const noexcept {
    detail::debug_assert(size_ > 0);
    return data_[0];
}

inline JsonArray::reference JsonArray::back() noexcept {
    detail::debug_assert(size_ > 0);
    return data_[size_ - 1];
}

inline JsonArray::const_reference JsonArray::back() const noexcept {
    detail::debug_assert(size_ > 0);
    return data_[size_ - 1];
}

inline JsonArray::reference JsonArray::operator[](usize index) noexcept {
    detail::debug_assert(index < size_);
    return data_[index];
}

inline JsonArray::const_reference JsonArray::operator[](usize index) const noexcept {
    detail::debug_assert(index < size_);
    return data_[index];
}

inline JsonArray::pointer JsonArray::get(usize index) noexcept { return index < size_ ? data_ + index : nullptr; }

inline JsonArray::const_pointer JsonArray::get(usize index) const noexcept { return index < size_ ? data_ + index : nullptr; }

template <class... Args>
    requires(is_constructible_v<Json, Args &&...>)
inline JsonArray::reference JsonArray::emplace_back(Args &&...args) {
    if (size_ < cap_) {
        Json *slot = base::construct_at(data_ + size_, base::forward<Args>(args)...);
        ++size_;
        return *slot;
    }
    const usize new_cap = grow_capacity(size_ + 1);
    if (new_cap == 0) base::oom_abort();
    void *mem = base::alloc_bytes(new_cap * sizeof(Json), alignof(Json));
    if (!mem) base::oom_abort();
    Json *new_data = static_cast<Json *>(mem);
    auto guard = base::make_defer([new_data, new_cap]() noexcept { base::free_bytes(new_data, new_cap * sizeof(Json), alignof(Json)); });
    Json *slot = base::construct_at(new_data + size_, base::forward<Args>(args)...);
    guard.dismiss();
    for (usize i = 0; i < size_; ++i) {
        base::construct_at(new_data + i, base::move(data_[i]));
        base::destroy_at(data_ + i);
    }
    if (data_) {
        base::free_bytes(data_, cap_ * sizeof(Json), alignof(Json));
    }
    data_ = new_data;
    cap_ = new_cap;
    ++size_;
    return *slot;
}

constexpr usize JsonArray::max_size() noexcept { return static_cast<usize>(-1) / sizeof(Json); }

inline JsonObject &JsonObject::operator=(JsonObject other) noexcept {
    swap(other);
    return *this;
}

inline JsonObject::iterator JsonObject::end() noexcept { return data_ + size_; }

inline JsonObject::const_iterator JsonObject::end() const noexcept { return data_ + size_; }

inline JsonObject::const_iterator JsonObject::cend() const noexcept { return data_ + size_; }

inline Json *JsonObject::find_value(StrView key) noexcept {
    iterator it = find(key);
    return it != end() ? &it->second : nullptr;
}

inline const Json *JsonObject::find_value(StrView key) const noexcept {
    const_iterator it = find(key);
    return it != end() ? &it->second : nullptr;
}

inline bool JsonObject::contains(StrView key) const noexcept { return find(key) != end(); }

inline Json &JsonObject::set(StrView key, Json value) { return insert_or_assign(key, base::move(value)); }

constexpr usize JsonObject::max_size() noexcept {
    constexpr usize by_bytes = static_cast<usize>(-1) / sizeof(value_type);
    return by_bytes < kCapMask ? by_bytes : kCapMask;
}

struct JsonReadOptions {
    bool allow_bom = true;
    u32 max_depth = 256;
    bool validate_utf8 = true;
    // Duplicate object keys resolve last-wins at first-seen position (or ascending key order when sort_keys is true).
    bool sort_keys = false;
};

enum class JsonToken : u8 {
    Eof = 0,
    Null,
    Bool,
    Number,
    String,
    ArrayStart,
    ObjectStart,
    Invalid,
};

struct JsonReader {
    explicit JsonReader(StrView input, JsonReadOptions opts = {}) noexcept;

    [[nodiscard]] usize offset() const noexcept { return pos_; }

    [[nodiscard]] const JsonError &error() const noexcept { return error_; }

    [[nodiscard]] bool has_error() const noexcept { return static_cast<bool>(error_); }

    void fail(JsonErrorCode code, usize at_offset, StrView detail = {}) noexcept {
        if (!error_ && code != JsonErrorCode::None) {
            error_ = JsonError{code, at_offset, detail};
        }
    }

    void fail_here(JsonErrorCode code, StrView detail = {}) noexcept { fail(code, pos_, detail); }

    void skip_ws() noexcept;

    [[nodiscard]] bool at_end() noexcept {
        skip_ws();
        return pos_ >= input_.size();
    }

    [[nodiscard]] bool expect_eof() noexcept;
    [[nodiscard]] JsonToken peek() noexcept;

    [[nodiscard]] bool read_null() noexcept;
    [[nodiscard]] bool read_bool(bool &out) noexcept;
    [[nodiscard]] bool read_i64(i64 &out) noexcept;
    [[nodiscard]] bool read_u64(u64 &out) noexcept;
    [[nodiscard]] bool read_int(int &out) noexcept;
    [[nodiscard]] bool read_f64(f64 &out) noexcept;
    [[nodiscard]] bool read_string(String &out);

    // Pass first = true on entry. next_* returns false on closing ']'/'}' OR parse error; check has_error() after the loop.
    [[nodiscard]] bool begin_array() noexcept;
    [[nodiscard]] bool next_array_elem(bool &first) noexcept;

    [[nodiscard]] bool begin_object() noexcept;
    [[nodiscard]] bool next_object_key(bool &first, String &key);

    [[nodiscard]] bool skip_value() noexcept;
    [[nodiscard]] bool read_raw_value(StrView &out) noexcept;
    [[nodiscard]] bool read_dom(Json &out);

private:
    struct NumberSpan {
        usize start = 0;
        usize end = 0;
        bool has_minus = false;
        bool has_frac = false;
        bool has_exp = false;
    };

    struct ParsedNumber {
        NumberSpan span{};
        u64 mag = 0;
        bool mag_overflow = false;
    };

    bool match_literal(StrView lit, JsonErrorCode wrong_start, StrView expected_msg) noexcept;
    bool scan_number_fast(ParsedNumber &num, JsonErrorCode wrong_start) noexcept;
    bool parse_f64_span(const NumberSpan &span, f64 &out) noexcept;
    bool parse_hex4(usize esc_pos, u32 &out) noexcept;
    bool scan_string_chunk(usize quote_pos) noexcept;
    bool skip_string() noexcept;

    StrView input_{};
    usize pos_ = 0;
    u32 depth_ = 0;
    JsonReadOptions opts_{};
    JsonError error_{};
};

struct JsonWriteOptions {
    int indent = -1;
    bool escape_slash = false;
    bool escape_del = false;
    bool repair_invalid_utf8 = true;
    bool sort_keys = false;
};

struct JsonWriter {
    struct [[nodiscard]] ArrayScope {
        explicit ArrayScope(JsonWriter &w) : w_(&w) { w_->begin_array(); }

        ArrayScope(const ArrayScope &) = delete;
        ArrayScope &operator=(const ArrayScope &) = delete;

        ArrayScope(ArrayScope &&other) noexcept : w_(base::exchange(other.w_, nullptr)) {}

        ArrayScope &operator=(ArrayScope &&) = delete;

        ~ArrayScope() {
            if (w_) w_->end_array();
        }

    private:
        JsonWriter *w_ = nullptr;
    };

    struct [[nodiscard]] ObjectScope {
        explicit ObjectScope(JsonWriter &w) : w_(&w) { w_->begin_object(); }

        ObjectScope(const ObjectScope &) = delete;
        ObjectScope &operator=(const ObjectScope &) = delete;

        ObjectScope(ObjectScope &&other) noexcept : w_(base::exchange(other.w_, nullptr)) {}

        ObjectScope &operator=(ObjectScope &&) = delete;

        ~ObjectScope() {
            if (w_) w_->end_object();
        }

    private:
        JsonWriter *w_ = nullptr;
    };

    explicit JsonWriter(JsonWriteOptions opts = {}) noexcept : opts_(opts), out_(&owned_) {}

    explicit JsonWriter(StrBuf &target, JsonWriteOptions opts = {}) noexcept : opts_(opts), out_(&target) {}

    JsonWriter(const JsonWriter &) = delete;
    JsonWriter &operator=(const JsonWriter &) = delete;

    JsonWriter(JsonWriter &&other) noexcept
        : opts_(other.opts_), owned_(base::move(other.owned_)), out_(other.out_ == &other.owned_ ? &owned_ : other.out_),
          stack_(base::move(other.stack_)), after_key_(base::exchange(other.after_key_, false)) {
        other.out_ = &other.owned_;
    }

    JsonWriter &operator=(JsonWriter &&other) noexcept {
        if (this == &other) return *this;
        opts_ = other.opts_;
        owned_ = base::move(other.owned_);
        out_ = (other.out_ == &other.owned_) ? &owned_ : other.out_;
        stack_ = base::move(other.stack_);
        after_key_ = base::exchange(other.after_key_, false);
        other.out_ = &other.owned_;
        return *this;
    }

    ~JsonWriter() noexcept = default;

    void write_null();
    void write_bool(bool v);
    void write_i64(i64 v);
    void write_u64(u64 v);
    void write_int(int v);
    void write_f64(f64 v);
    void write_string(StrView s);
    void write_raw(StrView raw_json);

    void begin_array();
    void end_array();

    void begin_object();
    void key(StrView k);
    void end_object();

    [[nodiscard]] ArrayScope array_scope() { return ArrayScope(*this); }

    [[nodiscard]] ObjectScope object_scope() { return ObjectScope(*this); }

    void write_dom(const Json &value);

    [[nodiscard]] StrView view() const noexcept { return out_->view(); }

    [[nodiscard]] String take() noexcept {
        detail::debug_assert(out_ == &owned_ && stack_.empty());
        stack_.clear();
        after_key_ = false;
        return out_->take();
    }

    void clear() noexcept {
        out_->clear();
        stack_.clear();
        after_key_ = false;
    }

private:
    void write_indent(usize depth);
    void before_value();
    void write_escaped_string(StrView s);

    JsonWriteOptions opts_{};
    StrBuf owned_{};
    StrBuf *out_ = nullptr;
    SmallVec<u8, 32> stack_{};
    bool after_key_ = false;
};

template <>
struct IsTriviallyRelocatable<JsonWriter> : false_type {};

[[nodiscard]] Expected<Json, JsonError> parse_json(StrView input, JsonReadOptions opts = {});
[[nodiscard]] String dump_json(const Json &value, JsonWriteOptions opts = {});

} // namespace base
