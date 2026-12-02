#pragma once

#include "loia/io_error.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/types.h"

namespace loia::detail {

Unexpected<IoError> make_io_error(IoErrorCode code, StrView message, i32 os_error = 0);

#if defined(_WIN32)
IoErrorCode map_win32_error(u32 err) noexcept;
String format_win32_message(u32 err);
Unexpected<IoError> make_win32_error(u32 err, StrView context = {});
#else
IoErrorCode map_errno(int err) noexcept;
String format_errno_message(int err);
Unexpected<IoError> make_errno_error(int err, StrView context = {});
#endif

} // namespace loia::detail
