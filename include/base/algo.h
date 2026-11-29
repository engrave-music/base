#pragma once

#include "base/traits.h"
#include "base/utility.h"

namespace base {

struct Less {
    using is_transparent = void;

    template <class T, class U>
    constexpr bool operator()(const T &a, const U &b) const {
        if constexpr (is_pointer_v<T> && is_pointer_v<U>) {
            if consteval {
                return a < b;
            } else {
                using Ptr = remove_cvref_t<decltype(true ? a : b)>;
                return reinterpret_cast<uptr>(static_cast<Ptr>(a)) < reinterpret_cast<uptr>(static_cast<Ptr>(b));
            }
        } else {
            return a < b;
        }
    }
};

template <class T>
[[nodiscard]] constexpr const T &min(const T &a, const T &b) {
    return (b < a) ? b : a;
}

template <class T, class Comp>
[[nodiscard]] constexpr const T &min(const T &a, const T &b, Comp comp) {
    return comp(b, a) ? b : a;
}

template <class T>
[[nodiscard]] constexpr const T &max(const T &a, const T &b) {
    return (a < b) ? b : a;
}

template <class T, class Comp>
[[nodiscard]] constexpr const T &max(const T &a, const T &b, Comp comp) {
    return comp(a, b) ? b : a;
}

template <class T>
[[nodiscard]] constexpr const T &clamp(const T &v, const T &lo, const T &hi) {
    return (v < lo) ? lo : (hi < v) ? hi : v;
}

template <class T, class Comp>
[[nodiscard]] constexpr const T &clamp(const T &v, const T &lo, const T &hi, Comp comp) {
    return comp(v, lo) ? lo : comp(hi, v) ? hi : v;
}

template <class It, class T>
[[nodiscard]] constexpr It find(It first, It last, const T &val) {
    for (; first != last; ++first) {
        if (*first == val) return first;
    }
    return last;
}

template <class It, class Pred>
[[nodiscard]] constexpr It find_if(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (pred(*first)) return first;
    }
    return last;
}

template <class It, class Pred>
[[nodiscard]] constexpr bool any_of(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (pred(*first)) return true;
    }
    return false;
}

template <class It, class Pred>
[[nodiscard]] constexpr bool all_of(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (!pred(*first)) return false;
    }
    return true;
}

template <class It, class Pred>
[[nodiscard]] constexpr bool none_of(It first, It last, Pred pred) {
    for (; first != last; ++first) {
        if (pred(*first)) return false;
    }
    return true;
}

template <class It, class Pred>
[[nodiscard]] constexpr usize count_if(It first, It last, Pred pred) {
    usize n = 0;
    for (; first != last; ++first) {
        if (pred(*first)) ++n;
    }
    return n;
}

template <class It, class T, class Comp>
[[nodiscard]] constexpr It lower_bound(It first, It last, const T &val, Comp comp) {
    isize len = last - first;
    while (len > 0) {
        const isize half = len / 2;
        It mid = first + half;
        if (comp(*mid, val)) {
            first = mid + 1;
            len -= half + 1;
        } else {
            len = half;
        }
    }
    return first;
}

template <class It, class T>
[[nodiscard]] constexpr It lower_bound(It first, It last, const T &val) {
    return base::lower_bound(first, last, val, Less{});
}

template <class It, class T, class Comp>
[[nodiscard]] constexpr It upper_bound(It first, It last, const T &val, Comp comp) {
    isize len = last - first;
    while (len > 0) {
        const isize half = len / 2;
        It mid = first + half;
        if (!comp(val, *mid)) {
            first = mid + 1;
            len -= half + 1;
        } else {
            len = half;
        }
    }
    return first;
}

template <class It, class T>
[[nodiscard]] constexpr It upper_bound(It first, It last, const T &val) {
    return base::upper_bound(first, last, val, Less{});
}

template <class It1, class It2, class Pred>
[[nodiscard]] constexpr bool equal(It1 first1, It1 last1, It2 first2, Pred pred) {
    for (; first1 != last1; ++first1, ++first2) {
        if (!pred(*first1, *first2)) return false;
    }
    return true;
}

template <class It1, class It2>
[[nodiscard]] constexpr bool equal(It1 first1, It1 last1, It2 first2) {
    for (; first1 != last1; ++first1, ++first2) {
        if (!(*first1 == *first2)) return false;
    }
    return true;
}

template <class It1, class It2, class Pred>
[[nodiscard]] constexpr bool equal(It1 first1, It1 last1, It2 first2, It2 last2, Pred pred) {
    for (; first1 != last1 && first2 != last2; ++first1, ++first2) {
        if (!pred(*first1, *first2)) return false;
    }
    return first1 == last1 && first2 == last2;
}

