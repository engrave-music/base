#include "loia/fs.h"

#include "loia/array.h"
#include "loia/atomic.h"
#include "loia/fmt.h"
#include "loia/limits.h"
#include "loia/rng.h"
#include "loia/utility.h"
#include "os_error_internal.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif
#else
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#endif

namespace loia::fs {
namespace {

constexpr bool is_sep(char c) noexcept {
#if defined(_WIN32)
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

#if defined(_WIN32)
constexpr bool is_ascii_alpha(char c) noexcept { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

constexpr bool is_wide_ascii_alpha(wchar_t c) noexcept { return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z'); }
#endif

bool has_nul(StrView s) noexcept { return s.contains('\0'); }

struct RootSpan {
    usize root_name_end = 0;
    usize root_end = 0;
    bool is_unc = false;
    bool has_unc_share = false;
};

RootSpan parse_root(StrView path) noexcept {
    RootSpan r;
#if defined(_WIN32)
    if (path.size() >= 2 && is_ascii_alpha(path[0]) && path[1] == ':') {
        r.root_name_end = 2;
        r.root_end = 2;
        if (path.size() > 2 && is_sep(path[2])) {
            r.root_end = 3;
            while (r.root_end < path.size() && is_sep(path[r.root_end])) ++r.root_end;
        }
        return r;
    }
    if (path.size() >= 2 && is_sep(path[0]) && is_sep(path[1]) && (path.size() == 2 || !is_sep(path[2]))) {
        usize i = 2;
        while (i < path.size() && !is_sep(path[i])) ++i;
        r.is_unc = true;
        usize after_server_sep = i;
        while (after_server_sep < path.size() && is_sep(path[after_server_sep])) ++after_server_sep;
        if (i > 2 && after_server_sep > i && after_server_sep < path.size()) {
            usize share_end = after_server_sep;
            while (share_end < path.size() && !is_sep(path[share_end])) ++share_end;
            r.root_name_end = share_end;
            r.root_end = share_end;
            r.has_unc_share = true;
            if (share_end < path.size() && is_sep(path[share_end])) {
                r.root_end = share_end + 1;
                while (r.root_end < path.size() && is_sep(path[r.root_end])) ++r.root_end;
            }
        } else {
            r.root_name_end = i;
            r.root_end = after_server_sep;
        }
        return r;
    }
    if (!path.empty() && is_sep(path[0])) {
        r.root_end = 1;
        while (r.root_end < path.size() && is_sep(path[r.root_end])) ++r.root_end;
        return r;
    }
#else
    if (!path.empty() && path[0] == '/') {
        r.root_end = 1;
        while (r.root_end < path.size() && path[r.root_end] == '/') ++r.root_end;
    }
#endif
    return r;
}

// Strips trailing separators from non-root paths so symlink-sensitive APIs
// operate on the link itself rather than following ".../dir_link/" into its target.
StrView strip_non_root_trailing_seps(StrView path) noexcept {
    const RootSpan r = parse_root(path);
    while (path.size() > r.root_end && is_sep(path.back())) {
        path.remove_suffix(1);
    }
    return path;
}

Vec<StrView> split_components(StrView path, RootSpan &root) {
    root = parse_root(path);
    Vec<StrView> parts;
    usize i = root.root_end;
    while (i < path.size()) {
        while (i < path.size() && is_sep(path[i])) ++i;
        if (i >= path.size()) break;
        usize j = i;
        while (j < path.size() && !is_sep(path[j])) ++j;
        parts.push_back(path.substr(i, j - i));
        i = j;
    }
    return parts;
}

Atomic<u64> g_atomic_tmp_counter{0};

#if defined(_WIN32)

HANDLE to_os_handle(uptr raw) noexcept { return reinterpret_cast<HANDLE>(raw); }

uptr from_os_handle(HANDLE h) noexcept { return reinterpret_cast<uptr>(h); }

void close_raw_ignore(uptr raw) noexcept { CloseHandle(to_os_handle(raw)); }

bool is_win32_not_found(DWORD err) noexcept {
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND || err == ERROR_INVALID_DRIVE || err == ERROR_BAD_NETPATH ||
           err == ERROR_BAD_NET_NAME;
}

struct WinHandle {
    HANDLE value = INVALID_HANDLE_VALUE;

    explicit WinHandle(HANDLE h) noexcept : value(h) {}

    ~WinHandle() noexcept {
        if (value != INVALID_HANDLE_VALUE && value != nullptr) CloseHandle(value);
    }

    WinHandle(const WinHandle &) = delete;
    WinHandle &operator=(const WinHandle &) = delete;
};

struct FindHandle {
    HANDLE value = INVALID_HANDLE_VALUE;

    explicit FindHandle(HANDLE h) noexcept : value(h) {}

    ~FindHandle() noexcept {
        if (value != INVALID_HANDLE_VALUE) FindClose(value);
    }

    FindHandle(const FindHandle &) = delete;
    FindHandle &operator=(const FindHandle &) = delete;
};

bool wide_starts_with(Span<const wchar_t> s, const wchar_t *prefix, usize prefix_len) noexcept {
    if (s.size() < prefix_len) return false;
    for (usize i = 0; i < prefix_len; ++i) {
        if (s[i] != prefix[i]) return false;
    }
    return true;
}

usize wide_z_len(const Vec<wchar_t> &wpath_z) noexcept { return wpath_z.empty() ? 0 : (wpath_z.size() - 1); }

Vec<wchar_t> strip_trailing_sep_for_find(const Vec<wchar_t> &wpath_z) {
    usize len = wide_z_len(wpath_z);
    while (len > 1 && wpath_z[len - 1] == L'\\') {
        if (len == 3 && wpath_z[1] == L':') break; // "C:\"
        if (len == 7 && wide_starts_with(Span<const wchar_t>(wpath_z.data(), len), L"\\\\?\\", 4) && wpath_z[5] == L':') {
            break; // "\\?\C:\"
        }
        --len;
    }
    Vec<wchar_t> out;
    out.reserve(len + 1);
    out.append_range(Span<const wchar_t>(wpath_z.data(), len));
    out.push_back(L'\0');
    return out;
}

bool is_reparse_symlink_tag(DWORD tag) noexcept { return tag == IO_REPARSE_TAG_SYMLINK || tag == IO_REPARSE_TAG_MOUNT_POINT; }

bool is_reparse_symlink_path(const Vec<wchar_t> &wpath_z) {
    const Vec<wchar_t> probe = strip_trailing_sep_for_find(wpath_z);
    WIN32_FIND_DATAW fd{};
    const HANDLE h = FindFirstFileExW(probe.data(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return false;
    FindClose(h);
    return (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_tag(fd.dwReserved0);
}

u32 perms_from_win32_attrs(DWORD attrs) noexcept {
    const bool dir = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool ro = (attrs & FILE_ATTRIBUTE_READONLY) != 0;
    if (dir) return ro ? 0555u : 0777u;
    return ro ? 0444u : 0666u;
}

i64 filetime_to_unix_sec(const FILETIME &ft) noexcept {
    ULARGE_INTEGER ui{};
    ui.LowPart = ft.dwLowDateTime;
    ui.HighPart = ft.dwHighDateTime;
    constexpr u64 kEpochDiff = 116444736000000000ULL;
    if (ui.QuadPart >= kEpochDiff) {
        return static_cast<i64>((ui.QuadPart - kEpochDiff) / 10000000ULL);
    }
    return -static_cast<i64>((kEpochDiff - ui.QuadPart + 9999999ULL) / 10000000ULL);
}

Vec<wchar_t> strip_win32_device_prefix(Span<const wchar_t> path) {
    if (wide_starts_with(path, L"\\\\?\\UNC\\", 8) || wide_starts_with(path, L"\\??\\UNC\\", 8)) {
        Vec<wchar_t> result;
        result.reserve(2 + (path.size() - 8));
        result.push_back(L'\\');
        result.push_back(L'\\');
        result.append_range(path.subspan(8));
        return result;
    }
    if (wide_starts_with(path, L"\\\\?\\", 4) || wide_starts_with(path, L"\\??\\", 4)) {
        return Vec<wchar_t>::from_span(path.subspan(4));
    }
    return Vec<wchar_t>::from_span(path);
}

// Mirrors the documented Windows REPARSE_DATA_BUFFER layout without requiring DDK headers.
struct SymlinkReparseData {
    USHORT substitute_name_offset;
    USHORT substitute_name_length;
    USHORT print_name_offset;
    USHORT print_name_length;
    ULONG flags;
    WCHAR path_buffer[1];
};

struct MountPointReparseData {
    USHORT substitute_name_offset;
    USHORT substitute_name_length;
    USHORT print_name_offset;
    USHORT print_name_length;
    WCHAR path_buffer[1];
};

struct ReparseDataBuffer {
    ULONG reparse_tag;
    USHORT reparse_data_length;
    USHORT reserved;

    union {
        SymlinkReparseData symbolic_link_reparse_buffer;
        MountPointReparseData mount_point_reparse_buffer;
    };
};

#else

int to_os_fd(uptr raw) noexcept { return static_cast<int>(static_cast<iptr>(raw)); }

uptr from_os_fd(int fd) noexcept { return static_cast<uptr>(static_cast<iptr>(fd)); }

void close_raw_ignore(uptr raw) noexcept { ::close(to_os_fd(raw)); }

int open_retry_eintr(const char *path, int flags, mode_t mode) noexcept {
    for (;;) {
        const int fd = ::open(path, flags, mode);
        if (fd >= 0 || errno != EINTR) return fd;
    }
}

FileStatus status_from_stat(const struct stat &st) noexcept {
    FileStatus out;
    out.perms = static_cast<u32>(st.st_mode & 0777u);
    if (S_ISREG(st.st_mode)) {
        out.type = FileType::Regular;
    } else if (S_ISDIR(st.st_mode)) {
        out.type = FileType::Directory;
    } else if (S_ISLNK(st.st_mode)) {
        out.type = FileType::Symlink;
    } else {
        out.type = FileType::Other;
    }
    return out;
}

#endif

} // namespace

#if defined(_WIN32)

IoResult<Vec<wchar_t>> to_wide_z(StrView utf8) {
    if (has_nul(utf8)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    if (utf8.empty()) {
        Vec<wchar_t> empty_z;
        empty_z.push_back(L'\0');
        return empty_z;
    }
    if (utf8.size() > static_cast<usize>(max_value<int>())) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "path exceeds maximum length");
    }
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return detail::make_win32_error(GetLastError(), "invalid UTF-8 path");
    Vec<wchar_t> result(static_cast<usize>(needed) + 1);
    const int written =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), result.data(), needed);
    if (written <= 0) return detail::make_win32_error(GetLastError(), "invalid UTF-8 path");
    result[static_cast<usize>(written)] = L'\0';
    return result;
}

IoResult<String> from_wide(Span<const wchar_t> wide) {
    for (wchar_t ch : wide) {
        if (ch == L'\0') {
            return detail::make_io_error(IoErrorCode::InvalidInput, "wide path contains NUL character");
        }
    }
    if (wide.empty()) return String{};
    if (wide.size() > static_cast<usize>(max_value<int>())) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "wide path exceeds maximum length");
    }
    const int needed =
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return detail::make_win32_error(GetLastError(), "path contains invalid UTF-16");
    String result = String::repeated('\0', static_cast<usize>(needed));
    const int written = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), result.data(),
                                            needed, nullptr, nullptr);
    if (written <= 0) return detail::make_win32_error(GetLastError(), "path contains invalid UTF-16");
    return result;
}

