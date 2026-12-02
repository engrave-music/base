#pragma once

#include "loia/alloc.h"
#include "loia/optional.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

template <class T>
class Ring {
public:
    template <bool IsConst>
    class IteratorImpl {
        friend class Ring;
        friend class IteratorImpl<true>;

    public:
        using value_type = T;
        using difference_type = isize;
        using pointer = conditional_t<IsConst, const T *, T *>;
        using reference = conditional_t<IsConst, const T &, T &>;

        constexpr IteratorImpl() noexcept = default;

        template <bool OtherConst>
            requires(IsConst && !OtherConst)
        constexpr IteratorImpl(const IteratorImpl<OtherConst> &other) noexcept
            : data_(other.data_), mask_(other.mask_), head_(other.head_), idx_(other.idx_) {}

        [[nodiscard]] reference operator*() const noexcept {
            detail::debug_assert(data_ != nullptr);
            return data_[(head_ + idx_) & mask_];
        }

        [[nodiscard]] pointer operator->() const noexcept {
            detail::debug_assert(data_ != nullptr);
            return loia::addressof(data_[(head_ + idx_) & mask_]);
        }

        [[nodiscard]] reference operator[](difference_type n) const noexcept {
            detail::debug_assert(data_ != nullptr);
            const usize target = static_cast<usize>(static_cast<isize>(idx_) + n);
            return data_[(head_ + target) & mask_];
        }

        IteratorImpl &operator++() noexcept {
            ++idx_;
            return *this;
        }

        IteratorImpl operator++(int) noexcept {
            IteratorImpl tmp(*this);
            ++idx_;
            return tmp;
        }

        IteratorImpl &operator--() noexcept {
            --idx_;
            return *this;
        }

        IteratorImpl operator--(int) noexcept {
            IteratorImpl tmp(*this);
            --idx_;
            return tmp;
        }

        IteratorImpl &operator+=(difference_type n) noexcept {
            idx_ = static_cast<usize>(static_cast<isize>(idx_) + n);
            return *this;
        }

        IteratorImpl &operator-=(difference_type n) noexcept {
            idx_ = static_cast<usize>(static_cast<isize>(idx_) - n);
            return *this;
        }

        [[nodiscard]] friend IteratorImpl operator+(const IteratorImpl &it, difference_type n) noexcept {
            IteratorImpl tmp(it);
            tmp += n;
            return tmp;
        }

        [[nodiscard]] friend IteratorImpl operator+(difference_type n, const IteratorImpl &it) noexcept { return it + n; }

        [[nodiscard]] friend IteratorImpl operator-(const IteratorImpl &it, difference_type n) noexcept {
            IteratorImpl tmp(it);
            tmp -= n;
            return tmp;
        }

        [[nodiscard]] friend difference_type operator-(const IteratorImpl &a, const IteratorImpl &b) noexcept {
            detail::debug_assert(a.data_ == b.data_ && a.head_ == b.head_);
            return static_cast<difference_type>(a.idx_) - static_cast<difference_type>(b.idx_);
        }

        [[nodiscard]] friend bool operator==(const IteratorImpl &a, const IteratorImpl &b) noexcept {
            return a.data_ == b.data_ && a.idx_ == b.idx_;
        }

        [[nodiscard]] friend bool operator!=(const IteratorImpl &a, const IteratorImpl &b) noexcept { return !(a == b); }

        [[nodiscard]] friend bool operator<(const IteratorImpl &a, const IteratorImpl &b) noexcept {
            detail::debug_assert(a.data_ == b.data_ && a.head_ == b.head_);
            return a.idx_ < b.idx_;
        }

        [[nodiscard]] friend bool operator<=(const IteratorImpl &a, const IteratorImpl &b) noexcept { return !(b < a); }

        [[nodiscard]] friend bool operator>(const IteratorImpl &a, const IteratorImpl &b) noexcept { return b < a; }

