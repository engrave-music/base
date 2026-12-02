#include <gtest/gtest.h>
#include <loia/env.h>
#include <loia/io.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdlib>

#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

class EnvVarGuard {
public:
    explicit EnvVarGuard(loia::StrView name) : name_(name), original_(loia::env::get(name)) {}

    ~EnvVarGuard() {
        if (original_.has_value()) {
            const auto res = loia::env::set(name_, original_->view());
            (void) res;
        } else {
            const auto res = loia::env::unset(name_);
            (void) res;
        }
    }

    EnvVarGuard(const EnvVarGuard &) = delete;
    EnvVarGuard &operator=(const EnvVarGuard &) = delete;

private:
    loia::String name_;
    loia::Optional<loia::String> original_;
};

loia::String make_test_var_name(loia::StrView suffix) { return loia::format("LOIA_ENV_TEST_{}_{}", loia::env::current_pid(), suffix); }

#if defined(_WIN32)

template <class Fn>
loia::String capture_std_handle(DWORD handle_id, Fn &&fn) {
    HANDLE read_h = nullptr;
    HANDLE write_h = nullptr;
    EXPECT_NE(CreatePipe(&read_h, &write_h, nullptr, 0), 0);
    if (!read_h || !write_h) {
        if (read_h) CloseHandle(read_h);
        if (write_h) CloseHandle(write_h);
        return {};
    }

    HANDLE orig = GetStdHandle(handle_id);
    EXPECT_NE(SetStdHandle(handle_id, write_h), 0);

    fn();

    SetStdHandle(handle_id, orig);
    CloseHandle(write_h);

    loia::String captured;
    char buf[256];
    DWORD bytes_read = 0;
    while (ReadFile(read_h, buf, sizeof(buf), &bytes_read, nullptr) && bytes_read > 0) {
        captured.append(buf, static_cast<loia::usize>(bytes_read));
    }
    CloseHandle(read_h);
    return captured;
}

#else

template <class Fn>
loia::String capture_fd(int target_fd, Fn &&fn) {
    int fds[2] = {-1, -1};
    EXPECT_EQ(::pipe(fds), 0);
    if (fds[0] < 0 || fds[1] < 0) return {};

    const int saved = ::dup(target_fd);
    EXPECT_GE(saved, 0);
    if (saved < 0) {
        ::close(fds[0]);
        ::close(fds[1]);
        return {};
    }

    EXPECT_EQ(::dup2(fds[1], target_fd), target_fd);
    ::close(fds[1]);

    fn();

    EXPECT_EQ(::dup2(saved, target_fd), target_fd);
    ::close(saved);

    loia::String captured;
    char buf[256];
    for (;;) {
        const ssize_t n = ::read(fds[0], buf, sizeof(buf));
        if (n <= 0) break;
        captured.append(buf, static_cast<loia::usize>(n));
    }
    ::close(fds[0]);
    return captured;
}

#endif

template <class Fn>
loia::String capture_stdout(Fn &&fn) {
#if defined(_WIN32)
    return capture_std_handle(STD_OUTPUT_HANDLE, loia::forward<Fn>(fn));
#else
    return capture_fd(STDOUT_FILENO, loia::forward<Fn>(fn));
#endif
}

template <class Fn>
loia::String capture_stderr(Fn &&fn) {
#if defined(_WIN32)
    return capture_std_handle(STD_ERROR_HANDLE, loia::forward<Fn>(fn));
#else
    return capture_fd(STDERR_FILENO, loia::forward<Fn>(fn));
#endif
}

TEST(EnvTest, MissingVariable) {
    const loia::String name = make_test_var_name("MISSING");
    EnvVarGuard guard(name);
    ASSERT_TRUE(loia::env::unset(name).has_value());

    EXPECT_FALSE(loia::env::has(name));
    EXPECT_FALSE(loia::env::get(name).has_value());
}

TEST(EnvTest, SetGetOverwriteUnsetAscii) {
    const loia::String name = make_test_var_name("ASCII");
    EnvVarGuard guard(name);

    ASSERT_TRUE(loia::env::set(name, "first_value").has_value());
    EXPECT_TRUE(loia::env::has(name));
    const auto v1 = loia::env::get(name);
    ASSERT_TRUE(v1.has_value());
    EXPECT_EQ(*v1, "first_value");

    ASSERT_TRUE(loia::env::set(name, "second_value_123").has_value());
    EXPECT_TRUE(loia::env::has(name));
    const auto v2 = loia::env::get(name);
    ASSERT_TRUE(v2.has_value());
    EXPECT_EQ(*v2, "second_value_123");

    ASSERT_TRUE(loia::env::unset(name).has_value());
    EXPECT_FALSE(loia::env::has(name));
    EXPECT_FALSE(loia::env::get(name).has_value());

    // Unsetting an already-missing variable must succeed.
    EXPECT_TRUE(loia::env::unset(name).has_value());
}