IoResult<String> from_wide_z(const wchar_t *wide) {
    if (wide == nullptr) return String{};
    usize len = 0;
    while (wide[len] != L'\0') ++len;
    return from_wide(Span<const wchar_t>(wide, len));
}

IoResult<Vec<wchar_t>> to_native_wide_z(StrView utf8) {
    auto wide = to_wide_z(utf8);
    if (!wide) return Unexpected(loia::move(wide.error()));
    usize len = wide_z_len(*wide);
    if (len == 0) return wide;
    const Span<const wchar_t> initial_view(wide->data(), len);
    if (wide_starts_with(initial_view, L"\\\\?\\", 4) || wide_starts_with(initial_view, L"\\\\.\\", 4)) {
        return wide;
    }
    for (usize i = 0; i < len; ++i) {
        if ((*wide)[i] == L'/') (*wide)[i] = L'\\';
    }
    if (len >= 248) {
        // Win32 disables lexical normalization once '\\?\' is prepended, so resolve
        // relative segments / '.' / '..' / duplicate separators first via GetFullPathNameW.
        const DWORD needed = GetFullPathNameW(wide->data(), 0, nullptr, nullptr);
        if (needed > 0) {
            Vec<wchar_t> full(static_cast<usize>(needed));
            const DWORD written = GetFullPathNameW(wide->data(), needed, full.data(), nullptr);
            if (written > 0 && written < needed) {
                full.resize(static_cast<usize>(written) + 1);
                full[static_cast<usize>(written)] = L'\0';
                *wide = loia::move(full);
                len = static_cast<usize>(written);
            }
        }
        const Span<const wchar_t> view(wide->data(), len);
        if (len >= 248 && !wide_starts_with(view, L"\\\\?\\", 4) && !wide_starts_with(view, L"\\\\.\\", 4)) {
            if (len >= 3 && is_wide_ascii_alpha(view[0]) && view[1] == L':' && view[2] == L'\\') {
                constexpr wchar_t kPrefix[4] = {L'\\', L'\\', L'?', L'\\'};
                Vec<wchar_t> prefixed;
                prefixed.reserve(4 + len + 1);
                prefixed.append_range(Span<const wchar_t>(kPrefix, 4));
                prefixed.append_range(view);
                prefixed.push_back(L'\0');
                *wide = loia::move(prefixed);
            } else if (len >= 2 && view[0] == L'\\' && view[1] == L'\\') {
                constexpr wchar_t kUncPrefix[8] = {L'\\', L'\\', L'?', L'\\', L'U', L'N', L'C', L'\\'};
                Vec<wchar_t> prefixed;
                prefixed.reserve(8 + (len - 2) + 1);
                prefixed.append_range(Span<const wchar_t>(kUncPrefix, 8));
                prefixed.append_range(view.subspan(2));
                prefixed.push_back(L'\0');
                *wide = loia::move(prefixed);
            }
        }
    }
    return wide;
}

#endif

File::~File() noexcept {
    if (is_open()) {
        close_raw_ignore(handle_);
        handle_ = kInvalidHandle;
    }
}

File::File(File &&other) noexcept : handle_(loia::exchange(other.handle_, kInvalidHandle)) {}

File &File::operator=(File &&other) noexcept {
    if (this != &other) {
        if (is_open()) {
            close_raw_ignore(handle_);
        }
        handle_ = loia::exchange(other.handle_, kInvalidHandle);
    }
    return *this;
}

