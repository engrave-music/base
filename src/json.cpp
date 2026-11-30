#include "base/json.h"

#include <charconv>
#include <cmath>
#include <limits>
#include <system_error>

namespace base {

namespace {

constexpr StrView kUtf8Replacement = "\xEF\xBF\xBD";
constexpr char kLowerHex[] = "0123456789abcdef";

// Returns the byte length of a valid UTF-8 sequence starting at i, or the
// length of the maximal ill-formed subpart to replace with a single U+FFFD.
usize utf8_step(StrView text, usize i, bool &valid) noexcept {
    const u8 byte = static_cast<u8>(text[i]);
    if (byte < 0x80u) {
        valid = true;
        return 1;
    }
    usize length = 0;
    u8 low = 0x80u;
    u8 high = 0xBFu;
    if (byte >= 0xC2u && byte <= 0xDFu) {
        length = 2;
    } else if (byte == 0xE0u) {
        length = 3;
        low = 0xA0u;
    } else if (byte >= 0xE1u && byte <= 0xECu) {
        length = 3;
    } else if (byte == 0xEDu) {
        length = 3;
        high = 0x9Fu;
    } else if (byte >= 0xEEu && byte <= 0xEFu) {
        length = 3;
    } else if (byte == 0xF0u) {
        length = 4;
        low = 0x90u;
    } else if (byte >= 0xF1u && byte <= 0xF3u) {
        length = 4;
    } else if (byte == 0xF4u) {
        length = 4;
        high = 0x8Fu;
    } else {
        valid = false;
        return 1;
    }
    for (usize offset = 1; offset < length; ++offset) {
        if (i + offset >= text.size()) {
            valid = false;
            return offset;
        }
        const u8 next = static_cast<u8>(text[i + offset]);
        const u8 min_b = (offset == 1) ? low : 0x80u;
        const u8 max_b = (offset == 1) ? high : 0xBFu;
        if (next < min_b || next > max_b) {
            valid = false;
            return offset;
        }
    }
    valid = true;
    return length;
}

usize find_invalid_utf8(StrView text) noexcept {
    for (usize i = 0; i < text.size();) {
        bool valid = false;
        const usize step = utf8_step(text, i, valid);
        if (!valid) return i;
        i += step;
    }
    return StrView::npos;
}

template <class T, class... Args>
T *alloc_node(Args &&...args) {
    void *mem = base::alloc_bytes(sizeof(T), alignof(T));
    if (!mem) base::oom_abort();
    return base::construct_at(static_cast<T *>(mem), base::forward<Args>(args)...);
}

template <class T>
void free_node(T *ptr) noexcept {
    if (!ptr) return;
    base::destroy_at(ptr);
    base::free_bytes(ptr, sizeof(T), alignof(T));
}

const Json &empty_null() noexcept {
    static const Json kNull{};
    return kNull;
}

const String &empty_string() noexcept {
    static const String kEmpty{};
    return kEmpty;
}

const JsonArray &empty_array() noexcept {
    static const JsonArray kEmpty{};
    return kEmpty;
}

const JsonObject &empty_object(bool sorted) noexcept {
    static const JsonObject kUnsorted(false);
    static const JsonObject kSorted(true);
    return sorted ? kSorted : kUnsorted;
}

constexpr bool is_ws(char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

constexpr bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

constexpr int hex_digit_value(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

void append_utf8_codepoint(String &out, u32 cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        char buf[2];
        buf[0] = static_cast<char>(0xC0u | (cp >> 6));
        buf[1] = static_cast<char>(0x80u | (cp & 0x3Fu));
        out.append(buf, 2);
    } else if (cp <= 0xFFFFu) {
        char buf[3];
        buf[0] = static_cast<char>(0xE0u | (cp >> 12));
        buf[1] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
        buf[2] = static_cast<char>(0x80u | (cp & 0x3Fu));
        out.append(buf, 3);
    } else {
        char buf[4];
        buf[0] = static_cast<char>(0xF0u | (cp >> 18));
        buf[1] = static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu));
        buf[2] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
        buf[3] = static_cast<char>(0x80u | (cp & 0x3Fu));
        out.append(buf, 4);
    }
}

bool eq_i64_f64(i64 i, f64 d) noexcept {
    if (!std::isfinite(d) || std::trunc(d) != d) return false;
    if (d < -9223372036854775808.0 || d >= 9223372036854775808.0) return false;
    return static_cast<i64>(d) == i;
}

bool eq_u64_f64(u64 u, f64 d) noexcept {
    if (!std::isfinite(d) || std::trunc(d) != d) return false;
    if (d < 0.0 || d >= 18446744073709551616.0) return false;
    return static_cast<u64>(d) == u;
}

bool view_aliases_string(StrView sv, const String &s) noexcept {
    if (!sv.data() || sv.empty()) return false;
    const uptr lo = reinterpret_cast<uptr>(s.data());
    const uptr hi = lo + s.size() + 1;
    const uptr p_lo = reinterpret_cast<uptr>(sv.data());
    const uptr p_hi = p_lo + sv.size();
    return p_lo < hi && p_hi > lo;
}

void append_decimal_u64(StrBuf &out, u64 v) {
    char buf[24];
    usize pos = sizeof(buf);
    if (v == 0) {
        buf[--pos] = '0';
    } else {
        while (v != 0) {
            buf[--pos] = static_cast<char>('0' + (v % 10u));
            v /= 10u;
        }
    }
    out.append(buf + pos, sizeof(buf) - pos);
}

void append_decimal_i64(StrBuf &out, i64 v) {
    if (v < 0) {
        out.push_back('-');
        const u64 mag = 0ULL - static_cast<u64>(v);
        append_decimal_u64(out, mag);
    } else {
        append_decimal_u64(out, static_cast<u64>(v));
    }
}

} // namespace

// --- UTF-8 helpers ---

bool is_valid_utf8(StrView text) noexcept { return find_invalid_utf8(text) == StrView::npos; }

String repair_utf8(StrView text) {
    String out;
    out.reserve(text.size());
    usize chunk_start = 0;
    for (usize i = 0; i < text.size();) {
        bool valid = false;
        const usize step = utf8_step(text, i, valid);
        if (valid) {
            i += step;
        } else {
            if (i > chunk_start) {
                out.append(text.data() + chunk_start, i - chunk_start);
            }
            out.append(kUtf8Replacement);
            i += step;
            chunk_start = i;
        }
    }
    if (text.size() > chunk_start) {
        out.append(text.data() + chunk_start, text.size() - chunk_start);
    }
    return out;
}

// --- Error diagnostics ---

