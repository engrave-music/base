#pragma once

#include "base/algo.h"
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

    template <class T>
        requires SameAs<T, bool>
    Json(T v) noexcept : kind_(JsonKind::Bool) {
        storage_.b = v;
    }

    template <SignedIntegral T>
        requires(!SameAs<remove_cv_t<T>, bool>)
    Json(T v) noexcept : kind_(JsonKind::Int) {
        storage_.i = static_cast<i64>(v);
    }

    template <UnsignedIntegral T>
        requires(!SameAs<remove_cv_t<T>, bool>)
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

    Json(JsonArray arr);
    Json(JsonObject obj);

    Json(const Json &other);
    Json(Json &&other) noexcept;
    Json &operator=(const Json &other);
    Json &operator=(Json &&other) noexcept;
    ~Json() noexcept;

    [[nodiscard]] static Json array() noexcept {
        Json j;
        j.kind_ = JsonKind::Array;
        j.storage_.arr = nullptr;
        return j;
    }

    [[nodiscard]] static Json object() noexcept {
        Json j;
        j.kind_ = JsonKind::Object;
        j.flags_ = 0;
        j.storage_.obj = nullptr;
        return j;
    }

    [[nodiscard]] static Json sorted_object() noexcept {
        Json j;
        j.kind_ = JsonKind::Object;
        j.flags_ = kSortedFlag;
        j.storage_.obj = nullptr;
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

    [[nodiscard]] bool is_sorted_object() const noexcept;

    [[nodiscard]] bool as_bool(bool fallback = false) const noexcept { return kind_ == JsonKind::Bool ? storage_.b : fallback; }

    [[nodiscard]] i64 as_i64(i64 fallback = 0) const noexcept {
        if (kind_ == JsonKind::Int) return storage_.i;
        if (kind_ == JsonKind::Uint) {
            constexpr u64 kI64Max = static_cast<u64>(0x7FFFFFFFFFFFFFFFULL);
            return storage_.u <= kI64Max ? static_cast<i64>(storage_.u) : fallback;
        }
        if (kind_ == JsonKind::Double) {
            const f64 d = storage_.d;
            if (d >= -9223372036854775808.0 && d < 9223372036854775808.0) {
                const i64 iv = static_cast<i64>(d);
                if (static_cast<f64>(iv) == d) return iv;
            }
        }
        return fallback;
    }

    [[nodiscard]] u64 as_u64(u64 fallback = 0) const noexcept {
        if (kind_ == JsonKind::Uint) return storage_.u;
        if (kind_ == JsonKind::Int) return storage_.i >= 0 ? static_cast<u64>(storage_.i) : fallback;
        if (kind_ == JsonKind::Double) {
            const f64 d = storage_.d;
            if (d >= 0.0 && d < 18446744073709551616.0) {
                const u64 uv = static_cast<u64>(d);
                if (static_cast<f64>(uv) == d) return uv;
            }
        }
        return fallback;
    }

    [[nodiscard]] f64 as_f64(f64 fallback = 0.0) const noexcept {
        if (kind_ == JsonKind::Double) return storage_.d;
        if (kind_ == JsonKind::Int) return static_cast<f64>(storage_.i);
        if (kind_ == JsonKind::Uint) return static_cast<f64>(storage_.u);
        return fallback;
    }

    [[nodiscard]] StrView as_str() const noexcept { return kind_ == JsonKind::String ? storage_.s.view() : StrView{}; }

    [[nodiscard]] Optional<StrView> try_str() const noexcept {
        return kind_ == JsonKind::String ? Optional<StrView>(storage_.s.view()) : nullopt;
    }

    [[nodiscard]] String &as_string() noexcept;
    [[nodiscard]] const String &as_string() const noexcept;

    [[nodiscard]] JsonArray &as_array();
    [[nodiscard]] const JsonArray &as_array() const noexcept;

    [[nodiscard]] JsonObject &as_object();
    [[nodiscard]] const JsonObject &as_object() const noexcept;

    [[nodiscard]] Json *find(StrView key) noexcept;
    [[nodiscard]] const Json *find(StrView key) const noexcept;

    [[nodiscard]] bool contains(StrView key) const noexcept { return find(key) != nullptr; }

    Json &operator[](StrView key);
    [[nodiscard]] const Json &operator[](StrView key) const noexcept;

    [[nodiscard]] Json &operator[](usize index) noexcept;
    [[nodiscard]] const Json &operator[](usize index) const noexcept;

    void push_back(Json value);

    [[nodiscard]] usize size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

    void swap(Json &other) noexcept;

    friend void swap(Json &a, Json &b) noexcept { a.swap(b); }

    friend bool operator==(const Json &lhs, const Json &rhs) noexcept { return json_equal(lhs, rhs, false); }

    friend bool operator!=(const Json &lhs, const Json &rhs) noexcept { return !json_equal(lhs, rhs, false); }

private:
    static constexpr u8 kSortedFlag = 0x01u;

    union Storage {
        bool b;
        i64 i;
        u64 u;
        f64 d;
        String s;
        JsonArray *arr;
        JsonObject *obj;

        Storage() noexcept : u(0) {}

        ~Storage() noexcept {}
    };

    void destroy() noexcept;
    void move_init_from(Json &&other) noexcept;
    JsonArray *ensure_array();
    JsonObject *ensure_object();

    JsonKind kind_ = JsonKind::Null;
    u8 flags_ = 0;
    Storage storage_{};
};

