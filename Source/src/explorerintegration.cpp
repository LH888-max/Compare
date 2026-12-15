#include "explorerintegration.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
class ScopedPairMutex {
public:
    ScopedPairMutex()
        : handle_(CreateMutexW(nullptr, FALSE, L"Local\\Compare_ExplorerPairMutex_v1"))
    {
        if (handle_) {
            const DWORD rc = WaitForSingleObject(handle_, 5000);
            locked_ = (rc == WAIT_OBJECT_0 || rc == WAIT_ABANDONED);
        }
    }
    ~ScopedPairMutex()
    {
        if (handle_) {
            if (locked_) {
                ReleaseMutex(handle_);
            }
            CloseHandle(handle_);
        }
    }
    ScopedPairMutex(const ScopedPairMutex&) = delete;
    ScopedPairMutex& operator=(const ScopedPairMutex&) = delete;

private:
    HANDLE handle_ = nullptr;
    bool locked_ = false;
};
#endif

const QString kSelectLeftOption = QStringLiteral("--shell-select-left");
const QString kCompareToOption = QStringLiteral("--shell-compare-to");
const QString kCompareSelectedOption = QStringLiteral("--shell-compare-selected");
const QString kLeftPathKey = QStringLiteral("explorer/selectedLeftPath");
const QString kPendingPairPathKey = QStringLiteral("explorer/pendingPairPath");
const QString kPendingPairMsKey = QStringLiteral("explorer/pendingPairMs");
constexpr qint64 kPairWindowMs = 3000;

QString normalizedExistingPath(const QString& path)
{
    const QFileInfo info(path);
    if (!info.exists() || (!info.isFile() && !info.isDir())) {
        return QString();
    }
    return QDir::toNativeSeparators(info.canonicalFilePath());
}

explorerintegration::Result errorResult(const QString& message)
{
    explorerintegration::Result result;
    result.outcome = explorerintegration::Outcome::Error;
    result.error = message;
    return result;
}

} // namespace

namespace explorerintegration {

Result handleStartupArguments(const QStringList& arguments, QSettings* settings)
{
    const bool containsShellOption = arguments.contains(kSelectLeftOption)
                                     || arguments.contains(kCompareToOption)
                                     || arguments.contains(kCompareSelectedOption);
    if (!containsShellOption) {
        return Result();
    }
    if (!settings) {
        return errorResult(QStringLiteral("资源管理器命令无法访问当前用户设置。"));
    }

    // Direct 2-item compare: --shell-compare-selected <path1> [<path2>]
    if (!arguments.isEmpty() && arguments.constFirst() == kCompareSelectedOption) {
        if (arguments.size() == 3) {
            const QString p1 = normalizedExistingPath(arguments.at(1));
            const QString p2 = normalizedExistingPath(arguments.at(2));
            if (p1.isEmpty() || p2.isEmpty()) {
                return errorResult(QStringLiteral("资源管理器命令失败：所选本地路径不存在或类型不受支持。"));
            }
            if (QFileInfo(p1).isDir() != QFileInfo(p2).isDir()) {
                return errorResult(QStringLiteral("项目类型不一致：请选择两个文件，或两个文件夹。"));
            }
            Result result;
            result.outcome = Outcome::ReadyToCompare;
            result.comparisonPaths << p1 << p2;
            return result;
        }
        if (arguments.size() != 2) {
            return errorResult(QStringLiteral("资源管理器直接比较命令需要一个或两个本地文件或文件夹路径。"));
        }
        const QString currentPath = normalizedExistingPath(arguments.at(1));
        if (currentPath.isEmpty()) {
            return errorResult(QStringLiteral("资源管理器命令失败：所选本地路径不存在或类型不受支持。"));
        }
#ifdef Q_OS_WIN
        ScopedPairMutex pairLock;
#endif
        settings->sync();
        const QString pendingRaw = settings->value(kPendingPairPathKey).toString();
        const qint64 pendingMs = settings->value(kPendingPairMsKey, 0).toLongLong();
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        const QString pendingPath = pendingRaw.isEmpty() ? QString() : normalizedExistingPath(pendingRaw);
        if (!pendingPath.isEmpty()
            && pendingMs > 0
            && (nowMs - pendingMs) >= 0
            && (nowMs - pendingMs) <= kPairWindowMs
            && pendingPath.compare(currentPath, Qt::CaseInsensitive) != 0) {
            settings->remove(kPendingPairPathKey);
            settings->remove(kPendingPairMsKey);
            settings->sync();
            if (QFileInfo(pendingPath).isDir() != QFileInfo(currentPath).isDir()) {
                return errorResult(QStringLiteral("项目类型不一致：请选择两个文件，或两个文件夹。"));
            }
            Result result;
            result.outcome = Outcome::ReadyToCompare;
            result.comparisonPaths << pendingPath << currentPath;
            return result;
        }
        settings->setValue(kPendingPairPathKey, currentPath);
        settings->setValue(kPendingPairMsKey, nowMs);
        settings->sync();
        if (settings->status() != QSettings::NoError) {
            return errorResult(QStringLiteral("无法保存所选项目：当前用户设置写入失败。"));
        }
        Result result;
        result.outcome = Outcome::SelectedLeft;
        return result;
    }

    if (arguments.size() != 2
        || (arguments.constFirst() != kSelectLeftOption
            && arguments.constFirst() != kCompareToOption)) {
        return errorResult(QStringLiteral("资源管理器命令需要且只需要一个本地文件或文件夹路径。"));
    }

    const QString currentPath = normalizedExistingPath(arguments.at(1));
    if (currentPath.isEmpty()) {
        return errorResult(QStringLiteral("资源管理器命令失败：所选本地路径不存在或类型不受支持。"));
    }

    if (arguments.constFirst() == kSelectLeftOption) {
        settings->setValue(kLeftPathKey, currentPath);
        settings->sync();
        if (settings->status() != QSettings::NoError) {
            return errorResult(QStringLiteral("无法保存左侧项目：当前用户设置写入失败。"));
        }
        Result result;
        result.outcome = Outcome::SelectedLeft;
        return result;
    }

    const QString savedValue = settings->value(kLeftPathKey).toString();
    if (savedValue.isEmpty()) {
        return errorResult(QStringLiteral("尚未选择左侧项目。请先右键一个文件或文件夹并选择“Compare：选择为左侧”。"));
    }
    const QString leftPath = normalizedExistingPath(savedValue);
    if (leftPath.isEmpty()) {
        return errorResult(QStringLiteral("已选择的左侧项目已不存在。请重新选择左侧文件或文件夹。"));
    }

    const QFileInfo leftInfo(leftPath);
    const QFileInfo currentInfo(currentPath);
    if (leftInfo.isDir() != currentInfo.isDir()) {
        return errorResult(QStringLiteral("项目类型不一致：请选择两个文件，或两个文件夹。"));
    }

    Result result;
    result.outcome = Outcome::ReadyToCompare;
    result.comparisonPaths << leftPath << currentPath;
    return result;
}

} // namespace explorerintegration
