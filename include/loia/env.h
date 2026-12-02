#pragma once

#include "loia/io_error.h"
#include "loia/optional.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/types.h"

namespace loia::env {

[[nodiscard]] Optional<String> get(StrView name);
[[nodiscard]] bool has(StrView name) noexcept;
IoResult<void> set(StrView name, StrView value);
IoResult<void> unset(StrView name);

[[nodiscard]] IoResult<String> exe_path();
[[nodiscard]] u64 current_pid() noexcept;

} // namespace loia::env