IoResult<File> File::open(StrView path, OpenMode mode) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    DWORD access = 0;
    DWORD disposition = 0;
    switch (mode) {
        case OpenMode::Read:
            access = GENERIC_READ;
            disposition = OPEN_EXISTING;
            break;
        case OpenMode::WriteTruncate:
            access = GENERIC_WRITE;
            disposition = CREATE_ALWAYS;
            break;
        case OpenMode::WriteAppend:
            // Grant append + flush without FILE_WRITE_DATA so every WriteFile atomically appends to EOF.
            access = FILE_GENERIC_WRITE & ~static_cast<DWORD>(FILE_WRITE_DATA);
            disposition = OPEN_ALWAYS;
            break;
        case OpenMode::CreateNew:
            access = GENERIC_WRITE;
            disposition = CREATE_NEW;
            break;
    }
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    const HANDLE h = CreateFileW(wpath->data(), access, share, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return detail::make_win32_error(GetLastError(), "CreateFileW failed");
    }
    return File(from_os_handle(h));
#else
    const String input(path);
    int flags = O_CLOEXEC;
    switch (mode) {
        case OpenMode::Read: flags |= O_RDONLY; break;
        case OpenMode::WriteTruncate: flags |= O_WRONLY | O_CREAT | O_TRUNC; break;
        case OpenMode::WriteAppend: flags |= O_WRONLY | O_CREAT | O_APPEND; break;
        case OpenMode::CreateNew: flags |= O_WRONLY | O_CREAT | O_EXCL; break;
    }
    const int fd = open_retry_eintr(input.c_str(), flags, 0666u);
    if (fd < 0) return detail::make_errno_error(errno, "open failed");
    return File(from_os_fd(fd));
#endif
}

IoResult<usize> File::read(Span<u8> buffer) {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    if (buffer.empty()) return usize{0};
#if defined(_WIN32)
    constexpr usize kMaxChunk = 0x7FFFFFFFu;
    const DWORD to_read = static_cast<DWORD>(buffer.size() > kMaxChunk ? kMaxChunk : buffer.size());
    DWORD bytes_read = 0;
    if (!ReadFile(to_os_handle(handle_), buffer.data(), to_read, &bytes_read, nullptr)) {
        return detail::make_win32_error(GetLastError(), "ReadFile failed");
    }
    return static_cast<usize>(bytes_read);
#else
    constexpr usize kMaxChunk = 0x7FFFF000u;
    const usize to_read = buffer.size() > kMaxChunk ? kMaxChunk : buffer.size();
    const int fd = to_os_fd(handle_);
    for (;;) {
        const ssize_t n = ::read(fd, buffer.data(), to_read);
        if (n >= 0) return static_cast<usize>(n);
        if (errno == EINTR) continue;
        return detail::make_errno_error(errno, "read failed");
    }
#endif
}

IoResult<void> File::write_all(Span<const u8> data) {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    if (data.empty()) return {};
#if defined(_WIN32)
    constexpr usize kMaxChunk = 0x7FFFFFFFu;
    const HANDLE h = to_os_handle(handle_);
    usize offset = 0;
    while (offset < data.size()) {
        const usize rem = data.size() - offset;
        const DWORD to_write = static_cast<DWORD>(rem > kMaxChunk ? kMaxChunk : rem);
        DWORD written = 0;
        if (!WriteFile(h, data.data() + offset, to_write, &written, nullptr)) {
            return detail::make_win32_error(GetLastError(), "WriteFile failed");
        }
        if (written == 0) {
            return detail::make_io_error(IoErrorCode::Io, "WriteFile wrote 0 bytes");
        }
        offset += static_cast<usize>(written);
    }
    return {};
#else
    constexpr usize kMaxChunk = 0x7FFFF000u;
    const int fd = to_os_fd(handle_);
    usize offset = 0;
    while (offset < data.size()) {
        const usize rem = data.size() - offset;
        const usize to_write = rem > kMaxChunk ? kMaxChunk : rem;
        const ssize_t written = ::write(fd, data.data() + offset, to_write);
        if (written < 0) {
            if (errno == EINTR) continue;
            return detail::make_errno_error(errno, "write failed");
        }
        if (written == 0) {
            return detail::make_io_error(IoErrorCode::Io, "write returned 0 bytes");
        }
        offset += static_cast<usize>(written);
    }
    return {};
#endif
}

IoResult<void> File::seek(u64 offset) {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    if (offset > static_cast<u64>(max_value<i64>())) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "seek offset out of range");
    }
#if defined(_WIN32)
    LARGE_INTEGER pos{};
    pos.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(to_os_handle(handle_), pos, nullptr, FILE_BEGIN)) {
        return detail::make_win32_error(GetLastError(), "SetFilePointerEx failed");
    }
    return {};
#else
    if (::lseek(to_os_fd(handle_), static_cast<off_t>(offset), SEEK_SET) == static_cast<off_t>(-1)) {
        return detail::make_errno_error(errno, "lseek failed");
    }
    return {};
#endif
}

IoResult<u64> File::tell() const {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
#if defined(_WIN32)
    LARGE_INTEGER zero{};
    LARGE_INTEGER pos{};
    if (!SetFilePointerEx(to_os_handle(handle_), zero, &pos, FILE_CURRENT)) {
        return detail::make_win32_error(GetLastError(), "SetFilePointerEx failed");
    }
    return static_cast<u64>(pos.QuadPart);
#else
    const off_t pos = ::lseek(to_os_fd(handle_), 0, SEEK_CUR);
    if (pos == static_cast<off_t>(-1)) {
        return detail::make_errno_error(errno, "lseek failed");
    }
    return static_cast<u64>(pos);
#endif
}

IoResult<void> File::flush() {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    return {};
}

IoResult<void> File::sync_data() {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
#if defined(_WIN32)
    if (!FlushFileBuffers(to_os_handle(handle_))) {
        return detail::make_win32_error(GetLastError(), "FlushFileBuffers failed");
    }
    return {};
#else
    const int fd = to_os_fd(handle_);
    for (;;) {
#if defined(__linux__)
        const int rc = ::fdatasync(fd);
#else
        const int rc = ::fsync(fd);
#endif
        if (rc == 0) return {};
        if (errno == EINTR) continue;
        return detail::make_errno_error(errno, "sync_data failed");
    }
#endif
}

IoResult<void> File::close() {
    if (!is_open()) return {};
    const uptr raw = loia::exchange(handle_, kInvalidHandle);
#if defined(_WIN32)
    if (!CloseHandle(to_os_handle(raw))) {
        return detail::make_win32_error(GetLastError(), "CloseHandle failed");
    }
    return {};
#else
    if (::close(to_os_fd(raw)) != 0) {
        if (errno == EINTR) return {};
        return detail::make_errno_error(errno, "close failed");
    }
    return {};
#endif
}

IoResult<String> current_path() {
#if defined(_WIN32)
    DWORD needed = GetCurrentDirectoryW(0, nullptr);
    if (needed == 0) return detail::make_win32_error(GetLastError(), "GetCurrentDirectoryW failed");
    for (;;) {
        Vec<wchar_t> buf(static_cast<usize>(needed));
        const DWORD written = GetCurrentDirectoryW(needed, buf.data());
        if (written == 0) return detail::make_win32_error(GetLastError(), "GetCurrentDirectoryW failed");
        if (written < needed) {
            auto utf8 = from_wide(Span<const wchar_t>(buf.data(), static_cast<usize>(written)));
            if (!utf8) return Unexpected(loia::move(utf8.error()));
            return path::to_generic(*utf8);
        }
        needed = written;
    }
#else
    Vec<char> buf(512);
    for (;;) {
        if (::getcwd(buf.data(), buf.size()) != nullptr) {
            return String(buf.data());
        }
        if (errno != ERANGE) return detail::make_errno_error(errno, "getcwd failed");
        if (buf.size() >= 1024u * 1024u) {
            return detail::make_io_error(IoErrorCode::FilenameTooLong, "current working directory path too long");
        }
        buf.resize(buf.size() * 2);
    }
#endif
}

