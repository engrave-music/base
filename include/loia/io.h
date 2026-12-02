#pragma once

#include "loia/fmt.h"
#include "loia/io_error.h"
#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/types.h"

namespace loia {
namespace io {

IoResult<void> write_stdout(Span<const u8> bytes);

inline IoResult<void> write_stdout(StrView text) { return write_stdout(text.as_bytes()); }

IoResult<void> write_stderr(Span<const u8> bytes);

inline IoResult<void> write_stderr(StrView text) { return write_stderr(text.as_bytes()); }

IoResult<void> flush_stdout();
IoResult<void> flush_stderr();
IoResult<void> set_stdout_binary();
IoResult<void> set_stdin_binary();

template <class... Args>
inline IoResult<void> print(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8);
    loia::format_to(buf, fmt, args...);
    return write_stdout(buf.view());
}

template <class... Args>
inline IoResult<void> println(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8 + 1);
    loia::format_to(buf, fmt, args...);
    buf.push_back('\n');
    return write_stdout(buf.view());
}

inline IoResult<void> println() { return write_stdout(StrView("\n", 1)); }

template <class... Args>
inline IoResult<void> eprint(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8);
    loia::format_to(buf, fmt, args...);
    return write_stderr(buf.view());
}

template <class... Args>
inline IoResult<void> eprintln(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8 + 1);
    loia::format_to(buf, fmt, args...);
    buf.push_back('\n');
    return write_stderr(buf.view());
}

inline IoResult<void> eprintln() { return write_stderr(StrView("\n", 1)); }

} // namespace io

using io::eprint;
using io::eprintln;
using io::print;
using io::println;

} // namespace loia
