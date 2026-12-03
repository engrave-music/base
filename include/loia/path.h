#pragma once

#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/types.h"

namespace loia::path {

[[nodiscard]] bool is_valid_utf8(StrView text) noexcept;

// Pure lexical UTF-8 path operations (outputs use '/' generic separators).
[[nodiscard]] String to_generic(StrView path) noexcept;
[[nodiscard]] bool is_absolute(StrView path) noexcept;
[[nodiscard]] bool has_root_name(StrView path) noexcept;
[[nodiscard]] bool has_root_directory(StrView path) noexcept;

[[nodiscard]] String join(StrView base, StrView child) noexcept;
[[nodiscard]] String join(StrView a, StrView b, StrView c) noexcept;
[[nodiscard]] String join(Span<const StrView> parts) noexcept;

// Zero-allocation lexical slices (root fixpoint on parent; empty filename on trailing separator).
[[nodiscard]] StrView parent(StrView path) noexcept;
[[nodiscard]] StrView filename(StrView path) noexcept;
[[nodiscard]] StrView extension(StrView path) noexcept;
[[nodiscard]] StrView stem(StrView path) noexcept;

// Collapses '.' / '..' / duplicate separators and strips trailing '/' except root.
[[nodiscard]] String lexically_normal(StrView path) noexcept;
[[nodiscard]] String lexically_relative(StrView path, StrView base) noexcept;

// Component-wise lexical comparison (ASCII case-insensitive on Windows, exact on POSIX).
// Does not collapse '.' or '..' components; call lexically_normal first if normalization is desired.
[[nodiscard]] bool equal(StrView lhs, StrView rhs) noexcept;
[[nodiscard]] bool is_prefix(StrView prefix, StrView path) noexcept;

} // namespace loia::path
