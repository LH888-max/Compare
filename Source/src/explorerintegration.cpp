#include "explorerintegration.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace {

const QString kSelectLeftOption = QStringLiteral("--shell-select-left");
const QString kCompareToOption = QStringLiteral("--shell-compare-to");
const QString kSelectedLeftPathKey = QStringLiteral("explorer/selectedLeftPath");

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
                                     || arguments.contains(kCompareToOption);
    if (!containsShellOption) {
        return Result();
    }
    if (!settings) {
        return errorResult(QStringLiteral("资源管理器命令无法访问当前用户设置。"));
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
        settings->setValue(kSelectedLeftPathKey, currentPath);
        settings->sync();
        if (settings->status() != QSettings::NoError) {
            return errorResult(QStringLiteral("无法保存左侧项目：当前用户设置写入失败。"));
        }
        Result result;
        result.outcome = Outcome::SelectedLeft;
        return result;
    }

    const QString savedValue = settings->value(kSelectedLeftPathKey).toString();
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
