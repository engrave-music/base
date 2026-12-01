# base

Zero-std, macro-free, module-ready C++23 foundational vocabulary library for `engrave-music`.

## Design Principles

- **Zero standard library includes**: None of the headers under `include/base/` include any C or C++ standard library header (not `<utility>`, `<type_traits>`, `<optional>`, `<expected>`, `<functional>`, `<algorithm>`, `<new>`, `<cstddef>`, or `<cstdint>`). Primitive types and type traits use Clang compiler builtins directly, and in-place construction uses a tagged placement `operator new` that never displaces global `::operator new(size_t, void*)`.
- **Zero public macros**: Headers define no preprocessor macros, enabling clean wrapping inside C++20/23 module units (`.cppm`).
- **Exception-free (`-fno-exceptions`-safe)**: All components compile cleanly with or without C++ exceptions enabled.
- **Zero-header stdlib interop**: `base::StrView`, `base::Span`, and `base::FnRef` interoperate seamlessly with `std::string`, `std::string_view`, `std::vector`, `std::array`, and `std::reference_wrapper` via structural concepts without pulling in standard headers.
- **Triviality preservation**: `base::Optional<T>`, `base::Expected<T, E>`, `base::Pair<A, B>`, `base::Array<T, N>`, `base::Span<T>`, `base::StrView`, and `base::FnRef<Sig>` preserve trivial copy/move/destruction via C++20 constrained special members.

- **Centralized swappable allocator**: All owning types route heap allocations through `<base/alloc.h>` (`alloc_bytes`/`realloc_bytes`/`free_bytes` with `(size, align)`), backed by a Bazel `label_flag` (`//:allocator`, defaulting to `//:system_alloc`) so switching to `mimalloc` or a custom allocator requires a single flag. Infallible operations abort on OOM; fallible `try_*` APIs return `bool`/`nullptr`/empty without throwing.
- **Trivial relocatability**: `base::TriviallyRelocatable<T>` / `base::is_trivially_relocatable_v<T>` combines explicit trait specialization, inheritance-safe intrusive opt-in (`using trivially_relocatable_self = MyType;`), trivially copyable detection, container propagation, and zero-bloat Clang structured-binding-pack inspection for plain aggregates — enabling `realloc`/`memmove` fast paths in `Vec` and `SmallVec`.

## Headers

