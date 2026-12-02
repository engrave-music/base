# base

Zero-std, macro-free, module-ready C++23 foundational vocabulary library for `engrave-music`.

## Design Principles

- **Zero C++ standard library includes**: None of the headers under `include/loia/` **or** implementation files under `src/` include any C++ standard library header (no `<utility>`, `<type_traits>`, `<optional>`, `<expected>`, `<functional>`, `<algorithm>`, `<new>`, `<charconv>`, `<cmath>`, `<system_error>`, `<atomic>`, `<cstddef>`, or `<cstdint>`). Primitive types and type traits use Clang compiler builtins directly, in-place construction uses a tagged placement `operator new` that never displaces global `::operator new(size_t, void*)`, and `src/` includes only minimal platform C/OS/SIMD headers (`<windows.h>`, `<pthread.h>`, `<time.h>`, `<immintrin.h>`, etc.).
- **Zero public macros**: Headers define no preprocessor macros, enabling clean wrapping inside C++20/23 module units (`.cppm`).
- **Exception-free (`-fno-exceptions`-safe)**: All components compile cleanly with or without C++ exceptions enabled.
- **Zero-header stdlib interop**: `loia::StrView`, `loia::Span`, `loia::FnRef`, and `loia::json_reflect` interoperate seamlessly with `std::string`, `std::string_view`, `std::vector`, `std::array`, `std::optional`, `std::variant`, and `std::reference_wrapper` via structural concepts without pulling in standard headers.
- **Triviality & niche optimization**: `loia::Optional<T>`, `loia::Optional<T &>`, `loia::Expected<T, E>`, `loia::Expected<T &, E>`, `loia::Pair<A, B>`, `loia::Array<T, N>`, `loia::Span<T>`, `loia::StrView`, and `loia::FnRef<Sig>` preserve trivial copy/move/destruction via C++20 constrained special members, while `Optional<Box<T>>` (8 B), `Optional<FnRef<Sig>>` (16 B), `Optional<T &>` (8 B), and `Optional<OffsetAlloc>` (8 B) use zero-overhead empty niches.
- **Centralized swappable allocator**: All owning types route heap allocations through `<loia/alloc.h>` (`alloc_bytes`/`realloc_bytes`/`free_bytes` with `(size, align)`), backed by a Bazel `label_flag` (`//:allocator`, defaulting to `//:system_alloc`) so switching to `mimalloc` or a custom allocator requires a single flag. Infallible operations abort on OOM; fallible `try_*` APIs return `bool`/`nullptr`/`Optional` without throwing.
- **Trivial relocatability**: `loia::TriviallyRelocatable<T>` / `loia::is_trivially_relocatable_v<T>` combines explicit trait specialization, inheritance-safe intrusive opt-in (`using trivially_relocatable_self = MyType;`), trivially copyable detection, container propagation, and zero-bloat Clang structured-binding-pack inspection for plain aggregates — enabling `realloc`/`memmove` fast paths in `Vec` and `SmallVec`.

## Headers

