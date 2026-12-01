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
#include "base/vec.h"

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

struct Json {
    static_assert(sizeof(usize) == 8, "base::Json 32-byte layout requires a 64-bit platform");

    Json() noexcept = default;

    Json(nullptr_t) noexcept : kind_(JsonKind::Null) {}

    Json(char) = delete;

    template <class T>
        requires SameAs<T, bool>
    Json(T v) noexcept : kind_(JsonKind::Bool) {
        storage_.b = v;
    }

    template <SignedIntegral T>
        requires(!SameAs<remove_cv_t<T>, bool> && !SameAs<remove_cv_t<T>, char>)
    Json(T v) noexcept : kind_(JsonKind::Int) {
        storage_.i = static_cast<i64>(v);
    }

    template <UnsignedIntegral T>
        requires(!SameAs<remove_cv_t<T>, bool> && !SameAs<remove_cv_t<T>, char>)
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

    Json(JsonArray arr) noexcept;
    Json(JsonObject obj) noexcept;

    Json(const Json &other);
    Json(Json &&other) noexcept;
    Json &operator=(const Json &other);
    Json &operator=(Json &&other) noexcept;
    ~Json() noexcept;

    [[nodiscard]] static Json array() noexcept;
    [[nodiscard]] static Json object() noexcept;
    [[nodiscard]] static Json sorted_object() noexcept;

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

    [[nodiscard]] bool is_sorted_object() const noexcept;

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

    [[nodiscard]] JsonArray *try_array() noexcept;
    [[nodiscard]] const JsonArray *try_array() const noexcept;

    [[nodiscard]] JsonObject *try_object() noexcept;
    [[nodiscard]] const JsonObject *try_object() const noexcept;

    [[nodiscard]] bool as_bool(bool fallback = false) const noexcept { return kind_ == JsonKind::Bool ? storage_.b : fallback; }

    [[nodiscard]] i64 as_i64(i64 fallback = 0) const noexcept {
        if (const Optional<i64> v = try_i64()) return *v;
        return fallback;
    }

    [[nodiscard]] u64 as_u64(u64 fallback = 0) const noexcept {
        if (const Optional<u64> v = try_u64()) return *v;
        return fallback;
    }

    [[nodiscard]] f64 as_f64(f64 fallback = 0.0) const noexcept {
        if (const Optional<f64> v = try_f64()) return *v;
        return fallback;
    }

    [[nodiscard]] StrView as_str(StrView fallback = {}) const noexcept { return kind_ == JsonKind::String ? storage_.s.view() : fallback; }

    [[nodiscard]] String &as_string() noexcept {
        detail::debug_assert(kind_ == JsonKind::String);
        return storage_.s;
    }

    [[nodiscard]] const String &as_string() const noexcept {
        detail::debug_assert(kind_ == JsonKind::String);
        return storage_.s;
    }

    [[nodiscard]] JsonArray &as_array() noexcept;
    [[nodiscard]] const JsonArray &as_array() const noexcept;

    [[nodiscard]] JsonObject &as_object() noexcept;
    [[nodiscard]] const JsonObject &as_object() const noexcept;

    [[nodiscard]] Json *find(StrView key) noexcept;
    [[nodiscard]] const Json *find(StrView key) const noexcept;

    [[nodiscard]] bool contains(StrView key) const noexcept { return find(key) != nullptr; }

    Json &operator[](StrView key);
    Json &set(StrView key, Json value);

    [[nodiscard]] Json &operator[](usize index) noexcept;
    [[nodiscard]] const Json &operator[](usize index) const noexcept;

    void push_back(Json value);

    [[nodiscard]] usize size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

    void swap(Json &other) noexcept;

    friend bool operator==(const Json &lhs, const Json &rhs) noexcept { return json_equal(lhs, rhs, false); }

    friend bool operator!=(const Json &lhs, const Json &rhs) noexcept { return !json_equal(lhs, rhs, false); }

private:
    union Storage {
        struct alignas(usize) RawInline {
            unsigned char bytes[24];
        };

        bool b;
        i64 i;
        u64 u;
        f64 d;
        String s;
        RawInline raw;

        Storage() noexcept : u(0) {}

        ~Storage() noexcept {}
    };

    [[nodiscard]] JsonArray *array_ptr() noexcept;
    [[nodiscard]] const JsonArray *array_ptr() const noexcept;
    [[nodiscard]] JsonObject *object_ptr() noexcept;
    [[nodiscard]] const JsonObject *object_ptr() const noexcept;

    void destroy() noexcept;
    void move_init_from(Json &&other) noexcept;

    JsonKind kind_ = JsonKind::Null;
    Storage storage_{};
};

inline void swap(Json &a, Json &b) noexcept { a.swap(b); }

