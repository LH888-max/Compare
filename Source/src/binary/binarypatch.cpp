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
#include <QVector>

#include <algorithm>
#include <cstring>
#include <unordered_map>

namespace {

constexpr qint64 kStreamBufferBytes = 1024 * 1024;
constexpr quint64 kMaxSerializedPatchBytes = 32ull * 1024ull * 1024ull;
constexpr quint64 kSha256PrecheckLimit = 256ull * 1024ull * 1024ull;
constexpr int kMaxPatchChunks = 65536;
constexpr int kMaxPatchOps = 131072;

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

QString opKindToString(binpatch::PatchOpKind kind)
{
    switch (kind) {
    case binpatch::PatchOpKind::Copy: return QStringLiteral("copy");
    case binpatch::PatchOpKind::Insert: return QStringLiteral("insert");
    case binpatch::PatchOpKind::Delete: return QStringLiteral("delete");
    case binpatch::PatchOpKind::Replace:
    default: return QStringLiteral("replace");
    }
}

bool parseOpKind(const QString& s, binpatch::PatchOpKind* out)
{
    if (s == QLatin1String("copy")) { *out = binpatch::PatchOpKind::Copy; return true; }
    if (s == QLatin1String("insert")) { *out = binpatch::PatchOpKind::Insert; return true; }
    if (s == QLatin1String("delete")) { *out = binpatch::PatchOpKind::Delete; return true; }
    if (s == QLatin1String("replace")) { *out = binpatch::PatchOpKind::Replace; return true; }
    return false;
}

bool copyRangeFromFile(QFile& inFile,
                       QIODevice& outDev,
                       quint64 srcOffset,
                       quint64 length,
                       quint64 fileSize,
                       const binpatch::CancelCallback& shouldCancel,
                       bool* canceled,
                       quint64* bytesWritten,
                       QString* streamErr)
{
    if (srcOffset > fileSize || length > fileSize - srcOffset) {
        if (streamErr) *streamErr = text("二进制补丁复制区间超出源文件范围。");
        return false;
    }
    if (length == 0) return true;
    if (!inFile.seek(static_cast<qint64>(srcOffset))) {
        if (streamErr) *streamErr = text("定位源文件偏移失败。");
        return false;
    }
    quint64 rem = length;
    while (rem > 0) {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            if (streamErr) *streamErr = text("应用二进制补丁已取消。");
            return false;
        }
        const qint64 step = static_cast<qint64>(qMin<quint64>(kStreamBufferBytes, rem));
        const QByteArray buf = inFile.read(step);
        if (buf.size() != step || outDev.write(buf) != step) {
            if (streamErr) *streamErr = text("写入二进制补丁输出失败。");
            return false;
        }
        rem -= static_cast<quint64>(step);
        if (bytesWritten) *bytesWritten += static_cast<quint64>(step);
    }
    return true;
}

} // namespace

namespace binpatch_detail {

QString computeFileSha256(const QString& path,
                          const binpatch::CancelCallback& shouldCancel,
                          bool* canceled,
                          QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开文件计算校验和：") + f.errorString();
        return QString();
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buf;
    buf.resize(static_cast<int>(kStreamBufferBytes));
    while (!f.atEnd()) {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return QString();
        }
        const qint64 n = f.read(buf.data(), buf.size());
        if (n < 0) {
            if (error) *error = text("读取文件计算校验和失败：") + f.errorString();
            return QString();
        }
        if (n > 0) hash.addData(QByteArrayView(buf.constData(), n));
    }
    return QString::fromLatin1(hash.result().toHex());
}

} // namespace binpatch_detail

