#include "executablecomparer.h"
#include "peauthenticode.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

QByteArray utf16Le(const QString& value)
{
    QByteArray result;
    result.reserve(value.size() * 2);
    for (int i = 0; i < value.size(); ++i) {
        const ushort code = value.at(i).unicode();
        result.append(static_cast<char>(code & 0xff));
        result.append(static_cast<char>((code >> 8) & 0xff));
    }
    return result;
}

bool copyFile(const QString& source, const QString& target)
{
    QFile::remove(target);
    return QFile::copy(source, target);
}

bool patchDescription(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite)) {
        return false;
    }
    QByteArray data = file.readAll();
    const QByteArray before = utf16Le(
        QStringLiteral("Executable compare fixture A"));
    const QByteArray after = utf16Le(
        QStringLiteral("Executable compare fixture B"));
    if (before.size() != after.size()) {
        return false;
    }
    int replacements = 0;
    int offset = 0;
    while ((offset = data.indexOf(before, offset)) >= 0) {
        data.replace(offset, before.size(), after);
        offset += after.size();
        ++replacements;
    }
    if (replacements == 0) {
        return false;
    }
    return file.seek(0)
        && file.write(data) == data.size()
        && file.resize(data.size())
        && file.flush();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    const QString self = QCoreApplication::applicationFilePath();
    const QString leftPath = directory.filePath(QStringLiteral("left.exe"));
    const QString rightPath = directory.filePath(QStringLiteral("right.exe"));
    int failures = 0;
    failures += !require(copyFile(self, leftPath) && copyFile(self, rightPath),
                         "versioned executable fixtures should be copied");

    QVector<executablecompare::ExecutableProgress> progress;
    executablecompare::ExecutableCompareResult result =
        executablecompare::compareExecutables(
            leftPath,
            rightPath,
            executablecompare::CancelCallback(),
            [&progress](const executablecompare::ExecutableProgress& value) {
                progress.append(value);
            });
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "identical executable metadata should compare equal");
    failures += !require(result.left.fields.value(QString::fromUtf8("文件版本（固定）"))
                             == QStringLiteral("1.2.3.4")
                         && result.left.fields.value(QString::fromUtf8("文件说明"))
                             == QStringLiteral("Executable compare fixture A")
                         && result.left.fields.contains(QString::fromUtf8("节数量"))
                         && result.left.fields.contains(QString::fromUtf8("入口点"))
                         && result.left.fields.contains(QString::fromUtf8("镜像大小（字节）"))
                         && result.left.fields.contains(QString::fromUtf8("节 [.text] 虚拟大小"))
                         && !result.left.fields.contains(QString::fromUtf8("PE/Section/1/名称"))
                         && result.left.fields.contains(QString::fromUtf8("导入 DLL 数量"))
                         && result.left.fields.contains(QString::fromUtf8("导入函数总数"))
                         && result.left.fields.contains(QString::fromUtf8("导入 DLL 列表"))
                         && !result.left.imports.isEmpty()
                         && result.left.fields.contains(QString::fromUtf8("数字签名")),
                         "version fields, clean PE headers, name-aligned sections, structured import functions, and signature fields should be extracted");
