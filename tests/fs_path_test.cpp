#include <loia/array.h>
#include <loia/fmt.h>
#include <loia/fs.h>
#include <loia/path.h>
#include <loia/rng.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/utility.h>
#include <loia/vec.h>

#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <gtest/gtest.h>

namespace {

namespace lpath = loia::path;
namespace lfs = loia::fs;

struct TempDir {
    loia::String path;
    loia::String error;

    TempDir() {
        auto temp = lfs::temp_directory_path();
        if (!temp.is_ok()) {
            error = temp.error().message;
            return;
        }
        auto rng = loia::Xoshiro256::from_os().value_or(loia::Xoshiro256(reinterpret_cast<loia::uptr>(this)));
        for (int i = 0; i < 64; ++i) {
            const loia::String name = loia::format("loia-fs-test-{:08x}-{:08x}", rng.next_u32(), rng.next_u32());
            const loia::String candidate = lpath::join(*temp, name);
            auto created = lfs::create_directory(candidate);
            if (created.is_ok() && *created) {
                path = candidate;
                return;
            }
        }
        error = "failed to allocate temp test directory";
    }

    [[nodiscard]] bool ok() const noexcept { return !path.empty(); }

    ~TempDir() {
        if (!path.empty()) {
            loia::ignore = lfs::remove_all(path);
        }
    }

    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
};

#if defined(_WIN32)

static_assert(loia::TriviallyRelocatable<lfs::WideString>);

loia::usize wide_cstr_len(const wchar_t *s) noexcept {
    loia::usize n = 0;
    while (s[n] != L'\0') ++n;
    return n;
}

bool wide_eq(const lfs::WideString &w, const wchar_t *expected) noexcept {
    const loia::usize n = wide_cstr_len(expected);
    if (w.size() != n || w.c_str()[n] != L'\0') return false;
    for (loia::usize i = 0; i < n; ++i) {
        if (w[i] != expected[i]) return false;
    }
    return true;
}

bool wide_starts_with(const lfs::WideString &w, const wchar_t *prefix) noexcept {
    const loia::usize n = wide_cstr_len(prefix);
    if (w.size() < n) return false;
    for (loia::usize i = 0; i < n; ++i) {
        if (w[i] != prefix[i]) return false;
    }
    return true;
}

bool wide_contains(const lfs::WideString &w, const wchar_t *needle) noexcept {
    const loia::usize len = w.size();
    const loia::usize nlen = wide_cstr_len(needle);
    if (nlen == 0) return true;
    if (nlen > len) return false;
    for (loia::usize i = 0; i + nlen <= len; ++i) {
        bool match = true;
        for (loia::usize j = 0; j < nlen; ++j) {
            if (w[i + j] != needle[j]) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

#endif

TEST(LoiaPath, Utf8Validation) {
    EXPECT_TRUE(lpath::is_valid_utf8(""));
    EXPECT_TRUE(lpath::is_valid_utf8("ascii/path.txt"));
    EXPECT_TRUE(lpath::is_valid_utf8("caf\xC3\xA9-\xE9\x9F\xB3\xE6\xA5\xBD-\xF0\x9D\x84\x9E.dat"));
    EXPECT_FALSE(lpath::is_valid_utf8("\x80"));             // stray continuation
    EXPECT_FALSE(lpath::is_valid_utf8("\xC0\xAF"));         // overlong '/'
    EXPECT_FALSE(lpath::is_valid_utf8("\xE0\x80\xAF"));     // overlong 3-byte
    EXPECT_FALSE(lpath::is_valid_utf8("\xED\xA0\x80"));     // UTF-16 high surrogate
    EXPECT_FALSE(lpath::is_valid_utf8("\xF0\x80\x80\xAF")); // overlong 4-byte
    EXPECT_FALSE(lpath::is_valid_utf8("\xF4\x90\x80\x80")); // > U+10FFFF
    EXPECT_FALSE(lpath::is_valid_utf8("\xE2\x82"));         // truncated 3-byte
    EXPECT_FALSE(lpath::is_valid_utf8("\xF0\x9D\x84"));     // truncated 4-byte
}

TEST(LoiaPath, LexicalSlicesNormalizationAndJoin) {
    EXPECT_EQ(lpath::filename("/a/b/file.mscx"), "file.mscx");
    EXPECT_EQ(lpath::filename("/a/b/"), "");
    EXPECT_EQ(lpath::filename("/"), "");
    EXPECT_EQ(lpath::filename("file.mscx"), "file.mscx");
    EXPECT_EQ(lpath::filename("."), ".");
    EXPECT_EQ(lpath::filename(".."), "..");
    EXPECT_EQ(lpath::filename(""), "");

    EXPECT_EQ(lpath::extension("a/b/score.tar.gz"), ".gz");
    EXPECT_EQ(lpath::extension("a/b/.hidden"), "");
    EXPECT_EQ(lpath::extension("a/b/.hidden.txt"), ".txt");
    EXPECT_EQ(lpath::extension("a/b/."), "");
    EXPECT_EQ(lpath::extension("a/b/.."), "");
    EXPECT_EQ(lpath::extension("a/b/"), "");
    EXPECT_EQ(lpath::stem("a/b/score.tar.gz"), "score.tar");
    EXPECT_EQ(lpath::stem("a/b/.hidden"), ".hidden");
    EXPECT_EQ(lpath::stem("a/b/.hidden.txt"), ".hidden");
    EXPECT_EQ(lpath::stem("a/b/"), "");

    EXPECT_EQ(lpath::parent("/a/b/c"), "/a/b");
    EXPECT_EQ(lpath::parent("/a/b/"), "/a/b");
    EXPECT_EQ(lpath::parent("/a"), "/");
    EXPECT_EQ(lpath::parent("/"), "/");
    EXPECT_EQ(lpath::parent("a"), "");
    EXPECT_EQ(lpath::parent(""), "");

    EXPECT_EQ(lpath::lexically_normal(""), "");
    EXPECT_EQ(lpath::lexically_normal("."), ".");
    EXPECT_EQ(lpath::lexically_normal("a/b/../c/./d/"), "a/c/d");
    EXPECT_EQ(lpath::lexically_normal("a/.."), ".");
    EXPECT_EQ(lpath::lexically_normal("a/../.."), "..");
    EXPECT_EQ(lpath::lexically_normal("/../.."), "/");
    EXPECT_EQ(lpath::lexically_normal("/a//b/./../c/"), "/a/c");

    EXPECT_EQ(lpath::lexically_relative("/a/b/c", "/a/d"), "../b/c");
    EXPECT_EQ(lpath::lexically_relative("/a/b", "/a/b"), ".");
    EXPECT_EQ(lpath::lexically_relative("/a/b/c", "/a/b"), "c");
    EXPECT_EQ(lpath::lexically_relative("/a/b", "a/b"), "");
    EXPECT_EQ(lpath::lexically_relative("a", "../.."), "");

    EXPECT_EQ(lpath::join("/a/b", "c"), "/a/b/c");
    EXPECT_EQ(lpath::join("/a/b/", "c"), "/a/b/c");
    EXPECT_EQ(lpath::join("/a/b", ""), "/a/b");
    EXPECT_EQ(lpath::join("", "c"), "c");
    EXPECT_EQ(lpath::join("a", "b", "c"), "a/b/c");

    const loia::Array<loia::StrView, 4> parts = {"/root", "sub", "", "leaf.txt"};
    EXPECT_EQ(lpath::join(loia::Span<const loia::StrView>(parts)), "/root/sub/leaf.txt");
    EXPECT_EQ(lpath::join(loia::Span<const loia::StrView>{}), "");
    const loia::Array<loia::StrView, 1> single = {"only"};
    EXPECT_EQ(lpath::join(loia::Span<const loia::StrView>(single)), "only");

#if defined(_WIN32)
    EXPECT_EQ(lpath::to_generic("C:\\a\\b\\c"), "C:/a/b/c");
    EXPECT_TRUE(lpath::is_absolute("C:/foo"));
    EXPECT_TRUE(lpath::is_absolute("C:\\foo"));
    EXPECT_TRUE(lpath::is_absolute("//server/share"));
    EXPECT_TRUE(lpath::is_absolute("//server/share/file"));
    EXPECT_FALSE(lpath::is_absolute("//server"));
    EXPECT_FALSE(lpath::is_absolute("/foo"));
    EXPECT_FALSE(lpath::is_absolute("C:foo"));

    EXPECT_TRUE(lpath::has_root_name("C:foo"));
    EXPECT_TRUE(lpath::has_root_name("//server/share/x"));
    EXPECT_FALSE(lpath::has_root_name("/foo"));
    EXPECT_TRUE(lpath::has_root_directory("C:/foo"));
    EXPECT_TRUE(lpath::has_root_directory("/foo"));
    EXPECT_FALSE(lpath::has_root_directory("C:foo"));

    EXPECT_EQ(lpath::join("C:/a", "/b"), "C:/b");
    EXPECT_EQ(lpath::join("C:", "foo"), "C:foo");
    EXPECT_EQ(lpath::join("C:/a", "D:/b"), "D:/b");

    EXPECT_EQ(lpath::parent("C:/a"), "C:/");
    EXPECT_EQ(lpath::parent("C:/"), "C:/");
    EXPECT_EQ(lpath::parent("C:a"), "C:");
    EXPECT_EQ(lpath::parent("C:"), "C:");
    EXPECT_EQ(lpath::parent("//server/share/a"), "//server/share/");
    EXPECT_EQ(lpath::parent("//server/share/"), "//server/share/");
    EXPECT_EQ(lpath::parent("//server/share"), "//server/share");
    EXPECT_EQ(lpath::filename("C:/"), "");
    EXPECT_EQ(lpath::filename("C:\\foo\\bar\\"), "");
    EXPECT_EQ(lpath::filename("//server/share"), "");
    EXPECT_EQ(lpath::filename("//server/share/"), "");

    EXPECT_EQ(lpath::lexically_normal("C:\\a\\b\\..\\c\\"), "C:/a/c");
    EXPECT_EQ(lpath::lexically_normal("C:\\..\\.."), "C:/");
    EXPECT_EQ(lpath::lexically_normal("\\\\server\\share\\a\\..\\b"), "//server/share/b");
    EXPECT_EQ(lpath::lexically_normal("\\\\server\\share\\..\\.."), "//server/share");
    EXPECT_EQ(lpath::lexically_relative("//server/share/a/b", "//server/share"), "a/b");
    EXPECT_EQ(lpath::lexically_relative("//server/share1/a", "//server/share2/a"), "");

    EXPECT_TRUE(lpath::equal("C:/Foo/Bar", "c:\\foo\\bar"));
    EXPECT_TRUE(lpath::equal("//SERVER/SHARE", "//server/share/"));
    EXPECT_FALSE(lpath::equal("C:/Foo", "C:/Bar"));
    EXPECT_TRUE(lpath::is_prefix("C:/Foo", "c:/foo/bar/baz"));
    EXPECT_FALSE(lpath::is_prefix("C:/Foo", "c:/foobar"));
    EXPECT_TRUE(lpath::is_prefix("//server/share", "//server/share/a/b"));
    EXPECT_FALSE(lpath::is_prefix("//server/share", "//server/share2/a"));
#else
    EXPECT_TRUE(lpath::is_absolute("/foo"));
    EXPECT_FALSE(lpath::is_absolute("foo"));
    EXPECT_FALSE(lpath::has_root_name("/foo"));
    EXPECT_TRUE(lpath::has_root_directory("/foo"));
    EXPECT_FALSE(lpath::has_root_directory("foo"));
    EXPECT_TRUE(lpath::equal("/foo/bar", "/foo//bar/"));
    EXPECT_FALSE(lpath::equal("/Foo", "/foo"));
    EXPECT_TRUE(lpath::is_prefix("/foo", "/foo/bar"));
    EXPECT_FALSE(lpath::is_prefix("/foo", "/foobar"));
#endif
}

#if defined(_WIN32)
TEST(LoiaFs, WindowsWideConversionsAndLongPaths) {
    // Default-constructed WideString is empty and safely NUL-terminated.
    {
        lfs::WideString empty_default;
        EXPECT_TRUE(empty_default.empty());
        EXPECT_EQ(empty_default.size(), 0u);
        EXPECT_EQ(empty_default.c_str()[0], L'\0');
        EXPECT_EQ(empty_default.data()[0], L'\0');
        EXPECT_TRUE(empty_default.view().empty());
        EXPECT_EQ(empty_default.begin(), empty_default.end());
    }

    const loia::String utf8 = "C:/dir/\xE9\x9F\xB3\xF0\x9D\x84\x9E/test.dat";
    auto w = lfs::to_wide(utf8);
    ASSERT_TRUE(w.is_ok()) << w.error().message.c_str();
    ASSERT_FALSE(w->empty());
    EXPECT_EQ(w->back(), L't');
    EXPECT_EQ((*w)[0], L'C');
    EXPECT_EQ(w->c_str()[w->size()], L'\0');
    EXPECT_EQ(static_cast<loia::usize>(w->end() - w->begin()), w->size());

    auto back = lfs::from_wide(w->view());
    ASSERT_TRUE(back.is_ok()) << back.error().message.c_str();
    EXPECT_EQ(*back, utf8);

    auto back_z = lfs::from_wide_z(w->c_str());
    ASSERT_TRUE(back_z.is_ok()) << back_z.error().message.c_str();
    EXPECT_EQ(*back_z, utf8);

    // Empty and null handling.
    auto empty_w = lfs::to_wide("");
    ASSERT_TRUE(empty_w.is_ok());
    EXPECT_TRUE(empty_w->empty());
    EXPECT_EQ(empty_w->size(), 0u);
    EXPECT_EQ(empty_w->c_str()[0], L'\0');
    auto empty_roundtrip = lfs::from_wide(empty_w->view());
    ASSERT_TRUE(empty_roundtrip.is_ok());
    EXPECT_TRUE(empty_roundtrip->empty());
    auto empty_back = lfs::from_wide_z(nullptr);
    ASSERT_TRUE(empty_back.is_ok());
    EXPECT_TRUE(empty_back->empty());

    // Embedded NUL and invalid UTF-8 rejected.
    auto nul_u8 = lfs::to_wide(loia::StrView("a\0b", 3));
    ASSERT_TRUE(nul_u8.is_err());
    EXPECT_EQ(nul_u8.error().code, loia::IoErrorCode::InvalidInput);

    auto bad_u8 = lfs::to_wide("\xFF\xFE");
    ASSERT_TRUE(bad_u8.is_err());
    EXPECT_EQ(bad_u8.error().code, loia::IoErrorCode::InvalidUtf8);

    const wchar_t embedded_nul[3] = {L'a', L'\0', L'b'};
    auto nul_wide = lfs::from_wide(loia::Span<const wchar_t>(embedded_nul, 3));
    ASSERT_TRUE(nul_wide.is_err());
    EXPECT_EQ(nul_wide.error().code, loia::IoErrorCode::InvalidInput);

    // Unpaired UTF-16 surrogates rejected with InvalidUtf8.
    const wchar_t bad_high[4] = {L'a', static_cast<wchar_t>(0xD800), L'b', L'\0'};
    const wchar_t bad_low[4] = {L'a', static_cast<wchar_t>(0xDC00), L'b', L'\0'};
    auto r1 = lfs::from_wide(loia::Span<const wchar_t>(bad_high, 3));
    ASSERT_TRUE(r1.is_err());
    EXPECT_EQ(r1.error().code, loia::IoErrorCode::InvalidUtf8);
    auto r2 = lfs::from_wide_z(bad_low);
    ASSERT_TRUE(r2.is_err());
    EXPECT_EQ(r2.error().code, loia::IoErrorCode::InvalidUtf8);

    // Short path converts '/' -> '\\' without adding '\\?\\'.
    auto native_short = lfs::to_native_wide("C:/a/b/c.txt");
    ASSERT_TRUE(native_short.is_ok()) << native_short.error().message.c_str();
    EXPECT_TRUE(wide_eq(*native_short, L"C:\\a\\b\\c.txt"));

    // 247 vs 248 code-unit boundary for extended-length '\\?\\' prefixing.
    const loia::String len247 = "C:/" + loia::String::repeated('a', 244);
    ASSERT_EQ(len247.size(), 247u);
    auto native_247 = lfs::to_native_wide(len247);
    ASSERT_TRUE(native_247.is_ok()) << native_247.error().message.c_str();
    EXPECT_EQ(native_247->size(), 247u);
    EXPECT_TRUE(wide_starts_with(*native_247, L"C:\\"));
    EXPECT_FALSE(wide_starts_with(*native_247, L"\\\\?\\"));

    const loia::String len248 = "C:/" + loia::String::repeated('a', 245);
    ASSERT_EQ(len248.size(), 248u);
    auto native_248 = lfs::to_native_wide(len248);
    ASSERT_TRUE(native_248.is_ok()) << native_248.error().message.c_str();
    EXPECT_TRUE(wide_starts_with(*native_248, L"\\\\?\\C:\\"));
    EXPECT_EQ(native_248->size(), 252u);

    // to_native_wide normalizes long paths before adding \\?\ and preserves explicit device paths.
    const loia::String long_seg = loia::String::repeated('a', 130);
    const loia::String long_drive = "C:/" + long_seg + "/skip/../" + long_seg + "//file.txt";
    auto native_drive = lfs::to_native_wide(long_drive);
    ASSERT_TRUE(native_drive.is_ok()) << native_drive.error().message.c_str();
    EXPECT_TRUE(wide_starts_with(*native_drive, L"\\\\?\\C:\\"));
    EXPECT_FALSE(wide_contains(*native_drive, L".."));
    EXPECT_FALSE(wide_contains(*native_drive, L"skip"));
    EXPECT_FALSE(wide_contains(*native_drive, L"/"));

    const loia::String long_unc = "//server/share/" + long_seg + "/skip/../" + long_seg + "/file.txt";
    auto native_unc = lfs::to_native_wide(long_unc);
    ASSERT_TRUE(native_unc.is_ok()) << native_unc.error().message.c_str();
    EXPECT_TRUE(wide_starts_with(*native_unc, L"\\\\?\\UNC\\server\\share\\"));
    EXPECT_FALSE(wide_contains(*native_unc, L".."));
    EXPECT_FALSE(wide_contains(*native_unc, L"skip"));

    const loia::String verbatim = R"(\\?\C:\keep\..\verbatim)";
    auto native_verbatim = lfs::to_native_wide(verbatim);
    ASSERT_TRUE(native_verbatim.is_ok()) << native_verbatim.error().message.c_str();
    EXPECT_TRUE(wide_eq(*native_verbatim, L"\\\\?\\C:\\keep\\..\\verbatim"));

    const loia::String device = R"(\\.\NUL)";
    auto native_device = lfs::to_native_wide(device);
    ASSERT_TRUE(native_device.is_ok()) << native_device.error().message.c_str();
    EXPECT_TRUE(wide_eq(*native_device, L"\\\\.\\NUL"));
}
#endif

TEST(LoiaFs, FileAllModesSeekTellSyncCloseAndMove) {
    TempDir root;
    ASSERT_TRUE(root.ok()) << root.error.c_str();
    const loia::String path = lpath::join(root.path, "stream.bin");

    // Default-constructed File is closed and rejects I/O cleanly.
    {
        lfs::File closed;
        EXPECT_FALSE(closed.is_open());
        EXPECT_FALSE(static_cast<bool>(closed));
        loia::Array<loia::u8, 4> buf{};
        EXPECT_EQ(closed.read(buf).error().code, loia::IoErrorCode::InvalidInput);
        EXPECT_EQ(closed.read_full(buf).error().code, loia::IoErrorCode::InvalidInput);
        EXPECT_EQ(closed.write_all(buf).error().code, loia::IoErrorCode::InvalidInput);
        EXPECT_EQ(closed.seek(0).error().code, loia::IoErrorCode::InvalidInput);
        EXPECT_EQ(closed.tell().error().code, loia::IoErrorCode::InvalidInput);
        EXPECT_EQ(closed.size().error().code, loia::IoErrorCode::InvalidInput);
        EXPECT_EQ(closed.flush().error().code, loia::IoErrorCode::InvalidInput);
        EXPECT_EQ(closed.sync_data().error().code, loia::IoErrorCode::InvalidInput);
        EXPECT_TRUE(closed.close().is_ok()); // idempotent
    }

    // CreateNew creates a fresh file; a second CreateNew fails with AlreadyExists.
    {
        auto f = lfs::File::open(path, lfs::OpenMode::CreateNew);
        ASSERT_TRUE(f.is_ok()) << f.error().message.c_str();
        EXPECT_TRUE(f->is_open());
        EXPECT_TRUE(static_cast<bool>(*f));

        auto dup = lfs::File::open(path, lfs::OpenMode::CreateNew);
        ASSERT_TRUE(dup.is_err());
        EXPECT_EQ(dup.error().code, loia::IoErrorCode::AlreadyExists);

        const loia::Array<loia::u8, 6> initial = {loia::u8{1}, loia::u8{2}, loia::u8{3}, loia::u8{4}, loia::u8{5}, loia::u8{6}};
        ASSERT_TRUE(f->write_all(initial).is_ok());
        EXPECT_EQ(f->tell().value_or(0), 6u);
        EXPECT_EQ(f->size().value_or(0), 6u);
        ASSERT_TRUE(f->seek(2).is_ok());
        EXPECT_EQ(f->tell().value_or(0), 2u);
        const loia::Array<loia::u8, 2> patch = {loia::u8{99}, loia::u8{100}};
        ASSERT_TRUE(f->write_all(patch).is_ok());
        ASSERT_TRUE(f->flush().is_ok());
        ASSERT_TRUE(f->sync_data().is_ok());

        // Move construction and move assignment transfer ownership cleanly.
        lfs::File moved_ctor = loia::move(*f);
        EXPECT_FALSE(f->is_open());
        EXPECT_TRUE(moved_ctor.is_open());

        lfs::File moved_assign;
        moved_assign = loia::move(moved_ctor);
        EXPECT_FALSE(moved_ctor.is_open());
        EXPECT_TRUE(moved_assign.is_open());

        ASSERT_TRUE(moved_assign.close().is_ok());
        EXPECT_FALSE(moved_assign.is_open());
        ASSERT_TRUE(moved_assign.close().is_ok()); // idempotent
    }

    // WriteAppend appends without truncating existing bytes.
    {
        auto f = lfs::File::open(path, lfs::OpenMode::WriteAppend);
        ASSERT_TRUE(f.is_ok()) << f.error().message.c_str();
        const loia::Array<loia::u8, 2> tail = {loia::u8{7}, loia::u8{8}};
        ASSERT_TRUE(f->write_all(tail).is_ok());
        EXPECT_EQ(f->size().value_or(0), 8u);
        ASSERT_TRUE(f->sync_data().is_ok());
        ASSERT_TRUE(f->close().is_ok());
    }

    // Read & read_full & size verify exact bytes after patch + append.
    {
        auto f = lfs::File::open(path, lfs::OpenMode::Read);
        ASSERT_TRUE(f.is_ok()) << f.error().message.c_str();
        auto fsz = f->size();
        ASSERT_TRUE(fsz.is_ok()) << fsz.error().message.c_str();
        EXPECT_EQ(*fsz, 8u);

        loia::Array<loia::u8, 3> head{};
        auto n1 = f->read_full(head);
        ASSERT_TRUE(n1.is_ok()) << n1.error().message.c_str();
        ASSERT_EQ(*n1, 3u);
        EXPECT_EQ(head[0], loia::u8{1});
        EXPECT_EQ(head[1], loia::u8{2});
        EXPECT_EQ(head[2], loia::u8{99});

        loia::Array<loia::u8, 10> rest{};
        auto n2 = f->read_full(rest);
        ASSERT_TRUE(n2.is_ok()) << n2.error().message.c_str();
        ASSERT_EQ(*n2, 5u);
        EXPECT_EQ(rest[0], loia::u8{100});
        EXPECT_EQ(rest[1], loia::u8{5});
        EXPECT_EQ(rest[2], loia::u8{6});
        EXPECT_EQ(rest[3], loia::u8{7});
        EXPECT_EQ(rest[4], loia::u8{8});

        auto n3 = f->read_full(head);
        ASSERT_TRUE(n3.is_ok());
        EXPECT_EQ(*n3, 0u);

        // Single-read loop from beginning.
        ASSERT_TRUE(f->seek(0).is_ok());
        loia::Array<loia::u8, 3> buf{};
        loia::Vec<loia::u8> all;
        for (;;) {
            auto n = f->read(buf);
            ASSERT_TRUE(n.is_ok()) << n.error().message.c_str();
            if (*n == 0) break;
            all.append_range(loia::Span<const loia::u8>(buf.data(), *n));
        }
        ASSERT_EQ(all.size(), 8u);
        EXPECT_EQ(all[0], loia::u8{1});
        EXPECT_EQ(all[2], loia::u8{99});
        EXPECT_EQ(all[7], loia::u8{8});
    }

    // WriteTruncate overwrites from zero length.
    {
        auto f = lfs::File::open(path, lfs::OpenMode::WriteTruncate);
        ASSERT_TRUE(f.is_ok()) << f.error().message.c_str();
        const loia::Array<loia::u8, 2> small = {loia::u8{42}, loia::u8{43}};
        ASSERT_TRUE(f->write_all(small).is_ok());
        EXPECT_EQ(f->size().value_or(0), 2u);
        ASSERT_TRUE(f->close().is_ok());
    }
    auto bytes = lfs::read_file_bytes(path);
    ASSERT_TRUE(bytes.is_ok()) << bytes.error().message.c_str();
    ASSERT_EQ(bytes->size(), 2u);
    EXPECT_EQ((*bytes)[0], loia::u8{42});
    EXPECT_EQ((*bytes)[1], loia::u8{43});

    // Missing file open fails with NotFound; NUL / empty path fails with InvalidInput.
    auto missing = lfs::File::open(lpath::join(root.path, "nope.bin"), lfs::OpenMode::Read);
    ASSERT_TRUE(missing.is_err());
    EXPECT_EQ(missing.error().code, loia::IoErrorCode::NotFound);
    EXPECT_EQ(lfs::File::open("", lfs::OpenMode::Read).error().code, loia::IoErrorCode::InvalidInput);
    EXPECT_EQ(lfs::File::open(loia::StrView("a\0b", 3), lfs::OpenMode::Read).error().code, loia::IoErrorCode::InvalidInput);
}

TEST(LoiaFs, WholeFileHelpersMaxBytesAndAtomicWrite) {
    TempDir root;
    ASSERT_TRUE(root.ok()) << root.error.c_str();
    const loia::String target = lpath::join(root.path, "atomic-\xC3\xA9.bin");

    // Atomic create of new file.
    const loia::String v1("first\0payload\xFF", 14);
    ASSERT_TRUE(lfs::write_file_atomic(target, v1.view().as_bytes()).is_ok());
    auto r1 = lfs::read_file_string(target);
    ASSERT_TRUE(r1.is_ok()) << r1.error().message.c_str();
    EXPECT_EQ(*r1, v1);

#if !defined(_WIN32)
    // New POSIX atomic file is created with restrictive 0600 permissions.
    auto st_new = lfs::status(target);
    ASSERT_TRUE(st_new.is_ok());
    EXPECT_EQ(st_new->perms, 0600u);
#endif

    // Atomic overwrite replaces existing file and leaves no stray temp files.
    const loia::String v2("second-version");
    ASSERT_TRUE(lfs::write_file_atomic(target, v2.view().as_bytes()).is_ok());
    auto r2 = lfs::read_file_string(target);
    ASSERT_TRUE(r2.is_ok()) << r2.error().message.c_str();
    EXPECT_EQ(*r2, v2);

#if !defined(_WIN32)
    // Overwriting an existing regular file preserves its mode bits without widening.
    ASSERT_EQ(::chmod(target.c_str(), 0640u), 0);
    const loia::String v3("third-version-with-mode");
    ASSERT_TRUE(lfs::write_file_atomic(target, v3.view().as_bytes()).is_ok());
    auto st_preserved = lfs::status(target);
    ASSERT_TRUE(st_preserved.is_ok());
    EXPECT_EQ(st_preserved->perms, 0640u);
    ASSERT_TRUE(lfs::write_file_atomic(target, v2.view().as_bytes()).is_ok());
#endif

    auto entries = lfs::list_directory(root.path);
    ASSERT_TRUE(entries.is_ok()) << entries.error().message.c_str();
    EXPECT_EQ(entries->size(), 1u);

    // max_bytes exact boundary succeeds; smaller limit fails with FileTooLarge.
    auto exact_str = lfs::read_file_string(target, v2.size());
    ASSERT_TRUE(exact_str.is_ok());
    EXPECT_EQ(*exact_str, v2);
    auto over_str = lfs::read_file_string(target, v2.size() - 1);
    ASSERT_TRUE(over_str.is_err());
    EXPECT_EQ(over_str.error().code, loia::IoErrorCode::FileTooLarge);

    auto exact_bytes = lfs::read_file_bytes(target, v2.size());
    ASSERT_TRUE(exact_bytes.is_ok());
    EXPECT_EQ(exact_bytes->size(), v2.size());
    auto over_bytes = lfs::read_file_bytes(target, 0);
    ASSERT_TRUE(over_bytes.is_err());
    EXPECT_EQ(over_bytes.error().code, loia::IoErrorCode::FileTooLarge);

    // Empty file with max_bytes == 0 succeeds.
    const loia::String empty_path = lpath::join(root.path, "empty.bin");
    ASSERT_TRUE(lfs::write_file_bytes(empty_path, {}).is_ok());
    auto empty_res = lfs::read_file_bytes(empty_path, 0);
    ASSERT_TRUE(empty_res.is_ok());
    EXPECT_TRUE(empty_res->empty());

    // Atomic write into nonexistent parent directory fails without leaving temp files.
    const loia::String bad_target = lpath::join(root.path, "missing_dir", "out.bin");
    auto bad_atomic = lfs::write_file_atomic(bad_target, v2.view().as_bytes());
    ASSERT_TRUE(bad_atomic.is_err());
    EXPECT_EQ(bad_atomic.error().code, loia::IoErrorCode::NotFound);

    // Atomic write over an existing directory fails cleanly and leaves no stray temp files in parent.
    const loia::String existing_dir = lpath::join(root.path, "subdir");
    ASSERT_TRUE(lfs::create_directory(existing_dir).is_ok());
    auto over_dir = lfs::write_file_atomic(existing_dir, v2.view().as_bytes());
    ASSERT_TRUE(over_dir.is_err());
    auto entries_after_err = lfs::list_directory(root.path);
    ASSERT_TRUE(entries_after_err.is_ok()) << entries_after_err.error().message.c_str();
    EXPECT_EQ(entries_after_err->size(), 3u); // target + empty.bin + subdir (no stray temp file)

    // Atomic write to directory-like trailing slash fails with InvalidInput.
    auto bad_slash = lfs::write_file_atomic(root.path + "/", v2.view().as_bytes());
    ASSERT_TRUE(bad_slash.is_err());
    EXPECT_EQ(bad_slash.error().code, loia::IoErrorCode::InvalidInput);
}

TEST(LoiaFs, UnicodeDirectoriesMetadataAndMutations) {
    TempDir root;
    ASSERT_TRUE(root.ok()) << root.error.c_str();
    const loia::String sub = lpath::join(root.path, "dir-\xE9\x9F\xB3\xE6\xA5\xBD", "nested-\xF0\x9D\x84\x9E");
    auto created = lfs::create_directories(sub);
    ASSERT_TRUE(created.is_ok()) << created.error().message.c_str();
    EXPECT_TRUE(*created);
    EXPECT_TRUE(lfs::is_directory(sub));
    EXPECT_FALSE(lfs::is_regular_file(sub));

    auto is_empty = lfs::is_empty_directory(sub);
    ASSERT_TRUE(is_empty.is_ok());
    EXPECT_TRUE(*is_empty);

    // Second create_directory / create_directories returns false for existing directory.
    auto dup = lfs::create_directory(sub);
    ASSERT_TRUE(dup.is_ok()) << dup.error().message.c_str();
    EXPECT_FALSE(*dup);
    auto dup_rec = lfs::create_directories(sub);
    ASSERT_TRUE(dup_rec.is_ok()) << dup_rec.error().message.c_str();
    EXPECT_FALSE(*dup_rec);

    const loia::String file_path = lpath::join(sub, "data-\xC3\xA9-\xF0\x9F\x8E\xBC.bin");
    const loia::String payload("hello\0world\xFF", 12);
    ASSERT_TRUE(lfs::write_file_string(file_path, payload).is_ok());
    EXPECT_TRUE(lfs::exists(file_path));
    EXPECT_TRUE(lfs::is_regular_file(file_path));

    auto sz = lfs::file_size(file_path);
    ASSERT_TRUE(sz.is_ok()) << sz.error().message.c_str();
    EXPECT_EQ(*sz, payload.size());

    auto dir_sz = lfs::file_size(sub);
    ASSERT_TRUE(dir_sz.is_err());
    EXPECT_EQ(dir_sz.error().code, loia::IoErrorCode::IsADirectory);

    // Missing status returns FileType::NotFound (not an error).
    auto missing = lfs::status(lpath::join(sub, "does-not-exist"));
    ASSERT_TRUE(missing.is_ok()) << missing.error().message.c_str();
    EXPECT_EQ(missing->type, lfs::FileType::NotFound);
    EXPECT_FALSE(missing->exists());

    // create_directory / create_directories over regular file fails.
    auto over_file = lfs::create_directory(file_path);
    ASSERT_TRUE(over_file.is_err());
    EXPECT_EQ(over_file.error().code, loia::IoErrorCode::AlreadyExists);

    auto mkdirs_over_file = lfs::create_directories(file_path);
    ASSERT_TRUE(mkdirs_over_file.is_err());
    EXPECT_EQ(mkdirs_over_file.error().code, loia::IoErrorCode::AlreadyExists);

    auto mkdirs_under_file = lfs::create_directories(lpath::join(file_path, "child"));
    ASSERT_TRUE(mkdirs_under_file.is_err());
#if defined(_WIN32)
    EXPECT_EQ(mkdirs_under_file.error().code, loia::IoErrorCode::AlreadyExists);
#else
    EXPECT_EQ(mkdirs_under_file.error().code, loia::IoErrorCode::NotADirectory);
#endif

    // remove on non-empty directory fails with DirectoryNotEmpty.
    auto rm_nonempty = lfs::remove(sub);
    ASSERT_TRUE(rm_nonempty.is_err());
    EXPECT_EQ(rm_nonempty.error().code, loia::IoErrorCode::DirectoryNotEmpty);

    // last_write_time_sec & available_space succeed.
    auto mtime = lfs::last_write_time_sec(file_path);
    ASSERT_TRUE(mtime.is_ok()) << mtime.error().message.c_str();
    EXPECT_GT(*mtime, 1500000000);
    auto space_file = lfs::available_space(file_path);
    ASSERT_TRUE(space_file.is_ok()) << space_file.error().message.c_str();
    EXPECT_GT(*space_file, 0u);
    auto space_dir = lfs::available_space(sub);
    ASSERT_TRUE(space_dir.is_ok()) << space_dir.error().message.c_str();
    EXPECT_GT(*space_dir, 0u);

    // copy_file with overwrite=false rejects existing destination; overwrite=true succeeds.
    const loia::String copy_path = lpath::join(sub, "copy.bin");
    ASSERT_TRUE(lfs::copy_file(file_path, copy_path, false).is_ok());
    auto dup_copy = lfs::copy_file(file_path, copy_path, false);
    ASSERT_TRUE(dup_copy.is_err());
    EXPECT_EQ(dup_copy.error().code, loia::IoErrorCode::AlreadyExists);
    ASSERT_TRUE(lfs::copy_file(file_path, copy_path, true).is_ok());

    // resize_file truncates and extends.
    ASSERT_TRUE(lfs::resize_file(copy_path, 5).is_ok());
    EXPECT_EQ(lfs::file_size(copy_path).value_or(0), 5u);
    ASSERT_TRUE(lfs::resize_file(copy_path, 32).is_ok());
    EXPECT_EQ(lfs::file_size(copy_path).value_or(0), 32u);

    // list_directory and is_empty_directory.
    auto non_empty = lfs::is_empty_directory(sub);
    ASSERT_TRUE(non_empty.is_ok());
    EXPECT_FALSE(*non_empty);
    auto entries = lfs::list_directory(sub);
    ASSERT_TRUE(entries.is_ok()) << entries.error().message.c_str();
    EXPECT_EQ(entries->size(), 2u);
    for (const auto &entry : *entries) {
        EXPECT_EQ(entry.symlink_type, lfs::FileType::Regular);
        EXPECT_TRUE(lpath::is_prefix(sub, entry.path));
    }

    // rename moves and overwrites an existing destination.
    const loia::String moved_path = lpath::join(sub, "moved.bin");
    ASSERT_TRUE(lfs::rename(copy_path, moved_path).is_ok());
    EXPECT_FALSE(lfs::exists(copy_path));
    EXPECT_TRUE(lfs::is_regular_file(moved_path));

    const loia::String overwrite_src = lpath::join(sub, "replace_src.bin");
    ASSERT_TRUE(lfs::write_file_string(overwrite_src, "replacement-data").is_ok());
    ASSERT_TRUE(lfs::rename(overwrite_src, moved_path).is_ok());
    EXPECT_FALSE(lfs::exists(overwrite_src));
    auto replaced_content = lfs::read_file_string(moved_path);
    ASSERT_TRUE(replaced_content.is_ok()) << replaced_content.error().message.c_str();
    EXPECT_EQ(*replaced_content, "replacement-data");

    // Read-only toggle & set_permissions_all.
    ASSERT_TRUE(lfs::set_read_only(moved_path, true).is_ok());
    auto ro_st = lfs::status(moved_path);
    ASSERT_TRUE(ro_st.is_ok());
    EXPECT_FALSE(ro_st->is_writable_perm());
    ASSERT_TRUE(lfs::set_read_only(moved_path, false).is_ok());
    auto rw_st = lfs::status(moved_path);
    ASSERT_TRUE(rw_st.is_ok());
    EXPECT_TRUE(rw_st->is_writable_perm());
    ASSERT_TRUE(lfs::set_permissions_all(moved_path).is_ok());
    auto all_st = lfs::status(moved_path);
    ASSERT_TRUE(all_st.is_ok());
    EXPECT_TRUE(all_st->is_writable_perm());

    // remove returns true on existing, false on missing.
    auto removed = lfs::remove(moved_path);
    ASSERT_TRUE(removed.is_ok());
    EXPECT_TRUE(*removed);
    auto removed_again = lfs::remove(moved_path);
    ASSERT_TRUE(removed_again.is_ok());
    EXPECT_FALSE(*removed_again);

    // remove_all on missing returns 0; on tree removes all entries.
    auto missing_rm = lfs::remove_all(lpath::join(root.path, "never-existed"));
    ASSERT_TRUE(missing_rm.is_ok());
    EXPECT_EQ(*missing_rm, 0u);
    auto tree_rm = lfs::remove_all(lpath::join(root.path, "dir-\xE9\x9F\xB3\xE6\xA5\xBD"));
    ASSERT_TRUE(tree_rm.is_ok()) << tree_rm.error().message.c_str();
    EXPECT_EQ(*tree_rm, 3u); // outer dir + nested dir + 1 remaining file
    EXPECT_FALSE(lfs::exists(sub));
}

TEST(LoiaFs, PathResolutionCurrentTempAbsoluteCanonicalRelative) {
    auto cwd = lfs::current_path();
    ASSERT_TRUE(cwd.is_ok()) << cwd.error().message.c_str();
    EXPECT_TRUE(lpath::is_absolute(*cwd));
    EXPECT_TRUE(lfs::is_directory(*cwd));

    auto tmp = lfs::temp_directory_path();
    ASSERT_TRUE(tmp.is_ok()) << tmp.error().message.c_str();
    EXPECT_TRUE(lpath::is_absolute(*tmp));
    EXPECT_TRUE(lfs::is_directory(*tmp));

    auto abs_rel = lfs::absolute("some/relative/file.txt");
    ASSERT_TRUE(abs_rel.is_ok()) << abs_rel.error().message.c_str();
    EXPECT_TRUE(lpath::is_absolute(*abs_rel));

    TempDir root;
    ASSERT_TRUE(root.ok()) << root.error.c_str();
    const loia::String sub = lpath::join(root.path, "alpha", "beta");
    ASSERT_TRUE(lfs::create_directories(sub).is_ok());

    auto canon_root = lfs::canonical(root.path);
    ASSERT_TRUE(canon_root.is_ok()) << canon_root.error().message.c_str();
    EXPECT_TRUE(lpath::is_absolute(*canon_root));

    const loia::String messy = lpath::join(root.path, "alpha/./beta/../beta");
    auto canon_sub = lfs::canonical(messy);
    ASSERT_TRUE(canon_sub.is_ok()) << canon_sub.error().message.c_str();
    EXPECT_EQ(*canon_sub, lpath::join(*canon_root, "alpha", "beta"));

    auto canon_missing = lfs::canonical(lpath::join(root.path, "no-such-entry"));
    ASSERT_TRUE(canon_missing.is_err());
    EXPECT_EQ(canon_missing.error().code, loia::IoErrorCode::NotFound);

    // Missing tail preserves normalized suffix over canonicalized existing prefix.
    const loia::String missing = lpath::join(root.path, "alpha/missing/../target.dat");
    auto weak = lfs::weakly_canonical(missing);
    ASSERT_TRUE(weak.is_ok()) << weak.error().message.c_str();
    EXPECT_EQ(*weak, lpath::join(*canon_root, "alpha", "target.dat"));

    auto rel = lfs::relative(missing, sub);
    ASSERT_TRUE(rel.is_ok()) << rel.error().message.c_str();
    EXPECT_EQ(*rel, "../target.dat");
}

TEST(LoiaFs, SymlinksAndRemoveAllDoesNotTraverseTarget) {
    TempDir root;
    ASSERT_TRUE(root.ok()) << root.error.c_str();
    const loia::String target_dir = lpath::join(root.path, "real_dir");
    const loia::String sentinel = lpath::join(target_dir, "keep.txt");
    ASSERT_TRUE(lfs::create_directory(target_dir).is_ok());
    ASSERT_TRUE(lfs::write_file_string(sentinel, "precious").is_ok());

    const loia::String link_parent = lpath::join(root.path, "holder");
    ASSERT_TRUE(lfs::create_directory(link_parent).is_ok());
    const loia::String link_path = lpath::join(link_parent, "dir_link");

    auto linked = lfs::create_symlink(target_dir, link_path, true);
    if (linked.is_err()) {
        // Unprivileged Windows environments without Developer Mode may disallow symlink creation.
        GTEST_SKIP() << "symlink creation unavailable: " << linked.error().message.c_str();
    }

    EXPECT_TRUE(lfs::is_symlink(link_path));
    auto lst = lfs::symlink_status(link_path);
    ASSERT_TRUE(lst.is_ok());
    EXPECT_EQ(lst->type, lfs::FileType::Symlink);
    auto fst = lfs::status(link_path);
    ASSERT_TRUE(fst.is_ok());
    EXPECT_EQ(fst->type, lfs::FileType::Directory);

    auto target_read = lfs::read_symlink(link_path);
    ASSERT_TRUE(target_read.is_ok()) << target_read.error().message.c_str();
    EXPECT_FALSE(target_read->empty());

    // Trailing separator on directory symlink must still be recognized as a symlink and never descend into target_dir.
    const loia::String link_with_slash = link_path + "/";
    EXPECT_TRUE(lfs::is_symlink(link_with_slash));
    auto lst_slash = lfs::symlink_status(link_with_slash);
    ASSERT_TRUE(lst_slash.is_ok()) << lst_slash.error().message.c_str();
    EXPECT_EQ(lst_slash->type, lfs::FileType::Symlink);
    auto target_read_slash = lfs::read_symlink(link_with_slash);
    ASSERT_TRUE(target_read_slash.is_ok()) << target_read_slash.error().message.c_str();

    auto removed_slash = lfs::remove_all(link_with_slash);
    ASSERT_TRUE(removed_slash.is_ok()) << removed_slash.error().message.c_str();
    EXPECT_EQ(*removed_slash, 1u);
    EXPECT_FALSE(lfs::exists(link_path));
    EXPECT_TRUE(lfs::is_regular_file(sentinel));
    EXPECT_EQ(lfs::read_file_string(sentinel).value_or(loia::String("")), "precious");

    // Same invariant for direct remove(".../dir_link/") and remove_all on parent directory.
    ASSERT_TRUE(lfs::create_symlink(target_dir, link_path, true).is_ok());
    auto removed_single = lfs::remove(link_with_slash);
    ASSERT_TRUE(removed_single.is_ok()) << removed_single.error().message.c_str();
    EXPECT_TRUE(*removed_single);
    EXPECT_FALSE(lfs::exists(link_path));
    EXPECT_TRUE(lfs::is_regular_file(sentinel));

    ASSERT_TRUE(lfs::create_symlink(target_dir, link_path, true).is_ok());
    auto removed = lfs::remove_all(link_parent);
    ASSERT_TRUE(removed.is_ok()) << removed.error().message.c_str();
    EXPECT_FALSE(lfs::exists(link_parent));
    EXPECT_TRUE(lfs::is_regular_file(sentinel));
}

TEST(LoiaFs, WeaklyCanonicalResolvesSymlinkBeforeDotDot) {
    TempDir root;
    ASSERT_TRUE(root.ok()) << root.error.c_str();
    const loia::String real_dir = lpath::join(root.path, "real");
    const loia::String real_sub = lpath::join(real_dir, "sub");
    ASSERT_TRUE(lfs::create_directories(real_sub).is_ok());
    const loia::String sibling = lpath::join(real_dir, "sibling.txt");
    ASSERT_TRUE(lfs::write_file_string(sibling, "ok").is_ok());

    const loia::String link_path = lpath::join(root.path, "link");
    auto linked = lfs::create_symlink(real_sub, link_path, true);
    if (linked.is_err()) {
        GTEST_SKIP() << "symlink creation unavailable: " << linked.error().message.c_str();
    }

    auto canon_real = lfs::canonical(real_dir);
    ASSERT_TRUE(canon_real.is_ok()) << canon_real.error().message.c_str();

    auto missing = lfs::weakly_canonical(lpath::join(root.path, "link/../missing.txt"));
    ASSERT_TRUE(missing.is_ok()) << missing.error().message.c_str();
    EXPECT_EQ(*missing, lpath::join(*canon_real, "missing.txt"));

    auto existing = lfs::weakly_canonical(lpath::join(root.path, "link/../sibling.txt"));
    ASSERT_TRUE(existing.is_ok()) << existing.error().message.c_str();
    EXPECT_EQ(*existing, lpath::join(*canon_real, "sibling.txt"));
}

TEST(LoiaFs, CopyFileRejectsSelfCopyWithoutTruncating) {
    TempDir root;
    ASSERT_TRUE(root.ok()) << root.error.c_str();
    const loia::String file = lpath::join(root.path, "original.txt");
    ASSERT_TRUE(lfs::write_file_string(file, "keep-intact").is_ok());

    auto self_copy = lfs::copy_file(file, file, true);
    EXPECT_TRUE(self_copy.is_err());
    auto content = lfs::read_file_string(file);
    ASSERT_TRUE(content.is_ok()) << content.error().message.c_str();
    EXPECT_EQ(*content, "keep-intact");

#if !defined(_WIN32)
    const loia::String hardlink = lpath::join(root.path, "hardlink.txt");
    ASSERT_EQ(::link(file.c_str(), hardlink.c_str()), 0);
    auto hardlink_copy = lfs::copy_file(file, hardlink, true);
    EXPECT_TRUE(hardlink_copy.is_err());
    auto after_hardlink = lfs::read_file_string(file);
    ASSERT_TRUE(after_hardlink.is_ok()) << after_hardlink.error().message.c_str();
    EXPECT_EQ(*after_hardlink, "keep-intact");
#endif
}

} // namespace
