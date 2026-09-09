#include "textmerger.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) std::cerr << "FAILED: " << message << std::endl;
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) return 1;
    const QString base = directory.filePath(QStringLiteral("base.txt"));
    const QString left = directory.filePath(QStringLiteral("left.txt"));
    const QString right = directory.filePath(QStringLiteral("right.txt"));
    int failures = 0;

    failures += !require(writeFile(base, "one\ntwo\nthree\n")
                         && writeFile(left, "one\nLEFT\nthree\n")
                         && writeFile(right, "one\ntwo\nRIGHT\n"),
                         "independent fixtures should be written");
    textmerge::TextMergeResult result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && result.clean && result.conflicts.isEmpty()
                         && result.mergedText == QByteArray("one\nLEFT\nRIGHT\n"),
                         "independent left and right edits should merge cleanly");

    failures += !require(writeFile(left, "one\nSAME\nthree\n")
                         && writeFile(right, "one\nSAME\nthree\n"),
                         "identical edit fixtures should be written");
    result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && result.clean
                         && result.mergedText == QByteArray("one\nSAME\nthree\n"),
                         "identical edits should be emitted once");

    failures += !require(writeFile(left, "one\nLEFT\nthree\n")
                         && writeFile(right, "one\nRIGHT\nthree\n"),
                         "conflict fixtures should be written");
    result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && !result.clean && result.conflicts.size() == 1
                         && result.conflicts.first().baseStartLine == 2
                         && result.conflicts.first().baseEndLine == 2
                         && result.conflicts.first().baseText == QByteArray("two\n")
                         && result.conflicts.first().leftText == QByteArray("LEFT\n")
                         && result.conflicts.first().rightText == QByteArray("RIGHT\n")
                         && result.mergedText.mid(
                                static_cast<int>(result.conflicts.first().outputOffset),
                                static_cast<int>(result.conflicts.first().outputLength))
                            == QByteArray("<<<<<<< LEFT\nLEFT\n||||||| BASE\ntwo\n=======\nRIGHT\n>>>>>>> RIGHT\n")
                         && result.mergedText.contains("<<<<<<< LEFT\nLEFT\n")
                         && result.mergedText.contains("||||||| BASE\ntwo\n")
                         && result.mergedText.contains("=======\nRIGHT\n")
                         && result.mergedText.contains(">>>>>>> RIGHT\n"),
                         "overlapping edits should produce one explicit conflict");

    failures += !require(writeFile(left, "zero\none\ntwo\nthree\n")
                         && writeFile(right, "one\ntwo\nthree\nfour\n"),
                         "insertion fixtures should be written");
    result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && result.clean
                         && result.mergedText == QByteArray("zero\none\ntwo\nthree\nfour\n"),
                         "independent boundary insertions should merge cleanly");

    failures += !require(writeFile(left, "one\nthree\n")
                         && writeFile(right, "one\ntwo\nthree\n"),
                         "deletion fixtures should be written");
    result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && result.clean
                         && result.mergedText == QByteArray("one\nthree\n"),
                         "one-sided deletion should merge cleanly");

    failures += !require(writeFile(left, "one\n  TWO  \nthree\n")
                         && writeFile(right, "one\ntwo\nthree\n"),
                         "normalization fixtures should be written");
    textmerge::TextMergeOptions normalizedOptions;
    normalizedOptions.ignoreWhitespace = true;
    normalizedOptions.ignoreCase = true;
    result = textmerge::mergeTextFiles(base, left, right, normalizedOptions);
    failures += !require(result.ok && result.clean && result.mergedText == QByteArray("one\ntwo\nthree\n"),
                         "ignored whitespace and case should not create a conflict");

    result = textmerge::mergeTextFiles(base, left, right,
                                       textmerge::TextMergeOptions(), []() { return true; });
    failures += !require(result.canceled && !result.ok,
                         "immediate cancellation should stop the merge");

    textmerge::TextMergeOptions limitedOptions;
    limitedOptions.maxInputBytes = 1;
    result = textmerge::mergeTextFiles(base, left, right, limitedOptions);
    failures += !require(!result.ok && result.error.contains(QString::fromUtf8("内存上限")),
                         "input byte limit should be enforced before reading");

    const QString output = directory.filePath(QStringLiteral("result.txt"));
    QString error;
    failures += !require(textmerge::saveMergedText(output, QByteArray("merged\n"), &error),
                         "merged output should be saved atomically");
    QFile saved(output);
    failures += !require(saved.open(QIODevice::ReadOnly) && saved.readAll() == QByteArray("merged\n"),
                         "saved output should match exactly");

    if (failures == 0) std::cout << "All text merger tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
