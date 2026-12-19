#include "binarypatch.h"

#include <QFile>
#include <QVector>

#include <cstring>
#include <unordered_map>

namespace binpatch_detail {
QString computeFileSha256(const QString& path,
                          const binpatch::CancelCallback& shouldCancel,
                          bool* canceled,
                          QString* error);
}

namespace {

constexpr qint64 kStreamBufferBytes = 1024 * 1024;
constexpr quint64 kMaxSerializedPatchBytes = 32ull * 1024ull * 1024ull;
constexpr int kMaxPatchChunks = 65536;
constexpr int kMaxPatchOps = 131072;
constexpr quint64 kMergeGapBytes = 16;
constexpr int kResyncWindowBytes = 64 * 1024;
constexpr int kAnchorBytes = 32;
constexpr int kSmallAnchorBytes = 16;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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

namespace binpatch {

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
