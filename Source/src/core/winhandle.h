#ifndef BFC_WINHANDLE_H
#define BFC_WINHANDLE_H

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <utility>

namespace winraii {

namespace detail {

template <typename HandleT, typename CloseFn, typename ValidityFn>
class BasicScopedHandle {
public:
    BasicScopedHandle() = default;
    explicit BasicScopedHandle(HandleT handle) noexcept : handle_(handle) {}
    ~BasicScopedHandle() noexcept { reset(); }

    BasicScopedHandle(const BasicScopedHandle&) = delete;
    BasicScopedHandle& operator=(const BasicScopedHandle&) = delete;

    BasicScopedHandle(BasicScopedHandle&& other) noexcept : handle_(other.release()) {}
    BasicScopedHandle& operator=(BasicScopedHandle&& other) noexcept
    {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    HandleT get() const noexcept { return handle_; }
    bool isValid() const noexcept { return ValidityFn{}(handle_); }
    explicit operator bool() const noexcept { return isValid(); }

    HandleT* put() noexcept
    {
        reset();
        return &handle_;
    }

    HandleT release() noexcept
    {
        HandleT raw = handle_;
        handle_ = nullptr;
        return raw;
    }

    void reset(HandleT handle = nullptr) noexcept
    {
        if (isValid()) {
            CloseFn{}(handle_);
        }
        handle_ = handle;
    }

private:
    HandleT handle_ = nullptr;
};

struct WinHandleCloser { void operator()(HANDLE h) const noexcept { CloseHandle(h); } };
struct WinHandleValid {
    bool operator()(HANDLE h) const noexcept
    {
        return h != nullptr && h != INVALID_HANDLE_VALUE;
    }
};
struct RegKeyCloser { void operator()(HKEY k) const noexcept { RegCloseKey(k); } };
struct LibraryCloser { void operator()(HMODULE m) const noexcept { FreeLibrary(m); } };

template <typename HandleT>
struct NonNullValid {
    bool operator()(HandleT h) const noexcept { return h != nullptr; }
};

} // namespace detail

using ScopedWinHandle =
    detail::BasicScopedHandle<HANDLE, detail::WinHandleCloser, detail::WinHandleValid>;

class ScopedNamedMutex final {
public:
    explicit ScopedNamedMutex(const wchar_t* name, DWORD waitTimeoutMs = 0) noexcept
        : handle_(CreateMutexW(nullptr, FALSE, name))
    {
        if (handle_ && waitTimeoutMs > 0) {
            const DWORD rc = WaitForSingleObject(handle_.get(), waitTimeoutMs);
            locked_ = (rc == WAIT_OBJECT_0 || rc == WAIT_ABANDONED);
        }
    }

    ~ScopedNamedMutex() noexcept
    {
        if (handle_ && locked_) {
            ReleaseMutex(handle_.get());
        }
    }

    ScopedNamedMutex(const ScopedNamedMutex&) = delete;
    ScopedNamedMutex& operator=(const ScopedNamedMutex&) = delete;

    ScopedNamedMutex(ScopedNamedMutex&& other) noexcept
        : handle_(std::move(other.handle_)),
          locked_(std::exchange(other.locked_, false))
    {
    }

    ScopedNamedMutex& operator=(ScopedNamedMutex&& other) noexcept
    {
        if (this != &other) {
            if (handle_ && locked_) {
                ReleaseMutex(handle_.get());
            }
            handle_ = std::move(other.handle_);
            locked_ = std::exchange(other.locked_, false);
        }
        return *this;
    }

    bool isValid() const noexcept { return handle_.isValid(); }
    bool isLocked() const noexcept { return locked_; }

private:
    ScopedWinHandle handle_;
    bool locked_ = false;
};

class ScopedRegKey final
    : public detail::BasicScopedHandle<HKEY, detail::RegKeyCloser, detail::NonNullValid<HKEY>> {
    using Base = detail::BasicScopedHandle<HKEY, detail::RegKeyCloser, detail::NonNullValid<HKEY>>;
public:
    using Base::Base;

    static LONG open(HKEY root, const wchar_t* subKey, REGSAM access, ScopedRegKey* out) noexcept
    {
        if (!out) {
            return ERROR_INVALID_PARAMETER;
        }
        out->reset();
        return RegOpenKeyExW(root, subKey, 0, access, out->put());
    }

    static LONG create(HKEY root, const wchar_t* subKey, REGSAM access, ScopedRegKey* out) noexcept
    {
        if (!out) {
            return ERROR_INVALID_PARAMETER;
        }
        out->reset();
        return RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                               access, nullptr, out->put(), nullptr);
    }
};

class ScopedLibrary final
    : public detail::BasicScopedHandle<HMODULE, detail::LibraryCloser, detail::NonNullValid<HMODULE>> {
    using Base =
        detail::BasicScopedHandle<HMODULE, detail::LibraryCloser, detail::NonNullValid<HMODULE>>;
public:
    using Base::Base;

    static ScopedLibrary loadSystem(const wchar_t* dllName) noexcept
    {
        return ScopedLibrary(LoadLibraryExW(dllName, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
    }
};

} // namespace winraii

#ifdef BFC_WINHANDLE_WINCRYPT
#include <wincrypt.h>
namespace winraii {
template <typename HandleT, typename CloseFn>
using ScopedCryptResource =
    detail::BasicScopedHandle<HandleT, CloseFn, detail::NonNullValid<HandleT>>;
struct CertStoreCloser { void operator()(HCERTSTORE h) const noexcept { CertCloseStore(h, 0); } };
struct CryptMsgCloser { void operator()(HCRYPTMSG h) const noexcept { CryptMsgClose(h); } };
struct CertContextCloser { void operator()(PCCERT_CONTEXT h) const noexcept { CertFreeCertificateContext(h); } };
using ScopedCertStore = ScopedCryptResource<HCERTSTORE, CertStoreCloser>;
using ScopedCryptMsg = ScopedCryptResource<HCRYPTMSG, CryptMsgCloser>;
using ScopedCertContext = ScopedCryptResource<PCCERT_CONTEXT, CertContextCloser>;
} // namespace winraii
#endif

#endif // _WIN32

#endif // BFC_WINHANDLE_H