template <class It1, class It2>
[[nodiscard]] constexpr bool equal(It1 first1, It1 last1, It2 first2, It2 last2) {
    for (; first1 != last1 && first2 != last2; ++first1, ++first2) {
        if (!(*first1 == *first2)) return false;
    }
    return first1 == last1 && first2 == last2;
}

template <class InIt, class OutIt>
constexpr OutIt copy(InIt first, InIt last, OutIt out) {
    for (; first != last; ++first, ++out) {
        *out = *first;
    }
    return out;
}

template <class It, class T>
constexpr void fill(It first, It last, const T &val) {
    for (; first != last; ++first) {
        *first = val;
    }
}

template <class It>
constexpr void reverse(It first, It last) {
    while (first != last && first != --last) {
        base::swap(*first, *last);
        ++first;
    }
}

template <class It1, class It2, class Comp>
[[nodiscard]] constexpr bool lexicographical_compare(It1 first1, It1 last1, It2 first2, It2 last2, Comp comp) {
    for (; first1 != last1 && first2 != last2; ++first1, ++first2) {
        if (comp(*first1, *first2)) return true;
        if (comp(*first2, *first1)) return false;
    }
    return first1 == last1 && first2 != last2;
}

template <class It1, class It2>
[[nodiscard]] constexpr bool lexicographical_compare(It1 first1, It1 last1, It2 first2, It2 last2) {
    return base::lexicographical_compare(first1, last1, first2, last2, Less{});
}

template <class It, class Comp>
constexpr void insertion_sort(It first, It last, Comp comp) {
    if (first == last) return;
    for (It i = first + 1; i != last; ++i) {
        auto key = base::move(*i);
        It j = i;
        while (j != first && comp(key, *(j - 1))) {
            *j = base::move(*(j - 1));
            --j;
        }
        *j = base::move(key);
    }
}

template <class It>
constexpr void insertion_sort(It first, It last) {
    base::insertion_sort(first, last, Less{});
}

namespace detail {

using base::insertion_sort;

template <class It, class Comp>
constexpr void insertion_sort_ref(It first, It last, Comp &comp) {
    if (first == last) return;
    for (It i = first + 1; i != last; ++i) {
        auto key = base::move(*i);
        It j = i;
        while (j != first && comp(key, *(j - 1))) {
            *j = base::move(*(j - 1));
            --j;
        }
        *j = base::move(key);
    }
}

template <class It, class Comp>
constexpr void sift_down(It first, isize root, isize count, Comp &comp) {
    while (true) {
        const isize left = 2 * root + 1;
        if (left >= count) break;
        isize largest = left;
        const isize right = left + 1;
        if (right < count && comp(*(first + left), *(first + right))) {
            largest = right;
        }
        if (!comp(*(first + root), *(first + largest))) break;
        base::swap(*(first + root), *(first + largest));
        root = largest;
    }
}

template <class It, class Comp>
constexpr void heap_sort(It first, It last, Comp &comp) {
    const isize n = last - first;
    if (n <= 1) return;
    for (isize start = (n - 2) / 2; start >= 0; --start) {
        sift_down(first, start, n, comp);
    }
    for (isize end = n - 1; end > 0; --end) {
        base::swap(*first, *(first + end));
        sift_down(first, 0, end, comp);
    }
}

template <class It, class Comp>
constexpr It partition_median3(It first, It last, Comp &comp) {
    It mid = first + (last - first) / 2;
    It back = last - 1;
    if (comp(*mid, *first)) base::swap(*mid, *first);
    if (comp(*back, *first)) base::swap(*back, *first);
    if (comp(*back, *mid)) base::swap(*back, *mid);

    It pivot = last - 2;
    base::swap(*mid, *pivot);

    It i = first;
    It j = pivot;
    for (;;) {
        do {
            ++i;
        } while (comp(*i, *pivot));
        do {
            --j;
        } while (comp(*pivot, *j));
        if (i >= j) break;
        base::swap(*i, *j);
    }
    base::swap(*i, *pivot);
    return i;
}

template <class It, class Comp>
constexpr void introsort_loop(It first, It last, int depth_limit, Comp &comp) {
    constexpr isize kInsertionThreshold = 16;
    while (last - first > kInsertionThreshold) {
        if (depth_limit == 0) {
            heap_sort(first, last, comp);
            return;
        }
        --depth_limit;
        It cut = partition_median3(first, last, comp);
        if (cut - first < last - (cut + 1)) {
            introsort_loop(first, cut, depth_limit, comp);
            first = cut + 1;
        } else {
            introsort_loop(cut + 1, last, depth_limit, comp);
            last = cut;
        }
    }
    insertion_sort_ref(first, last, comp);
}

template <class It>
constexpr It rotate_range(It first, It middle, It last) {
    if (first == middle) return last;
    if (middle == last) return first;
    base::reverse(first, middle);
    base::reverse(middle, last);
    base::reverse(first, last);
    return first + (last - middle);
}

template <class It, class Comp>
constexpr void inplace_merge_impl(It first, It mid, It last, Comp &comp) {
    const isize len1 = mid - first;
    const isize len2 = last - mid;
    if (len1 == 0 || len2 == 0) return;
    if (len1 + len2 == 2) {
        if (comp(*mid, *first)) {
            base::swap(*first, *mid);
        }
        return;
    }
    auto pred = [&comp](const auto &a, const auto &b) -> bool { return comp(a, b); };
    It first_cut = first;
    It second_cut = mid;
    if (len1 > len2) {
        first_cut = first + len1 / 2;
        second_cut = base::lower_bound(mid, last, *first_cut, pred);
    } else {
        second_cut = mid + len2 / 2;
        first_cut = base::upper_bound(first, mid, *second_cut, pred);
    }
    It new_mid = rotate_range(first_cut, mid, second_cut);
    inplace_merge_impl(first, first_cut, new_mid, comp);
    inplace_merge_impl(new_mid, second_cut, last, comp);
}

template <class It, class Comp>
constexpr void inplace_stable_sort_loop(It first, It last, Comp &comp) {
    constexpr isize kInsertionThreshold = 16;
    const isize n = last - first;
    if (n <= kInsertionThreshold) {
        insertion_sort_ref(first, last, comp);
        return;
    }
    It mid = first + n / 2;
    inplace_stable_sort_loop(first, mid, comp);
    inplace_stable_sort_loop(mid, last, comp);
    inplace_merge_impl(first, mid, last, comp);
}

template <class SrcIt, class DstIt, class Comp>
constexpr void merge_pass(SrcIt src, DstIt dst, isize n, isize width, Comp &comp) {
    for (isize left = 0; left < n; left += 2 * width) {
        const isize mid = (left + width < n) ? (left + width) : n;
        const isize right = (left + 2 * width < n) ? (left + 2 * width) : n;
        isize i = left;
        isize j = mid;
        isize out = left;
        while (i < mid && j < right) {
            if (comp(*(src + j), *(src + i))) {
                *(dst + out++) = base::move(*(src + j++));
            } else {
                *(dst + out++) = base::move(*(src + i++));
            }
        }
        while (i < mid) *(dst + out++) = base::move(*(src + i++));
        while (j < right) *(dst + out++) = base::move(*(src + j++));
    }
}

constexpr int log2_floor(isize n) noexcept {
    int k = 0;
    while (n > 1) {
        n >>= 1;
        ++k;
    }
    return k;
}

} // namespace detail