StrView json_error_code_name(JsonErrorCode code) noexcept {
    switch (code) {
        case JsonErrorCode::None: return "None";
        case JsonErrorCode::UnexpectedEof: return "UnexpectedEof";
        case JsonErrorCode::UnexpectedChar: return "UnexpectedChar";
        case JsonErrorCode::TrailingContent: return "TrailingContent";
        case JsonErrorCode::InvalidSyntax: return "InvalidSyntax";
        case JsonErrorCode::InvalidString: return "InvalidString";
        case JsonErrorCode::InvalidEscape: return "InvalidEscape";
        case JsonErrorCode::InvalidSurrogate: return "InvalidSurrogate";
        case JsonErrorCode::InvalidUtf8: return "InvalidUtf8";
        case JsonErrorCode::InvalidNumber: return "InvalidNumber";
        case JsonErrorCode::NumberOutOfRange: return "NumberOutOfRange";
        case JsonErrorCode::DepthExceeded: return "DepthExceeded";
        case JsonErrorCode::ExpectedNull: return "ExpectedNull";
        case JsonErrorCode::ExpectedBool: return "ExpectedBool";
        case JsonErrorCode::ExpectedNumber: return "ExpectedNumber";
        case JsonErrorCode::ExpectedInt: return "ExpectedInt";
        case JsonErrorCode::ExpectedString: return "ExpectedString";
        case JsonErrorCode::ExpectedArray: return "ExpectedArray";
        case JsonErrorCode::ExpectedObject: return "ExpectedObject";
        case JsonErrorCode::MissingKey: return "MissingKey";
        case JsonErrorCode::UnknownKey: return "UnknownKey";
        case JsonErrorCode::ConstraintViolated: return "ConstraintViolated";
    }
    return "Unknown";
}

String format_json_error(const JsonError &err, StrView input) {
    const usize off = err.offset <= input.size() ? err.offset : input.size();
    usize line = 1;
    usize line_start = 0;
    for (usize i = 0; i < off; ++i) {
        if (input[i] == '\n') {
            ++line;
            line_start = i + 1;
        }
    }
    usize line_end = line_start;
    while (line_end < input.size() && input[line_end] != '\n') {
        ++line_end;
    }
    if (line_end > line_start && input[line_end - 1] == '\r') {
        --line_end;
    }

    const usize col = (off - line_start) + 1;
    const StrView code_name = json_error_code_name(err.code);

    StrBuf out;
    if (err.detail.empty()) {
        format_to(out, "{}:{}: {}", line, col, code_name);
    } else {
        format_to(out, "{}:{}: {}: {}", line, col, code_name, err.detail);
    }

    const StrView full_line(input.data() + line_start, line_end - line_start);
    const usize caret_raw = (off - line_start <= full_line.size()) ? (off - line_start) : full_line.size();

    constexpr usize kMaxLineDisplay = 160;
    constexpr usize kHalfWindow = 80;
    usize win_start = 0;
    usize win_end = full_line.size();
    bool clipped_left = false;
    bool clipped_right = false;
    if (full_line.size() > kMaxLineDisplay) {
        win_start = caret_raw > kHalfWindow ? (caret_raw - kHalfWindow) : 0;
        win_end = win_start + kMaxLineDisplay;
        if (win_end > full_line.size()) {
            win_end = full_line.size();
            win_start = win_end - kMaxLineDisplay;
        }
        clipped_left = win_start > 0;
        clipped_right = win_end < full_line.size();
    }

    out.push_back('\n');
    if (clipped_left) out.append("...");
    out.append(full_line.substr(win_start, win_end - win_start));
    if (clipped_right) out.append("...");
    out.push_back('\n');

    if (clipped_left) out.append("   ");
    for (usize i = win_start; i < caret_raw; ++i) {
        out.push_back(full_line[i] == '\t' ? '\t' : ' ');
    }
    out.push_back('^');
    return out.take();
}

// --- Json DOM ---

Json::Json(JsonArray arr) : kind_(JsonKind::Array) { storage_.arr = arr.empty() ? nullptr : alloc_node<JsonArray>(base::move(arr)); }

Json::Json(JsonObject obj) : kind_(JsonKind::Object), flags_(obj.sorted ? kSortedFlag : 0) {
    storage_.obj = obj.empty() ? nullptr : alloc_node<JsonObject>(base::move(obj));
}

Json::Json(const Json &other) : kind_(other.kind_), flags_(other.flags_) {
    switch (other.kind_) {
        case JsonKind::Null: break;
        case JsonKind::Bool: storage_.b = other.storage_.b; break;
        case JsonKind::Int: storage_.i = other.storage_.i; break;
        case JsonKind::Uint: storage_.u = other.storage_.u; break;
        case JsonKind::Double: storage_.d = other.storage_.d; break;
        case JsonKind::String: base::construct_at(&storage_.s, other.storage_.s); break;
        case JsonKind::Array:
            storage_.arr = (other.storage_.arr && !other.storage_.arr->empty()) ? alloc_node<JsonArray>(*other.storage_.arr) : nullptr;
            break;
        case JsonKind::Object: {
            const bool is_sorted = other.is_sorted_object();
            flags_ = is_sorted ? kSortedFlag : 0;
            storage_.obj = (other.storage_.obj && !other.storage_.obj->empty()) ? alloc_node<JsonObject>(*other.storage_.obj) : nullptr;
            break;
        }
    }
}

void Json::move_init_from(Json &&other) noexcept {
    kind_ = other.kind_;
    flags_ = other.flags_;
    switch (other.kind_) {
        case JsonKind::Null: break;
        case JsonKind::Bool: storage_.b = other.storage_.b; break;
        case JsonKind::Int: storage_.i = other.storage_.i; break;
        case JsonKind::Uint: storage_.u = other.storage_.u; break;
        case JsonKind::Double: storage_.d = other.storage_.d; break;
        case JsonKind::String:
            base::construct_at(&storage_.s, base::move(other.storage_.s));
            base::destroy_at(&other.storage_.s);
            break;
        case JsonKind::Array: storage_.arr = base::exchange(other.storage_.arr, nullptr); break;
        case JsonKind::Object: storage_.obj = base::exchange(other.storage_.obj, nullptr); break;
    }
    other.kind_ = JsonKind::Null;
    other.flags_ = 0;
}

Json::Json(Json &&other) noexcept { move_init_from(base::move(other)); }

void Json::destroy() noexcept {
    switch (kind_) {
        case JsonKind::String: base::destroy_at(&storage_.s); break;
        case JsonKind::Array:
            free_node(storage_.arr);
            storage_.arr = nullptr;
            break;
        case JsonKind::Object:
            free_node(storage_.obj);
            storage_.obj = nullptr;
            break;
        case JsonKind::Null:
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: break;
    }
    kind_ = JsonKind::Null;
    flags_ = 0;
}

Json::~Json() noexcept { destroy(); }

void Json::swap(Json &other) noexcept {
    if (this == &other) return;
    Json tmp(base::move(*this));
    move_init_from(base::move(other));
    other.move_init_from(base::move(tmp));
}

Json &Json::operator=(const Json &other) {
    if (this == &other) return *this;
    // Clone before swapping so assigning a child back into its parent cannot UAF.
    Json copy(other);
    swap(copy);
    return *this;
}

Json &Json::operator=(Json &&other) noexcept {
    if (this == &other) return *this;
    // Detach incoming storage before destroying old storage: other may live inside *this.
    Json detached(base::move(other));
    swap(detached);
    return *this;
}

bool Json::is_sorted_object() const noexcept {
    if (kind_ != JsonKind::Object) return false;
    return storage_.obj ? storage_.obj->sorted : ((flags_ & kSortedFlag) != 0);
}

JsonArray *Json::ensure_array() {
    if (!storage_.arr) {
        storage_.arr = alloc_node<JsonArray>();
    }
    return storage_.arr;
}

JsonObject *Json::ensure_object() {
    if (!storage_.obj) {
        storage_.obj = alloc_node<JsonObject>((flags_ & kSortedFlag) != 0);
    }
    return storage_.obj;
}

String &Json::as_string() noexcept {
    if (kind_ != JsonKind::String) __builtin_trap();
    return storage_.s;
}