#ifdef Q_OS_WIN
    const QDir sys32Dir(QDir(qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows")))
                            .filePath(QStringLiteral("System32")));
    const QString kernel32 = sys32Dir.filePath(QStringLiteral("kernel32.dll"));
    if (QFileInfo::exists(kernel32)) {
        const auto k32Res = executablecompare::compareExecutables(kernel32, kernel32);
        failures += !require(k32Res.ok && k32Res.equal
                                 && k32Res.left.fields.contains(QString::fromUtf8("导出数量"))
                                 && k32Res.left.fields.contains(QString::fromUtf8("导出模块名"))
                                 && k32Res.left.fields.contains(QString::fromUtf8("导出序号基址"))
                                 && k32Res.left.fields.contains(QString::fromUtf8("按名导出数"))
                                 && k32Res.left.exports.size() > 100
                                 && k32Res.left.fields.value(QString::fromUtf8("导出符号摘要 SHA-256"))
                                        .size() == 64,
                             "Windows system DLL should expose full structured PE export symbols, ordinals, and SHA-256 digest");
        const auto k32VsSelf = executablecompare::compareExecutables(kernel32, leftPath);
        failures += !require(k32VsSelf.ok && !k32VsSelf.equal
                                 && !k32VsSelf.exportDifferences.isEmpty()
                                 && !k32VsSelf.importDifferences.isEmpty(),
                             "comparing two different PE modules should produce function-level export and import differences");
    }
    const QString ntoskrnl = sys32Dir.filePath(QStringLiteral("ntoskrnl.exe"));
    if (QFileInfo::exists(ntoskrnl)) {
        const auto ntRes = executablecompare::compareExecutables(ntoskrnl, ntoskrnl);
        const auto sigInfo = executablecompare::inspectAuthenticodeSignature(ntoskrnl);
        failures += !require(ntRes.ok && ntRes.equal && sigInfo.parsed
                                 && !sigInfo.subjectName.isEmpty()
                                 && !sigInfo.issuerName.isEmpty()
                                 && sigInfo.thumbprintSha1.size() == 40
                                 && ntRes.left.fields.contains(QString::fromUtf8("签名者主题"))
                                 && ntRes.left.fields.contains(QString::fromUtf8("颁发者"))
                                 && ntRes.left.fields.contains(QString::fromUtf8("证书指纹 SHA-1")),
                             "embedded-signed Windows kernel PE should expose Authenticode signer subject, issuer, and SHA-1 thumbprint");
    }
    const auto unsignedSig = executablecompare::inspectAuthenticodeSignature(leftPath);
    failures += !require(!unsignedSig.parsed && !unsignedSig.hasEmbeddedSignature,
                         "unsigned local test binary should report no embedded Authenticode signature cleanly");
#endif
    failures += !require(!progress.isEmpty()
                         && progress.last().filesProcessed == 2
                         && progress.last().filesTotal == 2,
                         "executable comparison should report both files processed");

    failures += !require(patchDescription(rightPath),
                         "right executable description should be patched in place");
    result = executablecompare::compareExecutables(leftPath, rightPath);
    bool foundDescription = false;
    for (int i = 0; i < result.differences.size(); ++i) {
        const executablecompare::ExecutableDifference& difference = result.differences.at(i);
        if (difference.field == QString::fromUtf8("文件说明")
            && difference.leftValue == QStringLiteral("Executable compare fixture A")
            && difference.rightValue == QStringLiteral("Executable compare fixture B")) {
            foundDescription = true;
        }
    }
    failures += !require(result.ok && !result.equal && foundDescription,
                         "changed executable version strings should be reported exactly");

    const QString invalidPath = directory.filePath(QStringLiteral("invalid.exe"));
    QFile invalid(invalidPath);
    failures += !require(invalid.open(QIODevice::WriteOnly)
                         && invalid.write("not a PE") == 8,
                         "invalid PE fixture should be written");
    invalid.close();
    result = executablecompare::compareExecutables(invalidPath, rightPath);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "invalid PE files should be rejected with a diagnostic");
    result = executablecompare::compareExecutables(
        directory.filePath(QStringLiteral("missing.exe")), rightPath);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "missing executable files should be rejected");
    result = executablecompare::compareExecutables(
        leftPath,
        rightPath,
        []() { return true; });
    failures += !require(result.canceled && !result.ok,
                         "executable comparison should honor cancellation before reading");

    // v7.8.0: Lightweight PE FileVersion extraction (readPeFileVersionFast)
    {
        QString fastVer;
        failures += !require(executablecompare::readPeFileVersionFast(leftPath, &fastVer)
                                 && fastVer == QStringLiteral("1.2.3.4"),
                             "readPeFileVersionFast should extract fixed PE FileVersion 1.2.3.4");
#ifdef Q_OS_WIN
        const QDir sysDir(QDir(qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows")))
                              .filePath(QStringLiteral("System32")));
        const QString k32 = sysDir.filePath(QStringLiteral("kernel32.dll"));
        if (QFileInfo::exists(k32)) {
            QString k32Ver;
            failures += !require(executablecompare::readPeFileVersionFast(k32, &k32Ver)
                                     && k32Ver.count(QLatin1Char('.')) == 3,
                                 "readPeFileVersionFast should extract 4-part version from system kernel32.dll");
        }
#endif
        QString badVer = QStringLiteral("stale");
        failures += !require(!executablecompare::readPeFileVersionFast(invalidPath, &badVer)
                                 && badVer.isEmpty(),
                             "readPeFileVersionFast should reject non-PE file and clear output");
        failures += !require(!executablecompare::readPeFileVersionFast(
                                 directory.filePath(QStringLiteral("missing.exe")), &badVer),
                             "readPeFileVersionFast should return false for missing file");
        failures += !require(!executablecompare::readPeFileVersionFast(QString(), &badVer)
                                 && !executablecompare::readPeFileVersionFast(leftPath, nullptr),
                             "readPeFileVersionFast should guard empty path and null output safely");
    }

    if (failures == 0) {
        std::cout << "All executable comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