static_assert(sizeof(Json) == 32, "base::Json must be exactly 32 bytes on 64-bit platforms");

template <>
struct IsTriviallyRelocatable<Json> : true_type {};

struct JsonArray : Vec<Json> {
    using Vec<Json>::Vec;

    JsonArray() noexcept = default;

    JsonArray(const JsonArray &other) : Vec<Json>(static_cast<const Vec<Json> &>(other)) {}

    JsonArray(JsonArray &&other) noexcept : Vec<Json>(static_cast<Vec<Json> &&>(base::move(other))) {}

    JsonArray &operator=(const JsonArray &other);
    JsonArray &operator=(JsonArray &&other) noexcept;
    ~JsonArray() noexcept = default;
};

template <>
struct IsTriviallyRelocatable<JsonArray> : true_type {};

struct JsonObject {
    using value_type = Pair<String, Json>;
    using iterator = Pair<String, Json> *;
    using const_iterator = const Pair<String, Json> *;

    Vec<Pair<String, Json>> entries;
    bool sorted = false;

    JsonObject() noexcept = default;

    explicit JsonObject(bool is_sorted) noexcept : sorted(is_sorted) {}

    JsonObject(const JsonObject &other) = default;
    JsonObject(JsonObject &&other) noexcept = default;
    JsonObject &operator=(const JsonObject &other);
    JsonObject &operator=(JsonObject &&other) noexcept;
    ~JsonObject() noexcept = default;

    [[nodiscard]] bool empty() const noexcept { return entries.empty(); }

    [[nodiscard]] usize size() const noexcept { return entries.size(); }

    void clear() noexcept { entries.clear(); }

    void reserve(usize n) { entries.reserve(n); }

    [[nodiscard]] iterator begin() noexcept { return entries.begin(); }

    [[nodiscard]] iterator end() noexcept { return entries.end(); }

    [[nodiscard]] const_iterator begin() const noexcept { return entries.begin(); }

    [[nodiscard]] const_iterator end() const noexcept { return entries.end(); }

    [[nodiscard]] const_iterator cbegin() const noexcept { return entries.cbegin(); }

    [[nodiscard]] const_iterator cend() const noexcept { return entries.cend(); }

    [[nodiscard]] iterator find(StrView key) noexcept;
    [[nodiscard]] const_iterator find(StrView key) const noexcept;

    [[nodiscard]] bool contains(StrView key) const noexcept { return find(key) != end(); }

    Json &operator[](StrView key);
    Json &insert_or_assign(StrView key, Json value);
    bool erase(StrView key) noexcept;
    void sort_keys();

    friend bool operator==(const JsonObject &lhs, const JsonObject &rhs) noexcept;

    friend bool operator!=(const JsonObject &lhs, const JsonObject &rhs) noexcept { return !(lhs == rhs); }
};

template <>
struct IsTriviallyRelocatable<JsonObject> : true_type {};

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

    bool expect_eof() noexcept;
    [[nodiscard]] JsonToken peek() noexcept;

    bool read_null() noexcept;
    bool read_bool(bool &out) noexcept;
    bool read_i64(i64 &out) noexcept;
    bool read_u64(u64 &out) noexcept;
    bool read_int(int &out) noexcept;
    bool read_f64(f64 &out) noexcept;
    bool read_string(String &out);

    bool begin_array() noexcept;
    bool next_array_elem(bool &first) noexcept;

    bool begin_object() noexcept;
    bool next_object_key(bool &first, String &key);

    bool skip_value() noexcept;
    bool read_raw_value(StrView &out) noexcept;
    bool read_dom(Json &out, bool sorted_objects = false);

private:
    struct NumberSpan {
        usize start = 0;
        usize end = 0;
        bool has_minus = false;
        bool has_frac = false;
        bool has_exp = false;
    };

    bool match_literal(StrView lit, JsonErrorCode wrong_start, StrView expected_msg) noexcept;
    bool scan_number(NumberSpan &span, JsonErrorCode wrong_start) noexcept;
    bool parse_f64_span(const NumberSpan &span, f64 &out) noexcept;
    bool parse_hex4(usize esc_pos, u32 &out) noexcept;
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

    void write_dom(const Json &value);

    [[nodiscard]] StrView view() const noexcept { return out_->view(); }

    [[nodiscard]] String take() noexcept {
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
