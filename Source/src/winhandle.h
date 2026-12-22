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

private:
    HKEY key_ = nullptr;
};

} // namespace winraii

#endif // _WIN32

#endif // BFC_WINHANDLE_H
