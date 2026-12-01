#include <base/json_reflect.h>
#include <base/reflect.h>

namespace reflect_link_test {

struct SharedLinkRecord {
    base::String label{};
    base::i32 count = 0;
    base::Optional<base::f64> weight{};

    bool operator==(const SharedLinkRecord &) const = default;
};

base::StrView tu2_field_name_0() noexcept { return base::reflect::field_name<SharedLinkRecord, 0>(); }

base::StrView tu2_field_name_1() noexcept { return base::reflect::field_name<SharedLinkRecord, 1>(); }

const base::Array<base::StrView, 3> *tu2_field_names_ptr() noexcept { return &base::reflect::field_names<SharedLinkRecord>(); }

base::String tu2_encode_shared(const SharedLinkRecord &rec) { return base::to_json(rec); }

base::Expected<SharedLinkRecord, base::JsonDecodeError> tu2_decode_shared(base::StrView text) {
    return base::from_json<SharedLinkRecord>(text);
}

base::Json tu2_encode_shared_dom(const SharedLinkRecord &rec) { return base::to_json_dom(rec); }

base::Expected<SharedLinkRecord, base::JsonDecodeError> tu2_decode_shared_dom(base::JsonRef ref) {
    return base::from_json_dom<SharedLinkRecord>(ref);
}

} // namespace reflect_link_test
