#include "foldercopy.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString source = directory.filePath(QStringLiteral("source.bin"));
    const QString destination = directory.filePath(QStringLiteral("nested/destination.bin"));
    QDir().mkpath(QFileInfo(source).absolutePath());
    if (!require(writeFile(source, QByteArray("0123456789ABCDEF")),
                 "source fixture should be written")) {
        return 1;
    }

    foldercopy::CopyOperation operation;
    operation.sourcePath = source;
    operation.destinationPath = destination;
    operation.relativePath = QStringLiteral("nested/destination.bin");
    QVector<foldercopy::CopyProgress> progress;
    const foldercopy::CopyResult copied = foldercopy::copyFilesAtomically(
        QVector<foldercopy::CopyOperation>() << operation,
        3,
        foldercopy::CancelCallback(),
        [&progress](const foldercopy::CopyProgress& value) { progress.append(value); });
    int failures = 0;
    failures += !require(copied.ok && !copied.canceled
                         && readFile(destination) == QByteArray("0123456789ABCDEF"),
                         "streamed copy should create nested destination atomically");
    failures += !require(!progress.isEmpty()
                         && progress.last().filesCopied == 1
                         && progress.last().bytesCopied == 16,
                         "copy progress should report committed files and bytes");

    const QString cancelSource = directory.filePath(QStringLiteral("cancel-source.bin"));
    const QString cancelDestination = directory.filePath(QStringLiteral("cancel-destination.bin"));
    writeFile(cancelSource, QByteArray("abcdefghijklmnopqrstuvwxyz"));
    writeFile(cancelDestination, QByteArray("original"));
    foldercopy::CopyOperation cancelOperation;
    cancelOperation.sourcePath = cancelSource;
    cancelOperation.destinationPath = cancelDestination;
    cancelOperation.relativePath = QStringLiteral("cancel-destination.bin");
    bool cancelNow = false;
    const foldercopy::CopyResult canceled = foldercopy::copyFilesAtomically(
        QVector<foldercopy::CopyOperation>() << cancelOperation,
        4,
        [&cancelNow]() { return cancelNow; },
        [&cancelNow](const foldercopy::CopyProgress&) { cancelNow = true; });
    failures += !require(canceled.canceled && !canceled.ok
                         && readFile(cancelDestination) == QByteArray("original"),
                         "canceled copy should preserve the previous destination");

    foldercopy::CopyOperation sameOperation;
    sameOperation.sourcePath = source;
    sameOperation.destinationPath = source;
    const foldercopy::CopyResult samePath = foldercopy::copyFilesAtomically(
        QVector<foldercopy::CopyOperation>() << sameOperation, 4);
    failures += !require(!samePath.ok && !samePath.error.isEmpty()
                         && readFile(source) == QByteArray("0123456789ABCDEF"),
                         "copying onto the source should be rejected without data loss");

    foldercopy::CopyOperation missingOperation;
    missingOperation.sourcePath = directory.filePath(QStringLiteral("missing.bin"));
    missingOperation.destinationPath = directory.filePath(QStringLiteral("missing-copy.bin"));
    const foldercopy::CopyResult missing = foldercopy::copyFilesAtomically(
        QVector<foldercopy::CopyOperation>() << missingOperation, 4);
    failures += !require(!missing.ok && !missing.error.isEmpty(),
                         "missing source should return a diagnostic");

#ifdef Q_OS_WIN
    // v7.8.0: NTFS attribute preservation across atomic copy
    {
        const QString attrSrc = directory.filePath(QStringLiteral("hidden_src.bin"));
        const QString attrDst = directory.filePath(QStringLiteral("hidden_dst.bin"));
        failures += !require(writeFile(attrSrc, QByteArray("ntfs-attrs-test")),
                             "attribute source fixture should be written");
        const std::wstring wSrc = QDir::toNativeSeparators(attrSrc).toStdWString();
        const std::wstring wDst = QDir::toNativeSeparators(attrDst).toStdWString();
        SetFileAttributesW(wSrc.c_str(), FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_ARCHIVE);
        foldercopy::CopyOperation attrOp;
        attrOp.sourcePath = attrSrc;
        attrOp.destinationPath = attrDst;
        attrOp.relativePath = QStringLiteral("hidden_dst.bin");
        const foldercopy::CopyResult attrRes = foldercopy::copyFilesAtomically(
            QVector<foldercopy::CopyOperation>() << attrOp, 64);
        const DWORD dstAttrs = GetFileAttributesW(wDst.c_str());
        SetFileAttributesW(wSrc.c_str(), FILE_ATTRIBUTE_NORMAL);
        SetFileAttributesW(wDst.c_str(), FILE_ATTRIBUTE_NORMAL);
        failures += !require(attrRes.ok && dstAttrs != INVALID_FILE_ATTRIBUTES
                                 && (dstAttrs & FILE_ATTRIBUTE_HIDDEN) != 0,
                             "copyFilesAtomically should preserve NTFS Hidden attribute on Windows");
    }
#endif

    if (failures == 0) {
        std::cout << "All folder copy tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
