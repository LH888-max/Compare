#include "registrycomparer.h"
#include "registryreport.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeUtf16(const QString& path, const QString& contents)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const ushort bom = 0xfeff;
    if (file.write(reinterpret_cast<const char*>(&bom), 2) != 2) {
        return false;
    }
    const QByteArray bytes(reinterpret_cast<const char*>(contents.utf16()),
                           contents.size() * 2);
    return file.write(bytes) == bytes.size();
}

bool writeBytes(const QString& path, const QByteArray& contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(contents) == contents.size();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    int failures = 0;
    const QString left = directory.filePath(QString::fromUtf8("左侧 导出.reg"));
    const QString right = directory.filePath(QString::fromUtf8("右侧 导出.reg"));
    const QString header = QStringLiteral("Windows Registry Editor Version 5.00\r\n\r\n");
    const QString leftContents = header
        + QStringLiteral("[HKEY_CURRENT_USER\\Software\\Example]\r\n")
        + QStringLiteral("\"Name\"=\"作品\"\r\n")
        + QStringLiteral("\"Count\"=dword:0000000A\r\n")
        + QStringLiteral("\"Bytes\"=hex:01,02,03,\\\r\n  04,05\r\n");
    const QString rightContents = header
        + QStringLiteral("[hkcu\\software\\example]\r\n")
        + QStringLiteral("\"bytes\"=hex:01,02,03,04,05\r\n")
        + QStringLiteral("\"COUNT\"=dword:a\r\n")
        + QStringLiteral("\"name\"=\"作品\"\r\n");
    failures += !require(writeUtf16(left, leftContents) && writeUtf16(right, rightContents),
                         "UTF-16 registry fixtures should be written");
    registrycompare::RegistryCompareOptions options;
    options.sortMemoryBytes = 1024ll * 1024ll;
    QVector<registrycompare::RegistryProgress> progress;
    registrycompare::RegistryCompareResult result = registrycompare::compareRegistryExports(
        left, right, options, registrycompare::CancelCallback(),
        [&progress](const registrycompare::RegistryProgress& value) { progress.append(value); });
    failures += !require(result.ok && result.equal && result.differences.isEmpty()
                         && result.progress.entriesA == 4 && result.progress.entriesB == 4,
                         "registry comparison should ignore order, hive aliases and name case");
    failures += !require(!progress.isEmpty()
                         && progress.last().bytesReadA == static_cast<quint64>(QFile(left).size())
                         && progress.last().phase == registrycompare::Comparing,
                         "registry comparison should report bounded streaming progress");

    const QString regedit4Left = directory.filePath(QStringLiteral("regedit4-left.reg"));
    const QString regedit4Right = directory.filePath(QStringLiteral("regedit4-right.reg"));
    const QByteArray regedit4 = QByteArray("REGEDIT4\r\n\r\n")
        + QByteArray("[HKEY_CURRENT_USER\\Software\\Example]\r\n")
        + QByteArray("\"Name\"=\"Value\"\r\n");
    failures += !require(writeBytes(regedit4Left, regedit4)
                         && writeBytes(regedit4Right, regedit4),
                         "REGEDIT4 fixtures should be written");
    result = registrycompare::compareRegistryExports(regedit4Left, regedit4Right, options);
    failures += !require(result.ok && result.equal && result.differences.isEmpty()
                         && result.progress.entriesA == 2 && result.progress.entriesB == 2,
                         "REGEDIT4 system-encoding files should remain supported");

    const QString key = header + QStringLiteral("[HKCU\\Software\\Example]\r\n");
    const QString unnamed = QStringLiteral("@=\"same\"\r\n");
    const QString namedAt = QStringLiteral("\"@\"=\"same\"\r\n");
    failures += !require(writeUtf16(regedit4Left, key + unnamed)
                         && writeUtf16(regedit4Right, key + namedAt), "write default and named at");
    result = registrycompare::compareRegistryExports(regedit4Left, regedit4Right, options);
    failures += !require(result.ok && !result.equal && result.differences.size() == 2
                         && result.differences[0].identity != result.differences[1].identity,
                         "default and named @ must be distinct");
    failures += !require(writeUtf16(regedit4Left, key + namedAt + unnamed)
                         && writeUtf16(regedit4Right, key + unnamed + namedAt), "write both values");
    result = registrycompare::compareRegistryExports(regedit4Left, regedit4Right, options);
    failures += !require(result.ok && result.equal, "both kinds of value can coexist in either order");

    const QString changedContents = header
        + QStringLiteral("[HKEY_CURRENT_USER\\Software\\Example]\r\n")
        + QStringLiteral("\"Name\"=\"另一作品\"\r\n")
        + QStringLiteral("\"RightOnly\"=dword:1\r\n");
    failures += !require(writeUtf16(right, changedContents),
                         "different registry fixture should be written");
    result = registrycompare::compareRegistryExports(left, right, options);
    failures += !require(result.ok && !result.equal && result.differences.size() == 4,
                         "modified and one-sided registry values should be reported");
    bool semanticValueDifference = false;
    for (const registrycompare::RegistryDifference& difference : result.differences) {
        if (difference.kind == registrycompare::Modified
            && difference.identity.endsWith(QStringLiteral("\\name"))) {
            semanticValueDifference = difference.typeA == QStringLiteral("REG_SZ")
                && difference.typeB == QStringLiteral("REG_SZ")
                && difference.valueA == QString::fromUtf8("作品")
                && difference.valueB == QString::fromUtf8("另一作品");
        }
    }
    failures += !require(semanticValueDifference,
                         "registry differences should expose type and data as separate fields");
    const QString reportPath = directory.filePath(QStringLiteral("registry-report.csv"));
    QString reportError;
    QFile report(reportPath);
    failures += !require(registrycompare::saveRegistryReportCsv(reportPath, result, &reportError)
                         && report.open(QIODevice::ReadOnly)
                         && report.read(3) == QByteArray("\xEF\xBB\xBF", 3),
                         "registry CSV report should be atomically written with a UTF-8 BOM");

    result = registrycompare::compareRegistryExports(
        left, right, options, []() { return true; });
    failures += !require(result.canceled && !result.ok,
                         "registry comparison should support cancellation");
    const QString malformed = directory.filePath(QStringLiteral("malformed.reg"));
    failures += !require(writeUtf16(malformed, header + QStringLiteral("\"NoKey\"=\"x\"\r\n")),
                         "malformed registry fixture should be written");
    result = registrycompare::compareRegistryExports(malformed, right, options);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "malformed registry exports should return clear diagnostics");

    if (failures == 0) {
        std::cout << "All registry comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
