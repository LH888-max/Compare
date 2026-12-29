#include "registrycomparer.h"
#include "registryreport.h"
#include "regsnapshot.h"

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

    // V5.4-3: Comment ending with backslash must not swallow the next key/value or fail at EOF
    {
        const QString commentLeft = directory.filePath(QStringLiteral("comment_left.reg"));
        const QString commentRight = directory.filePath(QStringLiteral("comment_right.reg"));
        const QString leftBody = header
            + QStringLiteral("; exported from C:\\Program Files\\\r\n")
            + QStringLiteral("[HKEY_CURRENT_USER\\Software\\CompareTest]\r\n")
            + QStringLiteral("\"Key\"=\"Old\"\r\n")
            + QStringLiteral("; trailing backslash at EOF\\\r\n");
        const QString rightBody = header
            + QStringLiteral("[HKEY_CURRENT_USER\\Software\\CompareTest]\r\n")
            + QStringLiteral("\"Key\"=\"New\"\r\n");
        failures += !require(writeUtf16(commentLeft, leftBody) && writeUtf16(commentRight, rightBody),
                             "comment backslash registry fixtures should be written");
        const auto commentRes = registrycompare::compareRegistryExports(commentLeft, commentRight, options);
        failures += !require(commentRes.ok && commentRes.differences.size() == 1
                                 && commentRes.differences.first().kind == registrycompare::Modified
                                 && commentRes.differences.first().identity.contains(
                                        QStringLiteral("key"), Qt::CaseInsensitive)
                                 && commentRes.differences.first().valueA == QStringLiteral("Old")
                                 && commentRes.differences.first().valueB == QStringLiteral("New")
                                 && !commentRes.equalEntries.isEmpty()
                                 && commentRes.equalEntries.first().kind == registrycompare::Equal,
                             "comment line ending with backslash must not swallow following registry key/value and equalEntries must populate");

        // V5.9-4: Export .reg patch (UTF-16LE BOM) and verify it parses as valid .reg
        const QString patchPath = directory.filePath(QStringLiteral("patch_r2l.reg"));
        QString patchErr;
        QFile patchFile(patchPath);
        failures += !require(registrycompare::exportRegistryPatch(commentRes.differences, true, patchPath, &patchErr)
                                 && patchFile.open(QIODevice::ReadOnly)
                                 && patchFile.read(2) == QByteArray("\xFF\xFE", 2),
                             "exportRegistryPatch should atomically write UTF-16LE BOM .reg file");
        patchFile.close();
        const auto patchCheck = registrycompare::compareRegistryExports(patchPath, patchPath, options);
        failures += !require(patchCheck.ok && patchCheck.equal,
                             "exported .reg patch should be valid and self-parseable");
    }

    // v6.5.0-1 [P0]: Long (>96 char) REG_SZ & REG_BINARY must NOT truncate in diff, equalEntries, or exported .reg patch
    {
        const QString longLeft = directory.filePath(QStringLiteral("long_left.reg"));
        const QString longRight = directory.filePath(QStringLiteral("long_right.reg"));
        const QString longStrA = QString(180, QLatin1Char('X')) + QStringLiteral("_OLD_TAIL_123456");
        const QString longStrB = QString(180, QLatin1Char('X')) + QStringLiteral("_NEW_TAIL_987654");
        const QString eqLongStr = QString(150, QLatin1Char('E')) + QStringLiteral("_EQUAL_TAIL");
        QStringList hexPairsA, hexPairsB;
        for (int i = 0; i < 64; ++i) {
            hexPairsA << QStringLiteral("%1").arg(i & 0xFF, 2, 16, QLatin1Char('0'));
            hexPairsB << QStringLiteral("%1").arg((i + 1) & 0xFF, 2, 16, QLatin1Char('0'));
        }
        const QString bodyA = header
            + QStringLiteral("[HKEY_CURRENT_USER\\Software\\CompareLongTest]\r\n")
            + QStringLiteral("\"LongText\"=\"") + longStrA + QStringLiteral("\"\r\n")
            + QStringLiteral("\"LongBin\"=hex:") + hexPairsA.join(',') + QStringLiteral("\r\n")
            + QStringLiteral("\"SameLong\"=\"") + eqLongStr + QStringLiteral("\"\r\n");
        const QString bodyB = header
            + QStringLiteral("[HKEY_CURRENT_USER\\Software\\CompareLongTest]\r\n")
            + QStringLiteral("\"LongText\"=\"") + longStrB + QStringLiteral("\"\r\n")
            + QStringLiteral("\"LongBin\"=hex:") + hexPairsB.join(',') + QStringLiteral("\r\n")
            + QStringLiteral("\"SameLong\"=\"") + eqLongStr + QStringLiteral("\"\r\n");
        failures += !require(writeUtf16(longLeft, bodyA) && writeUtf16(longRight, bodyB),
                             "long registry fixtures should be written");
        const auto longRes = registrycompare::compareRegistryExports(longLeft, longRight, options);
        bool sawFullStr = false;
        bool sawFullBin = false;
        bool sawFullEqual = false;
        for (const auto& d : longRes.differences) {
            if (d.identity.endsWith(QStringLiteral("longtext"), Qt::CaseInsensitive)) {
                sawFullStr = (d.valueA == longStrA && d.valueB == longStrB);
            } else if (d.identity.endsWith(QStringLiteral("longbin"), Qt::CaseInsensitive)) {
                sawFullBin = (d.valueA.size() == 128 && d.valueB.size() == 128);
            }
        }
        for (const auto& eq : longRes.equalEntries) {
            if (eq.identity.endsWith(QStringLiteral("samelong"), Qt::CaseInsensitive)) {
                sawFullEqual = (eq.typeA == QStringLiteral("REG_SZ") && eq.valueA == eqLongStr);
            }
        }
        failures += !require(longRes.ok && sawFullStr && sawFullBin && sawFullEqual,
                             "registry comparer must retain full >96-char values in both differences and equalEntries");

        const QString longPatch = directory.filePath(QStringLiteral("long_patch.reg"));
        QString patchErr;
        failures += !require(registrycompare::exportRegistryPatch(longRes.differences, true, longPatch, &patchErr),
                             "long registry patch export should succeed");
        const auto verifyPatch = registrycompare::compareRegistryExports(longPatch, longRight, options);
        bool longTextMatchesRight = true;
        for (const auto& d : verifyPatch.differences) {
            if (d.identity.endsWith(QStringLiteral("longtext"), Qt::CaseInsensitive)
                || d.identity.endsWith(QStringLiteral("longbin"), Qt::CaseInsensitive)) {
                longTextMatchesRight = false;
            }
        }
        failures += !require(verifyPatch.ok && longTextMatchesRight,
                             "exported .reg patch must preserve full >96-char REG_SZ and REG_BINARY without truncation corruption");
    }

    // v6.2.0-4b: Read-only live Windows registry tree snapshotter (KEY_READ only)
    {
        QString rootName, subKey, parseErr;
        failures += !require(regsnapshot::isLiveRegistryPath(QStringLiteral("HKCU\\Environment"))
                                 && regsnapshot::isLiveRegistryPath(QStringLiteral("reg://HKEY_CURRENT_USER/Environment"))
                                 && !regsnapshot::isLiveRegistryPath(QStringLiteral("C:\\temp\\a.reg"))
                                 && regsnapshot::parseLiveRegistryPath(
                                        QStringLiteral("reg://hkcu/Environment/"), &rootName, &subKey, &parseErr)
                                 && rootName == QStringLiteral("HKEY_CURRENT_USER")
                                 && subKey == QStringLiteral("Environment")
                                 && !regsnapshot::parseLiveRegistryPath(
                                        QStringLiteral("HKINVALID\\Sub"), &rootName, &subKey, &parseErr),
                             "parseLiveRegistryPath should normalize valid hives and reject invalid paths");
#ifdef Q_OS_WIN
        const QString snapA = directory.filePath(QStringLiteral("live_env_a.reg"));
        regsnapshot::LiveSnapshotOptions snapOpts;
        snapOpts.maxDepth = 2;
        snapOpts.maxKeys = 64;
        const auto snapRes = regsnapshot::exportLiveKeyToRegFile(
            QStringLiteral("HKCU\\Environment"), snapA, snapOpts);
        QFile snapFile(snapA);
        failures += !require(snapRes.ok && snapRes.keysRead >= 1
                                 && snapFile.open(QIODevice::ReadOnly)
                                 && snapFile.read(2) == QByteArray("\xFF\xFE", 2),
                             "exportLiveKeyToRegFile should snapshot HKCU\\Environment as UTF-16LE BOM .reg");
        snapFile.close();

        const auto selfCmp = registrycompare::compareRegistryExports(snapA, snapA, options);
        failures += !require(selfCmp.ok && selfCmp.equal,
                             "live Windows registry snapshot should parse and compare equal with itself");

        const auto missingRes = regsnapshot::exportLiveKeyToRegFile(
            QStringLiteral("HKCU\\Software\\__Compare_NonExistent_LiveKey_99999__"),
            directory.filePath(QStringLiteral("missing_live.reg")), snapOpts);
        failures += !require(!missingRes.ok && !missingRes.error.isEmpty(),
                             "missing live registry key should fail with Chinese diagnostic");

        const auto cancelRes = regsnapshot::exportLiveKeyToRegFile(
            QStringLiteral("HKCU\\Environment"),
            directory.filePath(QStringLiteral("cancel_live.reg")), snapOpts,
            []() { return true; });
        failures += !require(cancelRes.canceled && !cancelRes.ok,
                             "live registry snapshot should honor cancellation immediately");
#endif
    }

    // v6.6.0-2 Track 4C regressions: preserve original key/value casing, decode REG_EXPAND_SZ / REG_MULTI_SZ / REG_QWORD,
    // and verify lossless .reg patch round-trip
    {
        const QString richLeft = directory.filePath(QStringLiteral("rich_left.reg"));
        const QString richRight = directory.filePath(QStringLiteral("rich_right.reg"));
        // "C:\\App" in UTF-16LE hex + NUL: 43,00,3a,00,5c,00,41,00,70,00,70,00,00,00
        // "A\0B\0\0" in UTF-16LE hex: 41,00,00,00,42,00,00,00,00,00
        // QWORD 42 (0x2a) LE: 2a,00,00,00,00,00,00,00
        const QString bodyL = header
            + QStringLiteral("[HKEY_CURRENT_USER\\Software\\MyApp\\SubKey]\r\n")
            + QStringLiteral("\"ExpandPath\"=hex(2):43,00,3a,00,5c,00,41,00,70,00,70,00,00,00\r\n")
            + QStringLiteral("\"MultiList\"=hex(7):41,00,00,00,42,00,00,00,00,00\r\n")
            + QStringLiteral("\"BigNum\"=hex(b):2a,00,00,00,00,00,00,00\r\n");
        const QString bodyR = header
            + QStringLiteral("[HKEY_CURRENT_USER\\Software\\MyApp\\SubKey]\r\n")
            + QStringLiteral("\"ExpandPath\"=hex(2):44,00,3a,00,5c,00,41,00,70,00,70,00,00,00\r\n")
            + QStringLiteral("\"MultiList\"=hex(7):41,00,00,00,43,00,00,00,00,00\r\n")
            + QStringLiteral("\"BigNum\"=hex(b):64,00,00,00,00,00,00,00\r\n");
        failures += !require(writeUtf16(richLeft, bodyL) && writeUtf16(richRight, bodyR),
                             "rich registry type fixtures should be written");
        const auto richRes = registrycompare::compareRegistryExports(richLeft, richRight, options);
        bool sawExpand = false, sawMulti = false, sawQword = false, sawCasing = false;
        for (const auto& d : richRes.differences) {
            if (d.keyPath == QStringLiteral("HKEY_CURRENT_USER\\Software\\MyApp\\SubKey")) {
                sawCasing = true;
            }
            if (d.valueName == QStringLiteral("ExpandPath")) {
                sawExpand = (d.typeA == QStringLiteral("REG_EXPAND_SZ")
                             && d.valueA == QStringLiteral("C:\\App")
                             && d.valueB == QStringLiteral("D:\\App"));
            } else if (d.valueName == QStringLiteral("MultiList")) {
                sawMulti = (d.typeA == QStringLiteral("REG_MULTI_SZ")
                            && d.valueA == QStringLiteral("A | B")
                            && d.valueB == QStringLiteral("A | C"));
            } else if (d.valueName == QStringLiteral("BigNum")) {
                sawQword = (d.typeA == QStringLiteral("REG_QWORD")
                            && d.valueA.contains(QStringLiteral("(42)"))
                            && d.valueB.contains(QStringLiteral("(100)")));
            }
        }
        failures += !require(richRes.ok && sawCasing && sawExpand && sawMulti && sawQword,
                             "registry comparer should preserve original casing and decode REG_EXPAND_SZ/REG_MULTI_SZ/REG_QWORD");

        const QString richPatch = directory.filePath(QStringLiteral("rich_patch.reg"));
        QString richPatchErr;
        failures += !require(registrycompare::exportRegistryPatch(richRes.differences, true, richPatch, &richPatchErr),
                             "rich registry patch export should succeed");
        const auto richVerify = registrycompare::compareRegistryExports(richPatch, richRight, options);
        bool richValuesMatch = true;
        for (const auto& d : richVerify.differences) {
            if (d.identity.startsWith(QStringLiteral("V:"))) {
                richValuesMatch = false;
            }
        }
        failures += !require(richVerify.ok && richValuesMatch,
                             "exported .reg patch must losslessly round-trip REG_EXPAND_SZ, REG_MULTI_SZ, and REG_QWORD");
    }

    // v9.0.0 Bug 7a regression: REG_SZ containing newlines exported as hex(1): must parse cleanly without line fracture
    {
        // "Line1\r\nLine2" in UTF-16LE hex + NUL
        const QString hex1Left = directory.filePath(QStringLiteral("hex1_left.reg"));
        const QString hex1Right = directory.filePath(QStringLiteral("hex1_right.reg"));
        const QString h1L = header
            + QStringLiteral("[HKEY_CURRENT_USER\\Software\\MyApp\\Multiline]\r\n")
            + QStringLiteral("\"Note\"=hex(1):4c,00,69,00,6e,00,65,00,31,00,0d,00,0a,00,4c,00,69,00,6e,00,65,00,32,00,00,00\r\n");
        const QString h1R = header
            + QStringLiteral("[HKEY_CURRENT_USER\\Software\\MyApp\\Multiline]\r\n")
            + QStringLiteral("\"Note\"=hex(1):4c,00,69,00,6e,00,65,00,31,00,0d,00,0a,00,4c,00,69,00,6e,00,65,00,33,00,00,00\r\n");
        failures += !require(writeUtf16(hex1Left, h1L) && writeUtf16(hex1Right, h1R),
                             "hex(1) multiline REG_SZ fixtures should be written");
        const auto h1Res = registrycompare::compareRegistryExports(hex1Left, hex1Right, options);
        bool sawNoteDiff = false;
        for (const auto& d : h1Res.differences) {
            if (d.valueName == QStringLiteral("Note")) {
                sawNoteDiff = (d.typeA == QStringLiteral("REG_SZ")
                               && d.valueA == QStringLiteral("Line1\nLine2")
                               && d.valueB == QStringLiteral("Line1\nLine3"));
            }
        }
        failures += !require(h1Res.ok && sawNoteDiff,
                             "registry comparer must decode hex(1) multiline REG_SZ cleanly");
    }

    if (failures == 0) {
        std::cout << "All registry comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
