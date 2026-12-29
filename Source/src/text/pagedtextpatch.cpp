#include "pagedtextpatch.h"
#include "sharedreadfile_win.h"

#include <QFile>
#include <QFileInfo>
#include <QIODevice>

#include <algorithm>

namespace textwindow {

namespace {

inline QString trText(const char* value)
{
    return QString::fromUtf8(value);
}

QByteArray endingBytesFromKind(quint8 kind)
{
    switch (kind) {
    case LineEndingCrLf: return QByteArrayLiteral("\r\n");
    case LineEndingCr: return QByteArrayLiteral("\r");
    default: return QByteArrayLiteral("\n");
    }
}

quint8 endingKindFromBytes(const QByteArray& bytes)
{
    if (bytes == QByteArrayLiteral("\r\n")) return LineEndingCrLf;
    if (bytes == QByteArrayLiteral("\r")) return LineEndingCr;
    return LineEndingLf;
}

bool streamCopyRange(QFile& src, quint64 startOffset, quint64 endOffset, QIODevice& dst, QString* errorOut)
{
    if (endOffset <= startOffset) {
        return true;
    }
    if (!src.seek(static_cast<qint64>(startOffset))) {
        if (errorOut) *errorOut = trText("流式保存定位原文件失败。");
        return false;
    }
    QByteArray buf(128 * 1024, Qt::Uninitialized);
    quint64 remaining = endOffset - startOffset;
    while (remaining > 0) {
        const qint64 want = static_cast<qint64>((std::min)(remaining, static_cast<quint64>(buf.size())));
        const qint64 got = src.read(buf.data(), want);
        if (got <= 0) {
            if (errorOut) *errorOut = trText("流式保存读取原文件中断。");
            return false;
        }
        if (dst.write(buf.constData(), got) != got) {
            if (errorOut) *errorOut = trText("流式保存写入磁盘失败，请检查磁盘空间。");
            return false;
        }
        remaining -= static_cast<quint64>(got);
    }
    return true;
}

void stripTrailingLineEnding(QString* s)
{
    if (!s) return;
    if (s->endsWith(QStringLiteral("\r\n"))) {
        s->chop(2);
    } else if (s->endsWith(QLatin1Char('\n')) || s->endsWith(QLatin1Char('\r'))) {
        s->chop(1);
    }
}

} // namespace

void PagedTextPatch::reset(const std::shared_ptr<PagedTextIndex>& base,
                           const atomicwriter::FileSnapshot& snapshot)
{
    clear();
    base_ = base;
    snapshot_ = snapshot;
    if (!base_ || !base_->isOpen()) {
        return;
    }
    if (snapshot_.valid && !snapshot_.lineEnding.isEmpty()) {
        defaultLineEndingKind_ = endingKindFromBytes(snapshot_.lineEnding);
    } else if (base_->totalLines() > 0) {
        PagedLineInfo first;
        if (base_->readLine(0, &first) && first.lineEnding != LineEndingNone) {
            defaultLineEndingKind_ = first.lineEnding;
        }
    }
    origTrailingNewline_ = true;
    if (base_->totalLines() > 0) {
        PagedLineInfo last;
        if (base_->readLine(base_->totalLines() - 1, &last)) {
            origTrailingNewline_ = (last.lineEnding != LineEndingNone);
        }
        Piece initial;
        initial.isPatched = false;
        initial.origStartLine0 = 0;
        initial.patchIndex = -1;
        initial.lineCount = base_->totalLines();
        pieces_.append(initial);
    }
    rebuildPrefixIndex();
}

void PagedTextPatch::clear()
{
    base_.reset();
    snapshot_ = atomicwriter::FileSnapshot();
    pieces_.clear();
    prefixLines_.clear();
    patchBuffers_.clear();
    undoStack_.clear();
    redoStack_.clear();
    totalLines_ = 0;
    editRevision_ = 0;
    savedRevision_ = 0;
    defaultLineEndingKind_ = LineEndingLf;
    origTrailingNewline_ = true;
}

int PagedTextPatch::activePatchedPieceCount() const
{
    int count = 0;
    for (const Piece& p : pieces_) {
        if (p.isPatched) ++count;
    }
    return count;
}

quint64 PagedTextPatch::patchMemoryBytes() const
{
    quint64 bytes = static_cast<quint64>(pieces_.capacity()) * sizeof(Piece)
        + static_cast<quint64>(prefixLines_.capacity()) * sizeof(quint64);
    for (const auto& buf : patchBuffers_) {
        for (const QString& line : buf) {
            bytes += static_cast<quint64>(line.size()) * 2ull + 24ull;
        }
    }
    return bytes;
}

QByteArray PagedTextPatch::defaultLineEndingBytes() const
{
    return endingBytesFromKind(defaultLineEndingKind_);
}

void PagedTextPatch::rebuildPrefixIndex()
{
    prefixLines_.clear();
    prefixLines_.reserve(pieces_.size());
    quint64 acc = 0;
    for (const Piece& p : pieces_) {
        prefixLines_.append(acc);
        acc += p.lineCount;
    }
    totalLines_ = acc;
}

int PagedTextPatch::pieceIndexForVirtualLine(quint64 virtualLine0, quint64* localOffsetOut) const
{
    if (pieces_.isEmpty() || virtualLine0 >= totalLines_) {
        return -1;
    }
    const auto it = std::upper_bound(prefixLines_.constBegin(), prefixLines_.constEnd(), virtualLine0);
    int idx = static_cast<int>(it - prefixLines_.constBegin()) - 1;
    if (idx < 0 || idx >= pieces_.size()) {
        return -1;
    }
    if (localOffsetOut) {
        *localOffsetOut = virtualLine0 - prefixLines_.at(idx);
    }
    return idx;
}

void PagedTextPatch::coalescePieces()
{
    QVector<Piece> merged;
    merged.reserve(pieces_.size());
    for (const Piece& p : pieces_) {
        if (p.lineCount == 0) continue;
        if (!merged.isEmpty() && !merged.last().isPatched && !p.isPatched
            && merged.last().origStartLine0 + merged.last().lineCount == p.origStartLine0) {
            merged.last().lineCount += p.lineCount;
        } else {
            merged.append(p);
        }
    }
    pieces_ = std::move(merged);
    rebuildPrefixIndex();
}

bool PagedTextPatch::readLine(quint64 virtualLine0, PagedLineInfo* out) const
{
    if (!out || !base_ || !base_->isOpen()) {
        return false;
    }
    quint64 local = 0;
    const int idx = pieceIndexForVirtualLine(virtualLine0, &local);
    if (idx < 0) {
        return false;
    }
    const Piece& p = pieces_.at(idx);
    if (!p.isPatched) {
        if (!base_->readLine(p.origStartLine0 + local, out)) {
            return false;
        }
        out->lineNumber1 = virtualLine0 + 1;
        return true;
    }
    if (p.patchIndex < 0 || p.patchIndex >= patchBuffers_.size()) {
        return false;
    }
    const auto& lines = patchBuffers_.at(p.patchIndex);
    if (local >= static_cast<quint64>(lines.size())) {
        return false;
    }
    out->text = lines.at(static_cast<qsizetype>(local));
    out->lineNumber1 = virtualLine0 + 1;
    out->byteOffset = byteOffsetForLine(virtualLine0);
    out->byteLength = static_cast<quint64>(out->text.toUtf8().size());
    out->lineEnding = defaultLineEndingKind_;
    out->truncated = false;
    return true;
}

bool PagedTextPatch::isLinePatched(quint64 virtualLine0) const
{
    quint64 local = 0;
    const int idx = pieceIndexForVirtualLine(virtualLine0, &local);
    return idx >= 0 && pieces_.at(idx).isPatched;
}

quint64 PagedTextPatch::byteOffsetForLine(quint64 virtualLine0) const
{
    if (!base_ || !base_->isOpen() || totalLines_ == 0) {
        return 0;
    }
    const quint64 clamped = (std::min)(virtualLine0, totalLines_ - 1);
    quint64 local = 0;
    const int idx = pieceIndexForVirtualLine(clamped, &local);
    if (idx < 0) return base_->fileSize();
    const Piece& p = pieces_.at(idx);
    if (!p.isPatched) {
        return base_->byteOffsetForLine(p.origStartLine0 + local);
    }
    for (int i = idx + 1; i < pieces_.size(); ++i) {
        if (!pieces_.at(i).isPatched) {
            return base_->byteOffsetForLine(pieces_.at(i).origStartLine0);
        }
    }
    for (int i = idx - 1; i >= 0; --i) {
        if (!pieces_.at(i).isPatched) {
            const Piece& prev = pieces_.at(i);
            return base_->byteOffsetForLine(prev.origStartLine0 + prev.lineCount - 1);
        }
    }
    return base_->bomBytes();
}

quint64 PagedTextPatch::mapOriginalLineToVirtual(quint64 origLine0, bool* replacedOut) const
{
    if (replacedOut) *replacedOut = false;
    if (pieces_.isEmpty()) return 0;
    quint64 vLine = 0;
    for (const Piece& p : pieces_) {
        if (!p.isPatched) {
            if (origLine0 < p.origStartLine0) {
                if (replacedOut) *replacedOut = true;
                return vLine;
            }
            if (origLine0 < p.origStartLine0 + p.lineCount) {
                return vLine + (origLine0 - p.origStartLine0);
            }
        }
        vLine += p.lineCount;
    }
    if (replacedOut) *replacedOut = true;
    return totalLines_;
}

bool PagedTextPatch::readExactOriginalLine(quint64 origLine0,
                                           QFile* reusableFile,
                                           QString* lineOut,
                                           qint64* budgetRem,
                                           QString* errorOut) const
{
    if (!base_ || !base_->isOpen() || origLine0 >= base_->totalLines()) {
        if (errorOut) *errorOut = trText("行号超出原文件范围。");
        return false;
    }
    const quint64 startOff = base_->byteOffsetForLine(origLine0);
    const quint64 endOff = (origLine0 + 1 < base_->totalLines())
        ? base_->byteOffsetForLine(origLine0 + 1)
        : base_->fileSize();
    if (endOff < startOff) {
        if (errorOut) *errorOut = trText("原文件行偏移索引异常。");
        return false;
    }
    const quint64 byteLen = endOff - startOff;
    if (budgetRem && static_cast<qint64>(byteLen) > *budgetRem) {
        if (errorOut) *errorOut = trText("单次采纳差异块超过 16 MiB 安全上限，请缩小范围或使用外部工具合并。");
        return false;
    }
    QFile fallbackFile;
    QFile* filePtr = reusableFile ? reusableFile : &fallbackFile;
    if (!filePtr->isOpen() && !bfcplatform::openSharedReadOnlyFile(filePtr, base_->filePath())) {
        if (errorOut) *errorOut = trText("无法读取原文件用于精确采纳。");
        return false;
    }
    if (filePtr->pos() != static_cast<qint64>(startOff)
        && !filePtr->seek(static_cast<qint64>(startOff))) {
        if (errorOut) *errorOut = trText("无法定位原文件采纳偏移。");
        return false;
    }
    const QByteArray raw = (byteLen > 0) ? filePtr->read(static_cast<qint64>(byteLen)) : QByteArray();
    if (static_cast<quint64>(raw.size()) != byteLen) {
        if (errorOut) *errorOut = trText("读取原文件采纳内容不完整。");
        return false;
    }
    if (budgetRem) {
        *budgetRem -= static_cast<qint64>(byteLen);
    }
    const textcodec::Encoding bodyEnc =
        (base_->encoding() == textcodec::Encoding::Utf8Bom)
            ? textcodec::Encoding::Utf8
            : base_->encoding();
    QString decoded;
    if (!textcodec::decodeBytesWithEncoding(raw, bodyEnc, &decoded, nullptr, errorOut)) {
        return false;
    }
    stripTrailingLineEnding(&decoded);
    *lineOut = std::move(decoded);
    return true;
}

bool PagedTextPatch::readExactLinesForAdoption(quint64 virtualStartLine0,
                                               quint64 count,
                                               QVector<QString>* linesOut,
                                               QString* errorOut) const
{
    if (!linesOut) return false;
    linesOut->clear();
    if (count == 0) return true;
    if (!base_ || !base_->isOpen() || virtualStartLine0 > totalLines_
        || count > totalLines_ - virtualStartLine0) {
        if (errorOut) *errorOut = trText("采纳行范围超出文件边界。");
        return false;
    }
    linesOut->reserve(static_cast<qsizetype>((std::min)(count, quint64(65536))));
    qint64 budget = kMaxAdoptionBlockBytes;
    QFile sharedReadFile;
    for (quint64 i = 0; i < count; ++i) {
        const quint64 vLine = virtualStartLine0 + i;
        quint64 local = 0;
        const int idx = pieceIndexForVirtualLine(vLine, &local);
        if (idx < 0) {
            if (errorOut) *errorOut = trText("采纳行映射失败。");
            return false;
        }
        const Piece& p = pieces_.at(idx);
        if (p.isPatched) {
            const QString& s = patchBuffers_.at(p.patchIndex).at(static_cast<qsizetype>(local));
            const qint64 estBytes = static_cast<qint64>(s.size()) * 2;
            if (estBytes > budget) {
                if (errorOut) *errorOut = trText("单次采纳差异块超过 16 MiB 安全上限。");
                return false;
            }
            budget -= estBytes;
            linesOut->append(s);
        } else {
            QString exact;
            if (!readExactOriginalLine(p.origStartLine0 + local, &sharedReadFile, &exact, &budget, errorOut)) {
                return false;
            }
            linesOut->append(std::move(exact));
        }
    }
    return true;
}

bool PagedTextPatch::replaceLineRange(quint64 virtualStartLine0,
                                      quint64 oldLineCount,
                                      const QVector<QString>& newLines)
{
    if (!base_ || !base_->isOpen()) return false;
    if (virtualStartLine0 > totalLines_) return false;
    if (oldLineCount > totalLines_ - virtualStartLine0) {
        oldLineCount = totalLines_ - virtualStartLine0;
    }
    if (oldLineCount == 0 && newLines.isEmpty()) {
        return false;
    }

    if (undoStack_.size() >= kMaxUndoDepth) {
        undoStack_.removeFirst();
    }
    undoStack_.append(pieces_);
    redoStack_.clear();

    const quint64 delStart = virtualStartLine0;
    const quint64 delEnd = virtualStartLine0 + oldLineCount;

    int newPatchIdx = -1;
    if (!newLines.isEmpty()) {
        newPatchIdx = static_cast<int>(patchBuffers_.size());
        patchBuffers_.append(newLines);
    }

    QVector<Piece> next;
    next.reserve(pieces_.size() + 3);
    bool inserted = false;
    quint64 cur = 0;

    for (const Piece& p : pieces_) {
        const quint64 pStart = cur;
        const quint64 pEnd = cur + p.lineCount;
        cur = pEnd;

        if (pEnd <= delStart) {
            next.append(p);
            continue;
        }
        if (pStart >= delEnd) {
            if (!inserted) {
                if (newPatchIdx >= 0) {
                    next.append({true, 0, newPatchIdx, static_cast<quint64>(newLines.size())});
                }
                inserted = true;
            }
            next.append(p);
            continue;
        }

        // Left prefix before delStart
        if (pStart < delStart) {
            const quint64 keep = delStart - pStart;
            if (!p.isPatched) {
                next.append({false, p.origStartLine0, -1, keep});
            } else {
                const auto& srcBuf = patchBuffers_.at(p.patchIndex);
                const int subIdx = static_cast<int>(patchBuffers_.size());
                patchBuffers_.append(srcBuf.mid(0, static_cast<qsizetype>(keep)));
                next.append({true, 0, subIdx, keep});
            }
        }

        if (!inserted) {
            if (newPatchIdx >= 0) {
                next.append({true, 0, newPatchIdx, static_cast<quint64>(newLines.size())});
            }
            inserted = true;
        }

        // Right suffix after delEnd
        if (pEnd > delEnd) {
            const quint64 skip = delEnd - pStart;
            const quint64 keep = pEnd - delEnd;
            if (!p.isPatched) {
                next.append({false, p.origStartLine0 + skip, -1, keep});
            } else {
                const auto& srcBuf = patchBuffers_.at(p.patchIndex);
                const int subIdx = static_cast<int>(patchBuffers_.size());
                patchBuffers_.append(srcBuf.mid(static_cast<qsizetype>(skip), static_cast<qsizetype>(keep)));
                next.append({true, 0, subIdx, keep});
            }
        }
    }

    if (!inserted && newPatchIdx >= 0) {
        next.append({true, 0, newPatchIdx, static_cast<quint64>(newLines.size())});
    }

    pieces_ = std::move(next);
    coalescePieces();
    ++editRevision_;
    return true;
}

bool PagedTextPatch::undo()
{
    if (undoStack_.isEmpty()) return false;
    redoStack_.append(pieces_);
    pieces_ = undoStack_.takeLast();
    rebuildPrefixIndex();
    if (editRevision_ > 0) --editRevision_;
    return true;
}

bool PagedTextPatch::redo()
{
    if (redoStack_.isEmpty()) return false;
    undoStack_.append(pieces_);
    pieces_ = redoStack_.takeLast();
    rebuildPrefixIndex();
    ++editRevision_;
    return true;
}

QString PagedTextPatch::copyRange(quint64 startLine0,
                                  int startCol,
                                  quint64 endLine0,
                                  int endCol,
                                  qint64 maxBytes,
                                  bool* truncatedOut) const
{
    if (truncatedOut) *truncatedOut = false;
    if (!base_ || !base_->isOpen() || totalLines_ == 0) return QString();
    if (!isDirty()) {
        return base_->copyRange(startLine0, startCol, endLine0, endCol, maxBytes, truncatedOut);
    }
    if (startLine0 > endLine0 || (startLine0 == endLine0 && startCol > endCol)) {
        std::swap(startLine0, endLine0);
        std::swap(startCol, endCol);
    }
    if (startLine0 >= totalLines_) return QString();
    endLine0 = (std::min)(endLine0, totalLines_ - 1);

    QString out;
    qint64 usedBytes = 0;
    PagedLineInfo info;
    for (quint64 ln = startLine0; ln <= endLine0; ++ln) {
        if (!readLine(ln, &info)) break;
        const int s = (ln == startLine0) ? qBound(0, startCol, static_cast<int>(info.text.size())) : 0;
        const int e = (ln == endLine0) ? qBound(0, endCol, static_cast<int>(info.text.size())) : static_cast<int>(info.text.size());
        const QString seg = (e > s) ? info.text.mid(s, e - s) : QString();
        const QString sep = (ln < endLine0) ? QStringLiteral("\n") : QString();
        const qint64 addBytes = static_cast<qint64>(seg.toUtf8().size() + sep.size());
        if (usedBytes + addBytes > maxBytes) {
            if (truncatedOut) *truncatedOut = true;
            break;
        }
        out.append(seg);
        out.append(sep);
        usedBytes += addBytes;
    }
    return out;
}

bool PagedTextPatch::writeAtomically(const QString& targetPath,
                                     atomicwriter::FileSnapshot* updatedSnapshotOut,
                                     QString* errorOut) const
{
    if (!base_ || !base_->isOpen()) {
        if (errorOut) *errorOut = trText("分页索引未就绪，无法保存。");
        return false;
    }
    if (targetPath.trimmed().isEmpty()) {
        if (errorOut) *errorOut = trText("保存目标路径不能为空。");
        return false;
    }
    const QString srcPath = base_->filePath();
    const bool sameTarget = QFileInfo(srcPath).absoluteFilePath().compare(
        QFileInfo(targetPath).absoluteFilePath(), Qt::CaseInsensitive) == 0;

    if (sameTarget && snapshot_.valid && !atomicwriter::verifySnapshotUnchanged(snapshot_, errorOut)) {
        return false;
    }

    const textcodec::Encoding enc = base_->encoding();
    const textcodec::Encoding bodyEnc =
        (enc == textcodec::Encoding::Utf8Bom) ? textcodec::Encoding::Utf8 : enc;
    const quint64 bomBytes = base_->bomBytes();
    const quint64 baseTotal = base_->totalLines();
    const quint64 baseSize = base_->fileSize();
    const QByteArray eolBytes = defaultLineEndingBytes();
    const QByteArray encodedEol = textcodec::encodeText(QString::fromLatin1(eolBytes), bodyEnc, false, eolBytes);

    // Pre-validate lossless encoding for all active patched lines before touching disk (Writeback Invariant #1)
    for (const Piece& p : pieces_) {
        if (!p.isPatched) {
            continue;
        }
        const auto& lines = patchBuffers_.at(p.patchIndex);
        for (const QString& line : lines) {
            QChar badChar;
            if (!textcodec::canEncodeLosslessly(line, bodyEnc, &badChar)) {
                if (errorOut) {
                    *errorOut = trText("当前原文件编码（%1）无法无损保存字符「%2」(U+%3)，已阻止写入以避免数据损坏。")
                                    .arg(textcodec::encodingName(enc))
                                    .arg(badChar)
                                    .arg(QString::number(badChar.unicode(), 16).toUpper().rightJustified(4, QLatin1Char('0')));
                }
                return false;
            }
        }
    }

    QFile srcFile;
    if (!bfcplatform::openSharedReadOnlyFile(&srcFile, srcPath)) {
        if (errorOut) *errorOut = trText("无法打开源文件用于流式保存：%1").arg(srcFile.errorString());
        return false;
    }

    const atomicwriter::StreamWriter writer = [&](QIODevice& out, QString* writerErr) -> bool {
        // 1. Preserve original BOM bytes verbatim
        if (bomBytes > 0) {
            if (!streamCopyRange(srcFile, 0, bomBytes, out, writerErr)) {
                return false;
            }
        }

        // 2. Stream pieces in order: zero-reencode passthrough for untouched ranges
        for (int i = 0; i < pieces_.size(); ++i) {
            const Piece& p = pieces_.at(i);
            const bool isLastPiece = (i + 1 == pieces_.size());
            if (!p.isPatched) {
                const quint64 startOff = base_->byteOffsetForLine(p.origStartLine0);
                const quint64 origEndLine = p.origStartLine0 + p.lineCount;
                const quint64 endOff = (origEndLine < baseTotal)
                    ? base_->byteOffsetForLine(origEndLine)
                    : baseSize;
                if (!streamCopyRange(srcFile, startOff, endOff, out, writerErr)) {
                    return false;
                }
                // If original EOF line lacked a trailing newline but another piece follows, append EOL.
                if (!isLastPiece && origEndLine >= baseTotal && !origTrailingNewline_) {
                    if (out.write(encodedEol) != encodedEol.size()) {
                        if (writerErr) *writerErr = trText("写入换行符失败。");
                        return false;
                    }
                }
            } else {
                const auto& lines = patchBuffers_.at(p.patchIndex);
                for (int li = 0; li < lines.size(); ++li) {
                    const bool isLastOverall = isLastPiece && (li + 1 == lines.size());
                    const bool needEol = !isLastOverall || origTrailingNewline_;
                    const QByteArray encodedLine = textcodec::encodeText(lines.at(li), bodyEnc, false, eolBytes);
                    if (!encodedLine.isEmpty() && out.write(encodedLine) != encodedLine.size()) {
                        if (writerErr) *writerErr = trText("写入采纳行内容失败。");
                        return false;
                    }
                    if (needEol && !encodedEol.isEmpty() && out.write(encodedEol) != encodedEol.size()) {
                        if (writerErr) *writerErr = trText("写入采纳行换行符失败。");
                        return false;
                    }
                }
            }
        }

        // Release Windows read handles non-destructively before atomicwriter commits over targetPath
        srcFile.close();
        if (sameTarget) {
            base_->releaseFileHandle();
        }
        return true;
    };

    const bool ok = atomicwriter::writeStream(
        targetPath, writer, (sameTarget && snapshot_.valid) ? &snapshot_ : nullptr, errorOut);
    if (srcFile.isOpen()) {
        srcFile.close();
    }
    if (!ok && sameTarget) {
        // Restore OS handle on failed commit so patches, dirty state, undo/redo, and retry remain intact
        base_->reopenFileHandle(nullptr);
    }
    if (ok && updatedSnapshotOut) {
        atomicwriter::captureSnapshot(targetPath, updatedSnapshotOut, nullptr);
    }
    return ok;
}

} // namespace textwindow