static_assert(sizeof(Json) == 32, "base::Json must be exactly 32 bytes on 64-bit platforms");

template <>
struct IsTriviallyRelocatable<Json> : true_type {};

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

    JsonArray(const JsonArray &other) : elems_(other.elems_) {}

    JsonArray(JsonArray &&other) noexcept : elems_(base::move(other.elems_)) {}

    JsonArray &operator=(const JsonArray &other);
    JsonArray &operator=(JsonArray &&other) noexcept;
    ~JsonArray() noexcept = default;

    [[nodiscard]] bool empty() const noexcept { return elems_.empty(); }

    [[nodiscard]] usize size() const noexcept { return elems_.size(); }

    [[nodiscard]] usize capacity() const noexcept { return elems_.capacity(); }

    void clear() noexcept { elems_.clear(); }

    void reserve(usize n) { elems_.reserve(n); }

    [[nodiscard]] pointer data() noexcept { return elems_.data(); }

    [[nodiscard]] const_pointer data() const noexcept { return elems_.data(); }

    [[nodiscard]] iterator begin() noexcept { return elems_.begin(); }

    [[nodiscard]] iterator end() noexcept { return elems_.end(); }

    [[nodiscard]] const_iterator begin() const noexcept { return elems_.begin(); }

    [[nodiscard]] const_iterator end() const noexcept { return elems_.end(); }

    [[nodiscard]] const_iterator cbegin() const noexcept { return elems_.cbegin(); }

    [[nodiscard]] const_iterator cend() const noexcept { return elems_.cend(); }

    [[nodiscard]] reference front() noexcept { return elems_.front(); }

    [[nodiscard]] const_reference front() const noexcept { return elems_.front(); }

    [[nodiscard]] reference back() noexcept { return elems_.back(); }

    [[nodiscard]] const_reference back() const noexcept { return elems_.back(); }

    [[nodiscard]] reference operator[](usize index) noexcept { return elems_[index]; }

    [[nodiscard]] const_reference operator[](usize index) const noexcept { return elems_[index]; }

    [[nodiscard]] pointer get(usize index) noexcept { return elems_.get(index); }

    [[nodiscard]] const_pointer get(usize index) const noexcept { return elems_.get(index); }

    void push_back(const Json &value) { elems_.push_back(value); }

    void push_back(Json &&value) { elems_.push_back(base::move(value)); }

    template <class... Args>
        requires(is_constructible_v<Json, Args &&...>)
    reference emplace_back(Args &&...args) {
        return elems_.emplace_back(base::forward<Args>(args)...);
    }

    void pop_back() noexcept { elems_.pop_back(); }

    void swap(JsonArray &other) noexcept { elems_.swap(other.elems_); }

    friend bool operator==(const JsonArray &lhs, const JsonArray &rhs) noexcept;

    friend bool operator!=(const JsonArray &lhs, const JsonArray &rhs) noexcept { return !(lhs == rhs); }

private:
    Vec<Json> elems_{};
};

inline void swap(JsonArray &a, JsonArray &b) noexcept { a.swap(b); }

static_assert(sizeof(JsonArray) == 24 && alignof(JsonArray) == 8, "base::JsonArray must be 24 bytes and 8-byte aligned");

template <>
struct IsTriviallyRelocatable<JsonArray> : true_type {};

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

    explicit JsonObject(bool sorted) noexcept : cap_and_flags_(sorted ? kSortedFlag : 0) {}

    JsonObject(const JsonObject &other);
    JsonObject(JsonObject &&other) noexcept;
    JsonObject &operator=(const JsonObject &other);
    JsonObject &operator=(JsonObject &&other) noexcept;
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

    [[nodiscard]] iterator end() noexcept { return data_ + size_; }

    [[nodiscard]] const_iterator begin() const noexcept { return data_; }

    [[nodiscard]] const_iterator end() const noexcept { return data_ + size_; }

    [[nodiscard]] const_iterator cbegin() const noexcept { return data_; }

    [[nodiscard]] const_iterator cend() const noexcept { return data_ + size_; }

    [[nodiscard]] iterator find(StrView key) noexcept;
    [[nodiscard]] const_iterator find(StrView key) const noexcept;

    [[nodiscard]] Json *find_value(StrView key) noexcept {
        iterator it = find(key);
        return it != end() ? &it->second : nullptr;
    }

    [[nodiscard]] const Json *find_value(StrView key) const noexcept {
        const_iterator it = find(key);
        return it != end() ? &it->second : nullptr;
    }

    [[nodiscard]] bool contains(StrView key) const noexcept { return find(key) != end(); }

    Json &operator[](StrView key);
    Json &insert_or_assign(StrView key, Json value);

    Json &set(StrView key, Json value) { return insert_or_assign(key, base::move(value)); }

    bool erase(StrView key) noexcept;

    void push_back(String key, Json value);
    void sort_keys();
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

    [[nodiscard]] static constexpr usize max_size() noexcept {
        constexpr usize by_bytes = static_cast<usize>(-1) / sizeof(value_type);
        return by_bytes < kCapMask ? by_bytes : kCapMask;
    }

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