IoResult<String> temp_directory_path() {
#if defined(_WIN32)
    Vec<wchar_t> buf(static_cast<usize>(MAX_PATH) + 2);
    usize written_len = 0;
    for (;;) {
        const DWORD len = GetTempPathW(static_cast<DWORD>(buf.size()), buf.data());
        if (len == 0) return detail::make_win32_error(GetLastError(), "GetTempPathW failed");
        if (len < buf.size()) {
            written_len = static_cast<usize>(len);
            break;
        }
        buf.resize(static_cast<usize>(len) + 1);
    }
    auto utf8 = from_wide(Span<const wchar_t>(buf.data(), written_len));
    if (!utf8) return Unexpected(loia::move(utf8.error()));
    String result = path::to_generic(*utf8);
    while (result.size() > 1 && result.back() == '/') {
        if (result.size() == 3 && result[1] == ':') break;
        result.pop_back();
    }
    return result;
#else
    constexpr const char *kVars[4] = {"TMPDIR", "TMP", "TEMP", "TEMPDIR"};
    for (const char *var : kVars) {
        if (const char *val = ::getenv(var); val && *val) {
            String candidate(val);
            while (candidate.size() > 1 && candidate.back() == '/') candidate.pop_back();
            if (is_directory(candidate)) return candidate;
        }
    }
    if (is_directory("/tmp")) return String("/tmp");
    return detail::make_io_error(IoErrorCode::NotFound, "cannot locate temporary directory");
#endif
}

IoResult<String> absolute(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    DWORD needed = GetFullPathNameW(wpath->data(), 0, nullptr, nullptr);
    if (needed == 0) return detail::make_win32_error(GetLastError(), "GetFullPathNameW failed");
    for (;;) {
        Vec<wchar_t> buf(static_cast<usize>(needed));
        const DWORD written = GetFullPathNameW(wpath->data(), needed, buf.data(), nullptr);
        if (written == 0) return detail::make_win32_error(GetLastError(), "GetFullPathNameW failed");
        if (written < needed) {
            auto utf8 = from_wide(Span<const wchar_t>(buf.data(), static_cast<usize>(written)));
            if (!utf8) return Unexpected(loia::move(utf8.error()));
            return path::to_generic(*utf8);
        }
        needed = written;
    }
#else
    if (path::is_absolute(path)) return String(path);
    auto cwd = current_path();
    if (!cwd) return Unexpected(loia::move(cwd.error()));
    return path::join(*cwd, path);
#endif
}

IoResult<String> canonical(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->data(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                       FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) {
        return detail::make_win32_error(GetLastError(), "canonical failed");
    }
    DWORD needed = GetFinalPathNameByHandleW(handle.value, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (needed == 0) return detail::make_win32_error(GetLastError(), "GetFinalPathNameByHandleW failed");
    for (;;) {
        Vec<wchar_t> buf(static_cast<usize>(needed));
        const DWORD written = GetFinalPathNameByHandleW(handle.value, buf.data(), needed, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (written == 0) return detail::make_win32_error(GetLastError(), "GetFinalPathNameByHandleW failed");
        if (written < needed) {
            const Vec<wchar_t> stripped = strip_win32_device_prefix(Span<const wchar_t>(buf.data(), static_cast<usize>(written)));
            auto utf8 = from_wide(Span<const wchar_t>(stripped));
            if (!utf8) return Unexpected(loia::move(utf8.error()));
            return path::to_generic(*utf8);
        }
        needed = written;
    }
#else
    const String input(path);
    char *resolved = ::realpath(input.c_str(), nullptr);
    if (!resolved) return detail::make_errno_error(errno, "realpath failed");
    String out(resolved);
    ::free(resolved);
    return out;
#endif
}

IoResult<String> weakly_canonical(StrView path) {
    if (path.empty()) return String{};
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");

    // Build an un-normalized absolute path so symlinks are expanded before collapsing "..".
    String unnormalized;
#if defined(_WIN32)
    if (path::is_absolute(path)) {
        unnormalized = path::to_generic(path);
    } else if (path::has_root_name(path)) {
        const RootSpan r = parse_root(path);
        const String drive_dot = String(path.substr(0, r.root_name_end)) + ".";
        auto drive_cwd = absolute(drive_dot);
        if (!drive_cwd) return Unexpected(loia::move(drive_cwd.error()));
        unnormalized = path::join(*drive_cwd, path::to_generic(path.substr(r.root_end)));
    } else if (path::has_root_directory(path)) {
        auto cwd = current_path();
        if (!cwd) return Unexpected(loia::move(cwd.error()));
        const RootSpan cwd_root = parse_root(*cwd);
        unnormalized = String(cwd->view().substr(0, cwd_root.root_name_end)) + path::to_generic(path);
    } else {
        auto cwd = current_path();
        if (!cwd) return Unexpected(loia::move(cwd.error()));
        unnormalized = path::join(*cwd, path::to_generic(path));
    }
#else
    if (path::is_absolute(path)) {
        unnormalized.assign(path);
    } else {
        auto cwd = current_path();
        if (!cwd) return Unexpected(loia::move(cwd.error()));
        unnormalized = path::join(*cwd, path);
    }
#endif

    RootSpan root{};
    const auto parts = split_components(unnormalized, root);
    bool has_dotdot = false;
    for (StrView comp : parts) {
        if (comp == "..") {
            has_dotdot = true;
            break;
        }
    }
#if defined(_WIN32)
    // Win32 CreateFileW collapses ".." lexically before following symlinks, so skip the direct fast path when ".." is present.
    const bool allow_direct = !has_dotdot;
#else
    loia::ignore = has_dotdot;
    const bool allow_direct = true;
#endif
    if (allow_direct) {
        if (auto direct = canonical(unnormalized)) {
            return direct;
        } else if (direct.error().code != IoErrorCode::NotFound && direct.error().code != IoErrorCode::NotADirectory) {
            return Unexpected(loia::move(direct.error()));
        }
    }

    // Resolve existing components left-to-right so symlinks expand before any following "..".
    String result(unnormalized.view().substr(0, root.root_end));
    if (root.is_unc && root.has_unc_share && !result.ends_with('/')) {
        result.push_back('/');
    }
    bool scanning = true;
    if (auto canon_root = canonical(result)) {
        result = loia::move(*canon_root);
    } else if (canon_root.error().code == IoErrorCode::NotFound || canon_root.error().code == IoErrorCode::NotADirectory) {
        scanning = false;
    } else {
        return Unexpected(loia::move(canon_root.error()));
    }

    Vec<StrView> tail;
    for (StrView comp : parts) {
        if (scanning) {
            if (comp == ".") continue;
            if (comp == "..") {
                result = String(path::parent(result));
                continue;
            }
            const String candidate = path::join(result, comp);
            auto resolved = canonical(candidate);
            if (resolved) {
                result = loia::move(*resolved);
                continue;
            }
            if (resolved.error().code != IoErrorCode::NotFound && resolved.error().code != IoErrorCode::NotADirectory) {
                return Unexpected(loia::move(resolved.error()));
            }
            scanning = false;
        }
        tail.push_back(comp);
    }

    for (StrView comp : tail) {
        result = path::join(result, comp);
    }
    return path::lexically_normal(result);
}

IoResult<String> relative(StrView path, StrView base) {
    auto cp = weakly_canonical(path);
    if (!cp) return Unexpected(loia::move(cp.error()));
    auto cb = weakly_canonical(base);
    if (!cb) return Unexpected(loia::move(cb.error()));
    return path::lexically_relative(*cp, *cb);
}

IoResult<FileStatus> symlink_status(StrView path) {
    if (path.empty()) return FileStatus{FileType::NotFound, 0};
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->data(), GetFileExInfoStandard, &info)) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return FileStatus{FileType::NotFound, 0};
        return detail::make_win32_error(err, "GetFileAttributesExW failed");
    }
    const u32 perms = perms_from_win32_attrs(info.dwFileAttributes);
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_path(*wpath)) {
        return FileStatus{FileType::Symlink, perms};
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return FileStatus{FileType::Directory, perms};
    }
    return FileStatus{FileType::Regular, perms};