const String &Json::as_string() const noexcept { return kind_ == JsonKind::String ? storage_.s : empty_string(); }

JsonArray &Json::as_array() {
    if (kind_ != JsonKind::Array) __builtin_trap();
    return *ensure_array();
}

const JsonArray &Json::as_array() const noexcept {
    if (kind_ == JsonKind::Array && storage_.arr) return *storage_.arr;
    return empty_array();
}

JsonObject &Json::as_object() {
    if (kind_ != JsonKind::Object) __builtin_trap();
    return *ensure_object();
}

const JsonObject &Json::as_object() const noexcept {
    if (kind_ == JsonKind::Object) {
        return storage_.obj ? *storage_.obj : empty_object((flags_ & kSortedFlag) != 0);
    }
    return empty_object(false);
}

Json *Json::find(StrView key) noexcept {
    if (kind_ != JsonKind::Object || !storage_.obj) return nullptr;
    auto it = storage_.obj->find(key);
    return it != storage_.obj->end() ? &it->second : nullptr;
}

const Json *Json::find(StrView key) const noexcept {
    if (kind_ != JsonKind::Object || !storage_.obj) return nullptr;
    auto it = storage_.obj->find(key);
    return it != storage_.obj->end() ? &it->second : nullptr;
}

Json &Json::operator[](StrView key) {
    if (kind_ == JsonKind::Null) {
        kind_ = JsonKind::Object;
        flags_ = 0;
        storage_.obj = nullptr;
    } else if (kind_ != JsonKind::Object) {
        __builtin_trap();
    }
    return (*ensure_object())[key];
}

const Json &Json::operator[](StrView key) const noexcept {
    if (const Json *found = find(key)) return *found;
    return empty_null();
}

Json &Json::operator[](usize index) noexcept {
    if (kind_ != JsonKind::Array || !storage_.arr || index >= storage_.arr->size()) __builtin_trap();
    return (*storage_.arr)[index];
}

const Json &Json::operator[](usize index) const noexcept {
    if (kind_ != JsonKind::Array || !storage_.arr || index >= storage_.arr->size()) __builtin_trap();
    return (*storage_.arr)[index];
}

void Json::push_back(Json value) {
    if (kind_ == JsonKind::Null) {
        kind_ = JsonKind::Array;
        storage_.arr = nullptr;
    } else if (kind_ != JsonKind::Array) {
        __builtin_trap();
    }
    ensure_array()->push_back(base::move(value));
}

usize Json::size() const noexcept {
    switch (kind_) {
        case JsonKind::String: return storage_.s.size();
        case JsonKind::Array: return storage_.arr ? storage_.arr->size() : 0;
        case JsonKind::Object: return storage_.obj ? storage_.obj->size() : 0;
        case JsonKind::Null:
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: return 0;
    }
    return 0;
}

bool Json::empty() const noexcept {
    switch (kind_) {
        case JsonKind::Null: return true;
        case JsonKind::String: return storage_.s.empty();
        case JsonKind::Array: return !storage_.arr || storage_.arr->empty();
        case JsonKind::Object: return !storage_.obj || storage_.obj->empty();
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: return false;
    }
    return true;
}

// --- JsonArray ---

JsonArray &JsonArray::operator=(const JsonArray &other) {
    if (this == &other) return *this;
    // Clone before replacing so assigning a child array back into its parent cannot UAF.
    JsonArray copy(other);
    Vec<Json>::operator=(base::move(copy));
    return *this;
}

JsonArray &JsonArray::operator=(JsonArray &&other) noexcept {
    if (this == &other) return *this;
    // Detach incoming storage before destroying old elements: other may live inside *this.
    JsonArray detached(base::move(other));
    Vec<Json>::operator=(base::move(detached));
    return *this;
}

// --- JsonObject ---

JsonObject &JsonObject::operator=(const JsonObject &other) {
    if (this == &other) return *this;
    JsonObject copy(other);
    *this = base::move(copy);
    return *this;
}

JsonObject &JsonObject::operator=(JsonObject &&other) noexcept {
    if (this == &other) return *this;
    // Detach incoming entries before destroying old entries in case other lives inside *this.
    Vec<Pair<String, Json>> incoming = base::move(other.entries);
    const bool incoming_sorted = other.sorted;
    entries = base::move(incoming);
    sorted = incoming_sorted;
    return *this;
}

JsonObject::iterator JsonObject::find(StrView key) noexcept {
    if (sorted) {
        auto it = base::lower_bound(entries.begin(), entries.end(), key,
                                    [](const Pair<String, Json> &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != entries.end() && it->first.view() == key) return it;
        return entries.end();
    }
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (it->first.view() == key) return it;
    }
    return entries.end();
}

JsonObject::const_iterator JsonObject::find(StrView key) const noexcept {
    if (sorted) {
        auto it = base::lower_bound(entries.begin(), entries.end(), key,
                                    [](const Pair<String, Json> &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != entries.end() && it->first.view() == key) return it;
        return entries.end();
    }
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (it->first.view() == key) return it;
    }
    return entries.end();
}

Json &JsonObject::operator[](StrView key) {
    if (sorted) {
        auto it = base::lower_bound(entries.begin(), entries.end(), key,
                                    [](const Pair<String, Json> &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != entries.end() && it->first.view() == key) return it->second;
        Pair<String, Json> entry{String(key), Json{}};
        return entries.insert(it, base::move(entry))->second;
    }
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (it->first.view() == key) return it->second;
    }
    Pair<String, Json> entry{String(key), Json{}};
    return entries.emplace_back(base::move(entry)).second;
}

Json &JsonObject::insert_or_assign(StrView key, Json value) {
    if (sorted) {
        auto it = base::lower_bound(entries.begin(), entries.end(), key,
                                    [](const Pair<String, Json> &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != entries.end() && it->first.view() == key) {
            it->second = base::move(value);
            return it->second;
        }
        Pair<String, Json> entry{String(key), base::move(value)};
        return entries.insert(it, base::move(entry))->second;
    }
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (it->first.view() == key) {
            it->second = base::move(value);
            return it->second;
        }
    }
    Pair<String, Json> entry{String(key), base::move(value)};
    return entries.emplace_back(base::move(entry)).second;
}

bool JsonObject::erase(StrView key) noexcept {
    auto it = find(key);
    if (it == entries.end()) return false;
    entries.erase(it);
    return true;
}

void JsonObject::sort_keys() {
    if (entries.size() > 1) {
        base::stable_sort(entries.begin(), entries.end(), [](const Pair<String, Json> &a, const Pair<String, Json> &b) noexcept {
            return a.first.view() < b.first.view();
        });
        usize write = 0;
        for (usize read = 0; read < entries.size(); ++read) {
            if (read + 1 < entries.size() && entries[read].first == entries[read + 1].first) {
                continue;
            }
            if (write != read) {
                entries[write] = base::move(entries[read]);
            }
            ++write;
        }
        entries.erase(entries.begin() + write, entries.end());
    }
    sorted = true;
}

