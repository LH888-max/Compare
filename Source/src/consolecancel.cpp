#include "consolecancel.h"

#include <QtGlobal>

#include <atomic>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace consolecancel {

namespace {

std::atomic_bool gCancelRequested(false);

#ifdef Q_OS_WIN
BOOL WINAPI consoleControlHandler(DWORD controlType)
{
    if (controlType == CTRL_C_EVENT || controlType == CTRL_BREAK_EVENT
        || controlType == CTRL_CLOSE_EVENT) {
        gCancelRequested.store(true);
        return TRUE;
    }
    return FALSE;
}
#endif

} // namespace

ScopedCancelGuard::ScopedCancelGuard()
{
    gCancelRequested.store(false);
#ifdef Q_OS_WIN
    SetConsoleCtrlHandler(consoleControlHandler, TRUE);
#endif
}

ScopedCancelGuard::~ScopedCancelGuard()
{
#ifdef Q_OS_WIN
    SetConsoleCtrlHandler(consoleControlHandler, FALSE);
#endif
}

bool ScopedCancelGuard::isCanceled()
{
    return gCancelRequested.load();
}

} // namespace consolecancel