#else
    const String input(path);
    struct stat st{};
    if (::lstat(input.c_str(), &st) != 0) {
        if (errno == ENOENT) return FileStatus{FileType::NotFound, 0};
        return detail::make_errno_error(errno, "lstat failed");
    }
    return status_from_stat(st);
#endif
}

IoResult<FileStatus> status(StrView path) {
    if (path.empty()) return FileStatus{FileType::NotFound, 0};
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->data(), GetFileExInfoStandard, &info)) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return FileStatus{FileType::NotFound, 0};
        return detail::make_win32_error(err, "GetFileAttributesExW failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_path(*wpath)) {
        const WinHandle handle(CreateFileW(wpath->data(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                           FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (handle.value == INVALID_HANDLE_VALUE) {
            const DWORD err = GetLastError();
            if (is_win32_not_found(err) || err == ERROR_CANT_RESOLVE_FILENAME) {
                return FileStatus{FileType::NotFound, 0};
            }
            return detail::make_win32_error(err, "status symlink follow failed");
        }
        BY_HANDLE_FILE_INFORMATION bhfi{};
        if (!GetFileInformationByHandle(handle.value, &bhfi)) {
            return detail::make_win32_error(GetLastError(), "GetFileInformationByHandle failed");
        }
        const u32 perms = perms_from_win32_attrs(bhfi.dwFileAttributes);
        return FileStatus{(bhfi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? FileType::Directory : FileType::Regular, perms};
    }
    const u32 perms = perms_from_win32_attrs(info.dwFileAttributes);
    return FileStatus{(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? FileType::Directory : FileType::Regular, perms};
#else
    const String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) {
        if (errno == ENOENT) return FileStatus{FileType::NotFound, 0};
        return detail::make_errno_error(errno, "stat failed");
    }
    return status_from_stat(st);
#endif
}

bool exists(StrView path) noexcept {
    const auto st = status(path);
    return st && st->exists();
}

bool is_regular_file(StrView path) noexcept {
    const auto st = status(path);
    return st && st->is_regular_file();
}

bool is_directory(StrView path) noexcept {
    const auto st = status(path);
    return st && st->is_directory();
}

bool is_symlink(StrView path) noexcept {
    const auto st = symlink_status(path);
    return st && st->is_symlink();
}

IoResult<u64> file_size(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->data(), GetFileExInfoStandard, &info)) {
        return detail::make_win32_error(GetLastError(), "file_size failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_path(*wpath)) {
        const WinHandle handle(CreateFileW(wpath->data(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                           FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (handle.value == INVALID_HANDLE_VALUE) return detail::make_win32_error(GetLastError(), "file_size failed");
        BY_HANDLE_FILE_INFORMATION bhfi{};
        if (!GetFileInformationByHandle(handle.value, &bhfi)) return detail::make_win32_error(GetLastError(), "file_size failed");
        if ((bhfi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            return detail::make_io_error(IoErrorCode::IsADirectory, "cannot query file_size of a directory");
        }
        return (static_cast<u64>(bhfi.nFileSizeHigh) << 32) | bhfi.nFileSizeLow;
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return detail::make_io_error(IoErrorCode::IsADirectory, "cannot query file_size of a directory");
    }
    return (static_cast<u64>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
#else
    const String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return detail::make_errno_error(errno, "file_size failed");
    if (S_ISDIR(st.st_mode)) return detail::make_io_error(IoErrorCode::IsADirectory, "cannot query file_size of a directory");
    if (!S_ISREG(st.st_mode)) return detail::make_io_error(IoErrorCode::Unsupported, "not a regular file");
    return static_cast<u64>(st.st_size);
#endif
}

IoResult<u64> available_space(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto st = status(path);
    if (!st) return Unexpected(loia::move(st.error()));
    if (!st->exists()) return detail::make_io_error(IoErrorCode::NotFound, "path does not exist");
    String target(path);
    if (!st->is_directory()) {
        auto abs = absolute(path);
        if (!abs) return Unexpected(loia::move(abs.error()));
        target.assign(path::parent(*abs));
    }
    auto wpath = to_native_wide_z(target);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    ULARGE_INTEGER available{};
    if (!GetDiskFreeSpaceExW(wpath->data(), &available, nullptr, nullptr)) {
        return detail::make_win32_error(GetLastError(), "GetDiskFreeSpaceExW failed");
    }
    return static_cast<u64>(available.QuadPart);
#else
    const String input(path);
    struct statvfs sv{};
    if (::statvfs(input.c_str(), &sv) != 0) return detail::make_errno_error(errno, "statvfs failed");
    const u64 unit = sv.f_frsize != 0 ? static_cast<u64>(sv.f_frsize) : static_cast<u64>(sv.f_bsize);
    return static_cast<u64>(sv.f_bavail) * unit;
#endif
}

IoResult<i64> last_write_time_sec(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->data(), GetFileExInfoStandard, &info)) {
        return detail::make_win32_error(GetLastError(), "last_write_time_sec failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_path(*wpath)) {
        const WinHandle handle(CreateFileW(wpath->data(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                           FILE_FLAG_BACKUP_SEMANTICS, nullptr));
        if (handle.value == INVALID_HANDLE_VALUE) return detail::make_win32_error(GetLastError(), "last_write_time_sec failed");
        BY_HANDLE_FILE_INFORMATION bhfi{};
        if (!GetFileInformationByHandle(handle.value, &bhfi)) {
            return detail::make_win32_error(GetLastError(), "last_write_time_sec failed");
        }
        return filetime_to_unix_sec(bhfi.ftLastWriteTime);
    }
    return filetime_to_unix_sec(info.ftLastWriteTime);
#else
    const String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return detail::make_errno_error(errno, "stat failed");
    return static_cast<i64>(st.st_mtime);
#endif
}

IoResult<String> read_symlink(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->data(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                       FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) return detail::make_win32_error(GetLastError(), "read_symlink failed");
    Array<u8, MAXIMUM_REPARSE_DATA_BUFFER_SIZE> raw{};
    DWORD bytes = 0;
    if (!DeviceIoControl(handle.value, FSCTL_GET_REPARSE_POINT, nullptr, 0, raw.data(), static_cast<DWORD>(raw.size()), &bytes, nullptr)) {
        return detail::make_win32_error(GetLastError(), "FSCTL_GET_REPARSE_POINT failed");
    }
    const u8 *const raw_begin = raw.data();
    const u8 *const raw_end = raw.data() + bytes;
    if (bytes < sizeof(ULONG) + 2 * sizeof(USHORT)) {
        return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
    }
    const auto *rdb = reinterpret_cast<const ReparseDataBuffer *>(raw.data());
    const auto extract_wide = [&](const WCHAR *buf_base, USHORT off_bytes, USHORT len_bytes) -> IoResult<Span<const wchar_t>> {
        const auto *base = reinterpret_cast<const u8 *>(buf_base);
        if (base < raw_begin || base > raw_end || (off_bytes % sizeof(WCHAR)) != 0 || (len_bytes % sizeof(WCHAR)) != 0) {
            return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
        }
        const usize avail = static_cast<usize>(raw_end - base);
        if (static_cast<usize>(off_bytes) > avail || static_cast<usize>(len_bytes) > avail - static_cast<usize>(off_bytes)) {
            return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
        }
        return Span<const wchar_t>(buf_base + off_bytes / sizeof(WCHAR), len_bytes / sizeof(WCHAR));
    };

    Span<const wchar_t> target_wide;
    if (rdb->reparse_tag == IO_REPARSE_TAG_SYMLINK) {
        if (bytes < __builtin_offsetof(ReparseDataBuffer, symbolic_link_reparse_buffer.path_buffer)) {
            return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
        }
        const auto &sym = rdb->symbolic_link_reparse_buffer;
        auto extracted = sym.print_name_length > 0 ? extract_wide(sym.path_buffer, sym.print_name_offset, sym.print_name_length) :
                                                     extract_wide(sym.path_buffer, sym.substitute_name_offset, sym.substitute_name_length);
        if (!extracted) return Unexpected(loia::move(extracted.error()));
        target_wide = *extracted;
    } else if (rdb->reparse_tag == IO_REPARSE_TAG_MOUNT_POINT) {
        if (bytes < __builtin_offsetof(ReparseDataBuffer, mount_point_reparse_buffer.path_buffer)) {
            return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
        }
        const auto &mp = rdb->mount_point_reparse_buffer;
        auto extracted = mp.print_name_length > 0 ? extract_wide(mp.path_buffer, mp.print_name_offset, mp.print_name_length) :
                                                    extract_wide(mp.path_buffer, mp.substitute_name_offset, mp.substitute_name_length);
        if (!extracted) return Unexpected(loia::move(extracted.error()));
        target_wide = *extracted;
    } else {
        return detail::make_io_error(IoErrorCode::InvalidInput, "not a symbolic link");
    }
    const Vec<wchar_t> stripped = strip_win32_device_prefix(target_wide);
    auto utf8 = from_wide(Span<const wchar_t>(stripped));
    if (!utf8) return Unexpected(loia::move(utf8.error()));
    return path::to_generic(*utf8);
#else
    const String input(path);
    Vec<char> buf(512);
    for (;;) {
        const ssize_t n = ::readlink(input.c_str(), buf.data(), buf.size());
        if (n < 0) return detail::make_errno_error(errno, "readlink failed");
        if (static_cast<usize>(n) < buf.size()) {
            return String(buf.data(), static_cast<usize>(n));
        }
        if (buf.size() >= 1024u * 1024u) {
            return detail::make_io_error(IoErrorCode::FilenameTooLong, "symlink target too long");
        }
        buf.resize(buf.size() * 2);
    }
#endif
}

IoResult<Vec<DirEntry>> list_directory(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    const String generic_dir = path::to_generic(path);
#if defined(_WIN32)
    auto wdir = to_native_wide_z(path);
    if (!wdir) return Unexpected(loia::move(wdir.error()));
    const usize dir_len = wide_z_len(*wdir);
    Vec<wchar_t> pattern;
    pattern.reserve(dir_len + 3);
    pattern.append_range(Span<const wchar_t>(wdir->data(), dir_len));
    if (dir_len > 0 && pattern.back() != L'\\') pattern.push_back(L'\\');
    pattern.push_back(L'*');
    pattern.push_back(L'\0');

    WIN32_FIND_DATAW fd{};
    const FindHandle handle(FindFirstFileExW(pattern.data(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0));
    if (handle.value == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND) return Vec<DirEntry>{};
        return detail::make_win32_error(err, "FindFirstFileExW failed");
    }

    Vec<DirEntry> entries;
    for (;;) {
        usize name_len = 0;
        while (fd.cFileName[name_len] != L'\0') ++name_len;
        const bool is_dot = (name_len == 1 && fd.cFileName[0] == L'.');
        const bool is_dotdot = (name_len == 2 && fd.cFileName[0] == L'.' && fd.cFileName[1] == L'.');
        if (!is_dot && !is_dotdot) {
            auto name = from_wide(Span<const wchar_t>(fd.cFileName, name_len));
            if (!name) return Unexpected(loia::move(name.error()));
            FileType type = FileType::Regular;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_tag(fd.dwReserved0)) {
                type = FileType::Symlink;
            } else if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                type = FileType::Directory;
            }
            DirEntry entry;
            entry.path = path::join(generic_dir, *name);
            entry.name = loia::move(*name);
            entry.symlink_type = type;
            entries.push_back(loia::move(entry));
        }
        if (!FindNextFileW(handle.value, &fd)) {
            const DWORD err = GetLastError();
            if (err == ERROR_NO_MORE_FILES) break;
            return detail::make_win32_error(err, "FindNextFileW failed");
        }
    }
    return entries;
#else
    const String input(path);
    DIR *dir = ::opendir(input.c_str());
    if (!dir) return detail::make_errno_error(errno, "opendir failed");

    struct DirGuard {
        DIR *d;

        ~DirGuard() {
            if (d) ::closedir(d);
        }
    } guard{dir};

    Vec<DirEntry> entries;
    for (;;) {
        errno = 0;
        const struct dirent *ent = ::readdir(dir);
        if (!ent) {
            if (errno != 0) return detail::make_errno_error(errno, "readdir failed");
            break;
        }
        const StrView name(ent->d_name);
        if (name == "." || name == "..") continue;
        DirEntry entry;
        entry.name.assign(name);
        entry.path = path::join(generic_dir, name);
#if defined(DT_UNKNOWN)
        switch (ent->d_type) {
            case DT_REG: entry.symlink_type = FileType::Regular; break;
            case DT_DIR: entry.symlink_type = FileType::Directory; break;
            case DT_LNK: entry.symlink_type = FileType::Symlink; break;
            case DT_UNKNOWN: {
                auto st = symlink_status(entry.path);
                if (!st) return Unexpected(loia::move(st.error()));
                entry.symlink_type = st->type;
                break;
            }
            default: entry.symlink_type = FileType::Other; break;
        }
#else
        auto st = symlink_status(entry.path);
        if (!st) return Unexpected(loia::move(st.error()));
        entry.symlink_type = st->type;
#endif
        entries.push_back(loia::move(entry));
    }
    return entries;
#endif
}

IoResult<bool> is_empty_directory(StrView path) {
    auto entries = list_directory(path);
    if (!entries) return Unexpected(loia::move(entries.error()));
    return entries->empty();
}

IoResult<bool> create_directory(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    if (CreateDirectoryW(wpath->data(), nullptr)) return true;
    const DWORD err = GetLastError();
    if (err == ERROR_ALREADY_EXISTS) {
        auto st = status(path);
        if (st && st->is_directory()) return false;
        return detail::make_io_error(IoErrorCode::AlreadyExists, "path already exists and is not a directory");
    }
    return detail::make_win32_error(err, "CreateDirectoryW failed");
#else
    const String input(path);
    if (::mkdir(input.c_str(), 0777u) == 0) return true;
    if (errno == EEXIST) {
        auto st = status(path);
        if (st && st->is_directory()) return false;
        return detail::make_io_error(IoErrorCode::AlreadyExists, "path already exists and is not a directory");
    }
    return detail::make_errno_error(errno, "mkdir failed");
#endif
}

IoResult<bool> create_directories(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");

    auto st = status(path);
    if (!st) return Unexpected(loia::move(st.error()));
    if (st->is_directory()) return false;
    if (st->exists()) return detail::make_io_error(IoErrorCode::AlreadyExists, "path exists and is not a directory");

    // Trim trailing separators (except root) before recursing up parents.
    String trimmed = path::to_generic(path);
    const RootSpan r = parse_root(trimmed);
    while (trimmed.size() > r.root_end && trimmed.back() == '/') trimmed.pop_back();
    if (trimmed.size() <= r.root_end) {
        return detail::make_io_error(IoErrorCode::NotFound, "root directory does not exist");
    }

    const StrView parent = path::parent(trimmed);
    if (!parent.empty() && parent != trimmed) {
        auto parent_res = create_directories(parent);
        if (!parent_res.is_ok()) return Unexpected(loia::move(parent_res.error()));
    }
    return create_directory(trimmed);
}

IoResult<void> create_symlink(StrView target, StrView link_path, bool target_is_directory) {
    if (target.empty() || link_path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty symlink path");
    if (has_nul(target) || has_nul(link_path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wtarget = path::is_absolute(target) ? to_native_wide_z(target) : to_wide_z(target);
    if (!wtarget) return Unexpected(loia::move(wtarget.error()));
    if (!path::is_absolute(target)) {
        const usize n = wide_z_len(*wtarget);
        for (usize i = 0; i < n; ++i) {
            if ((*wtarget)[i] == L'/') (*wtarget)[i] = L'\\';
        }
    }
    auto wlink = to_native_wide_z(link_path);
    if (!wlink) return Unexpected(loia::move(wlink.error()));
    const DWORD base_flags = target_is_directory ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0;
    if (CreateSymbolicLinkW(wlink->data(), wtarget->data(), base_flags | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        return {};
    }
    const DWORD err = GetLastError();
    if (err == ERROR_INVALID_PARAMETER && CreateSymbolicLinkW(wlink->data(), wtarget->data(), base_flags)) {
        return {};
    }
    return detail::make_win32_error(err, "CreateSymbolicLinkW failed");
#else
    loia::ignore = target_is_directory;
    const String t(target);
    const String l(link_path);
    if (::symlink(t.c_str(), l.c_str()) != 0) return detail::make_errno_error(errno, "symlink failed");
    return {};
#endif
}

IoResult<bool> remove(StrView path) {
    if (path.empty()) return false;
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const DWORD attrs = GetFileAttributesW(wpath->data());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return false;
        return detail::make_win32_error(err, "remove failed");
    }
    const BOOL ok = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0 ? RemoveDirectoryW(wpath->data()) : DeleteFileW(wpath->data());
    if (ok) return true;
    const DWORD err = GetLastError();
    if (is_win32_not_found(err)) return false;
    return detail::make_win32_error(err, "remove failed");
#else
    const String input(path);
    if (::unlink(input.c_str()) == 0) return true;
    if (errno == ENOENT) return false;
    if (errno == EISDIR || errno == EPERM) {
        if (::rmdir(input.c_str()) == 0) return true;
        if (errno == ENOENT) return false;
    }
    return detail::make_errno_error(errno, "remove failed");
#endif
}

IoResult<u64> remove_all(StrView path) {
    if (path.empty()) return u64{0};
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
    auto st = symlink_status(path);
    if (!st) return Unexpected(loia::move(st.error()));
    if (!st->exists()) return u64{0};

    u64 count = 0;
    if (st->is_directory()) {
        auto entries = list_directory(path);
        if (!entries) return Unexpected(loia::move(entries.error()));
        for (const auto &entry : *entries) {
            if (entry.symlink_type == FileType::Directory) {
                auto sub = remove_all(entry.path);
                if (!sub) return Unexpected(loia::move(sub.error()));
                count += *sub;
            } else {
                auto removed = remove(entry.path);
                if (!removed.is_ok()) return Unexpected(loia::move(removed.error()));
                if (*removed) ++count;
            }
        }
    }
    auto removed_self = remove(path);
    if (!removed_self.is_ok()) return Unexpected(loia::move(removed_self.error()));
    if (*removed_self) ++count;
    return count;
}

IoResult<void> rename(StrView from, StrView to) {
    if (from.empty() || to.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(from) || has_nul(to)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wfrom = to_native_wide_z(from);
    if (!wfrom) return Unexpected(loia::move(wfrom.error()));
    auto wto = to_native_wide_z(to);
    if (!wto) return Unexpected(loia::move(wto.error()));
    DWORD err = ERROR_SUCCESS;
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (MoveFileExW(wfrom->data(), wto->data(), MOVEFILE_REPLACE_EXISTING)) {
            return {};
        }
        err = GetLastError();
        if (err != ERROR_SHARING_VIOLATION) break;
        Sleep(static_cast<DWORD>(1u << attempt));
    }
    return detail::make_win32_error(err, "MoveFileExW failed");
#else
    const String src(from);
    const String dst(to);
    if (::rename(src.c_str(), dst.c_str()) != 0) return detail::make_errno_error(errno, "rename failed");
    return {};
#endif
}

IoResult<void> copy_file(StrView from, StrView to, bool overwrite) {
    if (from.empty() || to.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(from) || has_nul(to)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wfrom = to_native_wide_z(from);
    if (!wfrom) return Unexpected(loia::move(wfrom.error()));
    auto wto = to_native_wide_z(to);
    if (!wto) return Unexpected(loia::move(wto.error()));
    if (!CopyFileW(wfrom->data(), wto->data(), overwrite ? FALSE : TRUE)) {
        return detail::make_win32_error(GetLastError(), "CopyFileW failed");
    }
    return {};
#else
    const String src(from);
    const String dst(to);
    const int in_fd = open_retry_eintr(src.c_str(), O_RDONLY | O_CLOEXEC, 0);
    if (in_fd < 0) return detail::make_errno_error(errno, "copy_file open source failed");

    struct FdGuard {
        int fd = -1;

        int close() noexcept {
            if (fd < 0) return 0;
            const int rc = ::close(fd);
            fd = -1;
            return rc;
        }

        ~FdGuard() { loia::ignore = close(); }
    } in_guard{in_fd};

    struct stat in_st{};
    if (::fstat(in_fd, &in_st) != 0) return detail::make_errno_error(errno, "copy_file stat source failed");
    if (!S_ISREG(in_st.st_mode)) return detail::make_io_error(IoErrorCode::Unsupported, "copy_file source is not a regular file");

    // Open without O_TRUNC first so copying a file onto itself (or a hard link to itself)
    // cannot truncate the source before we verify distinct inodes.
    const int out_flags = O_WRONLY | O_CREAT | (overwrite ? 0 : O_EXCL) | O_CLOEXEC;
    const int out_fd = open_retry_eintr(dst.c_str(), out_flags, in_st.st_mode & 0777u);
    if (out_fd < 0) return detail::make_errno_error(errno, "copy_file open destination failed");
    FdGuard out_guard{out_fd};

    struct stat dst_st{};
    if (::fstat(out_fd, &dst_st) != 0) return detail::make_errno_error(errno, "copy_file stat destination failed");
    if (in_st.st_dev == dst_st.st_dev && in_st.st_ino == dst_st.st_ino) {
        return detail::make_io_error(IoErrorCode::AlreadyExists, "copy_file source and destination are the same file");
    }
    if (overwrite) {
        for (;;) {
            if (::ftruncate(out_fd, 0) == 0) break;
            if (errno == EINTR) continue;
            return detail::make_errno_error(errno, "copy_file truncate destination failed");
        }
    }

    Array<u8, 65536> buf{};
    for (;;) {
        const ssize_t n = ::read(in_fd, buf.data(), buf.size());
        if (n < 0) {
            if (errno == EINTR) continue;
            const int err = errno;
            loia::ignore = out_guard.close();
            ::unlink(dst.c_str());
            return detail::make_errno_error(err, "copy_file read failed");
        }
        if (n == 0) break;
        usize off = 0;
        while (off < static_cast<usize>(n)) {
            const ssize_t w = ::write(out_fd, buf.data() + off, static_cast<usize>(n) - off);
            if (w < 0) {
                if (errno == EINTR) continue;
                const int err = errno;
                loia::ignore = out_guard.close();
                ::unlink(dst.c_str());
                return detail::make_errno_error(err, "copy_file write failed");
            }
            off += static_cast<usize>(w);
        }
    }
    if (out_guard.close() != 0 && errno != EINTR) return detail::make_errno_error(errno, "copy_file close failed");
    return {};
#endif
}

IoResult<void> resize_file(StrView path, u64 size) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    if (size > static_cast<u64>(max_value<i64>())) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "resize_file size out of range");
    }
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->data(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                       FILE_ATTRIBUTE_NORMAL, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) return detail::make_win32_error(GetLastError(), "resize_file open failed");
    LARGE_INTEGER pos{};
    pos.QuadPart = static_cast<LONGLONG>(size);
    if (!SetFilePointerEx(handle.value, pos, nullptr, FILE_BEGIN)) {
        return detail::make_win32_error(GetLastError(), "SetFilePointerEx failed");
    }
    if (!SetEndOfFile(handle.value)) {
        return detail::make_win32_error(GetLastError(), "SetEndOfFile failed");
    }
    return {};
#else
    const String input(path);
    for (;;) {
        if (::truncate(input.c_str(), static_cast<off_t>(size)) == 0) return {};
        if (errno == EINTR) continue;
        return detail::make_errno_error(errno, "truncate failed");
    }
#endif
}

IoResult<void> set_read_only(StrView path, bool read_only) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide_z(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const DWORD attrs = GetFileAttributesW(wpath->data());
    if (attrs == INVALID_FILE_ATTRIBUTES) return detail::make_win32_error(GetLastError(), "GetFileAttributesW failed");
    const DWORD next = read_only ? (attrs | FILE_ATTRIBUTE_READONLY) : (attrs & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
    if (next != attrs && !SetFileAttributesW(wpath->data(), next)) {
        return detail::make_win32_error(GetLastError(), "SetFileAttributesW failed");
    }
    return {};
#else
    const String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return detail::make_errno_error(errno, "stat failed");
    mode_t mode = st.st_mode & 07777u;
    if (read_only) {
        mode &= ~static_cast<mode_t>(0222u);
    } else {
        mode |= static_cast<mode_t>(0200u);
    }
    if (::chmod(input.c_str(), mode) != 0) return detail::make_errno_error(errno, "chmod failed");
    return {};
#endif
}

IoResult<void> set_permissions_all(StrView path) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    return set_read_only(path, false);
#else
    const String input(path);
    if (::chmod(input.c_str(), 0777u) != 0) return detail::make_errno_error(errno, "chmod failed");
    return {};
#endif
}

IoResult<String> read_file_string(StrView path, Optional<u64> max_bytes) {
    auto file = File::open(path, OpenMode::Read);
    if (!file) return Unexpected(loia::move(file.error()));
    String result;
    if (auto sz = file_size(path)) {
        if (max_bytes && *sz > *max_bytes) {
            return detail::make_io_error(IoErrorCode::InvalidInput, "file exceeds maximum read limit");
        }
        if (*sz <= static_cast<u64>(max_value<usize>())) {
            result.reserve(static_cast<usize>(*sz));
        }
    }
    Array<u8, 65536> buf{};
    for (;;) {
        auto n = file->read(buf);
        if (!n) return Unexpected(loia::move(n.error()));
        if (*n == 0) break;
        if (max_bytes && (*n > *max_bytes || result.size() > *max_bytes - *n)) {
            return detail::make_io_error(IoErrorCode::InvalidInput, "file exceeds maximum read limit");
        }
        result.append(reinterpret_cast<const char *>(buf.data()), *n);
    }
    return result;
}

IoResult<Vec<u8>> read_file_bytes(StrView path, Optional<u64> max_bytes) {
    auto file = File::open(path, OpenMode::Read);
    if (!file) return Unexpected(loia::move(file.error()));
    Vec<u8> result;
    if (auto sz = file_size(path)) {
        if (max_bytes && *sz > *max_bytes) {
            return detail::make_io_error(IoErrorCode::InvalidInput, "file exceeds maximum read limit");
        }
        if (*sz <= static_cast<u64>(max_value<usize>())) {
            result.reserve(static_cast<usize>(*sz));
        }
    }
    Array<u8, 65536> buf{};
    for (;;) {
        auto n = file->read(buf);
        if (!n) return Unexpected(loia::move(n.error()));
        if (*n == 0) break;
        if (max_bytes && (*n > *max_bytes || result.size() > *max_bytes - *n)) {
            return detail::make_io_error(IoErrorCode::InvalidInput, "file exceeds maximum read limit");
        }
        result.append_range(Span<const u8>(buf.data(), *n));
    }
    return result;
}

IoResult<void> write_file_bytes(StrView path, Span<const u8> data) {
    auto file = File::open(path, OpenMode::WriteTruncate);
    if (!file) return Unexpected(loia::move(file.error()));
    if (auto ok = file->write_all(data); !ok) return Unexpected(loia::move(ok.error()));
    return file->close();
}

IoResult<void> write_file_string(StrView path, StrView data) {
    return write_file_bytes(path, Span<const u8>(reinterpret_cast<const u8 *>(data.data()), data.size()));
}

IoResult<void> write_file_atomic(StrView path, Span<const u8> data) {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    if (path::filename(path).empty()) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "atomic write target has no filename");
    }

    const StrView dir = path::parent(path);
    const u64 seq = g_atomic_tmp_counter.fetch_add(1, MemoryOrder::Relaxed);
    Xoshiro256 rng = Xoshiro256::from_os().value_or(Xoshiro256(seq ^ reinterpret_cast<uptr>(&dir)));

    // Declare cleanup before File so ~File() closes the handle before remove() runs on early exit.
    String tmp_path;
    auto cleanup = loia::make_defer([&tmp_path]() noexcept {
        if (!tmp_path.empty()) {
            loia::ignore = remove(tmp_path);
        }
    });

    File tmp_file;
    bool opened = false;
    for (int attempt = 0; attempt < 64; ++attempt) {
        const String candidate_name = loia::format(".loia-tmp-{:016x}-{:08x}", rng.next_u64(), rng.next_u32());
        String candidate = path::join(dir, candidate_name);
        auto res = File::open(candidate, OpenMode::CreateNew);
        if (res) {
            tmp_path = loia::move(candidate);
            tmp_file = loia::move(*res);
            opened = true;
            break;
        }
        if (res.error().code != IoErrorCode::AlreadyExists) {
            return Unexpected(loia::move(res.error()));
        }
    }
    if (!opened) {
        return detail::make_io_error(IoErrorCode::AlreadyExists, "failed to allocate unique temporary file");
    }

    if (auto w = tmp_file.write_all(data); !w) return Unexpected(loia::move(w.error()));
    if (auto s = tmp_file.sync_data(); !s) return Unexpected(loia::move(s.error()));
    if (auto c = tmp_file.close(); !c) return Unexpected(loia::move(c.error()));
    if (auto r = rename(tmp_path, path); !r) return Unexpected(loia::move(r.error()));

    cleanup.dismiss();
    return {};
}

} // namespace loia::fs
