#include "binarypatch.h"

#include "atomicdocumentwriter.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <algorithm>

namespace {

constexpr qint64 kStreamBufferBytes = 1024 * 1024; // 1 MiB bounded streaming buffer
constexpr quint64 kMaxSerializedPatchBytes = 32ull * 1024ull * 1024ull;
constexpr int kMaxPatchChunks = 65536;
constexpr quint64 kMergeGapBytes = 16;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

bool parseU64String(const QJsonValue& val, quint64* out)
{
    if (!val.isString()) return false;
    const QString s = val.toString().trimmed();
    if (s.isEmpty() || s.startsWith(QLatin1Char('-'))) return false;
    bool ok = false;
    const quint64 v = s.toULongLong(&ok, 10);
    if (!ok) return false;
    *out = v;
    return true;
}

bool decodeHexStrict(const QString& hexStr, QByteArray* out)
{
    const QByteArray ascii = hexStr.toLatin1();
    if ((ascii.size() % 2) != 0) return false;
    QByteArray decoded;
    decoded.reserve(ascii.size() / 2);
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (int i = 0; i < ascii.size(); i += 2) {
        const int hi = hexVal(ascii.at(i));
        const int lo = hexVal(ascii.at(i + 1));
        if (hi < 0 || lo < 0) return false;
        decoded.append(static_cast<char>((hi << 4) | lo));
    }
    *out = decoded;
    return true;
}

bool appendOrMergeChunk(QVector<binpatch::PatchChunk>* chunks,
                        quint64 offset,
                        const QByteArray& origBytes,
                        const QByteArray& patchBytes,
                        quint64* payloadTotal,
                        quint64 maxPayload)
{
    const quint64 addedPayload = static_cast<quint64>(origBytes.size() + patchBytes.size());
    if (*payloadTotal + addedPayload > maxPayload) {
        return false;
    }
    if (!chunks->isEmpty()) {
        auto& prev = chunks->last();
        const bool prevSameLen = prev.originalBytes.size() == prev.patchedBytes.size();
        const bool curSameLen = origBytes.size() == patchBytes.size();
        const quint64 prevEnd = prev.offset + static_cast<quint64>(prev.originalBytes.size());
        if (prevSameLen && curSameLen && offset == prevEnd) {
            prev.originalBytes.append(origBytes);
            prev.patchedBytes.append(patchBytes);
            *payloadTotal += addedPayload;
            return true;
        }
    }
    if (chunks->size() >= kMaxPatchChunks) {
        return false;
    }
    binpatch::PatchChunk chunk;
    chunk.offset = offset;
    chunk.originalBytes = origBytes;
    chunk.patchedBytes = patchBytes;
    chunks->append(chunk);
    *payloadTotal += addedPayload;
    return true;
}

} // namespace