| Header | Contents |
| --- | --- |
| `base/traits.h` | Fixed-width, pointer-width & size aliases (`u8`..`u64`, `i8`..`i64`, `f32`, `f64`, `uptr`, `iptr`, `usize`, `isize`), core type traits, `INVOKE` traits, core concepts (`SameAs`, `Movable`, `NothrowMovable`, `Copyable`, `Relocatable`, `TriviallyRelocatable`), and `IsTriviallyRelocatable<T>`. |
| `base/utility.h` | `addressof`, `move`, `forward`, `[[nodiscard]] exchange`, `bit_cast`, `swap`, `declval`, `in_place`, `ignore`, `unreachable`, `IntegerSeq`/`IndexSeq`/`MakeIndexSeq`, `construct_at`, `destroy_at`, `destroy_n`, `mem_copy`/`mem_move`/`mem_set`, `relocate_at`/`relocate_n`/`relocate_backward_n`, `Pair<A, B>`, `to_underlying`, `Defer`, `invoke`. |
| `base/alloc.h` | Centralized sized+aligned allocator seam (`default_align`, `alloc_bytes`, `realloc_bytes`, `free_bytes`, `oom_abort`, overflow-checked `alloc_array`/`realloc_array`/`free_array`). |
| `base/arena.h` | Chained-block monotonic bump allocator `Arena` (geometric 2× block growth, `free_blocks_` reuse across `rewind`/`reset`, dedicated oversized blocks, LIFO non-trivial destructor tracking, ASan manual poisoning, `Mark`, `ArenaScope`, `TriviallyRelocatable`). |
| `base/offset_allocator.h` | O(1) two-level segregated float-bin suballocator `OffsetAllocator` (32×8 bins, `k_max_size = 0xf0000000`, bidirectional neighbor coalescing, `OffsetAlloc`, `OffsetAllocReport`, `OffsetAllocFullReport`, `TriviallyRelocatable`). |
| `base/str_view.h` | `constexpr` `StrView` (`substr`, `strip_prefix`, `strip_suffix`, `trim`/`trim_start`/`trim_end`, `split_once`/`rsplit_once`, `get`, `as_bytes`, `find`, `rfind`, `find_first_of`, `find_last_of`, `starts_with`, `ends_with`, `contains`, `remove_prefix`, `remove_suffix`, `compare`, `fnv1a_64`, zero-header string interop). |
| `base/span.h` | `Span<T, Extent>` (dynamic and fixed extent, qualification conversion, `first`, `last`, `subspan`, `as_bytes`, `as_writable_bytes`, `swap`, contiguous container interop). |
| `base/array.h` | Aggregate `Array<T, N>` (including `N == 0` specialization), `as_span`, `get`, comparisons, CTAD, `IsTriviallyRelocatable` propagation. |
| `base/optional.h` | `Optional<T>`, `NullOptT` / `nullopt`, `take`, `value_or_else`, monadic `and_then` / `transform` / `or_else`, `constexpr` empty default ctor/dtor, `IsTriviallyRelocatable` propagation. |
| `base/expected.h` | `[[nodiscard]] Expected<T, E>`, `Expected<void, E>`, `Unexpected<E>`, `unexpect`, `ok`, `err`, `value_or_else`, `swap`, strong-guarantee `emplace` for nothrow-movable types, monadic `and_then` / `transform` / `or_else` / `transform_error`, `IsTriviallyRelocatable` propagation. |
| `base/fn.h` | 16-byte trivially copyable `FnRef<R(Args...)>` (`const`/`noexcept` qualifiers, `nontype<V>` targets & member pointers, `.get()` reference-wrapper unwrapping, `swap`). |
| `base/unique_fn.h` | 32-byte move-only owning `UniqueFn<R(Args...)>` (`const`/`noexcept` qualifiers, 24-byte SBO for any small nothrow-movable target including move-only captures like `Box`/`String`/`Vec` with typed inline relocation/destruction, allocator-backed heap fallback, `swap`). |
| `base/algo.h` | `Less` (strict total order on pointers), `min`, `max`, `clamp`, `gcd`, `lcm`, `find`, `find_if`, `contains`, `any_of`, `all_of`, `none_of`, `count_if`, `lower_bound`, `upper_bound`, `equal`, `copy`, `fill`, `reverse`, `unique`, `lexicographical_compare`, `insertion_sort`, `sort` (introsort), `stable_sort` (with `Span` overloads). |
| `base/box.h` | 8-byte single-owner `Box<T>` (`make_box`, `try_make_box`, `Box::from_raw`, unconditionally `TriviallyRelocatable`). |
| `base/vec.h` | 24-byte `Vec<T>` (`constexpr` empty default ctor/dtor, 1.5× geometric growth, `realloc`/`memmove` fast paths, `explicit` `(count, val)` ctor, 0-arg `of()`, copy when `is_copy_constructible_v<T>`, move-only support, `try_*` OOM API, aliasing-safe operations, unconditionally `TriviallyRelocatable`). |
| `base/small_vec.h` | Non-self-referential `SmallVec<T, N>` (`constexpr` empty default ctor/dtor, `TriviallyRelocatable` whenever `T` is, `explicit` `(count, val)` ctor, 0-arg `of()`, 1.5× heap growth, inline shrink). |
| `base/string.h` | 24-byte little-endian 23-byte non-self-referential SSO `String` (`constexpr` empty & short-literal ctors/dtor, always NUL-terminated, 1.5× heap growth, unconditionally `TriviallyRelocatable`). |
| `base/fmt.h` | `StrBuf`, `FormatSpec`, C++23 `consteval`-validated `FormatString<Args...>`, type-erased `format` / `format_to` / `vformat_to`, `Formatter<T>` customization point. |
| `base/json.h` | Strict RFC 8259 streaming `JsonReader` pull parser, `JsonWriter` serializer (compact & pretty, default-on UTF-8 repair, optional slash/DEL escaping and `sort_keys`), 32-byte `TriviallyRelocatable` `Json` DOM (`constexpr` empty default ctors/dtors, total `JsonRef` chaining, strict `try_int<T>`, `try_*`/`*_or`, `elements`/`members`, `visit`, `JsonArray`, `JsonObject` insertion-ordered & sorted modes), `JsonDecodeError`, `json_equal`, `parse_json`, `dump_json`, `format_json_error`, and RFC 3629 `is_valid_utf8` / `repair_utf8`. |
| `base/reflect.h` | Zero-macro compile-time aggregate reflection (`FixedStr`, `ReflectableAggregate`, `field_count`, `field_type_t`, `field_name`, `field_names`, `get_field`, `visit_fields`, `for_each_field`, `field_index_of`). |
| `base/json_reflect.h` | Declarative table-driven JSON reflection codec (`from_json`, `from_json_dom`, `to_json`, `to_json_dom`, `JsonMeta<T>`, `JsonEnum<E>`, `JsonCodec<T>`, `JsonNullable<T>`, `JsonRaw`, `JsonKvMap<V>`, `JsonCase`, field modifiers & constraints, zero-header `std::` container/variant interop). |
| `base/time.h` | `Duration` (`as_s`, `as_ms_f64`, `as_us_f64`, `abs`), `TimePoint` (`elapsed`), `SteadyClock` (QPC / `CLOCK_MONOTONIC`), `SystemClock` (`GetSystemTimePreciseAsFileTime` / `CLOCK_REALTIME`). |
| `base/sync.h` | Opaque-storage `Mutex` (8-byte Windows `SRWLOCK` / 64-byte POSIX `pthread_mutex_t`), `[[nodiscard]] LockGuard`, `[[nodiscard]] UniqueLock`, `CondVar` (8-byte Windows `CONDITION_VARIABLE` / 64-byte monotonic `pthread_cond_t`), `OnceFlag` / `call_once`. |
| `base/thread.h` | `ThreadId`, `StopToken` (`TriviallyRelocatable`), single auto-joining `Thread` (`TriviallyRelocatable`, jthread semantics with `StopToken`-first overload priority, lazy `StopState` allocation, `try_spawn`, `native_handle`), `this_thread::{id, sleep_for, yield}`. |
| `base/base.h` | Umbrella header including all Tier 1 & Tier 2 headers. |

## v0.5.0 Breaking Changes

- `base::exchange` is now `[[nodiscard]]`.
- `Vec(usize count, const T &val)` and `SmallVec(usize count, const T &val)` are now `explicit` to prevent `{count, val}` brace-init confusion; use `Vec::filled(count, val)` or explicit construction.
- Removed release-UB `Json::as_*()` accessors and mutating `Json::operator[](StrView)` / `set()` / `push_back()` shorthands in favor of total `Json`/`JsonRef` navigation (`operator[] -> JsonRef`, `try_*`, `*_or`, `try_int<T>`, `visit`, and explicit `JsonObject`/`JsonArray` mutation).
- `StopToken(detail::StopState *)` is now private (`friend struct Thread`), and 0-arg `Thread` callables skip `StopState` allocation (`stop_possible() == false`).

## Building and Testing (Bazel)

Requires Bazel 9 (`9.3.2`) and C++23 (`xclang` 23.1.6.1 on `x86_64-pc-windows-msvc` and `x86_64-unknown-linux-gnu`):

```sh
bazel test --config=release //...
bazel test --config=asan //...
bazel test --config=tsan //...
```

## License

[MIT](LICENSE)