template <class It, class Comp>
constexpr void sort(It first, It last, Comp comp) {
    const isize n = last - first;
    if (n <= 1) return;
    detail::introsort_loop(first, last, 2 * detail::log2_floor(n), comp);
}

template <class It>
constexpr void sort(It first, It last) {
    base::sort(first, last, Less{});
}

template <class It, class ScratchIt, class Comp>
constexpr void stable_sort(It first, It last, ScratchIt scratch, Comp comp) {
    const isize n = last - first;
    if (n <= 1) return;
    constexpr isize kRun = 16;
    for (isize offset = 0; offset < n; offset += kRun) {
        const isize run_end = (offset + kRun < n) ? (offset + kRun) : n;
        detail::insertion_sort_ref(first + offset, first + run_end, comp);
    }
    if (n <= kRun) return;

    bool in_scratch = false;
    for (isize width = kRun; width < n;) {
        if (!in_scratch) {
            detail::merge_pass(first, scratch, n, width, comp);
        } else {
            detail::merge_pass(scratch, first, n, width, comp);
        }
        in_scratch = !in_scratch;
        if (width > (n - 1) / 2) break;
        width *= 2;
    }
    if (in_scratch) {
        for (isize i = 0; i < n; ++i) {
            *(first + i) = base::move(*(scratch + i));
        }
    }
}

template <class It, class ScratchIt>
    requires(!is_invocable_v<ScratchIt &, decltype(*declval<It &>()), decltype(*declval<It &>())>)
constexpr void stable_sort(It first, It last, ScratchIt scratch) {
    base::stable_sort(first, last, scratch, Less{});
}

template <class It, class Comp>
    requires(is_invocable_v<Comp &, decltype(*declval<It &>()), decltype(*declval<It &>())>)
constexpr void stable_sort(It first, It last, Comp comp) {
    const isize n = last - first;
    if (n <= 1) return;
    detail::inplace_stable_sort_loop(first, last, comp);
}

template <class It>
constexpr void stable_sort(It first, It last) {
    base::stable_sort(first, last, Less{});
}

} // namespace base
