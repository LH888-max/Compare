#include "singleinstanceipc.h"
#include "settingsstore.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

constexpr quintptr kCopyDataMagic = 0x42464331u; // 'BFC1'

QString ipcChannelName()
{
    const QString portable = settingsstore::portableConfigPath().toLower();
    const QByteArray scopeHash = portable.isEmpty()
        ? QByteArrayLiteral("default")
        : QCryptographicHash::hash(portable.toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    return QStringLiteral("CompareMaster_SingleInstance_%1").arg(QString::fromLatin1(scopeHash));
}

QByteArray encodePayload(const QString& mode, const QStringList& args)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("mode"), mode);
    QJsonArray arr;
    for (const QString& a : args) {
        arr.append(a);
    }
    obj.insert(QStringLiteral("args"), arr);
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

bool decodePayload(const QByteArray& bytes, QString* modeOut, QStringList* argsOut)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    const QString mode = obj.value(QStringLiteral("mode")).toString();
    if (mode.isEmpty()) {
        return false;
    }
    QStringList args;
    const QJsonArray arr = obj.value(QStringLiteral("args")).toArray();
    args.reserve(arr.size());
    for (const QJsonValue& v : arr) {
        args.append(v.toString());
    }
    if (modeOut) *modeOut = mode;
    if (argsOut) *argsOut = args;
    return true;
}

#ifdef Q_OS_WIN
constexpr wchar_t kIpcWindowClass[] = L"CompareMasterIpcWindowClass";

LRESULT CALLBACK ipcWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_COPYDATA && lParam != 0) {
        const auto* cds = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        auto* self = reinterpret_cast<SingleInstanceIpc*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self && cds->dwData == kCopyDataMagic && cds->lpData && cds->cbData > 0
            && cds->cbData <= 2 * 1024 * 1024) {
            const QByteArray payload(static_cast<const char*>(cds->lpData),
                                     static_cast<qsizetype>(cds->cbData));
            QString mode;
            QStringList args;
            if (decodePayload(payload, &mode, &args)) {
                QMetaObject::invokeMethod(
                    self,
                    [self, mode, args]() { emit self->requestReceived(mode, args); },
                    Qt::QueuedConnection);
                return 1;
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ensureWindowClassRegistered()
{
    static bool registered = false;
    if (registered) return;
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &ipcWindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kIpcWindowClass;
    RegisterClassExW(&wc);
    registered = true;
}
#endif

} // namespace

SingleInstanceIpc::SingleInstanceIpc(QObject* parent)
    : QObject(parent)
{
}

SingleInstanceIpc::~SingleInstanceIpc()
{
    stopListening();
}

bool SingleInstanceIpc::tryForwardToExisting(const QString& mode, const QStringList& args)
{
#ifdef Q_OS_WIN
    const QString name = ipcChannelName();
    const std::wstring wName = name.toStdWString();
    HWND target = FindWindowExW(HWND_MESSAGE, nullptr, kIpcWindowClass, wName.c_str());
    if (!target) {
        return false;
    }
    DWORD targetPid = 0;
    GetWindowThreadProcessId(target, &targetPid);
    if (targetPid != 0) {
        AllowSetForegroundWindow(targetPid);
    }
    const QByteArray payload = encodePayload(mode, args);
    COPYDATASTRUCT cds = {};
    cds.dwData = kCopyDataMagic;
    cds.cbData = static_cast<DWORD>(payload.size());
    cds.lpData = const_cast<char*>(payload.constData());
    DWORD_PTR result = 0;
    const LRESULT ok = SendMessageTimeoutW(
        target, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds),
        SMTO_ABORTIFHUNG | SMTO_BLOCK, 1500, &result);
    return ok != 0 && result == 1;
#else
    Q_UNUSED(mode);
    Q_UNUSED(args);
    return false;
#endif
}

bool SingleInstanceIpc::startListening()
{
#ifdef Q_OS_WIN
    if (messageHwnd_) {
        return true;
    }
    ensureWindowClassRegistered();
    const QString name = ipcChannelName();
    const std::wstring wName = name.toStdWString();
    HWND hwnd = CreateWindowExW(
        0, kIpcWindowClass, wName.c_str(), 0,
        0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd) {
        return false;
    }
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    messageHwnd_ = hwnd;
    return true;
#else
    return false;
#endif
}

void SingleInstanceIpc::stopListening()
{
#ifdef Q_OS_WIN
    if (messageHwnd_) {
        auto* hwnd = static_cast<HWND>(messageHwnd_);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        DestroyWindow(hwnd);
        messageHwnd_ = nullptr;
    }
#endif
}