| Header | Contents |
| --- | --- |
| `base/types.h` | Builtin fixed-width, pointer-width & size aliases in `loia::types` (`i8`..`i64`, `u8`..`u64`, `f32`, `f64`, `iptr`, `uptr`, `isize`, `usize`), re-exported into `loia::` along with `size_t`, `ptrdiff_t`, and `nullptr_t`. |
| `base/traits.h` | Includes `base/types.h`, core type traits, `INVOKE` traits, core concepts (`SameAs`, `Movable`, `NothrowMovable`, `Copyable`, `Relocatable`, `TriviallyRelocatable`), and `IsTriviallyRelocatable<T>`. |
| `base/utility.h` | `addressof`, `move`, `forward`, `[[nodiscard]] exchange`, `bit_cast`, `swap`, `declval`, `in_place`, `ignore`, `unreachable`, `IntegerSeq`/`IndexSeq`/`MakeIndexSeq`, `construct_at`, `destroy_at`, `destroy_n`, `mem_copy`/`mem_move`/`mem_set`, `relocate_at`/`relocate_n`/`relocate_backward_n`, `Pair<A, B>`, `to_underlying`, `Defer`, `invoke`. |
| `base/alloc.h` | Centralized sized+aligned allocator seam (`default_align`, `alloc_bytes`, `realloc_bytes`, `free_bytes`, `oom_abort`, overflow-checked `alloc_array`/`realloc_array`/`free_array`). |
| `base/arena.h` | Chained-block monotonic bump allocator `Arena` (geometric 2× block growth, `free_blocks_` reuse across `rewind`/`reset`, dedicated oversized blocks, O(1) single-node array destruction for `alloc_array`/`copy_slice` with reentrant LIFO unwind, ASan manual poisoning, generation-checked opaque `Mark`, `ArenaScope`, `[[clang::lifetimebound]]`, `TriviallyRelocatable`). |
| `base/offset_allocator.h` | O(1) two-level segregated float-bin suballocator `OffsetAllocator` (32×8 bins, `k_max_size = 0xf0000000`, bidirectional neighbor coalescing, opaque `OffsetAlloc`, niche-optimized 8-byte `Optional<OffsetAlloc>` returned from `allocate()`, `OffsetAllocReport`, `OffsetAllocFullReport`, `TriviallyRelocatable`). |
| `base/str_view.h` | `npos`-free `constexpr` `StrView` (`find`/`rfind`/`find_first_*`/`find_last_*` returning `Optional<usize>`, `slice(begin, end)`, 1-arg/2-arg `substr`, `strip_prefix`, `strip_suffix`, `trim`/`trim_start`/`trim_end`, `split_once`/`rsplit_once`, `get`, `as_bytes`, `starts_with`, `ends_with`, `contains`, `remove_prefix`, `remove_suffix`, `compare`, `fnv1a_64`, zero-header string interop with `[[clang::lifetimebound]]` on owning strings). |
| `base/span.h` | Unified `Span<T, Extent>` (dynamic and fixed extent, qualification conversion, `first`, `last`, `subspan(offset[, count])`, `get() -> Optional<T &>`, `as_bytes`, `as_writable_bytes`, `swap`, contiguous container interop with `[[clang::lifetimebound]]` on owning containers and unbound non-owning views like `StrView`). |
| `base/array.h` | Aggregate `Array<T, N>` (including `N == 0` specialization), `span` / `as_span`, `get() -> Optional<T &>`, `[[clang::lifetimebound]]`, comparisons, CTAD, `IsTriviallyRelocatable` propagation. |
| `base/optional.h` | `Optional<T>` and 8-byte `Optional<T &>` (C++26 reference optional forbidding temporaries), `NullOptT` / `nullopt`, `operator bool()` constrained away from `Optional<bool>`, `take`, `value_or_else`, monadic `and_then` / `transform` / `or_else`, `constexpr` empty default ctor/dtor, `IsTriviallyRelocatable` propagation. |
| `base/expected.h` | `[[nodiscard]] Expected<T, E>`, `Expected<T &, E>`, `Expected<void, E>`, `Unexpected<E>`, `Ok<T>`, `unexpect`, `loia::ok()`, `loia::err()`, `is_ok()`/`is_err()`, `operator bool()` constrained away from `Expected<bool, E>`, `value_or_else`, `swap`, exception-safe `emplace`/assignment, monadic `and_then` / `transform` / `or_else` / `transform_error`, `IsTriviallyRelocatable` propagation. |
| `base/fn.h` | 16-byte non-null trivially copyable `FnRef<R(Args...)>` (`const`/`noexcept` qualifiers, `nontype<V>` targets & member pointers, `.get()` reference-wrapper unwrapping, `[[clang::lifetimebound]]`, `swap`) plus niche-optimized 16-byte `Optional<FnRef<Sig>>`. |
| `base/unique_fn.h` | 32-byte move-only owning `UniqueFn<R(Args...)>` (`const`/`noexcept` qualifiers, 24-byte SBO for any small nothrow-movable target including move-only captures like `Box`/`String`/`Vec` with typed inline relocation/destruction, allocator-backed heap fallback, `swap`). |
| `base/algo.h` | `Less` (strict total order on pointers), `[[clang::lifetimebound]]` `min`/`max`/`clamp`, `gcd`, `lcm`, `find`, `find_if`, `find_index`/`find_index_if -> Optional<usize>`, `contains`, `any_of`, `all_of`, `none_of`, `count_if`, `lower_bound`, `upper_bound`, 4-iterator & `Span` `equal`, `copy`, `fill`, `reverse`, `unique`, `lexicographical_compare`, `insertion_sort`, `sort` (introsort), `stable_sort` (with `Span` overloads). |
| `base/box.h` | 8-byte non-null deep-`const` single-owner `Box<T>` (`make_box`, `Box::from_raw`, rvalue `into_raw() &&`, `Box<const T>`, value equality `==`/`!=`, unconditionally `TriviallyRelocatable`) plus niche-optimized 8-byte incomplete-type-safe `Optional<Box<T>>` (`try_make_box -> Optional<Box<T>>`). |
| `base/vec.h` | 24-byte `Vec<T>` (`constexpr` empty default ctor/dtor, 1.5× geometric growth, `realloc`/`memmove` fast paths, `Vec::filled(count, val)`, 0-arg `of()`, `retain`, `erase_if`, `get() -> Optional<T &>`, `span()`, `[[clang::lifetimebound]]`, move-only support, `try_*` OOM API, aliasing-safe operations, unconditionally `TriviallyRelocatable`). |
| `base/small_vec.h` | Non-self-referential `SmallVec<T, N>` (`constexpr` empty default ctor/dtor, `TriviallyRelocatable` whenever `T` is, `SmallVec::filled(count, val)`, 0-arg `of()`, `retain`, `erase_if`, `get() -> Optional<T &>`, `span()`, `[[clang::lifetimebound]]`, 1.5× heap growth, inline shrink). |
| `base/string.h` | 24-byte little-endian 23-byte non-self-referential SSO `String` (`constexpr` empty & short-literal ctors/dtor, always NUL-terminated, `npos`-free `find*`/`rfind* -> Optional<usize>`, `String::repeated(ch, count)`, `append_repeated`/`assign_repeated`, `get() -> Optional<char>`, `span()`, `[[clang::lifetimebound]]`, 1.5× heap growth, unconditionally `TriviallyRelocatable`). |
| `base/charconv.h` | Zero-STL numeric parsing & formatting (`from_chars`, `from_chars_prefix` with Eisel-Lemire + exact decimal fallback; shortest round-trip `to_chars` / `append_chars` via Zmij; exact IEEE-754 round-half-to-even `FloatFormat::{General, Fixed, Scientific}` formatted floats). |
| `base/fmt.h` | `StrBuf`, `FormatSpec`, C++23 `consteval` spec-vs-type validated `FormatString<Args...>`, `format`, `format_to(StrBuf &)`, bounded zero-alloc `format_to(Span<char>) -> Optional<StrView>`, Zmij `f32`/`f64` shortest formatting, `Formatter<T>` customization point. |
| `base/json.h` | Strict RFC 8259 streaming `JsonReader` pull parser (including zero-copy `read_string_view`, `next_object_key_view`, `next_object_key_view_with_offset`), `JsonWriter` serializer (compact & pretty, default-on UTF-8 repair, optional slash/DEL escaping and `sort_keys`), 32-byte `TriviallyRelocatable` `Json` DOM (`constexpr` empty default ctors/dtors, total `JsonRef` chaining, strict `try_int<T>`, `try_*`/`*_or`, `elements`/`members`, `visit`, `JsonArray`, `JsonObject` insertion-ordered & sorted modes), `JsonDecodeError`, `json_equal`, `parse_json`, `dump_json`, `format_json_error`, and RFC 3629 `is_valid_utf8` / `repair_utf8`. |
| `base/reflect.h` | Zero-macro compile-time aggregate reflection (`FixedStr`, `ReflectableAggregate`, `field_count`, `field_type_t`, `field_name`, `field_names`, `get_field`, `visit_fields`, `for_each_field`, `field_index_of`). |
| `base/json_reflect.h` | Declarative table-driven JSON reflection codec (`from_json`, `from_json_dom`, `to_json`, `to_json_dom`, `JsonMeta<T>`, `JsonEnum<E>`, `JsonCodec<T>`, `JsonNullable<T>`, `JsonRaw`, `JsonKvMap<V>`, `JsonCase`, `JsonNullPolicy::{AsEmpty, Reject}`, `json_reject_null`, field modifiers & constraints, zero-header `std::` container/variant interop). |
| `base/time.h` | `Duration` (private `nanos_`, `as_s`, `as_ms_f64`, `as_us_f64`, `abs`), monotonic `TimePoint` (private `nanos_`, `elapsed`), distinct wall-clock `SystemTime` (`from_unix_epoch`, `since_unix_epoch`), `SteadyClock` (QPC / `CLOCK_MONOTONIC`), `SystemClock::now() -> SystemTime` (`GetSystemTimePreciseAsFileTime` / `CLOCK_REALTIME`). |
| `base/sync.h` | Data-owning `Mutex<T>` / `Mutex<void>` with movable deep-`const` `[[nodiscard]] MutexGuard<T>`, `StopSource` (`try_create`, `none`) / `StopToken`, predicate-required `CondVar::{wait, wait_for, wait_until}` with lock-order-safe zero-alloc stoppable overloads, `OnceFlag` / `call_once`. |
| `base/thread.h` | Opaque `ThreadId`, single auto-joining `Thread` (`TriviallyRelocatable`, jthread semantics with `StopToken`-first overload priority, lazy `StopSource` allocation, `try_spawn`, explicit `spawn_detached` factory, `native_handle`), `this_thread::{id, sleep_for, yield}`. |
| `base/base.h` | Umbrella header including all Tier 1 & Tier 2 headers. |