namespace binpatch {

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
        if (patch.formatVersion >= 2) {
            obj.insert(QStringLiteral("targetOffset"), QString::number(c.targetOffset));
        }
        obj.insert(QStringLiteral("originalHex"), QString::fromLatin1(c.originalBytes.toHex()));
        obj.insert(QStringLiteral("patchedHex"), QString::fromLatin1(c.patchedBytes.toHex()));
        arr.append(obj);
    }
    root.insert(QStringLiteral("chunks"), arr);

    if (patch.formatVersion >= 2 && !patch.ops.isEmpty()) {
        QJsonArray opsArr;
        for (const PatchOp& op : patch.ops) {
            QJsonObject obj;
            obj.insert(QStringLiteral("op"), opKindToString(op.kind));
            obj.insert(QStringLiteral("sourceOffset"), QString::number(op.sourceOffset));
            obj.insert(QStringLiteral("targetOffset"), QString::number(op.targetOffset));
            obj.insert(QStringLiteral("length"), QString::number(op.length));
            if (op.kind != PatchOpKind::Copy) {
                obj.insert(QStringLiteral("originalHex"), QString::fromLatin1(op.originalBytes.toHex()));
                obj.insert(QStringLiteral("patchedHex"), QString::fromLatin1(op.patchedBytes.toHex()));
            }
            opsArr.append(obj);
        }
        root.insert(QStringLiteral("ops"), opsArr);
    }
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
    if (parsed.formatVersion != 1 && parsed.formatVersion != 2) {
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
        if (obj.contains(QStringLiteral("targetOffset"))) {
            if (!parseU64String(obj.value(QStringLiteral("targetOffset")), &c.targetOffset)) {
                if (error) *error = text("二进制补丁目标偏移无效。");
                return false;
            }
        } else {
            c.targetOffset = c.offset;
        }
        parsed.chunks.append(c);
    }
    std::sort(parsed.chunks.begin(), parsed.chunks.end(),
              [](const PatchChunk& a, const PatchChunk& b) { return a.offset < b.offset; });

    if (root.contains(QStringLiteral("ops"))) {
        const QJsonValue opsVal = root.value(QStringLiteral("ops"));
        if (!opsVal.isArray()) {
            if (error) *error = text("二进制补丁操作序列格式无效。");
            return false;
        }
        const QJsonArray opsArr = opsVal.toArray();
        if (opsArr.size() > kMaxPatchOps) {
            if (error) *error = text("二进制补丁操作数量超出上限。");
            return false;
        }
        parsed.ops.reserve(opsArr.size());
        for (const QJsonValue& item : opsArr) {
            if (!item.isObject()) {
                if (error) *error = text("二进制补丁操作项格式错误。");
                return false;
            }
            const QJsonObject obj = item.toObject();
            PatchOp op;
            if (!parseOpKind(obj.value(QStringLiteral("op")).toString(), &op.kind)
                || !parseU64String(obj.value(QStringLiteral("sourceOffset")), &op.sourceOffset)
                || !parseU64String(obj.value(QStringLiteral("targetOffset")), &op.targetOffset)
                || !parseU64String(obj.value(QStringLiteral("length")), &op.length)) {
                if (error) *error = text("二进制补丁操作字段无效。");
                return false;
            }
            if (op.kind != PatchOpKind::Copy) {
                if (!decodeHexStrict(obj.value(QStringLiteral("originalHex")).toString(), &op.originalBytes)
                    || !decodeHexStrict(obj.value(QStringLiteral("patchedHex")).toString(), &op.patchedBytes)) {
                    if (error) *error = text("二进制补丁操作十六进制字节无效。");
                    return false;
                }
            }
            parsed.ops.append(op);
        }
    }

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
    const QFileInfo fi(patchPath);
    if (fi.exists() && static_cast<quint64>(fi.size()) > kMaxSerializedPatchBytes) {
        if (error) *error = text("二进制补丁文件体积超出上限（32 MiB）。");
        return false;
    }
    QByteArray raw;
    QString readErr;
    if (!atomicwriter::readBoundedFile(patchPath, static_cast<qint64>(kMaxSerializedPatchBytes),
                                       &raw, &readErr)) {
        if (error) *error = text("无法打开二进制补丁文件：") + readErr;
        return false;
    }
    return parseBinaryPatch(raw, patchOut, error);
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

    const QString expectedSha = reverse ? patch.targetSha256 : patch.sourceSha256;
    if (!expectedSha.isEmpty() && actualSize <= kSha256PrecheckLimit) {
        bool shaCanceled = false;
        QString shaErr;
        const QString actualSha = binpatch_detail::computeFileSha256(
            targetPath, shouldCancel, &shaCanceled, &shaErr);
        if (shaCanceled) {
            res.canceled = true;
            res.error = text("应用二进制补丁已取消。");
            return res;
        }
        if (!shaErr.isEmpty()) {
            res.error = shaErr;
            return res;
        }
        if (actualSha.compare(expectedSha, Qt::CaseInsensitive) != 0) {
            res.conflictChunks = qMax(1, static_cast<int>(patch.chunks.size()));
            res.error = text("目标文件校验和与补丁预期不符，未写入目标文件。");
            return res;
        }
    }

    QFile src(targetPath);
    if (!src.open(QIODevice::ReadOnly)) {
        res.error = text("无法打开目标二进制文件：") + src.errorString();
        return res;
    }

    const bool useV2Ops = patch.formatVersion >= 2 && !patch.ops.isEmpty();
    QVector<PatchOp> orderedV2;
    if (useV2Ops) {
        orderedV2 = patch.ops;
        std::stable_sort(orderedV2.begin(), orderedV2.end(), [reverse](const PatchOp& a, const PatchOp& b) {
            const quint64 aOff = reverse ? a.sourceOffset : a.targetOffset;
            const quint64 bOff = reverse ? b.sourceOffset : b.targetOffset;
            if (aOff != bOff) return aOff < bOff;
            const quint64 aLen = (a.kind == PatchOpKind::Copy)
                ? a.length
                : static_cast<quint64>((reverse ? a.originalBytes : a.patchedBytes).size());
            const quint64 bLen = (b.kind == PatchOpKind::Copy)
                ? b.length
                : static_cast<quint64>((reverse ? b.originalBytes : b.patchedBytes).size());
            return (aLen == 0) && (bLen > 0);
        });
        quint64 checkCursor = 0;
        for (const PatchOp& op : orderedV2) {
            if (shouldCancel && shouldCancel()) {
                res.canceled = true;
                res.error = text("应用二进制补丁已取消。");
                return res;
            }
            const quint64 outStart = reverse ? op.sourceOffset : op.targetOffset;
            if (outStart != checkCursor) {
                res.error = text("二进制补丁操作序列存在空洞或重叠。");
                return res;
            }
            if (op.kind == PatchOpKind::Copy) {
                const quint64 readOff = reverse ? op.targetOffset : op.sourceOffset;
                if (readOff > actualSize || op.length > actualSize - readOff) {
                    ++res.conflictChunks;
                }
                checkCursor += op.length;
                continue;
            }
            const quint64 expectOff = reverse ? op.targetOffset : op.sourceOffset;
            const QByteArray& expectBytes = reverse ? op.patchedBytes : op.originalBytes;
            const QByteArray& writeBytes = reverse ? op.originalBytes : op.patchedBytes;
            if (!expectBytes.isEmpty()) {
                if (expectOff > actualSize
                    || static_cast<quint64>(expectBytes.size()) > actualSize - expectOff
                    || !src.seek(static_cast<qint64>(expectOff))
                    || src.read(expectBytes.size()) != expectBytes) {
                    ++res.conflictChunks;
                    checkCursor += static_cast<quint64>(writeBytes.size());
                    continue;
                }
            }
            checkCursor += static_cast<quint64>(writeBytes.size());
            ++res.appliedChunks;
        }
        if (res.conflictChunks == 0 && checkCursor != outputSize) {
            res.error = text("二进制补丁输出长度与预期不符。");
            return res;
        }
    } else {
        for (const PatchChunk& c : patch.chunks) {
            if (shouldCancel && shouldCancel()) {
                res.canceled = true;
                res.error = text("应用二进制补丁已取消。");
                return res;
            }
            const QByteArray& expectBytes = reverse ? c.patchedBytes : c.originalBytes;
            if (!expectBytes.isEmpty()) {
                if (c.offset > actualSize
                    || static_cast<quint64>(expectBytes.size()) > actualSize - c.offset
                    || !src.seek(static_cast<qint64>(c.offset))
                    || src.read(expectBytes.size()) != expectBytes) {
                    ++res.conflictChunks;
                    continue;
                }
            }
            ++res.appliedChunks;
        }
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

            if (useV2Ops) {
                quint64 dstCursor = 0;
                for (const PatchOp& op : orderedV2) {
                    const quint64 outStart = reverse ? op.sourceOffset : op.targetOffset;
                    if (outStart != dstCursor) {
                        if (streamErr) *streamErr = text("二进制补丁操作序列存在空洞或重叠。");
                        return false;
                    }
                    if (op.kind == PatchOpKind::Copy) {
                        const quint64 readOff = reverse ? op.targetOffset : op.sourceOffset;
                        if (!copyRangeFromFile(inFile, outDev, readOff, op.length, actualSize,
                                               shouldCancel, &res.canceled, &res.bytesWritten, streamErr)) {
                            return false;
                        }
                        dstCursor += op.length;
                    } else {
                        const QByteArray& writeBytes = reverse ? op.originalBytes : op.patchedBytes;
                        if (!writeBytes.isEmpty()) {
                            if (outDev.write(writeBytes) != writeBytes.size()) {
                                if (streamErr) *streamErr = text("写入补丁替换字节失败。");
                                return false;
                            }
                            res.bytesWritten += static_cast<quint64>(writeBytes.size());
                            dstCursor += static_cast<quint64>(writeBytes.size());
                        }
                    }
                }
                if (dstCursor != outputSize) {
                    if (streamErr) *streamErr = text("二进制补丁输出长度与预期不符。");
                    return false;
                }
                return true;
            }

            quint64 cursor = 0;
            for (const PatchChunk& c : patch.chunks) {
                const QByteArray& expectBytes = reverse ? c.patchedBytes : c.originalBytes;
                const QByteArray& writeBytes = reverse ? c.originalBytes : c.patchedBytes;
                if (c.offset < cursor) {
                    if (streamErr) *streamErr = text("二进制补丁段存在重叠偏移。");
                    return false;
                }
                if (!copyRangeFromFile(inFile, outDev, cursor, c.offset - cursor, actualSize,
                                       shouldCancel, &res.canceled, &res.bytesWritten, streamErr)) {
                    return false;
                }
                cursor = c.offset;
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
                if (!copyRangeFromFile(inFile, outDev, cursor, qMin(actualSize, outputSize) - cursor,
                                       actualSize, shouldCancel, &res.canceled, &res.bytesWritten, streamErr)) {
                    return false;
                }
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

namespace {

constexpr quint64 kMergeGapBytes = 16;
constexpr int kResyncWindowBytes = 64 * 1024;
constexpr int kAnchorBytes = 32;
constexpr int kSmallAnchorBytes = 16;

quint64 hashAnchor(const char* data, int len)
{
    quint64 h = 14695981039346656037ull;
    for (int i = 0; i < len; ++i) {
        h ^= static_cast<unsigned char>(data[i]);
        h *= 1099511628211ull;
    }
    return h;
}

bool appendCopyOp(QVector<binpatch::PatchOp>* ops,
                  quint64 srcOffset,
                  quint64 dstOffset,
                  quint64 length)
{
    if (length == 0) return true;
    if (!ops->isEmpty()) {
        auto& prev = ops->last();
        if (prev.kind == binpatch::PatchOpKind::Copy
            && prev.sourceOffset + prev.length == srcOffset
            && prev.targetOffset + prev.length == dstOffset) {
            prev.length += length;
            return true;
        }
    }
    if (ops->size() >= kMaxPatchOps) return false;
    binpatch::PatchOp op;
    op.kind = binpatch::PatchOpKind::Copy;
    op.sourceOffset = srcOffset;
    op.targetOffset = dstOffset;
    op.length = length;
    ops->append(op);
    return true;
}

bool appendDiffChunkAndOp(QVector<binpatch::PatchChunk>* chunks,
                          QVector<binpatch::PatchOp>* ops,
                          quint64 srcOffset,
                          quint64 dstOffset,
                          const QByteArray& origBytes,
                          const QByteArray& patchBytes,
                          quint64* payloadTotal,
                          quint64 maxPayload)
{
    if (origBytes.isEmpty() && patchBytes.isEmpty()) return true;
    const quint64 addedPayload = static_cast<quint64>(origBytes.size() + patchBytes.size());
    if (*payloadTotal + addedPayload > maxPayload) return false;

    const auto classify = [](const QByteArray& orig, const QByteArray& patch) {
        if (orig.isEmpty()) return binpatch::PatchOpKind::Insert;
        if (patch.isEmpty()) return binpatch::PatchOpKind::Delete;
        return binpatch::PatchOpKind::Replace;
    };

    const bool canMergeWithPrev = [&]() {
        if (chunks->isEmpty() || ops->isEmpty()) return false;
        const auto& pc = chunks->last();
        const auto& po = ops->last();
        if (po.kind == binpatch::PatchOpKind::Copy) return false;
        const quint64 pcSrcEnd = pc.offset + static_cast<quint64>(pc.originalBytes.size());
        const quint64 pcDstEnd = pc.targetOffset + static_cast<quint64>(pc.patchedBytes.size());
        return pcSrcEnd == srcOffset && pcDstEnd == dstOffset
            && pc.originalBytes.size() == pc.patchedBytes.size()
            && origBytes.size() == patchBytes.size();
    }();

    if (canMergeWithPrev) {
        chunks->last().originalBytes.append(origBytes);
        chunks->last().patchedBytes.append(patchBytes);
        ops->last().originalBytes.append(origBytes);
        ops->last().patchedBytes.append(patchBytes);
        ops->last().length = static_cast<quint64>(ops->last().patchedBytes.size());
        *payloadTotal += addedPayload;
        return true;
    }

    if (chunks->size() >= kMaxPatchChunks || ops->size() >= kMaxPatchOps) return false;

    binpatch::PatchChunk chunk;
    chunk.offset = srcOffset;
    chunk.targetOffset = dstOffset;
    chunk.originalBytes = origBytes;
    chunk.patchedBytes = patchBytes;
    chunks->append(chunk);

    binpatch::PatchOp op;
    op.kind = classify(origBytes, patchBytes);
    op.sourceOffset = srcOffset;
    op.targetOffset = dstOffset;
    op.length = static_cast<quint64>(qMax(origBytes.size(), patchBytes.size()));
    op.originalBytes = origBytes;
    op.patchedBytes = patchBytes;
    ops->append(op);

    *payloadTotal += addedPayload;
    return true;
}

struct StreamWindow {
    QFile file;
    quint64 fileSize = 0;
    quint64 fileCursor = 0;
    quint64 bufStartOffset = 0;
    QByteArray buf;
    qint64 bufPos = 0;

    bool open(const QString& path)
    {
        file.setFileName(path);
        if (!file.open(QIODevice::ReadOnly)) return false;
        fileSize = static_cast<quint64>(file.size());
        fileCursor = 0;
        bufStartOffset = 0;
        buf.clear();
        bufPos = 0;
        return true;
    }

    qint64 available() const { return buf.size() - bufPos; }
    quint64 logicalOffset() const { return bufStartOffset + static_cast<quint64>(bufPos); }
    bool atEnd() const { return available() <= 0 && fileCursor >= fileSize; }
    const char* data() const { return buf.constData() + bufPos; }

    bool ensure(qint64 minBytes, QString* error)
    {
        if (available() >= minBytes || fileCursor >= fileSize) return true;
        if (bufPos > 0) {
            const qint64 keep = available();
            if (keep > 0) {
                std::memmove(buf.data(), buf.constData() + bufPos, static_cast<std::size_t>(keep));
            }
            buf.resize(static_cast<int>(keep));
            bufStartOffset += static_cast<quint64>(bufPos);
            bufPos = 0;
        }
        const qint64 want = qMin<qint64>(
            kStreamBufferBytes - buf.size(),
            static_cast<qint64>(qMin<quint64>(static_cast<quint64>(kStreamBufferBytes),
                                              fileSize - fileCursor)));
        if (want <= 0) return true;
        const QByteArray chunk = file.read(want);
        if (chunk.size() != want) {
            if (error) *error = text("读取二进制文件内容时发生截断或 I/O 错误。");
            return false;
        }
        buf.append(chunk);
        fileCursor += static_cast<quint64>(want);
        return true;
    }

    void advance(qint64 n)
    {
        bufPos += n;
        if (bufPos >= buf.size()) {
            bufStartOffset += static_cast<quint64>(buf.size());
            buf.clear();
            bufPos = 0;
        }
    }
};

bool findResyncMatch(const char* a, qint64 lenA,
                     const char* b, qint64 lenB,
                     int* skipAOut,
                     int* skipBOut)
{
    const qint64 scanA = qMin<qint64>(lenA, kResyncWindowBytes);
    const qint64 scanB = qMin<qint64>(lenB, kResyncWindowBytes);
    const int anchor = (scanA >= kAnchorBytes + 4 && scanB >= kAnchorBytes + 4)
        ? kAnchorBytes
        : kSmallAnchorBytes;
    if (scanA < anchor || scanB < anchor) return false;

    std::unordered_map<quint64, QVector<int>> indexB;
    indexB.reserve(static_cast<std::size_t>(scanB / 2 + 16));
    for (int j = 0; j + anchor <= scanB; ++j) {
        const quint64 h = hashAnchor(b + j, anchor);
        auto& slotsVec = indexB[h];
        if (slotsVec.size() < 4) slotsVec.append(j);
    }

    int bestCost = 0;
    bool found = false;
    int bestA = 0;
    int bestB = 0;
    for (int i = 0; i + anchor <= scanA; ++i) {
        if (found && i >= bestCost) break;
        const quint64 h = hashAnchor(a + i, anchor);
        const auto it = indexB.find(h);
        if (it == indexB.end()) continue;
        for (int j : it->second) {
            const int cost = i + j;
            if (found && cost >= bestCost) continue;
            if (std::memcmp(a + i, b + j, static_cast<std::size_t>(anchor)) == 0) {
                bestCost = cost;
                bestA = i;
                bestB = j;
                found = true;
                break;
            }
        }
    }
    if (!found) return false;
    *skipAOut = bestA;
    *skipBOut = bestB;
    return true;
}

} // namespace

BuildPatchResult buildBinaryPatch(const QString& leftPath,
                                  const QString& rightPath,
                                  quint64 maxPatchPayloadBytes,
                                  CancelCallback shouldCancel)
{
    BuildPatchResult res;
    StreamWindow winA;
    StreamWindow winB;
    if (!winA.open(leftPath)) {
        res.error = text("无法打开左侧二进制文件：") + winA.file.errorString();
        return res;
    }
    if (!winB.open(rightPath)) {
        res.error = text("无法打开右侧二进制文件：") + winB.file.errorString();
        return res;
    }

    const quint64 maxPayload = qBound<quint64>(1024, maxPatchPayloadBytes, kMaxSerializedPatchBytes);
    res.patch.formatVersion = 2;
    res.patch.sourceSize = winA.fileSize;
    res.patch.targetSize = winB.fileSize;

    quint64 payloadTotal = 0;
    QString ioErr;

    while (!winA.atEnd() || !winB.atEnd()) {
        if (shouldCancel && shouldCancel()) {
            res.canceled = true;
            res.error = text("生成二进制补丁已取消。");
            return res;
        }
        if (!winA.ensure(kResyncWindowBytes, &ioErr) || !winB.ensure(kResyncWindowBytes, &ioErr)) {
            res.error = ioErr;
            return res;
        }

        const qint64 availA = winA.available();
        const qint64 availB = winB.available();

        if (availA == 0 && availB > 0) {
            const QByteArray tailB = QByteArray(winB.data(), static_cast<int>(availB));
            if (!appendDiffChunkAndOp(&res.patch.chunks, &res.patch.ops,
                                      winA.logicalOffset(), winB.logicalOffset(),
                                      QByteArray(), tailB, &payloadTotal, maxPayload)) {
                res.error = text("二进制差异体积超出补丁上限（%1 MiB）或差异段过多。")
                                .arg(maxPayload / (1024ull * 1024ull));
                return res;
            }
            res.changedBytes += static_cast<quint64>(tailB.size());
            winB.advance(availB);
            continue;
        }
        if (availB == 0 && availA > 0) {
            const QByteArray tailA = QByteArray(winA.data(), static_cast<int>(availA));
            if (!appendDiffChunkAndOp(&res.patch.chunks, &res.patch.ops,
                                      winA.logicalOffset(), winB.logicalOffset(),
                                      tailA, QByteArray(), &payloadTotal, maxPayload)) {
                res.error = text("二进制差异体积超出补丁上限（%1 MiB）或差异段过多。")
                                .arg(maxPayload / (1024ull * 1024ull));
                return res;
            }
            res.changedBytes += static_cast<quint64>(tailA.size());
            winA.advance(availA);
            continue;
        }

        const qint64 common = qMin(availA, availB);
        const char* pA = winA.data();
        const char* pB = winB.data();

        qint64 matchLen = 0;
        while (matchLen < common && pA[matchLen] == pB[matchLen]) {
            ++matchLen;
        }
        if (matchLen > 0) {
            if (!appendCopyOp(&res.patch.ops, winA.logicalOffset(), winB.logicalOffset(),
                              static_cast<quint64>(matchLen))) {
                res.error = text("二进制补丁操作数量超出上限。");
                return res;
            }
            winA.advance(matchLen);
            winB.advance(matchLen);
            continue;
        }

        qint64 runEnd = 1;
        qint64 lastDiff = 0;
        bool inPlaceResync = false;
        while (runEnd < common && runEnd <= static_cast<qint64>(kResyncWindowBytes)) {
            if (pA[runEnd] != pB[runEnd]) {
                lastDiff = runEnd;
                ++runEnd;
            } else if (static_cast<quint64>(runEnd - lastDiff) <= kMergeGapBytes) {
                ++runEnd;
            } else {
                inPlaceResync = true;
                break;
            }
        }
        if (inPlaceResync) {
            const qint64 runLen = lastDiff + 1;
            const qint64 verifyLen = qMin<qint64>(common - runLen, kSmallAnchorBytes);
            if (verifyLen >= 8 && std::memcmp(pA + runLen, pB + runLen, static_cast<std::size_t>(verifyLen)) == 0) {
                if (!appendDiffChunkAndOp(&res.patch.chunks, &res.patch.ops,
                                          winA.logicalOffset(), winB.logicalOffset(),
                                          QByteArray(pA, static_cast<int>(runLen)),
                                          QByteArray(pB, static_cast<int>(runLen)),
                                          &payloadTotal, maxPayload)) {
                    res.error = text("二进制差异体积超出补丁上限（%1 MiB）或差异段过多。")
                                    .arg(maxPayload / (1024ull * 1024ull));
                    return res;
                }
                res.changedBytes += static_cast<quint64>(runLen);
                winA.advance(runLen);
                winB.advance(runLen);
                continue;
            }
        }

        int skipA = 0;
        int skipB = 0;
        if (findResyncMatch(pA, availA, pB, availB, &skipA, &skipB)) {
            if (!appendDiffChunkAndOp(&res.patch.chunks, &res.patch.ops,
                                      winA.logicalOffset(), winB.logicalOffset(),
                                      QByteArray(pA, skipA),
                                      QByteArray(pB, skipB),
                                      &payloadTotal, maxPayload)) {
                res.error = text("二进制差异体积超出补丁上限（%1 MiB）或差异段过多。")
                                .arg(maxPayload / (1024ull * 1024ull));
                return res;
            }
            res.changedBytes += static_cast<quint64>(qMax(skipA, skipB));
            winA.advance(skipA);
            winB.advance(skipB);
            continue;
        }

        const qint64 step = qMin<qint64>(common, kResyncWindowBytes);
        if (!appendDiffChunkAndOp(&res.patch.chunks, &res.patch.ops,
                                  winA.logicalOffset(), winB.logicalOffset(),
                                  QByteArray(pA, static_cast<int>(step)),
                                  QByteArray(pB, static_cast<int>(step)),
                                  &payloadTotal, maxPayload)) {
            res.error = text("二进制差异体积超出补丁上限（%1 MiB）或差异段过多。")
                            .arg(maxPayload / (1024ull * 1024ull));
            return res;
        }
        res.changedBytes += static_cast<quint64>(step);
        winA.advance(step);
        winB.advance(step);
    }

    bool shaCanceled = false;
    QString shaErr;
    res.patch.sourceSha256 = binpatch_detail::computeFileSha256(leftPath, shouldCancel, &shaCanceled, &shaErr);
    if (shaCanceled) {
        res.canceled = true;
        res.error = text("生成二进制补丁已取消。");
        return res;
    }
    if (!shaErr.isEmpty()) {
        res.error = shaErr;
        return res;
    }
    res.patch.targetSha256 = binpatch_detail::computeFileSha256(rightPath, shouldCancel, &shaCanceled, &shaErr);
    if (shaCanceled) {
        res.canceled = true;
        res.error = text("生成二进制补丁已取消。");
        return res;
    }
    if (!shaErr.isEmpty()) {
        res.error = shaErr;
        return res;
    }
    res.ok = true;
    return res;
}

} // namespace binpatch
