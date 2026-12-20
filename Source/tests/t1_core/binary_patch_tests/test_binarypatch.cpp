#include "binarypatch.h"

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

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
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

    // 1. In-place multi-chunk diff + tail extension across >1 MiB streaming buffer
    const QString leftPath = dir.filePath(QStringLiteral("left.bin"));
    const QString rightPath = dir.filePath(QStringLiteral("right.bin"));
    const QString patchPath = dir.filePath(QStringLiteral("changes.bfcpatch"));

    QByteArray leftData(1200 * 1024, char(0x11));
    QByteArray rightData = leftData;
    rightData[16] = char(0xAA);
    rightData[17] = char(0xBB);
    rightData[1024 * 1024 + 50] = char(0xCC);
    rightData.append(QByteArray::fromHex("DEADBEEF"));

    failures += !require(writeFile(leftPath, leftData) && writeFile(rightPath, rightData),
                         "binary patch fixtures should be written");

    const binpatch::BuildPatchResult built = binpatch::buildBinaryPatch(leftPath, rightPath);
    failures += !require(built.ok && !built.canceled
                         && built.patch.chunks.size() == 3
                         && built.patch.sourceSize == static_cast<quint64>(leftData.size())
                         && built.patch.targetSize == static_cast<quint64>(rightData.size())
                         && !built.patch.sourceSha256.isEmpty()
                         && !built.patch.targetSha256.isEmpty(),
                         "buildBinaryPatch should capture cross-buffer chunks and tail append");

    QString ioErr;
    failures += !require(binpatch::saveBinaryPatch(patchPath, built.patch, &ioErr),
                         "saveBinaryPatch should atomically write .bfcpatch");
    binpatch::BinaryPatch loaded;
    failures += !require(binpatch::loadBinaryPatch(patchPath, &loaded, &ioErr)
                         && loaded.chunks.size() == 3
                         && loaded.sourceSha256 == built.patch.sourceSha256,
                         "loadBinaryPatch should round-trip serialized .bfcpatch");

    // 2. Dry-run must not modify file; forward apply must reproduce rightData identically
    const binpatch::ApplyPatchResult dry = binpatch::applyBinaryPatchToFile(leftPath, loaded, false, true);
    failures += !require(dry.ok && dry.appliedChunks == 3 && readFile(leftPath) == leftData,
                         "dryRun applyBinaryPatchToFile must validate without modifying disk");

    const binpatch::ApplyPatchResult fwd = binpatch::applyBinaryPatchToFile(leftPath, loaded, false, false);
    failures += !require(fwd.ok && fwd.appliedChunks == 3 && readFile(leftPath) == rightData,
                         "forward applyBinaryPatchToFile should reconstruct rightData byte-for-byte");

    // 3. Reverse apply must restore leftData (including tail truncation)
    const binpatch::ApplyPatchResult rev = binpatch::applyBinaryPatchToFile(leftPath, loaded, true, false);
    failures += !require(rev.ok && rev.appliedChunks == 3 && readFile(leftPath) == leftData,
                         "reverse applyBinaryPatchToFile should restore leftData including tail truncation");

    // 4. Mismatched content or size must be rejected safely without touching disk
    QByteArray corrupted = leftData;
    corrupted[16] = char(0x55);
    const QString badTarget = dir.filePath(QStringLiteral("bad_target.bin"));
    failures += !require(writeFile(badTarget, corrupted), "write corrupted target");
    const binpatch::ApplyPatchResult conflict = binpatch::applyBinaryPatchToFile(badTarget, loaded, false, false);
    failures += !require(!conflict.ok && conflict.conflictChunks >= 1
                         && readFile(badTarget) == corrupted,
                         "mismatched bytes should be rejected without altering target file");

    // 5. Malformed JSON / hex rejection
    binpatch::BinaryPatch dummy;
    QString parseErr;
    failures += !require(!binpatch::parseBinaryPatch(QByteArray("{not json"), &dummy, &parseErr)
                         && !parseErr.isEmpty(),
                         "invalid JSON binary patch should be rejected");
    failures += !require(!binpatch::parseBinaryPatch(
                             QByteArray("{\"magic\":\"CompareBinaryPatch\",\"formatVersion\":1,"
                                        "\"sourceSize\":\"4\",\"targetSize\":\"4\","
                                        "\"chunks\":[{\"offset\":\"0\",\"originalHex\":\"ZZ\",\"patchedHex\":\"00\"}]}"),
                             &dummy, &parseErr),
                         "invalid hex payload in binary patch should be rejected");

    // 6. v2 streaming insert/delete/copy ops + SHA-256 tamper rejection + v1 backward compat
    const QString insLeft = dir.filePath(QStringLiteral("ins_left.bin"));
    const QString insRight = dir.filePath(QStringLiteral("ins_right.bin"));
    const QString insPatch = dir.filePath(QStringLiteral("ins_v2.bfcpatch"));
    QByteArray baseBlock;
    baseBlock.reserve(160 * 1024);
    for (int i = 0; i < 160 * 1024; ++i) {
        baseBlock.append(static_cast<char>((i * 31 + (i >> 8) * 17) & 0xFF));
    }
    QByteArray shiftedBlock = baseBlock;
    shiftedBlock.insert(2048, QByteArray(29, char(0x7E)));
    shiftedBlock.remove(90000, 17);
    failures += !require(writeFile(insLeft, baseBlock) && writeFile(insRight, shiftedBlock),
                         "write v2 insert/delete fixtures");

    const binpatch::BuildPatchResult v2Built = binpatch::buildBinaryPatch(insLeft, insRight);
    bool sawCopy = false;
    bool sawInsert = false;
    bool sawDelete = false;
    for (const binpatch::PatchOp& op : v2Built.patch.ops) {
        if (op.kind == binpatch::PatchOpKind::Copy) sawCopy = true;
        if (op.kind == binpatch::PatchOpKind::Insert) sawInsert = true;
        if (op.kind == binpatch::PatchOpKind::Delete) sawDelete = true;
    }
    failures += !require(v2Built.ok && v2Built.patch.formatVersion == 2
                         && sawCopy && sawInsert && sawDelete
                         && v2Built.changedBytes < 200,
                         "v2 patch must emit compact Copy/Insert/Delete ops instead of rewriting shifted tail");
    failures += !require(binpatch::saveBinaryPatch(insPatch, v2Built.patch, &ioErr),
                         "save v2 patch");
    binpatch::BinaryPatch v2Loaded;
    failures += !require(binpatch::loadBinaryPatch(insPatch, &v2Loaded, &ioErr)
                         && v2Loaded.formatVersion == 2 && !v2Loaded.ops.isEmpty(),
                         "load v2 patch with ops");
    const binpatch::ApplyPatchResult v2Fwd = binpatch::applyBinaryPatchToFile(insLeft, v2Loaded, false, false);
    failures += !require(v2Fwd.ok && readFile(insLeft) == shiftedBlock,
                         "v2 forward apply must reconstruct insert/delete result byte-for-byte");
    const binpatch::ApplyPatchResult v2Rev = binpatch::applyBinaryPatchToFile(insLeft, v2Loaded, true, false);
    failures += !require(v2Rev.ok && readFile(insLeft) == baseBlock,
                         "v2 reverse apply must restore original file byte-for-byte");

    // Regression (P0-B): Reverse-ordered v2 ops with co-located Delete/Insert must still apply/revert cleanly,
    // and malformed v2 ops with a gap must fail even in dryRun mode.
    {
        binpatch::BinaryPatch reversedOps = v2Loaded;
        std::reverse(reversedOps.ops.begin(), reversedOps.ops.end());
        const binpatch::ApplyPatchResult revOrderFwd = binpatch::applyBinaryPatchToFile(insLeft, reversedOps, false, false);
        const binpatch::ApplyPatchResult revOrderRev = binpatch::applyBinaryPatchToFile(insLeft, reversedOps, true, false);
        failures += !require(revOrderFwd.ok && revOrderRev.ok && readFile(insLeft) == baseBlock,
                             "v2 patch must stably order co-located Delete/Insert ops regardless of input order");

        binpatch::BinaryPatch gapped = v2Loaded;
        for (int i = 0; i < gapped.ops.size(); ++i) {
            if (gapped.ops[i].kind == binpatch::PatchOpKind::Copy && gapped.ops[i].length > 10) {
                gapped.ops[i].length -= 5;
                break;
            }
        }
        const binpatch::ApplyPatchResult dryGap = binpatch::applyBinaryPatchToFile(insLeft, gapped, false, true);
        failures += !require(!dryGap.ok, "v2 dryRun must reject patch ops with gaps or output size mismatch");
    }

    // SHA-256 tamper rejection on an untouched byte
    QByteArray tampered = baseBlock;
    tampered[tampered.size() - 5] ^= 0x01;
    const QString tamperPath = dir.filePath(QStringLiteral("tampered.bin"));
    failures += !require(writeFile(tamperPath, tampered), "write tampered fixture");
    const binpatch::ApplyPatchResult tamperRes = binpatch::applyBinaryPatchToFile(tamperPath, v2Loaded, false, false);
    failures += !require(!tamperRes.ok && readFile(tamperPath) == tampered,
                         "SHA-256 mismatch on untouched byte must reject patch without modifying disk");

    // Legacy v1 patch compatibility
    const QString v1Target = dir.filePath(QStringLiteral("v1_target.bin"));
    const QByteArray v1Orig = QByteArray::fromHex("01020304");
    const QByteArray v1Want = QByteArray::fromHex("01AA0304");
    failures += !require(writeFile(v1Target, v1Orig), "write v1 fixture");
    binpatch::BinaryPatch v1Patch;
    failures += !require(binpatch::parseBinaryPatch(
                             QByteArray("{\"magic\":\"CompareBinaryPatch\",\"formatVersion\":1,"
                                        "\"sourceSize\":\"4\",\"targetSize\":\"4\","
                                        "\"chunks\":[{\"offset\":\"1\",\"originalHex\":\"02\",\"patchedHex\":\"AA\"}]}"),
                             &v1Patch, &parseErr),
                         "legacy v1 patch should still parse");
    const binpatch::ApplyPatchResult v1Fwd = binpatch::applyBinaryPatchToFile(v1Target, v1Patch, false, false);
    const binpatch::ApplyPatchResult v1Rev = binpatch::applyBinaryPatchToFile(v1Target, v1Patch, true, false);
    failures += !require(v1Fwd.ok && v1Rev.ok && readFile(v1Target) == v1Orig,
                         "legacy v1 patch must apply forward and revert cleanly");

    if (failures == 0) {
        std::cout << "All binary patch tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