## v0.7.1

- Rebranded module, include directory (<loia/...>), umbrella header (<loia/loia.h>), and namespace (loia:: / loia::types) from ase to loia.

## v0.7.0 Breaking Changes

- **Zero C++ STL in `src/` as well as `include/`**: `src/fmt.cpp` no longer includes `<charconv>`, `<cmath>`, or `<system_error>`; all formatted floats route through `base/charconv.h`.
- **`Optional<bool>` / `Expected<bool, E>` truthiness blocked**: `operator bool()` is constrained with `!SameAs<remove_cv_t<T>, bool>`; use `.has_value()` or `.is_ok()` / `.is_err()`. Non-`void` `Expected<T, E>` no longer has a default constructor.
- **Non-null `Box<T>` and `FnRef<Sig>`**: Removed default/`nullptr` constructors, `operator bool()`, `reset()`, and `release()` (use `into_raw() &&` for FFI ownership handoff). Use niche-optimized `Optional<Box<T>>` (8 B) and `Optional<FnRef<Sig>>` (16 B) for nullable slots; `Box<T>` is now deep-`const` and compares by value (`*a == *b`).
- **`npos`-free strings and unambiguous repeat factories**: Removed `StrView::npos` and `String::npos`; all `find*`/`rfind*` return `Optional<usize>`. Removed `String(usize, char)`, `String::append(usize, char)`, `String::assign(usize, char)`, `Vec(usize, val)`, and `SmallVec(usize, val)` in favor of `String::repeated(ch, count)`, `append_repeated(ch, count)`, `assign_repeated(ch, count)`, `Vec::filled(count, val)`, and `SmallVec::filled(count, val)`.
- **Safe indexing & algorithms**: `Array::get`, `Span::get`, `Vec::get`, and `SmallVec::get` return `Optional<T &>` / `Optional<const T &>`; removed unsafe 3-iterator `loia::equal`.
- **Opaque `OffsetAlloc` & `Arena::Mark`**: `OffsetAllocator::allocate()` returns niche-optimized `Optional<OffsetAlloc>` (8 B); `OffsetAlloc::k_no_space` / `valid()` removed; `Arena::Mark` fields are private with reset-generation checks.
- **Data-owning `Mutex<T>`, predicate-required `CondVar`, `SystemTime`, no `Thread::detach()`**: Replaced raw `Mutex`/`LockGuard`/`UniqueLock` and bare `CondVar::wait(lock)` with `Mutex<T>`/`Mutex<void>`, `MutexGuard<T>`, `StopSource`, and predicate-required/stoppable `CondVar` waits; replaced `SystemClock::now_unix_ns()` with `SystemClock::now() -> SystemTime`; removed `Thread::detach()` in favor of `Thread::spawn_detached(...)`.
- **`fmt.h` compile-time spec-vs-type checking**: `FormatString<Args...>` rejects mismatched format specifiers at `consteval`; `vformat_to` moved to `loia::detail`.
- **Strict JSON optional null policy**: Opt-in `JsonMeta<T>::null_policy = JsonNullPolicy::Reject` and per-field `json_reject_null` reject explicit JSON `null` on `Optional<U>` fields (including `Optional<Json>`) while keeping absent keys empty and `JsonNullable<U>` 3-state.

## Building and Testing (Bazel)

Requires Bazel 9 (`9.3.2`) and C++23 (`xclang` 23.1.6.1 on `x86_64-pc-windows-msvc` and `x86_64-unknown-linux-gnu`):

```sh
bazel test --config=release //...
bazel test --config=asan //...
bazel test --config=tsan //...
```

## License

[MIT](LICENSE)
