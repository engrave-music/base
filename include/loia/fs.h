#pragma once

#include "loia/io_error.h"
#include "loia/optional.h"
#include "loia/path.h"
#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/types.h"
#include "loia/utility.h"
#include "loia/vec.h"

namespace loia::fs {

enum class FileType : u8 {
    None,
    NotFound,
    Regular,
    Directory,
    Symlink,
    Other,
};

struct FileStatus {
    FileType type = FileType::None;
    // POSIX mode bits (st_mode & 0777u); synthetic 0444/0666 (or 0555/0777 for dirs) on Windows.
    u32 perms = 0;

    [[nodiscard]] constexpr bool exists() const noexcept { return type != FileType::None && type != FileType::NotFound; }

    [[nodiscard]] constexpr bool is_regular_file() const noexcept { return type == FileType::Regular; }

    [[nodiscard]] constexpr bool is_directory() const noexcept { return type == FileType::Directory; }

    [[nodiscard]] constexpr bool is_symlink() const noexcept { return type == FileType::Symlink; }

    [[nodiscard]] constexpr bool is_writable_perm() const noexcept { return (perms & 0222u) != 0; }
};

struct DirEntry {
    using trivially_relocatable_self = DirEntry;

    String name;
    String path;
    FileType symlink_type = FileType::None;
};

enum class OpenMode : u8 {
    Read,
    WriteTruncate,
    WriteAppend,
    CreateNew,
};

class File {
public:
    File() noexcept = default;
    ~File() noexcept;
    File(File &&other) noexcept;
    File &operator=(File &&other) noexcept;
    File(const File &) = delete;
    File &operator=(const File &) = delete;

    static IoResult<File> open(StrView path, OpenMode mode) noexcept;

    [[nodiscard]] bool is_open() const noexcept { return handle_ != kInvalidHandle; }

    [[nodiscard]] explicit operator bool() const noexcept { return is_open(); }

    // Performs a single OS read; may return fewer bytes than buffer.size() before EOF (0 indicates EOF).
    IoResult<usize> read(Span<u8> buffer) noexcept;
    // Loops until buffer.size() bytes are read or EOF (< buffer.size() only on EOF; 0 if already at EOF).
    IoResult<usize> read_full(Span<u8> buffer) noexcept;
    IoResult<void> write_all(Span<const u8> data) noexcept;
    IoResult<void> seek(u64 offset) noexcept;
    [[nodiscard]] IoResult<u64> tell() const noexcept;
    [[nodiscard]] IoResult<u64> size() const noexcept;
    IoResult<void> flush() noexcept;
    IoResult<void> sync_data() noexcept;
    IoResult<void> close() noexcept;

private:
    static constexpr uptr kInvalidHandle = ~uptr{0};

    explicit File(uptr handle) noexcept : handle_(handle) {}

