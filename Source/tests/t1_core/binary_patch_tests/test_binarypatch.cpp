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

    if (failures == 0) {
        std::cout << "All binary patch tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
