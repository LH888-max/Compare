#include "textpatch.h"
#include "textrulepresets.h"
#include "textcodec.h"

#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>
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

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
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
    QTemporaryDir dir;
    if (!require(dir.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    int failures = 0;

    // 1. Equal texts produce empty patch
    const QString samePatch = textpatch::buildUnifiedPatchFromText(
        QStringLiteral("a\nb\nc\n"), QStringLiteral("a\nb\nc\n"));
    failures += !require(samePatch.isEmpty(), "equal text should produce an empty patch");

    // 2. Standard unified diff generation, parse, forward apply, and reverse apply
    const QString leftDoc = QStringLiteral("line1\nline2\nold3\nline4\nline5\nline6\nline7\nold8\nline9\n");
    const QString rightDoc = QStringLiteral("line1\nline2\nnew3\nadded3b\nline4\nline5\nline6\nline7\nnew8\nline9\n");
    textpatch::PatchOptions opts;
    opts.contextLines = 1;
    opts.leftLabel = QStringLiteral("a/demo.txt");
    opts.rightLabel = QStringLiteral("b/demo.txt");
    const QString patchText = textpatch::buildUnifiedPatchFromText(leftDoc, rightDoc, opts);
    failures += !require(patchText.contains(QStringLiteral("--- a/demo.txt"))
                         && patchText.contains(QStringLiteral("+++ b/demo.txt"))
                         && patchText.contains(QStringLiteral("@@ "))
                         && patchText.contains(QStringLiteral("-old3"))
                         && patchText.contains(QStringLiteral("+new3"))
                         && patchText.contains(QStringLiteral("+added3b")),
                         "unified patch should contain standard headers, hunks, and +/- lines");

    const textpatch::ParsedPatch parsed = textpatch::parseUnifiedPatch(patchText);
    failures += !require(parsed.ok && parsed.files.size() == 1
                         && parsed.files.first().oldPath == QStringLiteral("demo.txt")
                         && parsed.files.first().newPath == QStringLiteral("demo.txt")
                         && parsed.files.first().hunks.size() == 2,
                         "parseUnifiedPatch should strip a/ b/ prefixes and parse 2 separate hunks");

    const textpatch::PatchApplyResult forward = textpatch::applyPatchToText(
        leftDoc, parsed.files.first(), false);
    failures += !require(forward.ok && !forward.hasConflicts
                         && forward.appliedHunks == 2
                         && forward.offsetHunks == 0
                         && forward.patchedText == rightDoc,
                         "forward applyPatchToText should reconstruct rightDoc exactly");

    const textpatch::PatchApplyResult backward = textpatch::applyPatchToText(
        rightDoc, parsed.files.first(), true);
    failures += !require(backward.ok && !backward.hasConflicts
                         && backward.appliedHunks == 2
                         && backward.patchedText == leftDoc,
                         "reverse applyPatchToText should restore leftDoc exactly");

    // 3. Fuzzy offset matching (+3 lines shifted)
    const QString shiftedLeft = QStringLiteral("extraA\nextraB\nextraC\n") + leftDoc;
    const textpatch::PatchApplyResult fuzzy = textpatch::applyPatchToText(
        shiftedLeft, parsed.files.first(), false, 20);
    failures += !require(fuzzy.ok && fuzzy.appliedHunks == 2 && fuzzy.offsetHunks == 2
                         && fuzzy.patchedText == (QStringLiteral("extraA\nextraB\nextraC\n") + rightDoc),
                         "applyPatchToText should locate hunks shifted within fuzz window");

    // 4. Conflict detection must fail cleanly
    const QString conflicting = QStringLiteral("totally\ndifferent\ncontent\n");
    const textpatch::PatchApplyResult conflictRes = textpatch::applyPatchToText(
        conflicting, parsed.files.first(), false, 10);
    failures += !require(!conflictRes.ok && conflictRes.hasConflicts
                         && conflictRes.conflictHunks == 2
                         && !conflictRes.error.isEmpty(),
                         "conflicting source should be rejected with Chinese error and conflict count");

    // 5. Empty file <-> non-empty file & no trailing newline round-trip
    const QString noNlLeft = QStringLiteral("alpha\nbeta");
    const QString nlRight = QStringLiteral("alpha\nbeta\n");
    const QString eofPatch = textpatch::buildUnifiedPatchFromText(noNlLeft, nlRight);
    failures += !require(eofPatch.contains(QStringLiteral("\\ No newline at end of file")),
                         "patch should emit no-newline marker when trailing newline differs");
    const textpatch::ParsedPatch eofParsed = textpatch::parseUnifiedPatch(eofPatch);
    failures += !require(eofParsed.ok && eofParsed.files.size() == 1,
                         "eof newline patch should parse cleanly");
    const textpatch::PatchApplyResult eofApplied = textpatch::applyPatchToText(
        noNlLeft, eofParsed.files.first(), false);
    failures += !require(eofApplied.ok && eofApplied.patchedText == nlRight,
                         "applying eof newline patch should restore trailing newline");

    const QString createPatch = textpatch::buildUnifiedPatchFromText(
        QString(), QStringLiteral("first\nsecond\n"));
    const textpatch::ParsedPatch createParsed = textpatch::parseUnifiedPatch(createPatch);
    const textpatch::PatchApplyResult createApplied = createParsed.ok
        ? textpatch::applyPatchToText(QString(), createParsed.files.first(), false)
        : textpatch::PatchApplyResult();
    failures += !require(createParsed.ok && createApplied.ok
                         && createApplied.patchedText == QStringLiteral("first\nsecond\n"),
                         "empty-to-nonempty patch should round-trip");

    // 6. Malformed patch rejection
    const textpatch::ParsedPatch badParsed = textpatch::parseUnifiedPatch(
        QStringLiteral("not a valid patch\njust random text\n"));
    failures += !require(!badParsed.ok && !badParsed.error.isEmpty(),
                         "malformed patch should be rejected with descriptive error");

    // 7. File-level GB18030 + CRLF atomic patch save & apply round-trip
    const QString gbLeftPath = dir.filePath(QStringLiteral("gb_left.txt"));
    const QString gbRightPath = dir.filePath(QStringLiteral("gb_right.txt"));
    const QString patchPath = dir.filePath(QStringLiteral("changes.patch"));
    const QString gbLeftText = QString::fromUtf8("标题行\r\n旧中文内容\r\n尾部\r\n");
    const QString gbRightText = QString::fromUtf8("标题行\r\n新中文内容\r\n尾部\r\n");
    const QByteArray gbLeftBytes = textcodec::encodeText(
        gbLeftText, textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"));
    const QByteArray gbRightBytes = textcodec::encodeText(
        gbRightText, textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"));
    failures += !require(!gbLeftBytes.isEmpty() && !gbRightBytes.isEmpty()
                         && writeFile(gbLeftPath, gbLeftBytes)
                         && writeFile(gbRightPath, gbRightBytes),
                         "GB18030+CRLF fixtures should encode and write");
    QString filePatch;
    QString patchErr;
    failures += !require(textpatch::buildUnifiedPatchFromFiles(
                             gbLeftPath, gbRightPath, textpatch::PatchOptions(), &filePatch, &patchErr)
                         && textpatch::saveUnifiedPatch(patchPath, filePatch, &patchErr),
                         "buildUnifiedPatchFromFiles and saveUnifiedPatch should succeed");
    const textpatch::ParsedPatch savedParsed = textpatch::parseUnifiedPatch(
        QString::fromUtf8(readFile(patchPath)));
    failures += !require(savedParsed.ok && savedParsed.files.size() == 1,
                         "saved patch file should parse cleanly");

    const textpatch::PatchApplyResult dryRes = textpatch::applyPatchToFile(
        gbLeftPath, savedParsed.files.first(), false, true);
    failures += !require(dryRes.ok && readFile(gbLeftPath) == gbLeftBytes,
                         "dryRun applyPatchToFile must not modify disk file");

    const textpatch::PatchApplyResult liveRes = textpatch::applyPatchToFile(
        gbLeftPath, savedParsed.files.first(), false, false);
    const QByteArray patchedBytes = readFile(gbLeftPath);
    QString decodedPatched;
    textcodec::Encoding encAfter = textcodec::Encoding::Utf8;
    bool bomAfter = false;
    failures += !require(liveRes.ok
                         && textcodec::decodeBytes(patchedBytes, &decodedPatched, &encAfter, &bomAfter)
                         && encAfter == textcodec::Encoding::Gb18030
                         && !bomAfter
                         && decodedPatched == gbRightText,
                         "applyPatchToFile should preserve GB18030 encoding and CRLF line endings atomically");

    // 8. Built-in unimportant rule presets validity & inline rule filtering
    const QVector<textcompare::UnimportantRulePreset> presets =
        textcompare::builtinUnimportantPresets();
    failures += !require(presets.size() >= 10, "should provide at least 10 built-in unimportant presets");
    for (const auto& preset : presets) {
        QRegularExpression rx(preset.pattern);
        const QVector<textcompare::InlineDifferenceRange> spans =
            textcompare::findUnimportantSpans(preset.sampleText, {preset.pattern});
        failures += !require(rx.isValid() && !spans.isEmpty(),
                             "every built-in unimportant preset regex should be valid and match its sample");
    }

    const QString merged = textcompare::mergeIgnorePatterns(
        {QStringLiteral("\\d+"), QStringLiteral("foo")},
        {QStringLiteral("foo"), QStringLiteral("bar")});
    failures += !require(merged == QStringLiteral("\\d+; foo; bar"),
                         "mergeIgnorePatterns should deduplicate while preserving order");

    const QString lineA = QStringLiteral("[2026-12-13 10:00:01] status=OLD");
    const QString lineB = QStringLiteral("[2026-12-13 11:22:33] status=NEW");
    const textcompare::InlineDifference rawInl = textcompare::compareInlineText(lineA, lineB);
    const QString isoPattern = presets.first().pattern;
    const textcompare::InlineDifference filteredInl =
        textcompare::filterInlineByUnimportantRules(lineA, lineB, rawInl, {isoPattern});
    failures += !require(rawInl.rangesA.size() >= 2
                         && filteredInl.rangesA.size() == 1
                         && lineA.mid(filteredInl.rangesA.first().start,
                                      filteredInl.rangesA.first().length) == QStringLiteral("OLD")
                         && filteredInl.rangesB.size() == 1
                         && lineB.mid(filteredInl.rangesB.first().start,
                                      filteredInl.rangesB.first().length) == QStringLiteral("NEW"),
                         "filterInlineByUnimportantRules should suppress timestamp diff while keeping real code diff");

    if (failures == 0) {
        std::cout << "All text patch and rule preset tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