bool operator==(const JsonObject &lhs, const JsonObject &rhs) noexcept {
    if (lhs.size() != rhs.size()) return false;
    if (lhs.empty()) return true;
    if (lhs.sorted && rhs.sorted) {
        for (usize i = 0; i < lhs.entries.size(); ++i) {
            if (lhs.entries[i].first != rhs.entries[i].first || !json_equal(lhs.entries[i].second, rhs.entries[i].second, false)) {
                return false;
            }
        }
        return true;
    }
    for (const auto &[key, val] : lhs.entries) {
        const auto it = rhs.find(key.view());
        if (it == rhs.end() || !json_equal(val, it->second, false)) return false;
    }
    if (!lhs.sorted) {
        for (const auto &[key, val] : rhs.entries) {
            base::ignore = val;
            if (!lhs.contains(key.view())) return false;
        }
    }
    return true;
}

bool json_equal(const Json &a, const Json &b, bool order_sensitive_objects) noexcept {
    if (a.is_number() && b.is_number()) {
        const JsonKind ka = a.kind();
        const JsonKind kb = b.kind();
        if (ka == kb) {
            if (ka == JsonKind::Int) return a.as_i64() == b.as_i64();
            if (ka == JsonKind::Uint) return a.as_u64() == b.as_u64();
            return a.as_f64() == b.as_f64();
        }
        if (ka == JsonKind::Int && kb == JsonKind::Uint) {
            const i64 iv = a.as_i64();
            return iv >= 0 && static_cast<u64>(iv) == b.as_u64();
        }
        if (ka == JsonKind::Uint && kb == JsonKind::Int) {
            const i64 iv = b.as_i64();
            return iv >= 0 && static_cast<u64>(iv) == a.as_u64();
        }
        if (ka == JsonKind::Int && kb == JsonKind::Double) return eq_i64_f64(a.as_i64(), b.as_f64());
        if (ka == JsonKind::Double && kb == JsonKind::Int) return eq_i64_f64(b.as_i64(), a.as_f64());
        if (ka == JsonKind::Uint && kb == JsonKind::Double) return eq_u64_f64(a.as_u64(), b.as_f64());
        return eq_u64_f64(b.as_u64(), a.as_f64());
    }
    if (a.kind() != b.kind()) return false;
    switch (a.kind()) {
        case JsonKind::Null: return true;
        case JsonKind::Bool: return a.as_bool() == b.as_bool();
        case JsonKind::String: return a.as_str() == b.as_str();
        case JsonKind::Array: {
            const JsonArray &aa = a.as_array();
            const JsonArray &ba = b.as_array();
            if (aa.size() != ba.size()) return false;
            for (usize i = 0; i < aa.size(); ++i) {
                if (!json_equal(aa[i], ba[i], order_sensitive_objects)) return false;
            }
            return true;
        }
        case JsonKind::Object: {
            const JsonObject &oa = a.as_object();
            const JsonObject &ob = b.as_object();
            if (oa.size() != ob.size()) return false;
            if (oa.empty()) return true;
            if (order_sensitive_objects || (oa.sorted && ob.sorted)) {
                for (usize i = 0; i < oa.entries.size(); ++i) {
                    if (oa.entries[i].first != ob.entries[i].first ||
                        !json_equal(oa.entries[i].second, ob.entries[i].second, order_sensitive_objects)) {
                        return false;
                    }
                }
                return true;
            }
            for (const auto &[key, val] : oa.entries) {
                const auto it = ob.find(key.view());
                if (it == ob.end() || !json_equal(val, it->second, false)) return false;
            }
            if (!oa.sorted) {
                for (const auto &[key, val] : ob.entries) {
                    base::ignore = val;
                    if (!oa.contains(key.view())) return false;
                }
            }
            return true;
        }
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: base::unreachable();
    }
    return false;
}

// --- JsonReader ---

JsonReader::JsonReader(StrView input, JsonReadOptions opts) noexcept : input_(input), opts_(opts) {
    if (opts_.allow_bom && input_.size() >= 3 && static_cast<u8>(input_[0]) == 0xEFu && static_cast<u8>(input_[1]) == 0xBBu &&
        static_cast<u8>(input_[2]) == 0xBFu) {
        pos_ = 3;
    }
}

void JsonReader::skip_ws() noexcept {
    while (pos_ < input_.size() && is_ws(input_[pos_])) {
        ++pos_;
    }
}

bool JsonReader::expect_eof() noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ < input_.size()) {
        fail_here(JsonErrorCode::TrailingContent, "unexpected trailing content");
        return false;
    }
    return true;
}

JsonToken JsonReader::peek() noexcept {
    if (has_error()) return JsonToken::Invalid;
    skip_ws();
    if (pos_ >= input_.size()) return JsonToken::Eof;
    const char c = input_[pos_];
    if (c == 'n') return JsonToken::Null;
    if (c == 't' || c == 'f') return JsonToken::Bool;
    if (c == '-' || is_digit(c)) return JsonToken::Number;
    if (c == '"') return JsonToken::String;
    if (c == '[') return JsonToken::ArrayStart;
    if (c == '{') return JsonToken::ObjectStart;
    return JsonToken::Invalid;
}

bool JsonReader::match_literal(StrView lit, JsonErrorCode wrong_start, StrView expected_msg) noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, expected_msg);
        return false;
    }
    if (input_[pos_] != lit[0]) {
        fail_here(wrong_start, expected_msg);
        return false;
    }
    for (usize i = 1; i < lit.size(); ++i) {
        if (pos_ + i >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, input_.size(), "truncated literal");
            return false;
        }
        if (input_[pos_ + i] != lit[i]) {
            fail(JsonErrorCode::InvalidSyntax, pos_, "invalid literal");
            return false;
        }
    }
    pos_ += lit.size();
    return true;
}

bool JsonReader::read_null() noexcept { return match_literal("null", JsonErrorCode::ExpectedNull, "expected null"); }

bool JsonReader::read_bool(bool &out) noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected boolean");
        return false;
    }
    if (input_[pos_] == 't') {
        if (!match_literal("true", JsonErrorCode::ExpectedBool, "expected boolean")) return false;
        out = true;
        return true;
    }
    if (input_[pos_] == 'f') {
        if (!match_literal("false", JsonErrorCode::ExpectedBool, "expected boolean")) return false;
        out = false;
        return true;
    }
    fail_here(JsonErrorCode::ExpectedBool, "expected boolean");
    return false;
}

bool JsonReader::scan_number(NumberSpan &span, JsonErrorCode wrong_start) noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected number");
        return false;
    }
    const usize start = pos_;
    const char first = input_[pos_];
    if (first == '"' || first == 't' || first == 'f' || first == 'n' || first == '[' || first == '{') {
        fail(wrong_start, start, "expected number");
        return false;
    }
    if (first != '-' && !is_digit(first)) {
        fail(JsonErrorCode::InvalidNumber, start, "invalid number");
        return false;
    }

    bool has_minus = false;
    if (input_[pos_] == '-') {
        has_minus = true;
        ++pos_;
        if (pos_ >= input_.size() || !is_digit(input_[pos_])) {
            fail(JsonErrorCode::InvalidNumber, start, "expected digit after '-'");
            return false;
        }
    }

    if (input_[pos_] == '0') {
        ++pos_;
        if (pos_ < input_.size() && is_digit(input_[pos_])) {
            fail(JsonErrorCode::InvalidNumber, start, "leading zero in number");
            return false;
        }
    } else {
        while (pos_ < input_.size() && is_digit(input_[pos_])) {
            ++pos_;
        }
    }

    bool has_frac = false;
    if (pos_ < input_.size() && input_[pos_] == '.') {
        has_frac = true;
        ++pos_;
        if (pos_ >= input_.size() || !is_digit(input_[pos_])) {
            fail(JsonErrorCode::InvalidNumber, start, "expected digit after '.'");
            return false;
        }
        while (pos_ < input_.size() && is_digit(input_[pos_])) {
            ++pos_;
        }
    }

    bool has_exp = false;
    if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
        has_exp = true;
        ++pos_;
        if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
            ++pos_;
        }
        if (pos_ >= input_.size() || !is_digit(input_[pos_])) {
            fail(JsonErrorCode::InvalidNumber, start, "expected digit in exponent");
            return false;
        }
        while (pos_ < input_.size() && is_digit(input_[pos_])) {
            ++pos_;
        }
    }

    if (pos_ < input_.size()) {
        const char next = input_[pos_];
        if (next == '.' || next == 'e' || next == 'E' || next == 'x' || next == 'X' || next == '_' || is_digit(next)) {
            fail(JsonErrorCode::InvalidNumber, start, "malformed number");
            return false;
        }
    }

    span = NumberSpan{start, pos_, has_minus, has_frac, has_exp};
    return true;
}

