#include "filesearcher.h"
#include "filereplacer.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly)
        && file.write(data) == data.size();
}

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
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

    const QString path = directory.filePath(QStringLiteral("search.bin"));
    const QByteArray data("00ABCDEF11ABCDEF22", 18);
    if (!require(writeFile(path, data), "test file should be written")) {
        return 1;
    }

    int failures = 0;

    const binsearch::SearchResult first = binsearch::searchFile(
        path, QByteArray("ABCDEF", 6), 0, 0, 4);
    failures += !require(first.ok && first.found && first.offset == 2,
                         "pattern crossing block boundary should be found");

    const binsearch::SearchResult second = binsearch::searchFile(
        path, QByteArray("ABCDEF", 6), 3, 0, 5);
    failures += !require(second.ok && second.found && second.offset == 10,
                         "start offset should skip the first match");

    const binsearch::SearchResult limited = binsearch::searchFile(
        path, QByteArray("ABCDEF", 6), 3, 10, 4);
    failures += !require(limited.ok && !limited.found,
                         "end offset should exclude matches outside the range");

    const binsearch::SearchResult missing = binsearch::searchFile(
        path, QByteArray("FFFF", 4), 0, 0, 3);
    failures += !require(missing.ok && !missing.found
                         && missing.bytesScanned == missing.totalBytes,
                         "missing pattern should scan the full range");

    const binsearch::SearchResult canceled = binsearch::searchFile(
        path,
        QByteArray("ABC", 3),
        0,
        0,
        4,
        []() { return true; });
    failures += !require(canceled.canceled && !canceled.ok,
                         "cancellation should stop the search");

    const binsearch::SearchResult empty = binsearch::searchFile(
        path, QByteArray(), 0, 0, 4);
    failures += !require(!empty.ok && !empty.error.isEmpty(),
                         "empty pattern should be rejected");

    const binsearch::SearchResult backwardLast = binsearch::searchFileBackward(
        path, QByteArray("ABCDEF", 6), 0, 0, 4);
    failures += !require(backwardLast.ok && backwardLast.found && backwardLast.offset == 10,
                         "backward search should return the last match across blocks");

    const binsearch::SearchResult backwardLimited = binsearch::searchFileBackward(
        path, QByteArray("ABCDEF", 6), 0, 10, 4);
    failures += !require(backwardLimited.ok && backwardLimited.found
                         && backwardLimited.offset == 2,
                         "backward end offset should exclude the later match");

    const QString overlapPath = directory.filePath(QStringLiteral("overlap.bin"));
    failures += !require(writeFile(overlapPath, QByteArray("ABABA", 5)),
                         "overlap test file should be written");
    const binsearch::SearchResult backwardOverlap = binsearch::searchFileBackward(
        overlapPath, QByteArray("ABA", 3), 0, 4, 2);
    failures += !require(backwardOverlap.ok && backwardOverlap.found
                         && backwardOverlap.offset == 0,
                         "backward search should find overlapping previous matches");

    const binsearch::SearchResult backwardCanceled = binsearch::searchFileBackward(
        path,
        QByteArray("ABC", 3),
        0,
        0,
        4,
        []() { return true; });
    failures += !require(backwardCanceled.canceled && !backwardCanceled.ok,
                         "backward cancellation should stop the search");

    const QString maskedPath = directory.filePath(QStringLiteral("masked.bin"));
    const QByteArray maskedData = QByteArray::fromHex("10A1FF20AF0030B2FF");
    failures += !require(writeFile(maskedPath, maskedData),
                         "masked search file should be written");
    const binsearch::SearchResult maskedForward = binsearch::searchFileMasked(
        maskedPath, QByteArray::fromHex("A0FF"), QByteArray::fromHex("F0FF"),
        0, 0, 2);
    failures += !require(maskedForward.ok && maskedForward.found
                         && maskedForward.offset == 1,
                         "high-nibble wildcard search should cross block boundaries");

    const binsearch::SearchResult maskedBackward = binsearch::searchFileBackwardMasked(
        maskedPath, QByteArray::fromHex("0F00"), QByteArray::fromHex("0FFF"),
        0, 0, 3);
    failures += !require(maskedBackward.ok && maskedBackward.found
                         && maskedBackward.offset == 4,
                         "low-nibble wildcard search should work backwards");

    const binsearch::SearchResult allWildcard = binsearch::searchFileMasked(
        maskedPath, QByteArray(2, char(0)), QByteArray(2, char(0)),
        3, 6, 2);
    failures += !require(allWildcard.ok && allWildcard.found
                         && allWildcard.offset == 3,
                         "all-wildcard search should honor the requested range");

    const binsearch::SearchResult invalidMask = binsearch::searchFileMasked(
        maskedPath, QByteArray::fromHex("A0FF"), QByteArray(1, char(0xF0)),
        0, 0, 2);
    failures += !require(!invalidMask.ok && !invalidMask.error.isEmpty(),
                         "mismatched search masks should be rejected");

    const QString replacePath = directory.filePath(QStringLiteral("replace.bin"));
    failures += !require(writeFile(replacePath, data),
                         "replacement test file should be written");
    quint64 lastProgress = 0;
    const binreplace::ReplaceResult replaced = binreplace::replaceAllInFile(
        replacePath, QByteArray("ABCDEF", 6), QByteArray("UVWXYZ", 6),
        0, 0, 4, binreplace::CancelCallback(),
        [&lastProgress](quint64, quint64 processed, quint64) {
            lastProgress = processed;
        });
    failures += !require(replaced.ok && replaced.replacements == 2
                         && lastProgress == static_cast<quint64>(data.size())
                         && readFile(replacePath) == QByteArray("00UVWXYZ11UVWXYZ22", 18),
                         "replace all should handle multiple cross-block matches atomically");

    failures += !require(writeFile(replacePath, data),
                         "limited replacement file should be reset");
    const binreplace::ReplaceResult limitedReplace = binreplace::replaceAllInFile(
        replacePath, QByteArray("ABCDEF", 6), QByteArray("UVWXYZ", 6), 0, 10, 3);
    failures += !require(limitedReplace.ok && limitedReplace.replacements == 1
                         && readFile(replacePath) == QByteArray("00UVWXYZ11ABCDEF22", 18),
                         "replacement end offset should preserve the suffix");

    const QByteArray beforeMissing = readFile(replacePath);
    const binreplace::ReplaceResult noReplace = binreplace::replaceAllInFile(
        replacePath, QByteArray("NOT", 3), QByteArray("YES", 3), 0, 0, 2);
    failures += !require(noReplace.ok && noReplace.replacements == 0
                         && readFile(replacePath) == beforeMissing,
                         "zero matches should leave the original file unchanged");

    int replaceCancelChecks = 0;
    const binreplace::ReplaceResult canceledReplace = binreplace::replaceAllInFile(
        replacePath, QByteArray("ABC", 3), QByteArray("XYZ", 3), 0, 0, 2,
        [&replaceCancelChecks]() { return ++replaceCancelChecks > 2; });
    failures += !require(canceledReplace.canceled && !canceledReplace.ok
                         && canceledReplace.bytesProcessed > 0
                         && readFile(replacePath) == beforeMissing,
                         "canceled replacement should roll back the temporary file");

    failures += !require(writeFile(replacePath, QByteArray("AAAAA", 5)),
                         "overlap replacement file should be written");
    const binreplace::ReplaceResult overlapReplace = binreplace::replaceAllInFile(
        replacePath, QByteArray("AA", 2), QByteArray("BB", 2), 0, 0, 1);
    failures += !require(overlapReplace.ok && overlapReplace.replacements == 2
                         && readFile(replacePath) == QByteArray("BBBBA", 5),
                         "replace all should use deterministic non-overlapping matches");

    failures += !require(writeFile(replacePath, data),
                         "shrinking replacement file should be reset");
    const binreplace::ReplaceResult shrinkingReplace = binreplace::replaceAllInFile(
        replacePath, QByteArray("ABCDEF", 6), QByteArray("X", 1), 0, 0, 4);
    failures += !require(shrinkingReplace.ok && shrinkingReplace.replacements == 2
                         && readFile(replacePath) == QByteArray("00X11X22", 8),
                         "replace all should shrink multiple cross-block matches");

    failures += !require(writeFile(replacePath, data),
                         "growing replacement file should be reset");
    const binreplace::ReplaceResult growingReplace = binreplace::replaceAllInFile(
        replacePath, QByteArray("ABCDEF", 6), QByteArray("LONGER!!", 8), 0, 10, 3);
    failures += !require(growingReplace.ok && growingReplace.replacements == 1
                         && readFile(replacePath) == QByteArray("00LONGER!!11ABCDEF22", 20),
                         "variable-length range replacement should preserve the original suffix");

    failures += !require(writeFile(replacePath, QByteArray("ABxxAB", 6)),
                         "deletion replacement file should be written");
    const binreplace::ReplaceResult deletingReplace = binreplace::replaceAllInFile(
        replacePath, QByteArray("AB", 2), QByteArray(), 0, 0, 1);
    failures += !require(deletingReplace.ok && deletingReplace.replacements == 2
                         && readFile(replacePath) == QByteArray("xx", 2),
                         "empty replacement should delete every non-overlapping match");

    const QByteArray oversizedReplacement(1024 * 1024 + 1, 'X');
    const QByteArray beforeOversized = readFile(replacePath);
    const binreplace::ReplaceResult oversized = binreplace::replaceAllInFile(
        replacePath, QByteArray("x", 1), oversizedReplacement, 0, 0, 4);
    failures += !require(!oversized.ok && !oversized.error.isEmpty()
                         && readFile(replacePath) == beforeOversized,
                         "replacement data above 1 MiB should be rejected without modifying the file");

    failures += !require(writeFile(maskedPath, maskedData),
                         "masked replacement file should be reset");
    const binreplace::ReplaceResult maskedReplace = binreplace::replaceAllInFileMasked(
        maskedPath, QByteArray::fromHex("A0"), QByteArray::fromHex("F0"),
        QByteArray::fromHex("DEAD"), 0, 0, 2);
    failures += !require(maskedReplace.ok && maskedReplace.replacements == 2
                         && readFile(maskedPath)
                            == QByteArray::fromHex("10DEADFF20DEAD0030B2FF"),
                         "masked replace all should grow every non-overlapping match");

    const QByteArray beforeInvalidMask = readFile(maskedPath);
    const binreplace::ReplaceResult invalidReplaceMask = binreplace::replaceAllInFileMasked(
        maskedPath, QByteArray::fromHex("A0FF"), QByteArray(1, char(0xF0)),
        QByteArray::fromHex("00"), 0, 0, 2);
    failures += !require(!invalidReplaceMask.ok && !invalidReplaceMask.error.isEmpty()
                         && readFile(maskedPath) == beforeInvalidMask,
                         "mismatched replacement masks should not modify the file");

    if (failures == 0) {
        std::cout << "All file search tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
