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

    base::Optional<int> opt = 21;
    auto doubled = opt.transform([](int x) { return x * 2; });
    if (!doubled || doubled.value() != 42) return 3;

    base::Expected<int, int> exp = 10;
    auto next = exp.and_then([](int x) { return base::Expected<int, int>(x + 5); });
    if (!next || next.value() != 15) return 4;

    base::Expected<void, int> vexp(base::Unexpected(7));
    if (vexp || vexp.error() != 7) return 5;

    Accum acc;
    base::FnRef<int(int) noexcept> cb(base::nontype<&Accum::add>, acc);
    if (cb(8) != 8 || cb(4) != 12) return 6;

    int deferred = 0;
    {
        base::Defer d([&] { deferred = 1; });
    }
    if (deferred != 1) return 7;

    return 0;
}