bool JsonReader::parse_f64_span(const NumberSpan &span, f64 &out) noexcept {
    const char *begin_p = input_.data() + span.start;
    const char *end_p = input_.data() + span.end;
    double val = 0.0;
    const std::from_chars_result res = std::from_chars(begin_p, end_p, val);
    if (res.ec == std::errc{} && res.ptr == end_p) {
        if (!std::isfinite(val)) {
            fail(JsonErrorCode::NumberOutOfRange, span.start, "floating-point overflow");
            return false;
        }
        out = val;
        return true;
    }
    if (res.ec == std::errc::result_out_of_range) {
        // Distinguish underflow to signed zero from overflow to +/-inf.
        const char *p = begin_p + (span.has_minus ? 1 : 0);
        const char *dot = nullptr;
        const char *exp_p = nullptr;
        const char *first_nz = nullptr;
        for (const char *q = p; q < end_p; ++q) {
            if (*q == '.') {
                dot = q;
            } else if (*q == 'e' || *q == 'E') {
                exp_p = q;
                break;
            } else if (!first_nz && *q != '0') {
                first_nz = q;
            }
        }
        if (!first_nz) {
            out = span.has_minus ? -0.0 : 0.0;
            return true;
        }
        const char *mantissa_end = exp_p ? exp_p : end_p;
        const char *int_end = dot ? dot : mantissa_end;
        const i64 digit_exp = (first_nz < int_end) ? static_cast<i64>(int_end - first_nz) - 1 : -static_cast<i64>(first_nz - dot);
        i64 exp_val = 0;
        if (exp_p) {
            const char *ep = exp_p + 1;
            bool exp_neg = false;
            if (ep < end_p && (*ep == '+' || *ep == '-')) {
                exp_neg = (*ep == '-');
                ++ep;
            }
            constexpr i64 kClamp = 1'000'000'000'000LL;
            while (ep < end_p) {
                if (exp_val < kClamp) {
                    exp_val = exp_val * 10 + static_cast<i64>(*ep - '0');
                }
                ++ep;
            }
            if (exp_neg) exp_val = -exp_val;
        }
        if (digit_exp + exp_val < 0) {
            out = span.has_minus ? -0.0 : 0.0;
            return true;
        }
        fail(JsonErrorCode::NumberOutOfRange, span.start, "floating-point overflow");
        return false;
    }
    fail(JsonErrorCode::InvalidNumber, span.start, "invalid floating-point number");
    return false;
}

bool JsonReader::read_i64(i64 &out) noexcept {
    NumberSpan span{};
    if (!scan_number(span, JsonErrorCode::ExpectedInt)) return false;
    if (span.has_frac || span.has_exp) {
        fail(JsonErrorCode::ExpectedInt, span.start, "expected integer");
        return false;
    }
    const char *begin_p = input_.data() + span.start;
    const char *end_p = input_.data() + span.end;
    i64 val = 0;
    const std::from_chars_result res = std::from_chars(begin_p, end_p, val);
    if (res.ec == std::errc::result_out_of_range) {
        fail(JsonErrorCode::NumberOutOfRange, span.start, "integer out of i64 range");
        return false;
    }
    if (res.ec != std::errc{} || res.ptr != end_p) {
        fail(JsonErrorCode::InvalidNumber, span.start, "invalid integer");
        return false;
    }
    out = val;
    return true;
}

bool JsonReader::read_u64(u64 &out) noexcept {
    NumberSpan span{};
    if (!scan_number(span, JsonErrorCode::ExpectedInt)) return false;
    if (span.has_frac || span.has_exp) {
        fail(JsonErrorCode::ExpectedInt, span.start, "expected unsigned integer");
        return false;
    }
    if (span.has_minus) {
        fail(JsonErrorCode::NumberOutOfRange, span.start, "negative integer out of u64 range");
        return false;
    }
    const char *begin_p = input_.data() + span.start;
    const char *end_p = input_.data() + span.end;
    u64 val = 0;
    const std::from_chars_result res = std::from_chars(begin_p, end_p, val);
    if (res.ec == std::errc::result_out_of_range) {
        fail(JsonErrorCode::NumberOutOfRange, span.start, "integer out of u64 range");
        return false;
    }
    if (res.ec != std::errc{} || res.ptr != end_p) {
        fail(JsonErrorCode::InvalidNumber, span.start, "invalid unsigned integer");
        return false;
    }
    out = val;
    return true;
}

bool JsonReader::read_int(int &out) noexcept {
    if (has_error()) return false;
    skip_ws();
    const usize start = pos_;
    i64 val = 0;
    if (!read_i64(val)) return false;
    if (val < static_cast<i64>(std::numeric_limits<int>::min()) || val > static_cast<i64>(std::numeric_limits<int>::max())) {
        fail(JsonErrorCode::NumberOutOfRange, start, "integer out of int range");
        return false;
    }
    out = static_cast<int>(val);
    return true;
}

bool JsonReader::read_f64(f64 &out) noexcept {
    NumberSpan span{};
    if (!scan_number(span, JsonErrorCode::ExpectedNumber)) return false;
    return parse_f64_span(span, out);
}

bool JsonReader::parse_hex4(usize esc_pos, u32 &out) noexcept {
    u32 cp = 0;
    for (usize i = 0; i < 4; ++i) {
        if (pos_ + i >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, esc_pos, "truncated \\u escape");
            return false;
        }
        const int d = hex_digit_value(input_[pos_ + i]);
        if (d < 0) {
            fail(JsonErrorCode::InvalidEscape, esc_pos, "invalid hex digit in \\u escape");
            return false;
        }
        cp = (cp << 4) | static_cast<u32>(d);
    }
    pos_ += 4;
    out = cp;
    return true;
}