namespace binpatch {

BuildPatchResult buildBinaryPatch(const QString& leftPath,
                                  const QString& rightPath,
                                  quint64 maxPatchPayloadBytes,
                                  CancelCallback shouldCancel)
{
    BuildPatchResult res;
    QFile fLeft(leftPath);
    QFile fRight(rightPath);
    if (!fLeft.open(QIODevice::ReadOnly)) {
        res.error = text("无法打开左侧二进制文件：") + fLeft.errorString();
        return res;
    }
    if (!fRight.open(QIODevice::ReadOnly)) {
        res.error = text("无法打开右侧二进制文件：") + fRight.errorString();
        return res;
    }

    const quint64 sizeA = static_cast<quint64>(fLeft.size());
    const quint64 sizeB = static_cast<quint64>(fRight.size());
    const quint64 maxPayload = qBound<quint64>(1024, maxPatchPayloadBytes, kMaxSerializedPatchBytes);

    res.patch.formatVersion = 1;
    res.patch.sourceSize = sizeA;
    res.patch.targetSize = sizeB;

    QCryptographicHash hashA(QCryptographicHash::Sha256);
    QCryptographicHash hashB(QCryptographicHash::Sha256);

    const quint64 commonSize = qMin(sizeA, sizeB);
    quint64 offset = 0;
    quint64 payloadTotal = 0;

    while (offset < commonSize) {
        if (shouldCancel && shouldCancel()) {
            res.canceled = true;
            res.error = text("生成二进制补丁已取消。");
            return res;
        }
        const qint64 toRead = static_cast<qint64>(qMin<quint64>(kStreamBufferBytes, commonSize - offset));
        const QByteArray bufA = fLeft.read(toRead);
        const QByteArray bufB = fRight.read(toRead);
        if (bufA.size() != toRead || bufB.size() != toRead) {
            res.error = text("读取二进制文件内容时发生截断或 I/O 错误。");
            return res;
        }
        hashA.addData(bufA);
        hashB.addData(bufB);

        if (bufA != bufB) {
            qint64 i = 0;
            while (i < toRead) {
                if (bufA.at(i) == bufB.at(i)) {
                    ++i;
                    continue;
                }
                const qint64 runStart = i;
                qint64 lastDiff = i;
                ++i;
                while (i < toRead) {
                    if (bufA.at(i) != bufB.at(i)) {
                        lastDiff = i;
                        ++i;
                    } else if (static_cast<quint64>(i - lastDiff) <= kMergeGapBytes) {
                        ++i;
                    } else {
                        break;
                    }
                }
                const qint64 runLen = lastDiff - runStart + 1;
                if (!appendOrMergeChunk(
                        &res.patch.chunks,
                        offset + static_cast<quint64>(runStart),
                        bufA.mid(runStart, runLen),
                        bufB.mid(runStart, runLen),
                        &payloadTotal,
                        maxPayload)) {
                    res.error = text("二进制差异体积超出补丁上限（%1 MiB）或差异段过多。")
                                    .arg(maxPayload / (1024ull * 1024ull));
                    return res;
                }
                res.changedBytes += static_cast<quint64>(runLen);
            }
        }
        offset += static_cast<quint64>(toRead);
    }

    // Handle trailing tail if file sizes differ
    if (sizeA > commonSize) {
        QByteArray tailA;
        quint64 rem = sizeA - commonSize;
        if (rem > maxPayload || payloadTotal + rem > maxPayload) {
            res.error = text("二进制尾部截断体积超出补丁上限。");
            return res;
        }
        while (rem > 0) {
            if (shouldCancel && shouldCancel()) {
                res.canceled = true;
                res.error = text("生成二进制补丁已取消。");
                return res;
            }
            const qint64 step = static_cast<qint64>(qMin<quint64>(kStreamBufferBytes, rem));
            const QByteArray chunk = fLeft.read(step);
            if (chunk.size() != step) {
                res.error = text("读取左侧文件尾部失败。");
                return res;
            }
            hashA.addData(chunk);
            tailA.append(chunk);
            rem -= static_cast<quint64>(step);
        }
        if (!appendOrMergeChunk(&res.patch.chunks, commonSize, tailA, QByteArray(),
                                &payloadTotal, maxPayload)) {
            res.error = text("二进制差异体积超出补丁上限。");
            return res;
        }
        res.changedBytes += static_cast<quint64>(tailA.size());
    } else if (sizeB > commonSize) {
        QByteArray tailB;
        quint64 rem = sizeB - commonSize;
        if (rem > maxPayload || payloadTotal + rem > maxPayload) {
            res.error = text("二进制尾部追加体积超出补丁上限。");
            return res;
        }
        while (rem > 0) {
            if (shouldCancel && shouldCancel()) {
                res.canceled = true;
                res.error = text("生成二进制补丁已取消。");
                return res;
            }
            const qint64 step = static_cast<qint64>(qMin<quint64>(kStreamBufferBytes, rem));
            const QByteArray chunk = fRight.read(step);
            if (chunk.size() != step) {
                res.error = text("读取右侧文件尾部失败。");
                return res;
            }
            hashB.addData(chunk);
            tailB.append(chunk);
            rem -= static_cast<quint64>(step);
        }
        if (!appendOrMergeChunk(&res.patch.chunks, commonSize, QByteArray(), tailB,
                                &payloadTotal, maxPayload)) {
            res.error = text("二进制差异体积超出补丁上限。");
            return res;
        }
        res.changedBytes += static_cast<quint64>(tailB.size());
    }

    res.patch.sourceSha256 = QString::fromLatin1(hashA.result().toHex());
    res.patch.targetSha256 = QString::fromLatin1(hashB.result().toHex());
    res.ok = true;
    return res;
}

QByteArray serializeBinaryPatch(const BinaryPatch& patch)
{
    QJsonObject root;
    root.insert(QStringLiteral("magic"), QStringLiteral("CompareBinaryPatch"));
    root.insert(QStringLiteral("formatVersion"), patch.formatVersion);
    root.insert(QStringLiteral("sourceSize"), QString::number(patch.sourceSize));
    root.insert(QStringLiteral("targetSize"), QString::number(patch.targetSize));
    root.insert(QStringLiteral("sourceSha256"), patch.sourceSha256);
    root.insert(QStringLiteral("targetSha256"), patch.targetSha256);

    QJsonArray arr;
    for (const PatchChunk& c : patch.chunks) {
        QJsonObject obj;
        obj.insert(QStringLiteral("offset"), QString::number(c.offset));
        obj.insert(QStringLiteral("originalHex"), QString::fromLatin1(c.originalBytes.toHex()));
        obj.insert(QStringLiteral("patchedHex"), QString::fromLatin1(c.patchedBytes.toHex()));
        arr.append(obj);
    }
    root.insert(QStringLiteral("chunks"), arr);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool parseBinaryPatch(const QByteArray& raw,
                      BinaryPatch* patchOut,
                      QString* error)
{
    if (!patchOut) return false;
    if (raw.isEmpty()) {
        if (error) *error = text("二进制补丁内容为空。");
        return false;
    }
    if (static_cast<quint64>(raw.size()) > kMaxSerializedPatchBytes) {
        if (error) *error = text("二进制补丁文件体积超出上限（32 MiB）。");
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = text("二进制补丁格式无效：") + parseErr.errorString();
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("magic")).toString() != QLatin1String("CompareBinaryPatch")) {
        if (error) *error = text("不是有效的 Compare 二进制补丁文件。");
        return false;
    }
    BinaryPatch parsed;
    parsed.formatVersion = root.value(QStringLiteral("formatVersion")).toInt(0);
    if (parsed.formatVersion != 1) {
        if (error) *error = text("不支持的二进制补丁版本。");
        return false;
    }
    if (!parseU64String(root.value(QStringLiteral("sourceSize")), &parsed.sourceSize)
        || !parseU64String(root.value(QStringLiteral("targetSize")), &parsed.targetSize)) {
        if (error) *error = text("二进制补丁长度元数据无效。");
        return false;
    }
    parsed.sourceSha256 = root.value(QStringLiteral("sourceSha256")).toString();
    parsed.targetSha256 = root.value(QStringLiteral("targetSha256")).toString();

    const QJsonValue chunksVal = root.value(QStringLiteral("chunks"));
    if (!chunksVal.isArray()) {
        if (error) *error = text("二进制补丁缺少差异段数组。");
        return false;
    }
    const QJsonArray arr = chunksVal.toArray();
    if (arr.size() > kMaxPatchChunks) {
        if (error) *error = text("二进制补丁差异段数量超出上限。");
        return false;
    }
    parsed.chunks.reserve(arr.size());
    for (const QJsonValue& item : arr) {
        if (!item.isObject()) {
            if (error) *error = text("二进制补丁差异段项格式错误。");
            return false;
        }
        const QJsonObject obj = item.toObject();
        PatchChunk c;
        if (!parseU64String(obj.value(QStringLiteral("offset")), &c.offset)
            || !decodeHexStrict(obj.value(QStringLiteral("originalHex")).toString(), &c.originalBytes)
            || !decodeHexStrict(obj.value(QStringLiteral("patchedHex")).toString(), &c.patchedBytes)) {
            if (error) *error = text("二进制补丁差异段偏移或十六进制字节无效。");
            return false;
        }
        parsed.chunks.append(c);
    }
    std::sort(parsed.chunks.begin(), parsed.chunks.end(),
              [](const PatchChunk& a, const PatchChunk& b) { return a.offset < b.offset; });
    *patchOut = std::move(parsed);
    return true;
}

bool saveBinaryPatch(const QString& patchPath,
                     const BinaryPatch& patch,
                     QString* error)
{
    if (patchPath.trimmed().isEmpty()) {
        if (error) *error = text("请指定二进制补丁保存路径。");
        return false;
    }
    return atomicwriter::writeBytes(patchPath, serializeBinaryPatch(patch), error);
}

bool loadBinaryPatch(const QString& patchPath,
                     BinaryPatch* patchOut,
                     QString* error)
{
    QFile f(patchPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开二进制补丁文件：") + f.errorString();
        return false;
    }
    if (static_cast<quint64>(f.size()) > kMaxSerializedPatchBytes) {
        if (error) *error = text("二进制补丁文件体积超出上限（32 MiB）。");
        return false;
    }
    return parseBinaryPatch(f.readAll(), patchOut, error);
}

ApplyPatchResult applyBinaryPatchToFile(const QString& targetPath,
                                        const BinaryPatch& patch,
                                        bool reverse,
                                        bool dryRun,
                                        CancelCallback shouldCancel)
{
    ApplyPatchResult res;
    if (targetPath.trimmed().isEmpty()) {
        res.error = text("请指定要应用补丁的目标二进制文件。");
        return res;
    }
    const QFileInfo fi(targetPath);
    if (!fi.exists() || !fi.isFile()) {
        res.error = text("目标二进制文件不存在。");
        return res;
    }

    const quint64 expectedSize = reverse ? patch.targetSize : patch.sourceSize;
    const quint64 outputSize = reverse ? patch.sourceSize : patch.targetSize;
    const quint64 actualSize = static_cast<quint64>(fi.size());
    if (actualSize != expectedSize) {
        res.conflictChunks = qMax(1, static_cast<int>(patch.chunks.size()));
        res.error = text("目标文件大小不匹配（当前 %1 字节，预期 %2 字节），已拒绝应用以防损坏文件。")
                        .arg(actualSize).arg(expectedSize);
        return res;
    }

    QFile src(targetPath);
    if (!src.open(QIODevice::ReadOnly)) {
        res.error = text("无法打开目标二进制文件：") + src.errorString();
        return res;
    }

    // Validate every chunk's expected original bytes before touching disk
    for (const PatchChunk& c : patch.chunks) {
        if (shouldCancel && shouldCancel()) {
            res.canceled = true;
            res.error = text("应用二进制补丁已取消。");
            return res;
        }
        const QByteArray& expectBytes = reverse ? c.patchedBytes : c.originalBytes;
        if (!expectBytes.isEmpty()) {
            if (c.offset + static_cast<quint64>(expectBytes.size()) > actualSize
                || !src.seek(static_cast<qint64>(c.offset))) {
                ++res.conflictChunks;
                continue;
            }
            const QByteArray actual = src.read(expectBytes.size());
            if (actual != expectBytes) {
                ++res.conflictChunks;
                continue;
            }
        }
        ++res.appliedChunks;
    }

    if (res.conflictChunks > 0) {
        res.error = text("有 %1 个字节段与补丁预期不符，未写入目标文件。")
                        .arg(res.conflictChunks);
        return res;
    }
    if (dryRun) {
        res.ok = true;
        return res;
    }

    atomicwriter::FileSnapshot snap;
    QString snapErr;
    const bool hasSnap = actualSize <= 64ull * 1024ull * 1024ull
        && atomicwriter::captureSnapshot(targetPath, &snap, &snapErr);

    src.close();

    QString writeErr;
    const bool wrote = atomicwriter::writeStream(
        targetPath,
        [&](QIODevice& outDev, QString* streamErr) {
            QFile inFile(targetPath);
            if (!inFile.open(QIODevice::ReadOnly)) {
                if (streamErr) *streamErr = text("无法重新打开源文件：") + inFile.errorString();
                return false;
            }
            quint64 cursor = 0;
            const auto copyRange = [&](quint64 upTo) -> bool {
                while (cursor < upTo) {
                    if (shouldCancel && shouldCancel()) {
                        res.canceled = true;
                        if (streamErr) *streamErr = text("应用二进制补丁已取消。");
                        return false;
                    }
                    const qint64 step = static_cast<qint64>(qMin<quint64>(kStreamBufferBytes, upTo - cursor));
                    if (!inFile.seek(static_cast<qint64>(cursor))) {
                        if (streamErr) *streamErr = text("定位源文件偏移失败。");
                        return false;
                    }
                    const QByteArray buf = inFile.read(step);
                    if (buf.size() != step || outDev.write(buf) != step) {
                        if (streamErr) *streamErr = text("写入二进制补丁输出失败。");
                        return false;
                    }
                    cursor += static_cast<quint64>(step);
                    res.bytesWritten += static_cast<quint64>(step);
                }
                return true;
            };

            for (const PatchChunk& c : patch.chunks) {
                const QByteArray& expectBytes = reverse ? c.patchedBytes : c.originalBytes;
                const QByteArray& writeBytes = reverse ? c.originalBytes : c.patchedBytes;
                if (c.offset < cursor) {
                    if (streamErr) *streamErr = text("二进制补丁段存在重叠偏移。");
                    return false;
                }
                if (!copyRange(c.offset)) return false;
                if (!writeBytes.isEmpty()) {
                    if (outDev.write(writeBytes) != writeBytes.size()) {
                        if (streamErr) *streamErr = text("写入补丁替换字节失败。");
                        return false;
                    }
                    res.bytesWritten += static_cast<quint64>(writeBytes.size());
                }
                cursor += static_cast<quint64>(expectBytes.size());
            }

            if (cursor < qMin(actualSize, outputSize)) {
                if (!copyRange(qMin(actualSize, outputSize))) return false;
            }
            return true;
        },
        hasSnap ? &snap : nullptr,
        &writeErr);

    if (!wrote) {
        res.error = writeErr.isEmpty() ? text("应用二进制补丁写入失败。") : writeErr;
        return res;
    }
    res.ok = true;
    return res;
}

} // namespace binpatch
