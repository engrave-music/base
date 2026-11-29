#pragma once

#include "base/traits.h"
#include "base/utility.h"

namespace base {

struct Less {
    template <class T, class U>
    constexpr bool operator()(const T &a, const U &b) const {
        return a < b;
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

namespace detail {

template <class It, class Comp>
constexpr void insertion_sort(It first, It last, Comp &comp) {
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
    insertion_sort(first, last, comp);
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

} // namespace base
