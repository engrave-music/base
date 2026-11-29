// Deliberately includes ONLY <base/base.h> with ZERO C/C++ standard library
// headers and compiles under -fno-exceptions -Wall -Wextra -Wpedantic -Werror.
#include <base/base.h>

namespace {

struct Accum {
    int total = 0;

    int add(int x) noexcept {
        total += x;
        return total;
    }
};

} // namespace

int main() {
    base::StrView sv = "engrave::base";
    if (!sv.starts_with("engrave") || sv.find("base") != 9) return 1;

    base::Array<int, 5> arr = {5, 1, 4, 2, 3};
    base::sort(arr.begin(), arr.end());
    base::Span<const int> sp = arr;
    if (sp.front() != 1 || sp.back() != 5) return 2;

    base::Array<int, 5> arr2 = {5, 1, 4, 2, 3};
    base::Array<int, 5> scratch{};
    base::stable_sort(arr2.begin(), arr2.end(), scratch.begin());
    if (arr2.front() != 1 || arr2.back() != 5) return 8;

    base::Array<int, 4> arr3 = {4, 2, 3, 1};
    base::insertion_sort(arr3.begin(), arr3.end());
    if (arr3.front() != 1 || arr3.back() != 4) return 9;

    int x = 1;
    int y = 2;
    if (base::Less{}(&x, &y) == base::Less{}(&y, &x)) return 10;

    base::Optional<int> opt = 21;
    auto doubled = opt.transform([](int v) { return v * 2; });
    if (!doubled || doubled.value() != 42) return 3;
    opt = {};
    if (opt.has_value()) return 11;

    base::Expected<int, int> exp = 10;
    auto next = exp.and_then([](int v) { return base::Expected<int, int>(v + 5); });
    if (!next || next.value() != 15) return 4;

    base::Expected<void, int> vexp(base::Unexpected(7));
    if (vexp || vexp.error() != 7) return 5;

    Accum acc;
    base::FnRef<int(int) noexcept> cb(base::nontype<&Accum::add>, acc);
    if (cb(8) != 8 || cb(4) != 12) return 6;

    base::ignore = x;
    int slot = 0;
    base::construct_at(&slot, 99);
    if (slot != 99) return 12;
    base::destroy_at(&slot);

    int deferred = 0;
    {
        base::Defer d([&] { deferred = 1; });
    }
    if (deferred != 1) return 7;

    return 0;
}