bool JsonReader::read_string(String &out) {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected string");
        return false;
    }
    if (input_[pos_] != '"') {
        fail_here(JsonErrorCode::ExpectedString, "expected string");
        return false;
    }

    const usize quote_pos = pos_;
    ++pos_;
    const usize content_start = pos_;

    // Fast path: escape-free string copies directly in one memcpy.
    while (pos_ < input_.size()) {
        const u8 c = static_cast<u8>(input_[pos_]);
        if (c == '"') {
            const StrView raw(input_.data() + content_start, pos_ - content_start);
            if (opts_.validate_utf8) {
                const usize bad = find_invalid_utf8(raw);
                if (bad != StrView::npos) {
                    fail(JsonErrorCode::InvalidUtf8, content_start + bad, "invalid UTF-8 in string");
                    return false;
                }
            }
            out.assign(raw);
            ++pos_;
            return true;
        }
        if (c == '\\') break;
        if (c < 0x20u) {
            fail(JsonErrorCode::InvalidString, pos_, "unescaped control character in string");
            return false;
        }
        ++pos_;
    }

    if (pos_ >= input_.size()) {
        fail(JsonErrorCode::UnexpectedEof, quote_pos, "unterminated string");
        return false;
    }

    // Slow path: decode escape sequences chunk by chunk.
    out.clear();
    usize chunk_start = content_start;

    for (;;) {
        if (pos_ > chunk_start) {
            const StrView chunk(input_.data() + chunk_start, pos_ - chunk_start);
            if (opts_.validate_utf8) {
                const usize bad = find_invalid_utf8(chunk);
                if (bad != StrView::npos) {
                    fail(JsonErrorCode::InvalidUtf8, chunk_start + bad, "invalid UTF-8 in string");
                    return false;
                }
            }
            out.append(chunk);
        }

        if (pos_ >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, quote_pos, "unterminated string");
            return false;
        }

        if (input_[pos_] == '"') {
            ++pos_;
            return true;
        }

        // Handle '\\' escape.
        const usize esc_pos = pos_;
        ++pos_;
        if (pos_ >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, esc_pos, "unterminated escape sequence");
            return false;
        }
        const char esc = input_[pos_++];
        switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                u32 cp = 0;
                if (!parse_hex4(esc_pos, cp)) return false;

                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (pos_ + 2 > input_.size() || input_[pos_] != '\\' || input_[pos_ + 1] != 'u') {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired high surrogate");
                        return false;
                    }
                    const usize low_esc_pos = pos_;
                    pos_ += 2;
                    u32 low = 0;
                    if (!parse_hex4(low_esc_pos, low)) return false;
                    if (low < 0xDC00u || low > 0xDFFFu) {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "high surrogate not followed by low surrogate");
                        return false;
                    }
                    cp = 0x10000u + ((cp - 0xD800u) << 10) + (low - 0xDC00u);
                } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                    fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired low surrogate");
                    return false;
                }
                append_utf8_codepoint(out, cp);
                break;
            }
            default: fail(JsonErrorCode::InvalidEscape, esc_pos, "unknown escape sequence"); return false;
        }

        chunk_start = pos_;
        while (pos_ < input_.size()) {
            const u8 c = static_cast<u8>(input_[pos_]);
            if (c == '"' || c == '\\') break;
            if (c < 0x20u) {
                fail(JsonErrorCode::InvalidString, pos_, "unescaped control character in string");
                return false;
            }
            ++pos_;
        }
    }
}

bool JsonReader::skip_string() noexcept {
    if (has_error()) return false;
    if (pos_ >= input_.size() || input_[pos_] != '"') {
        fail_here(JsonErrorCode::ExpectedString, "expected string");
        return false;
    }
    const usize quote_pos = pos_;
    ++pos_;
    usize chunk_start = pos_;

    for (;;) {
        while (pos_ < input_.size()) {
            const u8 c = static_cast<u8>(input_[pos_]);
            if (c == '"' || c == '\\') break;
            if (c < 0x20u) {
                fail(JsonErrorCode::InvalidString, pos_, "unescaped control character in string");
                return false;
            }
            ++pos_;
        }
        if (opts_.validate_utf8 && pos_ > chunk_start) {
            const StrView chunk(input_.data() + chunk_start, pos_ - chunk_start);
            const usize bad = find_invalid_utf8(chunk);
            if (bad != StrView::npos) {
                fail(JsonErrorCode::InvalidUtf8, chunk_start + bad, "invalid UTF-8 in string");
                return false;
            }
        }
        if (pos_ >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, quote_pos, "unterminated string");
            return false;
        }
        if (input_[pos_] == '"') {
            ++pos_;
            return true;
        }

        const usize esc_pos = pos_;
        ++pos_;
        if (pos_ >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, esc_pos, "unterminated escape sequence");
            return false;
        }
        const char esc = input_[pos_++];
        switch (esc) {
            case '"':
            case '\\':
            case '/':
            case 'b':
            case 'f':
            case 'n':
            case 'r':
            case 't': break;
            case 'u': {
                u32 cp = 0;
                if (!parse_hex4(esc_pos, cp)) return false;
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (pos_ + 2 > input_.size() || input_[pos_] != '\\' || input_[pos_ + 1] != 'u') {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired high surrogate");
                        return false;
                    }
                    const usize low_esc_pos = pos_;
                    pos_ += 2;
                    u32 low = 0;
                    if (!parse_hex4(low_esc_pos, low)) return false;
                    if (low < 0xDC00u || low > 0xDFFFu) {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "high surrogate not followed by low surrogate");
                        return false;
                    }
                } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                    fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired low surrogate");
                    return false;
                }
                break;
            }
            default: fail(JsonErrorCode::InvalidEscape, esc_pos, "unknown escape sequence"); return false;
        }
        chunk_start = pos_;
    }
}

bool JsonReader::begin_array() noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected '['");
        return false;
    }
    if (input_[pos_] != '[') {
        fail_here(JsonErrorCode::ExpectedArray, "expected '['");
        return false;
    }
    if (depth_ >= opts_.max_depth) {
        fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
        return false;
    }
    ++depth_;
    ++pos_;
    return true;
}

bool JsonReader::next_array_elem(bool &first) noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "unterminated array");
        return false;
    }
    if (input_[pos_] == ']') {
        ++pos_;
        if (depth_ > 0) --depth_;
        first = false;
        return false;
    }
    if (first) {
        if (input_[pos_] == ',') {
            fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
            return false;
        }
        first = false;
        return true;
    }
    if (input_[pos_] != ',') {
        fail_here(JsonErrorCode::UnexpectedChar, "expected ',' or ']' in array");
        return false;
    }
    ++pos_;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "unterminated array after ','");
        return false;
    }
    if (input_[pos_] == ']') {
        fail_here(JsonErrorCode::UnexpectedChar, "trailing comma in array");
        return false;
    }
    if (input_[pos_] == ',') {
        fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' in array");
        return false;
    }
    return true;
}

bool JsonReader::begin_object() noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected '{'");
        return false;
    }
    if (input_[pos_] != '{') {
        fail_here(JsonErrorCode::ExpectedObject, "expected '{'");
        return false;
    }
    if (depth_ >= opts_.max_depth) {
        fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
        return false;
    }
    ++depth_;
    ++pos_;
    return true;
}

bool JsonReader::next_object_key(bool &first, String &key) {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "unterminated object");
        return false;
    }
    if (input_[pos_] == '}') {
        ++pos_;
        if (depth_ > 0) --depth_;
        first = false;
        return false;
    }
    if (first) {
        first = false;
    } else {
        if (input_[pos_] != ',') {
            fail_here(JsonErrorCode::UnexpectedChar, "expected ',' or '}' in object");
            return false;
        }
        ++pos_;
        skip_ws();
        if (pos_ >= input_.size()) {
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated object after ','");
            return false;
        }
        if (input_[pos_] == '}') {
            fail_here(JsonErrorCode::UnexpectedChar, "trailing comma in object");
            return false;
        }
    }
    if (input_[pos_] != '"') {
        fail_here(JsonErrorCode::ExpectedString, "expected object key string");
        return false;
    }
    if (!read_string(key)) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected ':' after object key");
        return false;
    }
    if (input_[pos_] != ':') {
        fail_here(JsonErrorCode::UnexpectedChar, "expected ':' after object key");
        return false;
    }
    ++pos_;
    return true;
}

