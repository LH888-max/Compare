#ifndef CONSOLECANCEL_H
#define CONSOLECANCEL_H

namespace consolecancel {

class ScopedCancelGuard final {
public:
    ScopedCancelGuard();
    ~ScopedCancelGuard();

    ScopedCancelGuard(const ScopedCancelGuard&) = delete;
    ScopedCancelGuard& operator=(const ScopedCancelGuard&) = delete;

    static bool isCanceled();
};

} // namespace consolecancel

#endif // CONSOLECANCEL_H