TEST(EnvTest, EmptyValueVsUnset) {
    const loia::String name = make_test_var_name("EMPTY");
    EnvVarGuard guard(name);

    ASSERT_TRUE(loia::env::set(name, "").has_value());
    EXPECT_TRUE(loia::env::has(name));
    const auto val = loia::env::get(name);
    ASSERT_TRUE(val.has_value());
    EXPECT_TRUE(val->empty());
    EXPECT_EQ(*val, "");

    ASSERT_TRUE(loia::env::unset(name).has_value());
    EXPECT_FALSE(loia::env::has(name));
    EXPECT_FALSE(loia::env::get(name).has_value());
}

TEST(EnvTest, Utf8UnicodeValues) {
    const loia::String name = make_test_var_name("UTF8");
    EnvVarGuard guard(name);

    const loia::StrView unicode_val = "caf\xC3\xA9_\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E_\xF0\x9F\x8E\xB5_\xCE\xB1\xCE\xB2\xCE\xB3";
    ASSERT_TRUE(loia::env::set(name, unicode_val).has_value());
    EXPECT_TRUE(loia::env::has(name));
    const auto got = loia::env::get(name);
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(*got, unicode_val);

    // UTF-8 variable name as well.
    const loia::String utf8_name = make_test_var_name("\xCE\xB1\xCE\xB2\xCE\xB3");
    EnvVarGuard utf8_guard(utf8_name);
    ASSERT_TRUE(loia::env::set(utf8_name, unicode_val).has_value());
    EXPECT_TRUE(loia::env::has(utf8_name));
    const auto got2 = loia::env::get(utf8_name);
    ASSERT_TRUE(got2.has_value());
    EXPECT_EQ(*got2, unicode_val);
}

TEST(EnvTest, LongValueOver4KB) {
    const loia::String name = make_test_var_name("LONG");
    EnvVarGuard guard(name);

    const loia::String long_val = loia::String::repeated('A', 8192);
    ASSERT_TRUE(loia::env::set(name, long_val).has_value());
    EXPECT_TRUE(loia::env::has(name));
    const auto got = loia::env::get(name);
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(got->size(), 8192u);
    EXPECT_EQ(*got, long_val);
}

TEST(EnvTest, InvalidNamesAndValues) {
    EXPECT_FALSE(loia::env::has(""));
    EXPECT_FALSE(loia::env::get("").has_value());
    {
        const auto res = loia::env::set("", "val");
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidInput);
    }
    {
        const auto res = loia::env::unset("");
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidInput);
    }

    EXPECT_FALSE(loia::env::has("BAD=NAME"));
    EXPECT_FALSE(loia::env::get("BAD=NAME").has_value());
    {
        const auto res = loia::env::set("BAD=NAME", "val");
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidInput);
    }
    {
        const auto res = loia::env::unset("BAD=NAME");
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidInput);
    }

    const loia::StrView nul_name("BAD\0NAME", 8);
    EXPECT_FALSE(loia::env::has(nul_name));
    EXPECT_FALSE(loia::env::get(nul_name).has_value());
    {
        const auto res = loia::env::set(nul_name, "val");
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidInput);
    }
    {
        const auto res = loia::env::unset(nul_name);
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidInput);
    }

    const loia::String ok_name = make_test_var_name("NUL_VAL");
    EnvVarGuard guard(ok_name);
    const loia::StrView nul_val("v\0w", 3);
    {
        const auto res = loia::env::set(ok_name, nul_val);
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidInput);
    }

#if defined(_WIN32)
    const loia::StrView invalid_utf8("\xFF\xFE", 2);
    EXPECT_FALSE(loia::env::has(invalid_utf8));
    EXPECT_FALSE(loia::env::get(invalid_utf8).has_value());
    {
        const auto res = loia::env::set(ok_name, invalid_utf8);
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidUtf8);
    }
    {
        const auto res = loia::env::set(invalid_utf8, "val");
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidUtf8);
    }
    {
        const auto res = loia::env::unset(invalid_utf8);
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error().code, loia::IoErrorCode::InvalidUtf8);
    }
#endif
}