bool JsonReader::skip_value() noexcept {
    if (has_error()) return false;
    // Frame byte: bit 0 = Object(1)/Array(0), bit 1 = has_elements.
    SmallVec<u8, 64> stack;
    bool expecting_value = true;
    for (;;) {
        if (expecting_value) {
            skip_ws();
            if (pos_ >= input_.size()) {
                fail_here(JsonErrorCode::UnexpectedEof, "expected JSON value");
                return false;
            }
            const char c = input_[pos_];
            if (c == '[') {
                if (depth_ >= opts_.max_depth) {
                    fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
                    return false;
                }
                ++depth_;
                ++pos_;
                stack.push_back(0x00u);
                expecting_value = false;
            } else if (c == '{') {
                if (depth_ >= opts_.max_depth) {
                    fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
                    return false;
                }
                ++depth_;
                ++pos_;
                stack.push_back(0x01u);
                expecting_value = false;
            } else if (c == '"') {
                if (!skip_string()) return false;
                expecting_value = false;
            } else if (c == 'n') {
                if (!read_null()) return false;
                expecting_value = false;
            } else if (c == 't' || c == 'f') {
                bool ignored = false;
                if (!read_bool(ignored)) return false;
                expecting_value = false;
            } else if (c == '-' || is_digit(c)) {
                NumberSpan span{};
                if (!scan_number(span, JsonErrorCode::InvalidNumber)) return false;
                expecting_value = false;
            } else if (c == '+' || c == '.' || c == 'N' || c == 'I') {
                fail_here(JsonErrorCode::InvalidNumber, "invalid number");
                return false;
            } else {
                fail_here(JsonErrorCode::UnexpectedChar, "unexpected character while parsing value");
                return false;
            }
        }

        if (stack.empty()) return true;

        skip_ws();
        if (pos_ >= input_.size()) {
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated container");
            return false;
        }
        u8 &top = stack.back();
        const bool is_obj = (top & 0x01u) != 0;
        const bool is_first = (top & 0x02u) == 0;
        const char close = is_obj ? '}' : ']';

        if (input_[pos_] == close) {
            ++pos_;
            if (depth_ > 0) --depth_;
            stack.pop_back();
            continue;
        }
        if (!is_first) {
            if (input_[pos_] != ',') {
                fail_here(JsonErrorCode::UnexpectedChar, is_obj ? "expected ',' or '}' in object" : "expected ',' or ']' in array");
                return false;
            }
            ++pos_;
            skip_ws();
            if (pos_ >= input_.size()) {
                fail_here(JsonErrorCode::UnexpectedEof, "unterminated container after ','");
                return false;
            }
            if (input_[pos_] == close) {
                fail_here(JsonErrorCode::UnexpectedChar, is_obj ? "trailing comma in object" : "trailing comma in array");
                return false;
            }
        } else {
            if (!is_obj && input_[pos_] == ',') {
                fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
                return false;
            }
            top |= 0x02u;
        }
        if (is_obj) {
            if (input_[pos_] != '"') {
                fail_here(JsonErrorCode::ExpectedString, "expected object key string");
                return false;
            }
            if (!skip_string()) return false;
            skip_ws();
            if (pos_ >= input_.size()) {
                fail_here(JsonErrorCode::UnexpectedEof, "expected ':' after object key");
                return false;
            }
            if (input_[pos_] != ':') {
                fail_here(JsonErrorCode::UnexpectedChar, "expected ':' after object key");
                return false;
            }
            ++pos_;
        }
        expecting_value = true;
    }
}

bool JsonReader::read_raw_value(StrView &out) noexcept {
    if (has_error()) return false;
    skip_ws();
    const usize start = pos_;
    if (!skip_value()) return false;
    out = StrView(input_.data() + start, pos_ - start);
    return true;
}

bool JsonReader::read_dom(Json &out, bool sorted_objects) {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, "expected JSON value");
        return false;
    }
    const char c = input_[pos_];
    if (c == 'n') {
        if (!read_null()) return false;
        out = Json(nullptr);
        return true;
    }
    if (c == 't' || c == 'f') {
        bool b = false;
        if (!read_bool(b)) return false;
        out = Json(b);
        return true;
    }
    if (c == '"') {
        String s;
        if (!read_string(s)) return false;
        out = Json(base::move(s));
        return true;
    }
    if (c == '-' || is_digit(c)) {
        NumberSpan span{};
        if (!scan_number(span, JsonErrorCode::InvalidNumber)) return false;
        const char *begin_p = input_.data() + span.start;
        const char *end_p = input_.data() + span.end;
        if (!span.has_frac && !span.has_exp) {
            i64 iv = 0;
            const auto ires = std::from_chars(begin_p, end_p, iv);
            if (ires.ec == std::errc{} && ires.ptr == end_p) {
                out = Json(iv);
                return true;
            }
            if (!span.has_minus) {
                u64 uv = 0;
                const auto ures = std::from_chars(begin_p, end_p, uv);
                if (ures.ec == std::errc{} && ures.ptr == end_p) {
                    out = Json(uv);
                    return true;
                }
            }
        }
        f64 dv = 0.0;
        if (!parse_f64_span(span, dv)) return false;
        out = Json(dv);
        return true;
    }
    if (c == '[') {
        if (!begin_array()) return false;
        JsonArray arr;
        bool first = true;
        while (next_array_elem(first)) {
            Json elem;
            if (!read_dom(elem, sorted_objects)) return false;
            arr.push_back(base::move(elem));
        }
        if (has_error()) return false;
        out = arr.empty() ? Json::array() : Json(base::move(arr));
        return true;
    }
    if (c == '{') {
        if (!begin_object()) return false;
        JsonObject obj(sorted_objects);
        String key;
        bool first = true;
        if (sorted_objects) {
            while (next_object_key(first, key)) {
                Json val;
                if (!read_dom(val, sorted_objects)) return false;
                obj.entries.emplace_back(base::move(key), base::move(val));
            }
            if (has_error()) return false;
            if (obj.entries.empty()) {
                out = Json::sorted_object();
            } else {
                obj.sort_keys();
                out = Json(base::move(obj));
            }
        } else {
            while (next_object_key(first, key)) {
                Json val;
                if (!read_dom(val, sorted_objects)) return false;
                obj.insert_or_assign(key.view(), base::move(val));
            }
            if (has_error()) return false;
            out = obj.entries.empty() ? Json::object() : Json(base::move(obj));
        }
        return true;
    }
    if (c == '+' || c == '.' || c == 'N' || c == 'I') {
        fail_here(JsonErrorCode::InvalidNumber, "invalid number");
        return false;
    }
    fail_here(JsonErrorCode::UnexpectedChar, "unexpected character while parsing value");
    return false;
}

// --- JsonWriter ---

void JsonWriter::write_indent(usize depth) {
    if (opts_.indent > 0 && depth > 0) {
        out_->append(depth * static_cast<usize>(opts_.indent), ' ');
    }
}