    uptr handle_ = kInvalidHandle;
};

// Path resolution (all returned paths are UTF-8 with '/' separators).
IoResult<String> current_path() noexcept;
IoResult<String> temp_directory_path() noexcept;
IoResult<String> absolute(StrView path) noexcept;
IoResult<String> canonical(StrView path) noexcept;
IoResult<String> weakly_canonical(StrView path) noexcept;
IoResult<String> relative(StrView path, StrView base) noexcept;

// Metadata queries. Missing paths return FileStatus{FileType::NotFound, 0}.
// Note: traversing through a non-directory parent component returns NotADirectory on POSIX (ENOTDIR)
// and FileType::NotFound on Windows (ERROR_PATH_NOT_FOUND).
IoResult<FileStatus> status(StrView path) noexcept;
IoResult<FileStatus> symlink_status(StrView path) noexcept;

[[nodiscard]] bool exists(StrView path) noexcept;
[[nodiscard]] bool is_regular_file(StrView path) noexcept;
[[nodiscard]] bool is_directory(StrView path) noexcept;
[[nodiscard]] bool is_symlink(StrView path) noexcept;

IoResult<u64> file_size(StrView path) noexcept;
IoResult<u64> available_space(StrView path) noexcept;
IoResult<i64> last_write_time_sec(StrView path) noexcept;
IoResult<String> read_symlink(StrView path) noexcept;
IoResult<bool> is_empty_directory(StrView path) noexcept;
IoResult<Vec<DirEntry>> list_directory(StrView path) noexcept;

// Filesystem mutations.
// create_directory returns true if newly created, false if already an existing directory.
IoResult<bool> create_directory(StrView path) noexcept;
IoResult<bool> create_directories(StrView path) noexcept;
IoResult<void> create_symlink(StrView target, StrView link_path, bool target_is_directory = false) noexcept;
// remove returns false (not an error) if path did not exist.
// Read-only attributes/permissions are not auto-cleared by remove or remove_all.
IoResult<bool> remove(StrView path) noexcept;
// remove_all never follows symlinks (even with a trailing separator); returns removed count (0 if missing).
IoResult<u64> remove_all(StrView path) noexcept;
IoResult<void> rename(StrView from, StrView to) noexcept;
IoResult<void> copy_file(StrView from, StrView to, bool overwrite = false) noexcept;
IoResult<void> resize_file(StrView path, u64 size) noexcept;
IoResult<void> set_read_only(StrView path, bool read_only) noexcept;
IoResult<void> set_permissions_all(StrView path) noexcept;

// Whole-file I/O helpers.
// read_file_string/read_file_bytes fail with IoErrorCode::FileTooLarge if the file exceeds *max_bytes.
IoResult<String> read_file_string(StrView path, Optional<u64> max_bytes = nullopt) noexcept;
IoResult<Vec<u8>> read_file_bytes(StrView path, Optional<u64> max_bytes = nullopt) noexcept;
IoResult<void> write_file_bytes(StrView path, Span<const u8> data) noexcept;
IoResult<void> write_file_string(StrView path, StrView data) noexcept;
// Atomically replaces path via a same-directory temp file and rename.
// Replaces symlinks directly (does not write through them).
// POSIX: creates temp with mode 0600, preserving an existing regular destination's mode bits on overwrite
// (new files keep 0600). Windows: inherits parent directory ACL unless the caller adjusts ACLs separately.
IoResult<void> write_file_atomic(StrView path, Span<const u8> data) noexcept;

#if defined(_WIN32)
// Owning NUL-terminated UTF-16 string without <string>; size()/view()/end() exclude the trailing NUL.
struct WideString {
    using trivially_relocatable_self = WideString;
    using value_type = wchar_t;

    WideString() noexcept = default;

    [[nodiscard]] const wchar_t *c_str() const noexcept { return buf_.empty() ? L"" : buf_.data(); }

    [[nodiscard]] const wchar_t *data() const noexcept { return c_str(); }

    [[nodiscard]] usize size() const noexcept { return buf_.empty() ? 0 : (buf_.size() - 1); }

    [[nodiscard]] bool empty() const noexcept { return size() == 0; }

    [[nodiscard]] Span<const wchar_t> view() const noexcept { return {data(), size()}; }

    [[nodiscard]] wchar_t operator[](usize i) const noexcept {
        detail::debug_assert(i < size());
        return data()[i];
    }

    [[nodiscard]] wchar_t back() const noexcept {
        detail::debug_assert(!empty());
        return data()[size() - 1];
    }

    [[nodiscard]] const wchar_t *begin() const noexcept { return data(); }

    [[nodiscard]] const wchar_t *end() const noexcept { return data() + size(); }

private:
    explicit WideString(Vec<wchar_t> null_terminated) noexcept : buf_(loia::move(null_terminated)) {}

    friend IoResult<WideString> to_wide(StrView utf8) noexcept;
    friend IoResult<WideString> to_native_wide(StrView utf8) noexcept;

    Vec<wchar_t> buf_;
};

// Strict UTF-8 <-> UTF-16 conversions rejecting embedded NUL and unpaired surrogates.
IoResult<WideString> to_wide(StrView utf8) noexcept;
IoResult<WideString> to_native_wide(StrView utf8) noexcept;
IoResult<String> from_wide(Span<const wchar_t> wide) noexcept;
IoResult<String> from_wide_z(const wchar_t *wide) noexcept;
#endif

} // namespace loia::fs