TEST(EnvTest, ExePathAndCurrentPid) {
    const loia::u64 pid1 = loia::env::current_pid();
    const loia::u64 pid2 = loia::env::current_pid();
    EXPECT_GT(pid1, 0u);
    EXPECT_EQ(pid1, pid2);

    const auto path = loia::env::exe_path();
    ASSERT_TRUE(path.has_value());
    EXPECT_FALSE(path->empty());
    EXPECT_TRUE(path->contains('/'));
    EXPECT_FALSE(path->contains('\\'));
    EXPECT_FALSE(path->find('\0').has_value());
#if defined(_WIN32)
    EXPECT_TRUE(path->ends_with(".exe") || path->ends_with(".EXE"));
#else
    EXPECT_TRUE(path->starts_with('/'));
#endif
}

#if defined(_WIN32)
TEST(EnvTest, WindowsCrtGetenvInterop) {
    const loia::String name = make_test_var_name("CRT_INTEROP");
    EnvVarGuard guard(name);

    ASSERT_TRUE(loia::env::set(name, "crt_visible").has_value());
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
    const char *got = std::getenv(name.c_str());
    ASSERT_NE(got, nullptr);
    EXPECT_STREQ(got, "crt_visible");

    // Setting an empty value clears any stale CRT entry while keeping the Win32 variable empty.
    ASSERT_TRUE(loia::env::set(name, "").has_value());
    EXPECT_TRUE(loia::env::has(name));
    EXPECT_EQ(std::getenv(name.c_str()), nullptr);

    ASSERT_TRUE(loia::env::set(name, "crt_visible_2").has_value());
    const char *got2 = std::getenv(name.c_str());
    ASSERT_NE(got2, nullptr);
    EXPECT_STREQ(got2, "crt_visible_2");

    ASSERT_TRUE(loia::env::unset(name).has_value());
    EXPECT_EQ(std::getenv(name.c_str()), nullptr);
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
}
#endif

TEST(IoTest, EmptyWritesAndFlushAndBinaryMode) {
    EXPECT_TRUE(loia::io::write_stdout(loia::Span<const loia::u8>{}).has_value());
    EXPECT_TRUE(loia::io::write_stdout(loia::StrView{}).has_value());
    EXPECT_TRUE(loia::io::write_stderr(loia::Span<const loia::u8>{}).has_value());
    EXPECT_TRUE(loia::io::write_stderr(loia::StrView{}).has_value());

    EXPECT_TRUE(loia::io::flush_stdout().has_value());
    EXPECT_TRUE(loia::io::flush_stderr().has_value());
    EXPECT_TRUE(loia::io::set_stdout_binary().has_value());
    EXPECT_TRUE(loia::io::set_stdin_binary().has_value());
}

TEST(IoTest, WriteStdoutStderrAndPrintHelpers) {
    static_assert(loia::is_void_v<decltype(loia::print("{}", 1))>);
    static_assert(loia::is_void_v<decltype(loia::println("{}", 1))>);
    static_assert(loia::is_void_v<decltype(loia::println())>);
    static_assert(loia::is_void_v<decltype(loia::eprint("{}", 1))>);
    static_assert(loia::is_void_v<decltype(loia::eprintln("{}", 1))>);
    static_assert(loia::is_void_v<decltype(loia::eprintln())>);

    const loia::String out = capture_stdout([]() {
        const loia::u8 raw_bytes[3] = {'a', 'b', 'c'};
        EXPECT_TRUE(loia::io::write_stdout(loia::Span<const loia::u8>(raw_bytes, 3)).has_value());
        EXPECT_TRUE(loia::io::write_stdout(loia::StrView("!")).has_value());
        loia::print(" n={} hex={:#x}", 42, 0x2a);
        loia::println(" str={}", "ok");
        loia::println();
        loia::io::print("io");
        loia::io::println("!");
        EXPECT_TRUE(loia::io::flush_stdout().has_value());
    });
    EXPECT_EQ(out, "abc! n=42 hex=0x2a str=ok\n\nio!\n");

    const loia::String err = capture_stderr([]() {
        const loia::u8 raw_bytes[2] = {'e', 'r'};
        EXPECT_TRUE(loia::io::write_stderr(loia::Span<const loia::u8>(raw_bytes, 2)).has_value());
        EXPECT_TRUE(loia::io::write_stderr(loia::StrView("r:")).has_value());
        loia::eprint(" code={}", 7);
        loia::eprintln(" msg={}", "bad");
        loia::eprintln();
        loia::io::eprint("end");
        loia::io::eprintln("!");
        EXPECT_TRUE(loia::io::flush_stderr().has_value());
    });
    EXPECT_EQ(err, "err: code=7 msg=bad\n\nend!\n");
}

} // namespace