inline JsonArray *Json::array_ptr() noexcept {
    static_assert(sizeof(JsonArray) == sizeof(Storage::RawInline) && alignof(JsonArray) == alignof(Storage::RawInline));
    return __builtin_launder(static_cast<JsonArray *>(static_cast<void *>(storage_.raw.bytes)));
}

inline const JsonArray *Json::array_ptr() const noexcept {
    static_assert(sizeof(JsonArray) == sizeof(Storage::RawInline) && alignof(JsonArray) == alignof(Storage::RawInline));
    return __builtin_launder(static_cast<const JsonArray *>(static_cast<const void *>(storage_.raw.bytes)));
}

inline JsonObject *Json::object_ptr() noexcept {
    static_assert(sizeof(JsonObject) == sizeof(Storage::RawInline) && alignof(JsonObject) == alignof(Storage::RawInline));
    return __builtin_launder(static_cast<JsonObject *>(static_cast<void *>(storage_.raw.bytes)));
}

inline const JsonObject *Json::object_ptr() const noexcept {
    static_assert(sizeof(JsonObject) == sizeof(Storage::RawInline) && alignof(JsonObject) == alignof(Storage::RawInline));
    return __builtin_launder(static_cast<const JsonObject *>(static_cast<const void *>(storage_.raw.bytes)));
}

inline Json Json::array() noexcept {
    Json j;
    j.kind_ = JsonKind::Array;
    base::construct_at(&j.storage_.raw);
    base::construct_at(static_cast<JsonArray *>(static_cast<void *>(j.storage_.raw.bytes)));
    return j;
}

inline Json Json::object() noexcept {
    Json j;
    j.kind_ = JsonKind::Object;
    base::construct_at(&j.storage_.raw);
    base::construct_at(static_cast<JsonObject *>(static_cast<void *>(j.storage_.raw.bytes)), false);
    return j;
}

inline Json Json::sorted_object() noexcept {
    Json j;
    j.kind_ = JsonKind::Object;
    base::construct_at(&j.storage_.raw);
    base::construct_at(static_cast<JsonObject *>(static_cast<void *>(j.storage_.raw.bytes)), true);
    return j;
}

inline bool Json::is_sorted_object() const noexcept { return kind_ == JsonKind::Object && object_ptr()->is_sorted(); }

inline JsonArray *Json::try_array() noexcept { return kind_ == JsonKind::Array ? array_ptr() : nullptr; }

inline const JsonArray *Json::try_array() const noexcept { return kind_ == JsonKind::Array ? array_ptr() : nullptr; }

inline JsonObject *Json::try_object() noexcept { return kind_ == JsonKind::Object ? object_ptr() : nullptr; }

inline const JsonObject *Json::try_object() const noexcept { return kind_ == JsonKind::Object ? object_ptr() : nullptr; }

inline JsonArray &Json::as_array() noexcept {
    detail::debug_assert(kind_ == JsonKind::Array);
    return *array_ptr();
}

inline const JsonArray &Json::as_array() const noexcept {
    detail::debug_assert(kind_ == JsonKind::Array);
    return *array_ptr();
}

inline JsonObject &Json::as_object() noexcept {
    detail::debug_assert(kind_ == JsonKind::Object);
    return *object_ptr();
}

inline const JsonObject &Json::as_object() const noexcept {
    detail::debug_assert(kind_ == JsonKind::Object);
    return *object_ptr();
}

struct JsonReadOptions {
    bool allow_bom = true;
    u32 max_depth = 256;
    bool validate_utf8 = true;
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

    [[nodiscard]] bool begin_array() noexcept;
    [[nodiscard]] bool next_array_elem(bool &first) noexcept;

    [[nodiscard]] bool begin_object() noexcept;
    [[nodiscard]] bool next_object_key(bool &first, String &key);

    [[nodiscard]] bool skip_value() noexcept;
    [[nodiscard]] bool read_raw_value(StrView &out) noexcept;
    [[nodiscard]] bool read_dom(Json &out, bool sorted_objects = false);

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
        detail::debug_assert(out_ == &owned_);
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

[[nodiscard]] Expected<Json, JsonError> parse_json(StrView input, JsonReadOptions opts = {}, bool sorted_objects = false);
[[nodiscard]] String dump_json(const Json &value, JsonWriteOptions opts = {});

} // namespace base
