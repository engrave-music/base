# base

Zero-std, macro-free, module-ready C++23 foundational vocabulary library for `engrave-music`.

## Design Principles

- **Zero standard library includes**: None of the headers under `include/base/` include any C or C++ standard library header (not `<utility>`, `<type_traits>`, `<optional>`, `<expected>`, `<functional>`, `<algorithm>`, `<new>`, `<cstddef>`, or `<cstdint>`). Primitive types and type traits use Clang compiler builtins directly, and in-place construction uses a tagged placement `operator new` that never displaces global `::operator new(size_t, void*)`.
- **Zero public macros**: Headers define no preprocessor macros, enabling clean wrapping inside C++20/23 module units (`.cppm`).
- **Exception-free (`-fno-exceptions`-safe)**: All components compile cleanly with or without C++ exceptions enabled.
- **Zero-header stdlib interop**: `base::StrView`, `base::Span`, and `base::FnRef` interoperate seamlessly with `std::string`, `std::string_view`, `std::vector`, `std::array`, and `std::reference_wrapper` via structural concepts without pulling in standard headers.
- **Triviality preservation**: `base::Optional<T>`, `base::Expected<T, E>`, `base::Pair<A, B>`, `base::Array<T, N>`, `base::Span<T>`, `base::StrView`, and `base::FnRef<Sig>` preserve trivial copy/move/destruction via C++20 constrained special members.

## Headers

| Header | Contents |
| --- | --- |
| `base/traits.h` | Fixed-width, pointer-width & size aliases (`u8`..`u64`, `i8`..`i64`, `uptr`, `iptr`, `usize`, `isize`), core type traits (`is_scalar_v`, `is_signed_v`, `is_unsigned_v`, ...), `INVOKE` traits (`invoke_result_t`, `is_invocable_r_v`), and core concepts (`SameAs`, `DerivedFrom`, `ConvertibleTo`, `Integral`, `FloatingPoint`, `Enum`, `Invocable`). |
| `base/utility.h` | `addressof`, `move`, `forward`, `exchange`, `swap`, `declval`, `in_place`, `ignore`, `construct_at`, `destroy_at`, `Pair<A, B>`, `to_underlying`, `Defer` (RAII scope exit), `invoke`. |
| `base/str_view.h` | `constexpr` `StrView` (`substr`, `find`, `rfind`, `find_first_of`, `find_last_of`, `starts_with`, `ends_with`, `contains`, `remove_prefix`, `remove_suffix`, `compare`, `fnv1a_64`, zero-header string interop). |
| `base/span.h` | `Span<T, Extent>` (dynamic and fixed extent, `Span<T>` to `Span<const T>` qualification conversion, `first`, `last`, `subspan`, `as_bytes`, `as_writable_bytes`, contiguous container interop). |
| `base/array.h` | Aggregate `Array<T, N>` (including `N == 0` specialization), comparisons, CTAD. |
| `base/optional.h` | `Optional<T>`, `NullOptT` / `nullopt`, monadic `and_then` / `transform` / `or_else`. |
| `base/expected.h` | `Expected<T, E>`, `Expected<void, E>`, `Unexpected<E>`, `unexpect`, monadic `and_then` / `transform` / `or_else` / `transform_error`. |
| `base/fn.h` | 16-byte trivially copyable `FnRef<R(Args...)>` (`const`/`noexcept` qualifiers, `nontype<V>` unbound/bound targets & member pointers, `.get()` reference-wrapper unwrapping). |
| `base/algo.h` | `Less` (strict total order on pointers), `min`, `max`, `clamp`, `find`, `find_if`, `any_of`, `all_of`, `none_of`, `count_if`, `lower_bound`, `upper_bound`, `equal`, `copy`, `fill`, `reverse`, `lexicographical_compare`, `insertion_sort`, `sort` (introsort), `stable_sort` (in-place and scratch-buffer). |
| `base/base.h` | Umbrella header including all Tier 1 headers. |

## Building and Testing (Bazel)

Requires Bazel 9 (`9.3.2`) and C++23 (`xclang` 23.1.5.2 on `x86_64-pc-windows-msvc` and `x86_64-unknown-linux-gnu`):

```sh
bazel test --config=release //...
bazel test --config=asan //...
```

## License

[MIT](LICENSE)
