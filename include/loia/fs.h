#pragma once

#include "loia/io_error.h"
#include "loia/optional.h"
#include "loia/path.h"
#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/types.h"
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

    static IoResult<File> open(StrView path, OpenMode mode);

    [[nodiscard]] bool is_open() const noexcept { return handle_ != kInvalidHandle; }

    [[nodiscard]] explicit operator bool() const noexcept { return is_open(); }

    // Returns bytes read (0 on EOF); fails on I/O error.
    IoResult<usize> read(Span<u8> buffer);
    IoResult<void> write_all(Span<const u8> data);
    IoResult<void> seek(u64 offset);
    [[nodiscard]] IoResult<u64> tell() const;
    IoResult<void> flush();
    IoResult<void> sync_data();
    IoResult<void> close();

private:
    static constexpr uptr kInvalidHandle = ~uptr{0};

    explicit File(uptr handle) noexcept : handle_(handle) {}

    uptr handle_ = kInvalidHandle;
};

// Path resolution (all returned paths are UTF-8 with '/' separators).
IoResult<String> current_path();
IoResult<String> temp_directory_path();
IoResult<String> absolute(StrView path);
IoResult<String> canonical(StrView path);
IoResult<String> weakly_canonical(StrView path);
IoResult<String> relative(StrView path, StrView base);

// Metadata queries. Missing paths return FileStatus{FileType::NotFound, 0}.
IoResult<FileStatus> status(StrView path);
IoResult<FileStatus> symlink_status(StrView path);

[[nodiscard]] bool exists(StrView path) noexcept;
[[nodiscard]] bool is_regular_file(StrView path) noexcept;
[[nodiscard]] bool is_directory(StrView path) noexcept;
[[nodiscard]] bool is_symlink(StrView path) noexcept;

IoResult<u64> file_size(StrView path);
IoResult<u64> available_space(StrView path);
IoResult<i64> last_write_time_sec(StrView path);
IoResult<String> read_symlink(StrView path);
IoResult<bool> is_empty_directory(StrView path);
IoResult<Vec<DirEntry>> list_directory(StrView path);

// Filesystem mutations.
// create_directory returns true if newly created, false if already an existing directory.
IoResult<bool> create_directory(StrView path);
IoResult<bool> create_directories(StrView path);
IoResult<void> create_symlink(StrView target, StrView link_path, bool target_is_directory = false);
// remove returns false (not an error) if path did not exist.
IoResult<bool> remove(StrView path);
// remove_all never follows symlinks (even with a trailing separator); returns removed count (0 if missing).
IoResult<u64> remove_all(StrView path);
IoResult<void> rename(StrView from, StrView to);
IoResult<void> copy_file(StrView from, StrView to, bool overwrite = false);
IoResult<void> resize_file(StrView path, u64 size);
IoResult<void> set_read_only(StrView path, bool read_only);
IoResult<void> set_permissions_all(StrView path);

// Whole-file I/O helpers.
IoResult<String> read_file_string(StrView path, Optional<u64> max_bytes = nullopt);
IoResult<Vec<u8>> read_file_bytes(StrView path, Optional<u64> max_bytes = nullopt);
IoResult<void> write_file_bytes(StrView path, Span<const u8> data);
IoResult<void> write_file_string(StrView path, StrView data);
IoResult<void> write_file_atomic(StrView path, Span<const u8> data);

#if defined(_WIN32)
// Strict UTF-8 <-> UTF-16 conversions rejecting embedded NUL and unpaired surrogates.
// to_wide_z / to_native_wide_z return NUL-terminated Vec<wchar_t> (back() == L'\0', size() == code_units + 1).
IoResult<Vec<wchar_t>> to_wide_z(StrView utf8);
IoResult<Vec<wchar_t>> to_native_wide_z(StrView utf8);
IoResult<String> from_wide(Span<const wchar_t> wide);
IoResult<String> from_wide_z(const wchar_t *wide);
#endif

} // namespace loia::fs
