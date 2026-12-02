#include "loia/rng.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#if (defined(__linux__) || defined(__FreeBSD__)) && __has_include(<sys/random.h>)
#include <sys/random.h>
#define LOIA_HAS_GETRANDOM_HDR 1
#elif defined(__linux__)
#include <sys/syscall.h>
#endif
#endif

namespace loia {

#if defined(_WIN32)

namespace {

using BCryptGenRandomFn = LONG(WINAPI *)(PVOID, PUCHAR, ULONG, ULONG);
using RtlGenRandomFn = BOOLEAN(WINAPI *)(PVOID, ULONG);

template <class FnPtr>
FnPtr load_win_proc(const wchar_t *dll_name, const char *proc_name) noexcept {
    HMODULE mod = GetModuleHandleW(dll_name);
    if (mod == nullptr) {
        mod = LoadLibraryExW(dll_name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    if (mod == nullptr) {
        return nullptr;
    }
    FARPROC proc = GetProcAddress(mod, proc_name);
    if (proc == nullptr) {
        return nullptr;
    }
    FnPtr fn = nullptr;
    static_assert(sizeof(fn) == sizeof(proc));
    __builtin_memcpy(&fn, &proc, sizeof(fn));
    return fn;
}

template <class FnPtr>
FnPtr cached_win_proc(uptr &cache, const wchar_t *dll_name, const char *proc_name) noexcept {
    uptr raw = __atomic_load_n(&cache, __ATOMIC_ACQUIRE);
    if (raw == 0) {
        const FnPtr fn = load_win_proc<FnPtr>(dll_name, proc_name);
        if (fn != nullptr) {
            static_assert(sizeof(raw) == sizeof(fn));
            __builtin_memcpy(&raw, &fn, sizeof(raw));
        } else {
            raw = 1;
        }
        __atomic_store_n(&cache, raw, __ATOMIC_RELEASE);
    }
    if (raw == 1) {
        return nullptr;
    }
    FnPtr fn = nullptr;
    __builtin_memcpy(&fn, &raw, sizeof(fn));
    return fn;
}

bool fill_via_bcrypt(Span<u8> out) noexcept {
    static uptr cache = 0;
    const BCryptGenRandomFn fn = cached_win_proc<BCryptGenRandomFn>(cache, L"bcrypt.dll", "BCryptGenRandom");
    if (fn == nullptr) {
        return false;
    }
    constexpr ULONG kUseSystemPreferredRng = 0x00000002UL;
    constexpr usize kMaxChunk = 0x7FFFFFFFUL;
    usize offset = 0;
    while (offset < out.size()) {
        const usize rem = out.size() - offset;
        const ULONG chunk = static_cast<ULONG>(rem > kMaxChunk ? kMaxChunk : rem);
        if (fn(nullptr, reinterpret_cast<PUCHAR>(out.data() + offset), chunk, kUseSystemPreferredRng) < 0) {
            return false;
        }
        offset += chunk;
    }
    return true;
}

bool fill_via_rtl_gen_random(Span<u8> out) noexcept {
    static uptr cache = 0;
    const RtlGenRandomFn fn = cached_win_proc<RtlGenRandomFn>(cache, L"advapi32.dll", "SystemFunction036");
    if (fn == nullptr) {
        return false;
    }
    constexpr usize kMaxChunk = 0x7FFFFFFFUL;
    usize offset = 0;
    while (offset < out.size()) {
        const usize rem = out.size() - offset;
        const ULONG chunk = static_cast<ULONG>(rem > kMaxChunk ? kMaxChunk : rem);
        if (fn(out.data() + offset, chunk) == 0) {
            return false;
        }
        offset += chunk;
    }
    return true;
}

} // namespace

bool os_random_bytes(Span<u8> out) noexcept {
    if (out.empty()) return true;
    if (fill_via_bcrypt(out)) return true;
    return fill_via_rtl_gen_random(out);
}

#else

namespace {

bool read_urandom(Span<u8> out) noexcept {
    int fd = -1;
    for (;;) {
        fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
        if (fd >= 0) break;
        if (errno == EINTR) continue;
        return false;
    }
    usize offset = 0;
    while (offset < out.size()) {
        const ssize_t n = ::read(fd, out.data() + offset, out.size() - offset);
        if (n > 0) {
            offset += static_cast<usize>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        ::close(fd);
        return false;
    }
    ::close(fd);
    return true;
}

} // namespace

bool os_random_bytes(Span<u8> out) noexcept {
    if (out.empty()) return true;
#if defined(LOIA_HAS_GETRANDOM_HDR) || (defined(__linux__) && defined(SYS_getrandom))
    usize offset = 0;
    while (offset < out.size()) {
        const usize rem = out.size() - offset;
        const usize chunk = rem > 33554431u ? 33554431u : rem;
#if defined(LOIA_HAS_GETRANDOM_HDR)
        const ssize_t n = ::getrandom(out.data() + offset, chunk, 0);
#else
        const ssize_t n = static_cast<ssize_t>(::syscall(SYS_getrandom, out.data() + offset, chunk, 0u));
#endif
        if (n > 0) {
            offset += static_cast<usize>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == ENOSYS) {
            return read_urandom(out.subspan(offset));
        }
        return false;
    }
    return true;
#else
    return read_urandom(out);
#endif
}

#endif

} // namespace loia
