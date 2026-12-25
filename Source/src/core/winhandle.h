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

class ScopedWinHandle final {
public:
    ScopedWinHandle() = default;
    explicit ScopedWinHandle(HANDLE handle) noexcept
        : handle_(handle)
    {
    }

    ~ScopedWinHandle() noexcept
    {
        reset();
    }

    ScopedWinHandle(const ScopedWinHandle&) = delete;
    ScopedWinHandle& operator=(const ScopedWinHandle&) = delete;

    ScopedWinHandle(ScopedWinHandle&& other) noexcept
        : handle_(other.release())
    {
    }

    ScopedWinHandle& operator=(ScopedWinHandle&& other) noexcept
    {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    HANDLE get() const noexcept { return handle_; }

    bool isValid() const noexcept
    {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }

    explicit operator bool() const noexcept { return isValid(); }

    HANDLE release() noexcept
    {
        HANDLE raw = handle_;
        handle_ = nullptr;
        return raw;
    }

    void reset(HANDLE handle = nullptr) noexcept
    {
        if (isValid()) {
            CloseHandle(handle_);
        }
        handle_ = handle;
    }

private:
    HANDLE handle_ = nullptr;
};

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
          locked_(other.locked_)
    {
        other.locked_ = false;
    }

    ScopedNamedMutex& operator=(ScopedNamedMutex&& other) noexcept
    {
        if (this != &other) {
            if (handle_ && locked_) {
                ReleaseMutex(handle_.get());
            }
            handle_ = std::move(other.handle_);
            locked_ = other.locked_;
            other.locked_ = false;
        }
        return *this;
    }

    bool isValid() const noexcept { return handle_.isValid(); }
    bool isLocked() const noexcept { return locked_; }

private:
    ScopedWinHandle handle_;
    bool locked_ = false;
};

class ScopedRegKey final {
public:
    ScopedRegKey() = default;
    explicit ScopedRegKey(HKEY key) noexcept
        : key_(key)
    {
    }

    ~ScopedRegKey() noexcept
    {
        reset();
    }

    ScopedRegKey(const ScopedRegKey&) = delete;
    ScopedRegKey& operator=(const ScopedRegKey&) = delete;

    ScopedRegKey(ScopedRegKey&& other) noexcept
        : key_(other.release())
    {
    }

    ScopedRegKey& operator=(ScopedRegKey&& other) noexcept
    {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    HKEY get() const noexcept { return key_; }
    explicit operator bool() const noexcept { return key_ != nullptr; }

    HKEY* put() noexcept
    {
        reset();
        return &key_;
    }

    HKEY release() noexcept
    {
        HKEY raw = key_;
        key_ = nullptr;
        return raw;
    }

    void reset(HKEY key = nullptr) noexcept
    {
        if (key_ != nullptr) {
            RegCloseKey(key_);
        }
        key_ = key;
    }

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
        return RegCreateKeyExW(root,
                               subKey,
                               0,
                               nullptr,
                               REG_OPTION_NON_VOLATILE,
                               access,
                               nullptr,
                               out->put(),
                               nullptr);
    }

private:
    HKEY key_ = nullptr;
};

class ScopedLibrary final {
public:
    ScopedLibrary() = default;
    explicit ScopedLibrary(HMODULE module) noexcept
        : module_(module)
    {
    }

    static ScopedLibrary loadSystem(const wchar_t* dllName) noexcept
    {
        return ScopedLibrary(LoadLibraryExW(dllName, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
    }

    ~ScopedLibrary() noexcept
    {
        reset();
    }

    ScopedLibrary(const ScopedLibrary&) = delete;
    ScopedLibrary& operator=(const ScopedLibrary&) = delete;

    ScopedLibrary(ScopedLibrary&& other) noexcept
        : module_(other.release())
    {
    }

    ScopedLibrary& operator=(ScopedLibrary&& other) noexcept
    {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    HMODULE get() const noexcept { return module_; }
    explicit operator bool() const noexcept { return module_ != nullptr; }

    HMODULE release() noexcept
    {
        HMODULE raw = module_;
        module_ = nullptr;
        return raw;
    }

    void reset(HMODULE module = nullptr) noexcept
    {
        if (module_ != nullptr) {
            FreeLibrary(module_);
        }
        module_ = module;
    }

private:
    HMODULE module_ = nullptr;
};

} // namespace winraii

#ifdef BFC_WINHANDLE_WINCRYPT
#include <wincrypt.h>
namespace winraii {
template <typename HandleT, typename CloseFn>
class ScopedCryptResource final {
public:
    ScopedCryptResource() = default;
    explicit ScopedCryptResource(HandleT handle) noexcept : handle_(handle) {}
    ~ScopedCryptResource() noexcept { reset(); }
    ScopedCryptResource(const ScopedCryptResource&) = delete;
    ScopedCryptResource& operator=(const ScopedCryptResource&) = delete;
    HandleT get() const noexcept { return handle_; }
    explicit operator bool() const noexcept { return handle_ != nullptr; }
    HandleT* put() noexcept { reset(); return &handle_; }
    void reset(HandleT handle = nullptr) noexcept { if (handle_) CloseFn{}(handle_); handle_ = handle; }
private:
    HandleT handle_ = nullptr;
};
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