void JsonWriter::before_value() {
    if (stack_.empty()) return;
    if (after_key_) {
        after_key_ = false;
        return;
    }
    u8 &top = stack_.back();
    if ((top & 0x02u) != 0) {
        out_->push_back(',');
        if (opts_.indent >= 0) {
            out_->push_back('\n');
            write_indent(stack_.size());
        }
    } else {
        top |= 0x02u;
        if (opts_.indent >= 0) {
            out_->push_back('\n');
            write_indent(stack_.size());
        }
    }
}

void JsonWriter::write_escaped_string(StrView s) {
    String copy;
    if (view_aliases_string(s, out_->str())) {
        copy = String(s);
        s = copy.view();
    }

    out_->push_back('"');
    usize chunk_start = 0;
    for (usize i = 0; i < s.size();) {
        const u8 c = static_cast<u8>(s[i]);
        if (c >= 0x20u && c < 0x80u && c != '"' && c != '\\' && (c != '/' || !opts_.escape_slash) && (c != 0x7Fu || !opts_.escape_del)) {
            ++i;
            continue;
        }
        if (c >= 0x80u) {
            if (!opts_.repair_invalid_utf8) {
                ++i;
                continue;
            }
            bool valid = false;
            const usize step = utf8_step(s, i, valid);
            if (valid) {
                i += step;
                continue;
            }
            if (i > chunk_start) {
                out_->append(s.data() + chunk_start, i - chunk_start);
            }
            out_->append(kUtf8Replacement);
            i += step;
            chunk_start = i;
            continue;
        }
        if (i > chunk_start) {
            out_->append(s.data() + chunk_start, i - chunk_start);
        }
        switch (c) {
            case '"': out_->append("\\\"", 2); break;
            case '\\': out_->append("\\\\", 2); break;
            case '/': out_->append("\\/", 2); break;
            case '\b': out_->append("\\b", 2); break;
            case '\f': out_->append("\\f", 2); break;
            case '\n': out_->append("\\n", 2); break;
            case '\r': out_->append("\\r", 2); break;
            case '\t': out_->append("\\t", 2); break;
            case 0x7Fu: out_->append("\\u007f", 6); break;
            default: {
                char esc[6] = {'\\', 'u', '0', '0', kLowerHex[c >> 4], kLowerHex[c & 0x0Fu]};
                out_->append(esc, 6);
                break;
            }
        }
        ++i;
        chunk_start = i;
    }
    if (s.size() > chunk_start) {
        out_->append(s.data() + chunk_start, s.size() - chunk_start);
    }
    out_->push_back('"');
}

void JsonWriter::write_null() {
    before_value();
    out_->append("null", 4);
}

void JsonWriter::write_bool(bool v) {
    before_value();
    if (v) {
        out_->append("true", 4);
    } else {
        out_->append("false", 5);
    }
}

void JsonWriter::write_i64(i64 v) {
    before_value();
    append_decimal_i64(*out_, v);
}

void JsonWriter::write_u64(u64 v) {
    before_value();
    append_decimal_u64(*out_, v);
}

void JsonWriter::write_int(int v) { write_i64(static_cast<i64>(v)); }

void JsonWriter::write_f64(f64 v) {
    before_value();
    if (!std::isfinite(v)) {
        out_->append("null", 4);
        return;
    }
    char buf[64];
    const std::to_chars_result res = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::general);
    if (res.ec != std::errc{}) {
        out_->append("null", 4);
        return;
    }
    out_->append(buf, static_cast<usize>(res.ptr - buf));
}

void JsonWriter::write_string(StrView s) {
    String copy;
    if (view_aliases_string(s, out_->str())) {
        copy = String(s);
        s = copy.view();
    }
    before_value();
    write_escaped_string(s);
}

void JsonWriter::write_raw(StrView raw_json) {
    String copy;
    if (view_aliases_string(raw_json, out_->str())) {
        copy = String(raw_json);
        raw_json = copy.view();
    }
    before_value();
    out_->append(raw_json);
}

void JsonWriter::begin_array() {
    before_value();
    out_->push_back('[');
    stack_.push_back(0x00u);
}

void JsonWriter::end_array() {
    if (!stack_.empty()) {
        const u8 top = stack_.back();
        stack_.pop_back();
        if (opts_.indent >= 0 && (top & 0x02u) != 0) {
            out_->push_back('\n');
            write_indent(stack_.size());
        }
    }
    out_->push_back(']');
}

void JsonWriter::begin_object() {
    before_value();
    out_->push_back('{');
    stack_.push_back(0x01u);
}

void JsonWriter::key(StrView k) {
    String copy;
    if (view_aliases_string(k, out_->str())) {
        copy = String(k);
        k = copy.view();
    }
    if (!stack_.empty()) {
        u8 &top = stack_.back();
        if ((top & 0x02u) != 0) {
            out_->push_back(',');
            if (opts_.indent >= 0) {
                out_->push_back('\n');
                write_indent(stack_.size());
            }
        } else {
            top |= 0x02u;
            if (opts_.indent >= 0) {
                out_->push_back('\n');
                write_indent(stack_.size());
            }
        }
    }
    write_escaped_string(k);
    out_->push_back(':');
    if (opts_.indent >= 0) {
        out_->push_back(' ');
    }
    after_key_ = true;
}

void JsonWriter::end_object() {
    after_key_ = false;
    if (!stack_.empty()) {
        const u8 top = stack_.back();
        stack_.pop_back();
        if (opts_.indent >= 0 && (top & 0x02u) != 0) {
            out_->push_back('\n');
            write_indent(stack_.size());
        }
    }
    out_->push_back('}');
}

void JsonWriter::write_dom(const Json &value) {
    switch (value.kind()) {
        case JsonKind::Null: write_null(); break;
        case JsonKind::Bool: write_bool(value.as_bool()); break;
        case JsonKind::Int: write_i64(value.as_i64()); break;
        case JsonKind::Uint: write_u64(value.as_u64()); break;
        case JsonKind::Double: write_f64(value.as_f64()); break;
        case JsonKind::String: write_string(value.as_str()); break;
        case JsonKind::Array: {
            begin_array();
            for (const Json &elem : value.as_array()) {
                write_dom(elem);
            }
            end_array();
            break;
        }
        case JsonKind::Object: {
            begin_object();
            const JsonObject &obj = value.as_object();
            if (opts_.sort_keys && !obj.sorted && obj.size() > 1) {
                SmallVec<usize, 16> order;
                order.reserve(obj.size());
                for (usize i = 0; i < obj.size(); ++i) {
                    order.push_back(i);
                }
                base::stable_sort(order.begin(), order.end(),
                                  [&obj](usize a, usize b) noexcept { return obj.entries[a].first.view() < obj.entries[b].first.view(); });
                for (usize idx : order) {
                    key(obj.entries[idx].first.view());
                    write_dom(obj.entries[idx].second);
                }
            } else {
                for (const auto &[k, v] : obj) {
                    key(k.view());
                    write_dom(v);
                }
            }
            end_object();
            break;
        }
    }
}

// --- Free helpers ---

Expected<Json, JsonError> parse_json(StrView input, JsonReadOptions opts, bool sorted_objects) {
    JsonReader reader(input, opts);
    Json value;
    if (!reader.read_dom(value, sorted_objects) || !reader.expect_eof()) {
        return Unexpected(reader.error());
    }
    return value;
}

String dump_json(const Json &value, JsonWriteOptions opts) {
    JsonWriter writer(opts);
    writer.write_dom(value);
    return writer.take();
}

} // namespace base