        [[nodiscard]] friend bool operator>=(const IteratorImpl &a, const IteratorImpl &b) noexcept { return !(a < b); }

    private:
        constexpr IteratorImpl(pointer data, usize mask, usize head, usize idx) noexcept
            : data_(data), mask_(mask), head_(head), idx_(idx) {}

        pointer data_ = nullptr;
        usize mask_ = 0;
        usize head_ = 0;
        usize idx_ = 0;
    };

    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using Iterator = IteratorImpl<false>;
    using ConstIterator = IteratorImpl<true>;
    using iterator = Iterator;
    using const_iterator = ConstIterator;

    constexpr Ring() noexcept = default;

    Ring(const Ring &other)
        requires(is_copy_constructible_v<T>)
    {
        if (other.size_ == 0) return;
        const usize new_cap = pow2_ceil(other.size_);
        if (new_cap == 0) loia::oom_abort();
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) loia::oom_abort();
        T *new_data = static_cast<T *>(mem);
        auto free_guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
        copy_from_ring(other, new_data);
        free_guard.dismiss();
        data_ = new_data;
        head_ = 0;
        size_ = other.size_;
        cap_ = new_cap;
    }

    Ring &operator=(const Ring &other)
        requires(is_copy_constructible_v<T>)
    {
        if (this == loia::addressof(other)) return *this;
        if (other.size_ == 0) {
            clear();
            return *this;
        }
        const uptr addr = reinterpret_cast<uptr>(loia::addressof(other));
        const bool aliases = data_ != nullptr && addr >= reinterpret_cast<uptr>(data_) && addr < reinterpret_cast<uptr>(data_ + cap_);
        if (!aliases && cap_ >= other.size_) {
            clear();
            copy_from_ring(other, data_);
            head_ = 0;
            size_ = other.size_;
            return *this;
        }
        Ring tmp(other);
        swap(tmp);
        return *this;
    }

    Ring(Ring &&other) noexcept
        : data_(loia::exchange(other.data_, nullptr)),
          head_(loia::exchange(other.head_, 0)),
          size_(loia::exchange(other.size_, 0)),
          cap_(loia::exchange(other.cap_, 0)) {}

    Ring &operator=(Ring &&other) noexcept {
        if (this == loia::addressof(other)) return *this;
        // Detach incoming storage before destroying old storage: other may live inside *this.
        T *new_data = loia::exchange(other.data_, nullptr);
        const usize new_head = loia::exchange(other.head_, 0);
        const usize new_size = loia::exchange(other.size_, 0);
        const usize new_cap = loia::exchange(other.cap_, 0);
        if (data_) {
            destroy_elements();
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        head_ = new_head;
        size_ = new_size;
        cap_ = new_cap;
        return *this;
    }

    constexpr ~Ring() noexcept {
        if (data_) {
            destroy_elements();
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
    }

    [[nodiscard]] static Ring with_capacity(usize min_cap) {
        Ring r;
        if (min_cap > 0) r.reserve(min_cap);
        return r;
    }

    [[nodiscard]] static constexpr usize max_size() noexcept {
        constexpr usize kRawMax = static_cast<usize>(-1) / sizeof(T);
        if constexpr (kRawMax == 0) {
            return 0;
        } else {
            usize p = usize{1} << (sizeof(usize) * 8 - 1);
            while (p > kRawMax) {
                p >>= 1;
            }
            return p;
        }
    }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize capacity() const noexcept { return cap_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] Iterator begin() noexcept [[clang::lifetimebound]] { return Iterator(data_, cap_ > 0 ? cap_ - 1 : 0, head_, 0); }

    [[nodiscard]] ConstIterator begin() const noexcept [[clang::lifetimebound]] {
        return ConstIterator(data_, cap_ > 0 ? cap_ - 1 : 0, head_, 0);
    }

    [[nodiscard]] Iterator end() noexcept [[clang::lifetimebound]] { return Iterator(data_, cap_ > 0 ? cap_ - 1 : 0, head_, size_); }

    [[nodiscard]] ConstIterator end() const noexcept [[clang::lifetimebound]] {
        return ConstIterator(data_, cap_ > 0 ? cap_ - 1 : 0, head_, size_);
    }

    [[nodiscard]] ConstIterator cbegin() const noexcept [[clang::lifetimebound]] { return begin(); }

    [[nodiscard]] ConstIterator cend() const noexcept [[clang::lifetimebound]] { return end(); }

    [[nodiscard]] T &front() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[head_];
    }

    [[nodiscard]] const T &front() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[head_];
    }

    [[nodiscard]] T &back() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[(head_ + size_ - 1) & (cap_ - 1)];
    }

    [[nodiscard]] const T &back() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(size_ > 0);
        return data_[(head_ + size_ - 1) & (cap_ - 1)];
    }

    [[nodiscard]] T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data_[(head_ + i) & (cap_ - 1)];
    }

    [[nodiscard]] const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size_);
        return data_[(head_ + i) & (cap_ - 1)];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data_[(head_ + i) & (cap_ - 1)];
    }

    [[nodiscard]] constexpr Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
        if (i >= size_) return nullopt;
        return data_[(head_ + i) & (cap_ - 1)];
    }

    [[nodiscard]] bool try_reserve(usize min_cap) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (min_cap <= cap_) return true;
        const usize new_cap = grow_capacity(min_cap);
        if (new_cap == 0) return false;
        return reallocate_to(new_cap);
    }

    void reserve(usize min_cap) {
        if (!try_reserve(min_cap)) loia::oom_abort();
    }

    void shrink_to_fit() noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (size_ == 0) {
            if (data_) {
                loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
                data_ = nullptr;
                head_ = 0;
                cap_ = 0;
            }
            return;
        }
        const usize target = pow2_ceil(size_);
        if (target >= cap_) return;
        loia::ignore = reallocate_to(target);
    }

    void clear() noexcept {
        if (size_ > 0) {
            destroy_elements();
            size_ = 0;
        }
        head_ = 0;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    [[nodiscard]] T *try_emplace_back(Args &&...args) [[clang::lifetimebound]] {
        if (size_ < cap_) {
            const usize idx = (head_ + size_) & (cap_ - 1);
            T *slot = loia::construct_at(data_ + idx, loia::forward<Args>(args)...);
            ++size_;
            return slot;
        }
        const usize new_cap = grow_capacity(size_ + 1);
        if (new_cap == 0) return nullptr;
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return nullptr;
        T *new_data = static_cast<T *>(mem);
        bool slot_constructed = false;
        auto guard = loia::make_defer([new_data, new_cap, &slot_constructed, old_size = size_]() noexcept {
            if (slot_constructed) loia::destroy_at(new_data + old_size);
            loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T));
        });
        // Construct the new element before relocating old elements so aliasing args (e.g. ring.front()) remain valid.
        T *slot = loia::construct_at(new_data + size_, loia::forward<Args>(args)...);
        slot_constructed = true;
        relocate_elements_to(new_data);
        guard.dismiss();
        if (data_) {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        head_ = 0;
        cap_ = new_cap;
        ++size_;
        return slot;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    T &emplace_back(Args &&...args) [[clang::lifetimebound]] {
        T *p = try_emplace_back(loia::forward<Args>(args)...);
        if (!p) loia::oom_abort();
        return *p;
    }

    [[nodiscard]] T *try_push_back(const T &val)
        [[clang::lifetimebound]] requires(is_copy_constructible_v<T>) { return try_emplace_back(val); }

    [[nodiscard]] T *try_push_back(T &&val)
        [[clang::lifetimebound]] requires(is_move_constructible_v<T>) { return try_emplace_back(loia::move(val)); }

    void push_back(const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (!try_push_back(val)) loia::oom_abort();
    }

    void push_back(T &&val)
        requires(is_move_constructible_v<T>)
    {
        if (!try_push_back(loia::move(val))) loia::oom_abort();
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    [[nodiscard]] T *try_emplace_front(Args &&...args) [[clang::lifetimebound]] {
        if (size_ < cap_) {
            const usize new_head = (head_ + cap_ - 1) & (cap_ - 1);
            T *slot = loia::construct_at(data_ + new_head, loia::forward<Args>(args)...);
            head_ = new_head;
            ++size_;
            return slot;
        }
        const usize new_cap = grow_capacity(size_ + 1);
        if (new_cap == 0) return nullptr;
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return nullptr;
        T *new_data = static_cast<T *>(mem);
        bool slot_constructed = false;
        auto guard = loia::make_defer([new_data, new_cap, &slot_constructed]() noexcept {
            if (slot_constructed) loia::destroy_at(new_data);
            loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T));
        });
        T *slot = loia::construct_at(new_data, loia::forward<Args>(args)...);
        slot_constructed = true;
        relocate_elements_to(new_data + 1);
        guard.dismiss();
        if (data_) {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        head_ = 0;
        cap_ = new_cap;
        ++size_;
        return slot;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args &&...>)
    T &emplace_front(Args &&...args) [[clang::lifetimebound]] {
        T *p = try_emplace_front(loia::forward<Args>(args)...);
        if (!p) loia::oom_abort();
        return *p;
    }

    [[nodiscard]] T *try_push_front(const T &val)
        [[clang::lifetimebound]] requires(is_copy_constructible_v<T>) { return try_emplace_front(val); }

    [[nodiscard]] T *try_push_front(T &&val)
        [[clang::lifetimebound]] requires(is_move_constructible_v<T>) { return try_emplace_front(loia::move(val)); }

    void push_front(const T &val)
        requires(is_copy_constructible_v<T>)
    {
        if (!try_push_front(val)) loia::oom_abort();
    }

    void push_front(T &&val)
        requires(is_move_constructible_v<T>)
    {
        if (!try_push_front(loia::move(val))) loia::oom_abort();
    }

    void pop_front() noexcept {
        detail::debug_assert(size_ > 0);
        loia::destroy_at(data_ + head_);
        head_ = (head_ + 1) & (cap_ - 1);
        --size_;
    }

    void pop_back() noexcept {
        detail::debug_assert(size_ > 0);
        --size_;
        loia::destroy_at(data_ + ((head_ + size_) & (cap_ - 1)));
    }

    [[nodiscard]] Optional<T> try_pop_front() noexcept(is_nothrow_move_constructible_v<T>)
        requires(is_move_constructible_v<T>)
    {
        if (size_ == 0) return nullopt;
        T *slot = data_ + head_;
        Optional<T> out(in_place, loia::move(*slot));
        loia::destroy_at(slot);
        head_ = (head_ + 1) & (cap_ - 1);
        --size_;
        return out;
    }

    [[nodiscard]] Optional<T> try_pop_back() noexcept(is_nothrow_move_constructible_v<T>)
        requires(is_move_constructible_v<T>)
    {
        if (size_ == 0) return nullopt;
        const usize idx = (head_ + size_ - 1) & (cap_ - 1);
        T *slot = data_ + idx;
        Optional<T> out(in_place, loia::move(*slot));
        loia::destroy_at(slot);
        --size_;
        return out;
    }

    void swap(Ring &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(head_, other.head_);
        loia::swap(size_, other.size_);
        loia::swap(cap_, other.cap_);
    }

    friend bool operator==(const Ring &lhs, const Ring &rhs) {
        if (lhs.size_ != rhs.size_) return false;
        for (usize i = 0; i < lhs.size_; ++i) {
            if (!(lhs[i] == rhs[i])) return false;
        }
        return true;
    }

    friend bool operator!=(const Ring &lhs, const Ring &rhs) { return !(lhs == rhs); }

private:
    void destroy_elements() noexcept {
        if (size_ == 0) return;
        const usize first_len = (head_ + size_ <= cap_) ? size_ : (cap_ - head_);
        loia::destroy_n(data_ + head_, first_len);
        if (first_len < size_) {
            loia::destroy_n(data_, size_ - first_len);
        }
    }

    void relocate_elements_to(T *dst) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        if (size_ == 0) return;
        if constexpr (TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
            const usize first_len = (head_ + size_ <= cap_) ? size_ : (cap_ - head_);
            loia::relocate_n(data_ + head_, first_len, dst);
            if (first_len < size_) {
                loia::relocate_n(data_, size_ - first_len, dst + first_len);
            }
        } else {
            usize moved = 0;
            auto guard = loia::make_defer([dst, &moved]() noexcept { loia::destroy_n(dst, moved); });
            const usize mask = cap_ - 1;
            for (; moved < size_; ++moved) {
                loia::construct_at(dst + moved, loia::move(data_[(head_ + moved) & mask]));
            }
            guard.dismiss();
            destroy_elements();
        }
    }

    [[nodiscard]] bool reallocate_to(usize new_cap) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
        void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
        if (!mem) return false;
        T *new_data = static_cast<T *>(mem);
        auto free_guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
        relocate_elements_to(new_data);
        free_guard.dismiss();
        if (data_) {
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
        }
        data_ = new_data;
        head_ = 0;
        cap_ = new_cap;
        return true;
    }

    [[nodiscard]] static constexpr usize pow2_ceil(usize n) noexcept {
        constexpr usize kMax = max_size();
        if (n > kMax) return 0;
        if (n <= 1) return 1 <= kMax ? 1 : 0;
        usize p = 1;
        while (p < n) {
            p <<= 1;
        }
        return p;
    }

    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept {
        constexpr usize kMax = max_size();
        if (min_cap > kMax) return 0;
        constexpr usize kInit = sizeof(T) <= 8 ? 8 : 4;
        usize new_cap = cap_ == 0 ? (kInit <= kMax ? kInit : kMax) : cap_;
        while (new_cap < min_cap) {
            new_cap <<= 1;
        }
        return new_cap;
    }

    static void copy_construct_range(T *dst, const T *src, usize n) {
        if constexpr (is_trivially_copy_constructible_v<T>) {
            loia::mem_copy(dst, src, n * sizeof(T));
        } else if constexpr (is_nothrow_copy_constructible_v<T>) {
            for (usize i = 0; i < n; ++i) {
                loia::construct_at(dst + i, src[i]);
            }
        } else {
            usize i = 0;
            auto guard = loia::make_defer([dst, &i]() noexcept { loia::destroy_n(dst, i); });
            for (; i < n; ++i) {
                loia::construct_at(dst + i, src[i]);
            }
            guard.dismiss();
        }
    }

    static void copy_from_ring(const Ring &other, T *dst) {
        const usize n = other.size_;
        if (n == 0) return;
        const usize first_len = (other.head_ + n <= other.cap_) ? n : (other.cap_ - other.head_);
        copy_construct_range(dst, other.data_ + other.head_, first_len);
        if (first_len < n) {
            usize copied = first_len;
            auto guard = loia::make_defer([dst, &copied]() noexcept { loia::destroy_n(dst, copied); });
            copy_construct_range(dst + first_len, other.data_, n - first_len);
            copied = n;
            guard.dismiss();
        }
    }

    T *data_ = nullptr;
    usize head_ = 0;
    usize size_ = 0;
    usize cap_ = 0;
};

template <class T>
inline void swap(Ring<T> &lhs, Ring<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T>
struct IsTriviallyRelocatable<Ring<T>> : true_type {};

} // namespace loia
