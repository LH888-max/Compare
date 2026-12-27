#include "folderpaireval.h"
#include "filecontentpipeline.h"
#include "textcomparer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>

#include <array>
#include <cstring>
#include <optional>
#include <vector>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "winhandle.h"
#endif

namespace foldercompare {
namespace detail {

namespace {

QString buildFullEntryPath(const QString& rootPrefix, const QString& relativePath, bool isDirectory)
{
    QString rel = relativePath;
    if (isDirectory && rel.endsWith(QLatin1Char('/'))) {
        rel.chop(1);
    }
    QString full;
    full.reserve(rootPrefix.size() + rel.size());
    full.append(rootPrefix);
    full.append(rel);
    return full;
}

void appendDetail(QString* detail, const QString& extra)
{
    if (!detail || extra.isEmpty()) return;
    if (detail->isEmpty()) {
        *detail = extra;
    } else {
        detail->append(QStringLiteral(" · "));
        detail->append(extra);
    }
}

#ifdef Q_OS_WIN
std::wstring toWinComparePath(const QString& path)
{
    QString native = QDir::toNativeSeparators(path);
    if (native.size() >= 240
        && !native.startsWith(QStringLiteral("\\\\?\\"))
        && !native.startsWith(QStringLiteral("\\\\.\\"))) {
        if (native.startsWith(QStringLiteral("\\\\"))) {
            return (QStringLiteral("\\\\?\\UNC\\") + native.mid(2)).toStdWString();
        }
        if (native.size() >= 2 && native.at(1) == QLatin1Char(':')) {
            return (QStringLiteral("\\\\?\\") + native).toStdWString();
        }
    }
    return native.toStdWString();
}
#endif

EntryStatus compareContents(const QString& leftPath,
                            const QString& rightPath,
                            qint64 expectedSize,
                            qint64 blockSize,
                            std::atomic<quint64>* bytesCompared,
                            QString* detail,
                            const CancelCallback& shouldCancel,
                            const std::function<void()>& reportProgress,
                            bool* canceled)
{
    static const QString kCannotOpen = QStringLiteral("无法打开一个或两个文件");
    static const QString kReadChanged = QStringLiteral("读取失败或比较期间文件发生变化");
    static const QString kContentDiff = QStringLiteral("文件内容不同");

#ifdef Q_OS_WIN
    const std::wstring wLeft = toWinComparePath(leftPath);
    const std::wstring wRight = toWinComparePath(rightPath);
    const winraii::ScopedWinHandle hLeft(CreateFileW(
        wLeft.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    const winraii::ScopedWinHandle hRight(CreateFileW(
        wRight.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!hLeft || !hRight) {
        *detail = kCannotOpen;
        return ReadError;
    }

    const qint64 chunkSize = blockSize > 0 ? blockSize : 8ll * 1024ll * 1024ll;
    const qint64 wantBuf = qMin<qint64>(qMax<qint64>(expectedSize, 1), chunkSize) + 1;
    thread_local std::vector<char> leftBuf;
    thread_local std::vector<char> rightBuf;
    if (static_cast<qint64>(leftBuf.size()) < wantBuf) {
        leftBuf.resize(static_cast<size_t>(wantBuf));
        rightBuf.resize(static_cast<size_t>(wantBuf));
    }

    // Reads up to maxToRead bytes until EOF or maxToRead is reached.
    auto readUpTo = [](HANDLE h, char* dst, DWORD maxToRead, DWORD* outGot) -> bool {
        DWORD total = 0;
        while (total < maxToRead) {
            DWORD got = 0;
            if (!ReadFile(h, dst + total, maxToRead - total, &got, nullptr)) {
                return false;
            }
            if (got == 0) break;
            total += got;
        }
        *outGot = total;
        return true;
    };

    qint64 remaining = expectedSize;
    EntryStatus status = Equal;
    if (remaining == 0) {
        DWORD gotL = 0, gotR = 0;
        if (!readUpTo(hLeft.get(), leftBuf.data(), 1, &gotL)
            || !readUpTo(hRight.get(), rightBuf.data(), 1, &gotR)
            || gotL != 0 || gotR != 0) {
            *detail = kReadChanged;
            status = ReadError;
        }
    }
    while (remaining > 0) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            status = ReadError;
            break;
        }
        const bool lastChunk = remaining <= chunkSize;
        const DWORD want = static_cast<DWORD>(lastChunk ? remaining : chunkSize);
        const DWORD ask = lastChunk ? (want + 1u) : want;
        DWORD gotL = 0, gotR = 0;
        if (!readUpTo(hLeft.get(), leftBuf.data(), ask, &gotL)
            || !readUpTo(hRight.get(), rightBuf.data(), ask, &gotR)
            || gotL != want || gotR != want) {
            *detail = kReadChanged;
            status = ReadError;
            break;
        }
        bytesCompared->fetch_add(static_cast<quint64>(want), std::memory_order_relaxed);
        if (reportProgress) reportProgress();
        if (std::memcmp(leftBuf.data(), rightBuf.data(), want) != 0) {
            *detail = kContentDiff;
            status = Different;
            break;
        }
        remaining -= static_cast<qint64>(want);
    }

    constexpr size_t kRetainCap = 256u * 1024u;
    if (leftBuf.capacity() > kRetainCap) {
        std::vector<char>().swap(leftBuf);
        std::vector<char>().swap(rightBuf);
    }
    return status;
#else
    QFile left(leftPath);
    QFile right(rightPath);
    if (!left.open(QIODevice::ReadOnly) || !right.open(QIODevice::ReadOnly)) {
        *detail = kCannotOpen;
        return ReadError;
    }
    const qint64 chunkSize = blockSize > 0 ? blockSize : 8ll * 1024ll * 1024ll;
    qint64 remaining = expectedSize;
    while (remaining > 0) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return ReadError;
        }
        const qint64 want = qMin(remaining, chunkSize);
        const QByteArray leftData = left.read(want);
        const QByteArray rightData = right.read(want);
        if (leftData.size() != want || rightData.size() != want) {
            *detail = kReadChanged;
            return ReadError;
        }
        bytesCompared->fetch_add(static_cast<quint64>(want), std::memory_order_relaxed);
        if (reportProgress) reportProgress();
        if (leftData != rightData) {
            *detail = kContentDiff;
            return Different;
        }
        remaining -= want;
    }
    if (!left.atEnd() || !right.atEnd()) {
        *detail = kReadChanged;
        return ReadError;
    }
    return Equal;
#endif
}

EntryStatus compareContentsByRules(const QString& leftPath,
                                   const QString& rightPath,
                                   qint64 leftSize,
                                   qint64 rightSize,
                                   const FolderCompareOptions& options,
                                   std::atomic<quint64>* bytesCompared,
                                   QString* detail,
                                   const CancelCallback& shouldCancel,
                                   const std::function<void()>& reportProgress,
                                   bool* canceled)
{
    const contentpipeline::ContentKind leftKind = contentpipeline::classifyPath(leftPath, true);
    const contentpipeline::ContentKind rightKind = contentpipeline::classifyPath(rightPath, true);
    if (!contentpipeline::canCompareAsRulesText(leftKind, rightKind)) {
        if (leftSize != rightSize) {
            *detail = QStringLiteral("文件大小不同");
            return Different;
        }
        return compareContents(leftPath, rightPath, leftSize, options.blockSize,
                               bytesCompared, detail, shouldCancel, reportProgress, canceled);
    }

    textcompare::TextCompareOptions textOpts;
    textOpts.hideMinor = true;
    textOpts.ignoreWhitespace = options.rulesIgnoreWhitespace;
    textOpts.ignoreCase = options.rulesIgnoreCase;
    textOpts.compareEol = !options.rulesIgnoreEol;
    textOpts.ignoreComments = options.rulesIgnoreComments;
    if (options.rulesStructuredNormalize) {
        textOpts.structuredFormat = textcompare::StructuredFormat::Auto;
    }
    textOpts.ignorePatterns = options.rulesIgnorePatterns;
    textOpts.maxDifferences = 1;
    textOpts.stopAfterMaxDifferences = true;

    const bool needsPipelineExtract =
        leftKind == contentpipeline::ContentKind::DocumentExtract
        || rightKind == contentpipeline::ContentKind::DocumentExtract
        || leftKind == contentpipeline::ContentKind::ExternalConverted
        || rightKind == contentpipeline::ContentKind::ExternalConverted;

    textcompare::TextCompareResult res;
    QString pipelineTag;
    if (needsPipelineExtract) {
        contentpipeline::ExtractOptions extOpts;
        extOpts.allowExternalConverter = true;
        extOpts.allowDocumentExtract = true;
        extOpts.allowStructuredNormalize = options.rulesStructuredNormalize;
        extOpts.maxBytes = 64ll * 1024ll * 1024ll;
        const auto extLeft = contentpipeline::extractFileContent(leftPath, extOpts, shouldCancel);
        if (extLeft.canceled) {
            *canceled = true;
            return ReadError;
        }
        const auto extRight = extLeft.ok
            ? contentpipeline::extractFileContent(rightPath, extOpts, shouldCancel)
            : contentpipeline::ExtractedContent{};
        if (extRight.canceled) {
            *canceled = true;
            return ReadError;
        }
        if (!extLeft.ok || !extRight.ok
            || extLeft.kind == contentpipeline::ContentKind::Binary
            || extRight.kind == contentpipeline::ContentKind::Binary) {
            // Graceful fallback to byte comparison for image-only/protected/corrupted documents
            // (still returns ReadError if the underlying file cannot be opened/read).
            if (leftSize != rightSize) {
                QFile probeL(leftPath);
                QFile probeR(rightPath);
                if (probeL.open(QIODevice::ReadOnly) && probeR.open(QIODevice::ReadOnly)) {
                    *detail = QStringLiteral("文档无可提取文本，已回退字节比对（文件大小不同）");
                    return Different;
                }
            }
            QString binDetail;
            const EntryStatus binStatus = compareContents(
                leftPath, rightPath, leftSize, options.blockSize,
                bytesCompared, &binDetail, shouldCancel, reportProgress, canceled);
            if (*canceled) return ReadError;
            if (binStatus == ReadError) {
                *detail = !extLeft.ok ? extLeft.error : extRight.error;
                if (detail->isEmpty()) *detail = binDetail;
                return ReadError;
            }
            *detail = (binStatus == Equal)
                ? QStringLiteral("文档无可提取文本，已回退字节比对（完全相同）")
                : QStringLiteral("文档无可提取文本，已回退字节比对（文件内容不同）");
            return binStatus;
        }
        textOpts.structuredFormat = textcompare::StructuredFormat::None;
        textOpts.languageHintPath = leftPath;
        res = textcompare::compareTextContents(extLeft.text, extRight.text, textOpts, shouldCancel);
        pipelineTag = !extLeft.formatBadge.isEmpty() ? extLeft.formatBadge : extRight.formatBadge;
    } else {
        res = textcompare::compareTextFiles(leftPath, rightPath, textOpts, shouldCancel);
        if (options.rulesStructuredNormalize
            && (leftKind == contentpipeline::ContentKind::StructuredData
                || rightKind == contentpipeline::ContentKind::StructuredData)) {
            pipelineTag = contentpipeline::contentKindLabel(
                contentpipeline::ContentKind::StructuredData,
                leftKind == contentpipeline::ContentKind::StructuredData ? leftPath : rightPath);
        }
    }

    if (res.canceled) {
        *canceled = true;
        return ReadError;
    }
    if (!res.ok) {
        *detail = res.error.isEmpty() ? QStringLiteral("文本规则比较失败") : res.error;
        return ReadError;
    }
    if (leftSize > 0) {
        bytesCompared->fetch_add(static_cast<quint64>(leftSize), std::memory_order_relaxed);
        if (reportProgress) reportProgress();
    }
    if (!res.equal) {
        *detail = pipelineTag.isEmpty()
            ? QStringLiteral("文件内容不同（规则比对）")
            : QStringLiteral("文件内容不同（%1 规则比对）").arg(pipelineTag);
        return Different;
    }
    *detail = pipelineTag.isEmpty()
        ? QStringLiteral("按文本规则相同")
        : QStringLiteral("按 %1 规则相同").arg(pipelineTag);
    return Equal;
}

EntryStatus classifyNewerStatus(qint64 leftMs,
                                qint64 rightMs,
                                qint64 toleranceMs,
                                bool ignoreDstHour)
{
    const qint64 clampedTol = qMax<qint64>(0, toleranceMs);
    const qint64 delta = effectiveTimeDeltaMs(leftMs, rightMs, clampedTol, ignoreDstHour);
    if (delta > clampedTol) return LeftNewer;
    if (delta < -clampedTol) return RightNewer;
    return Different;
}

std::optional<std::array<quint64, 4>> parseFourPartVersion(const QString& version)
{
    const QString trimmed = version.trimmed();
    if (trimmed.isEmpty()) return std::nullopt;
    QString normalized = trimmed;
    normalized.replace(QLatin1Char(','), QLatin1Char('.'));
    const QStringList parts = normalized.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    if (parts.isEmpty() || parts.size() > 4) return std::nullopt;
    std::array<quint64, 4> vals = {0, 0, 0, 0};
    for (int i = 0; i < parts.size(); ++i) {
        bool ok = false;
        vals[static_cast<size_t>(i)] = parts.at(i).trimmed().toULongLong(&ok);
        if (!ok) return std::nullopt;
    }
    return vals;
}

QString normalizeLinkTarget(const QString& target)
{
    QString norm = QDir::fromNativeSeparators(target.trimmed());
    while (norm.size() > 3 && norm.endsWith(QLatin1Char('/'))) norm.chop(1);
    return norm;
}

bool hasMetadataFilter(const FolderCompareOptions& options)
{
    return options.minFileSizeBytes >= 0
        || options.maxFileSizeBytes >= 0
        || options.minModifiedMs >= 0
        || options.maxModifiedMs >= 0
        || options.attributeFilter.isActive();
}

} // namespace

void evaluateEntryInPlace(FolderEntry& entry,
                          quint8 pairFlags,
                          const RarePairInfo* rare,
                          const QString& leftRootPrefix,
                          const QString& rightRootPrefix,
                          const FolderCompareOptions& options,
                          std::atomic<quint64>* bytesCompared,
                          const CancelCallback& shouldCancel,
                          const std::function<void()>& reportProgress,
                          bool* canceledOut)
{
    static const QString kEmptyDir = QStringLiteral("空目录");
    static const QString kSizeDifferent = QStringLiteral("文件大小不同");
    static const QString kSizeAndTimeSame = QStringLiteral("大小和修改时间相同");
    static const QString kSizeSame = QStringLiteral("文件大小相同");
    static const QString kCannotReadSize = QStringLiteral("无法读取文件大小");
    static const QString kArchiveSizeSame = QStringLiteral("归档条目大小相同");
    static const QString kContentDiffSameSec = QStringLiteral("文件内容不同（同秒/容差内）");
    static const QString kRulesDiffSameSec = QStringLiteral("文件内容不同（规则比对，同秒/容差内）");

    const bool hasLeft = (pairFlags & PairHasLeft) != 0;
    const bool hasRight = (pairFlags & PairHasRight) != 0;
    const bool leftVirtual = (pairFlags & PairLeftVirtual) != 0;
    const bool rightVirtual = (pairFlags & PairRightVirtual) != 0;
    const bool alignedOverride = (pairFlags & PairAlignedOverride) != 0;

    if (hasLeft && !leftVirtual) {
        entry.leftPath = buildFullEntryPath(leftRootPrefix, entry.relativePath, entry.isDirectory);
    }
    if (hasRight && !rightVirtual) {
        const QString& rightRel = entry.rightRelativePath.isEmpty()
            ? entry.relativePath : entry.rightRelativePath;
        entry.rightPath = buildFullEntryPath(rightRootPrefix, rightRel, entry.isDirectory);
    }

    if (rare && (rare->leftReadError || rare->rightReadError)) {
        entry.status = ReadError;
        if (rare->leftReadError && rare->rightReadError
            && rare->leftReadErrorDetail != rare->rightReadErrorDetail) {
            entry.detail = QStringLiteral("左：%1；右：%2")
                .arg(rare->leftReadErrorDetail, rare->rightReadErrorDetail);
        } else {
            entry.detail = rare->leftReadError ? rare->leftReadErrorDetail : rare->rightReadErrorDetail;
        }
        return;
    }

    if (options.compareSymlinks
        && (isReparseLinkKind(entry.leftLinkKind) || isReparseLinkKind(entry.rightLinkKind))) {
        const QString lt = entry.leftLinkTarget();
        const QString rt = entry.rightLinkTarget();
        if (!hasRight) {
            entry.status = LeftOnly;
            entry.detail = QStringLiteral("%1%2 -> %3")
                .arg(entry.leftLinkBroken() ? QStringLiteral("悬空") : QString(),
                     linkKindName(entry.leftLinkKind), lt);
        } else if (!hasLeft) {
            entry.status = RightOnly;
            entry.detail = QStringLiteral("%1%2 -> %3")
                .arg(entry.rightLinkBroken() ? QStringLiteral("悬空") : QString(),
                     linkKindName(entry.rightLinkKind), rt);
        } else if (entry.leftLinkKind != entry.rightLinkKind) {
            entry.status = Different;
            entry.detail = QStringLiteral("链接类型不同（左：%1 / 右：%2）")
                .arg(linkKindName(entry.leftLinkKind), linkKindName(entry.rightLinkKind));
        } else {
            const QString normL = normalizeLinkTarget(lt);
            const QString normR = normalizeLinkTarget(rt);
#ifdef Q_OS_WIN
            const bool sameTarget = normL.compare(normR, Qt::CaseInsensitive) == 0;
#else
            const bool sameTarget = normL == normR;
#endif
            if (sameTarget) {
                entry.status = Equal;
                entry.detail = QStringLiteral("%1目标相同（-> %2%3）")
                    .arg(linkKindName(entry.leftLinkKind), lt,
                         (entry.leftLinkBroken() || entry.rightLinkBroken())
                             ? QStringLiteral("，目标不存在") : QString());
            } else {
                entry.status = Different;
                entry.detail = QStringLiteral("%1目标不同（左 -> %2 / 右 -> %3）")
                    .arg(linkKindName(entry.leftLinkKind), lt, rt);
            }
        }
        if (options.compareAttributes && hasLeft && hasRight
            && entry.leftAttributes != entry.rightAttributes) {
            if (entry.status == Equal) entry.status = Different;
            appendDetail(&entry.detail,
                         QStringLiteral("属性不同（左 %1 / 右 %2）")
                             .arg(formatAttributes(entry.leftAttributes),
                                  formatAttributes(entry.rightAttributes)));
        }
        return;
    }

    const bool needContent = options.compareContent || options.compareRules;
    if (entry.isDirectory) {
        entry.detail = kEmptyDir;
        if (!hasRight) {
            entry.status = LeftOnly;
        } else if (!hasLeft) {
            entry.status = RightOnly;
        } else {
            entry.status = Equal;
            if (options.compareAttributes && !leftVirtual && !rightVirtual
                && entry.leftAttributes != entry.rightAttributes) {
                entry.status = Different;
                appendDetail(&entry.detail,
                             QStringLiteral("属性不同（左 %1 / 右 %2）")
                                 .arg(formatAttributes(entry.leftAttributes),
                                      formatAttributes(entry.rightAttributes)));
            }
        }
        return;
    }

    if (!hasRight) {
        entry.status = LeftOnly;
        if (options.compareFileVersions && options.versionExtractor && !leftVirtual) {
            QString ver;
            if (options.versionExtractor(entry.leftPath, &ver) && !ver.isEmpty()) {
                entry.ensureExtra().leftVersion = std::move(ver);
            }
        }
        return;
    }
    if (!hasLeft) {
        entry.status = RightOnly;
        if (options.compareFileVersions && options.versionExtractor && !rightVirtual) {
            QString ver;
            if (options.versionExtractor(entry.rightPath, &ver) && !ver.isEmpty()) {
                entry.ensureExtra().rightVersion = std::move(ver);
            }
        }
        return;
    }

    const bool sameHardLinkInode = options.compareSymlinks && rare
        && entry.leftLinkKind == LinkKind::HardLink
        && entry.rightLinkKind == LinkKind::HardLink
        && rare->leftVolumeSerial != 0
        && rare->leftVolumeSerial == rare->rightVolumeSerial
        && rare->leftFileIndex == rare->rightFileIndex;

    if (sameHardLinkInode) {
        entry.status = Equal;
        entry.detail = QStringLiteral("硬链接相同节点（链接数 %1）").arg(entry.leftHardLinkCount());
    } else if (entry.leftSize < 0 || entry.rightSize < 0) {
        entry.status = ReadError;
        entry.detail = kCannotReadSize;
    } else if (entry.leftSize != entry.rightSize
               && !(options.compareRules && !leftVirtual && !rightVirtual)) {
        if (options.compareModifiedTimes) {
            const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
            entry.status = classifyNewerStatus(entry.leftModifiedMs, entry.rightModifiedMs,
                                               toleranceMs, options.ignoreDstHour);
        } else {
            entry.status = Different;
        }
        entry.detail = kSizeDifferent;
    } else if (!needContent) {
        entry.status = Equal;
        entry.detail = options.compareModifiedTimes ? kSizeAndTimeSame : kSizeSame;
    } else if (leftVirtual || rightVirtual) {
        quint32 lCrc = rare ? rare->leftCrc32 : 0u;
        quint32 rCrc = rare ? rare->rightCrc32 : 0u;
        bool lHaveCrc = rare && rare->hasLeftCrc;
        bool rHaveCrc = rare && rare->hasRightCrc;
        QString crcErr;
        if (!lHaveCrc && !leftVirtual) {
            if (computeFileCrc32(entry.leftPath, &lCrc, &crcErr, shouldCancel)) {
                lHaveCrc = true;
            } else if (shouldCancel && shouldCancel()) {
                *canceledOut = true;
                return;
            } else {
                entry.status = ReadError;
                entry.detail = crcErr;
            }
        }
        if (entry.status != ReadError && !rHaveCrc && !rightVirtual) {
            if (computeFileCrc32(entry.rightPath, &rCrc, &crcErr, shouldCancel)) {
                rHaveCrc = true;
            } else if (shouldCancel && shouldCancel()) {
                *canceledOut = true;
                return;
            } else {
                entry.status = ReadError;
                entry.detail = crcErr;
            }
        }
        if (entry.status != ReadError) {
            if (lHaveCrc && rHaveCrc) {
                if (lCrc == rCrc) {
                    entry.status = Equal;
                    entry.detail = QStringLiteral("CRC32 校验一致（%1）")
                        .arg(QString::number(lCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')));
                } else {
                    if (options.compareModifiedTimes) {
                        const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
                        entry.status = classifyNewerStatus(entry.leftModifiedMs, entry.rightModifiedMs,
                                                           toleranceMs, options.ignoreDstHour);
                    } else {
                        entry.status = Different;
                    }
                    entry.detail = QStringLiteral("CRC32 校验不同（左 %1 / 右 %2）")
                        .arg(QString::number(lCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')),
                             QString::number(rCrc, 16).toUpper().rightJustified(8, QLatin1Char('0')));
                }
            } else {
                entry.status = Equal;
                entry.detail = kArchiveSizeSame;
            }
        }
    } else {
        bool canceled = false;
        entry.status = options.compareRules
            ? compareContentsByRules(entry.leftPath, entry.rightPath,
                                     entry.leftSize, entry.rightSize,
                                     options, bytesCompared, &entry.detail,
                                     shouldCancel, reportProgress, &canceled)
            : compareContents(entry.leftPath, entry.rightPath, entry.leftSize,
                              options.blockSize, bytesCompared, &entry.detail,
                              shouldCancel, reportProgress, &canceled);
        if (canceled) {
            *canceledOut = true;
            return;
        }
        if (entry.status == Different && options.compareModifiedTimes) {
            const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
            entry.status = classifyNewerStatus(entry.leftModifiedMs, entry.rightModifiedMs,
                                               toleranceMs, options.ignoreDstHour);
            if (entry.status == Different
                && entry.leftModifiedMs >= 0 && entry.rightModifiedMs >= 0) {
                entry.detail = options.compareRules ? kRulesDiffSameSec : kContentDiffSameSec;
            }
        }
    }

    if (options.compareFileVersions && options.versionExtractor
        && !leftVirtual && !rightVirtual && entry.status != ReadError) {
        QString leftVer;
        QString rightVer;
        (void)options.versionExtractor(entry.leftPath, &leftVer);
        (void)options.versionExtractor(entry.rightPath, &rightVer);
        if (!leftVer.isEmpty() || !rightVer.isEmpty()) {
            FolderEntryExtra& ex = entry.ensureExtra();
            ex.leftVersion = leftVer;
            ex.rightVersion = rightVer;
            if (leftVer.compare(rightVer, Qt::CaseInsensitive) != 0) {
                const QString lv = leftVer.isEmpty() ? QStringLiteral("无") : leftVer;
                const QString rv = rightVer.isEmpty() ? QStringLiteral("无") : rightVer;
                if (entry.status == Equal) {
                    const auto vl = parseFourPartVersion(leftVer);
                    const auto vr = parseFourPartVersion(rightVer);
                    if (vl && vr && *vl != *vr) {
                        entry.status = (*vl > *vr) ? LeftNewer : RightNewer;
                    } else {
                        entry.status = Different;
                    }
                    entry.detail = QStringLiteral("文件版本不同（左 %1 / 右 %2）").arg(lv, rv);
                } else {
                    appendDetail(&entry.detail, QStringLiteral("版本 左 %1 / 右 %2").arg(lv, rv));
                }
            } else if (entry.status == Equal) {
                appendDetail(&entry.detail, QStringLiteral("版本 %1").arg(leftVer));
            }
        }
    }

    if (entry.status == Equal && options.compareModifiedTimes && !sameHardLinkInode) {
        const qint64 toleranceMs = options.modifiedTimeToleranceSeconds * 1000ll;
        const qint64 effectiveDelta = effectiveTimeDeltaMs(
            entry.leftModifiedMs, entry.rightModifiedMs, toleranceMs, options.ignoreDstHour);
        const qint64 absDelta = qAbs(effectiveDelta);
        if (absDelta > toleranceMs) {
            entry.status = classifyNewerStatus(entry.leftModifiedMs, entry.rightModifiedMs,
                                               toleranceMs, options.ignoreDstHour);
            entry.detail = needContent
                ? QStringLiteral("内容相同，修改时间不同（相差 %1 秒）").arg(absDelta / 1000.0, 0, 'f', 3)
                : QStringLiteral("修改时间不同（相差 %1 秒）").arg(absDelta / 1000.0, 0, 'f', 3);
        }
    }

    if (options.compareAttributes && !leftVirtual && !rightVirtual
        && entry.status != ReadError && entry.leftAttributes != entry.rightAttributes) {
        const QString attrNote = QStringLiteral("属性不同（左 %1 / 右 %2）")
            .arg(formatAttributes(entry.leftAttributes), formatAttributes(entry.rightAttributes));
        if (entry.status == Equal) {
            entry.status = Different;
            entry.detail = attrNote;
        } else {
            appendDetail(&entry.detail, attrNote);
        }
    }

    if (options.compareSymlinks && !sameHardLinkInode
        && (entry.leftHardLinkCount() > 1 || entry.rightHardLinkCount() > 1)) {
        appendDetail(&entry.detail,
                     QStringLiteral("硬链接（左 %1 / 右 %2）")
                         .arg(entry.leftHardLinkCount())
                         .arg(entry.rightHardLinkCount()));
    }

    if (alignedOverride && !entry.rightRelativePath.isEmpty()) {
        const QString rightTag = QStringLiteral("对齐覆盖（右：%1）")
                                     .arg(QFileInfo(entry.rightRelativePath).fileName());
        appendDetail(&entry.detail, rightTag);
    }
}

void applyAlignmentOverrides(const AlignmentOverrideMatcher& matcher,
                             PairedWorkspace* ws)
{
    if (!ws || ws->entries.isEmpty() || matcher.isEmpty()) return;

    QHash<QString, int> rightOnlyByKey;
    for (int i = 0; i < ws->entries.size(); ++i) {
        const quint8 f = ws->flags.at(i);
        if ((f & PairHasLeft) == 0 && (f & PairHasRight) != 0 && !ws->entries.at(i).isDirectory) {
            rightOnlyByKey.insert(ws->entries.at(i).relativePath.toCaseFolded(), i);
        }
    }
    if (rightOnlyByKey.isEmpty()) return;

    std::vector<bool> removed(static_cast<size_t>(ws->entries.size()), false);
    bool anyMerged = false;
    for (int i = 0; i < ws->entries.size(); ++i) {
        const quint8 df = ws->flags.at(i);
        FolderEntry& dst = ws->entries[i];
        if ((df & PairHasLeft) == 0 || (df & PairHasRight) != 0 || dst.isDirectory) continue;
        const QString mappedRight = matcher.mapLeftPath(dst.relativePath);
        if (mappedRight.isEmpty()) continue;
        const auto it = rightOnlyByKey.constFind(mappedRight.toCaseFolded());
        if (it == rightOnlyByKey.constEnd()) continue;
        const int rIdx = it.value();
        if (removed[static_cast<size_t>(rIdx)]) continue;

        FolderEntry& src = ws->entries[rIdx];
        const quint8 sf = ws->flags.at(rIdx);
        ws->flags[i] |= PairHasRight | PairAlignedOverride | (sf & PairRightVirtual);
        dst.rightPath = std::move(src.rightPath);
        dst.rightSize = src.rightSize;
        dst.rightModifiedMs = src.rightModifiedMs;
        dst.rightAttributes = src.rightAttributes;
        dst.rightLinkKind = src.rightLinkKind;
        if (src.extra) {
            FolderEntryExtra& dex = dst.ensureExtra();
            dex.rightLinkTarget = std::move(src.extra->rightLinkTarget);
            dex.rightLinkBroken = src.extra->rightLinkBroken;
            dex.rightHardLinkCount = src.extra->rightHardLinkCount;
        }
        if (ws->rare.contains(rIdx)) {
            const RarePairInfo sr = ws->rare.take(rIdx);
            RarePairInfo& dr = ws->rare[i];
            dr.hasRightCrc = sr.hasRightCrc;
            dr.rightCrc32 = sr.rightCrc32;
            dr.rightReadError = sr.rightReadError;
            dr.rightReadErrorDetail = sr.rightReadErrorDetail;
            dr.rightVolumeSerial = sr.rightVolumeSerial;
            dr.rightFileIndex = sr.rightFileIndex;
            ws->flags[i] |= PairHasRare;
        }
        dst.rightRelativePath = std::move(src.relativePath);
        removed[static_cast<size_t>(rIdx)] = true;
        anyMerged = true;
    }

    if (anyMerged) {
        QHash<int, RarePairInfo> newRare;
        int writeIdx = 0;
        for (int i = 0; i < ws->entries.size(); ++i) {
            if (!removed[static_cast<size_t>(i)]) {
                if (writeIdx != i) {
                    ws->entries[writeIdx] = std::move(ws->entries[i]);
                    ws->flags[writeIdx] = ws->flags[i];
                }
                if (ws->rare.contains(i)) {
                    newRare.insert(writeIdx, ws->rare.take(i));
                }
                ++writeIdx;
            }
        }
        ws->entries.resize(writeIdx);
        ws->flags.resize(writeIdx);
        ws->rare = std::move(newRare);
    }
}

void filterWorkspaceByMetadata(const FolderCompareOptions& options,
                               PairedWorkspace* ws)
{
    if (!ws || ws->entries.isEmpty() || !hasMetadataFilter(options)) return;
    QHash<int, RarePairInfo> newRare;
    int writeIdx = 0;
    for (int i = 0; i < ws->entries.size(); ++i) {
        const FolderEntry& e = ws->entries.at(i);
        const quint8 f = ws->flags.at(i);
        const auto rareIt = (f & PairHasRare) ? ws->rare.constFind(i) : ws->rare.constEnd();
        const bool hasReadErr = rareIt != ws->rare.constEnd()
            && (rareIt->leftReadError || rareIt->rightReadError);
        bool keep = true;
        if (hasReadErr) {
            keep = true;
        } else if (e.isDirectory) {
            if (options.attributeFilter.isActive()) {
                const bool leftOk = (f & PairHasLeft) && !(f & PairLeftVirtual)
                    && options.attributeFilter.matches(e.leftAttributes);
                const bool rightOk = (f & PairHasRight) && !(f & PairRightVirtual)
                    && options.attributeFilter.matches(e.rightAttributes);
                keep = leftOk || rightOk;
            }
        } else {
            const bool leftOk = (f & PairHasLeft)
                && matchesMetadataFilter(options, e.leftSize, e.leftModifiedMs,
                                         e.leftAttributes, (f & PairLeftVirtual) != 0);
            const bool rightOk = (f & PairHasRight)
                && matchesMetadataFilter(options, e.rightSize, e.rightModifiedMs,
                                         e.rightAttributes, (f & PairRightVirtual) != 0);
            keep = leftOk || rightOk;
        }
        if (keep) {
            if (writeIdx != i) {
                ws->entries[writeIdx] = std::move(ws->entries[i]);
                ws->flags[writeIdx] = f;
            }
            if (rareIt != ws->rare.constEnd()) {
                newRare.insert(writeIdx, rareIt.value());
            }
            ++writeIdx;
        }
    }
    ws->entries.resize(writeIdx);
    ws->flags.resize(writeIdx);
    ws->rare = std::move(newRare);
}

} // namespace detail
} // namespace foldercompare
