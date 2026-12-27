#include "document_extractor_pdf_layout.h"

#include <QtMath>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace textcompare {
namespace docext {

bool isWideCjkChar(QChar ch)
{
    const ushort u = ch.unicode();
    return (u >= 0x2E80u && u <= 0x9FFFu)
        || (u >= 0xAC00u && u <= 0xD7AFu)
        || (u >= 0xF900u && u <= 0xFAFFu)
        || (u >= 0xFF00u && u <= 0xFFEFu);
}

namespace {

constexpr int kMaxProseColumns = 4;

struct LayoutLine {
    double y = 0.0;
    double minX = 0.0;
    double maxX = 0.0;
    double avgFontSize = 12.0;
    QVector<PdfTextFragment> items;
};

QVector<LayoutLine> clusterIntoLines(QVector<PdfTextFragment> frags)
{
    QVector<LayoutLine> lines;
    if (frags.isEmpty()) return lines;

    std::sort(frags.begin(), frags.end(), [](const PdfTextFragment& a, const PdfTextFragment& b) {
        if (a.y != b.y) return a.y > b.y;
        if (a.x != b.x) return a.x < b.x;
        return a.streamOrder < b.streamOrder;
    });

    for (const PdfTextFragment& f : std::as_const(frags)) {
        if (lines.isEmpty()) {
            LayoutLine line;
            line.y = f.y;
            line.avgFontSize = f.fontSize;
            line.items.append(f);
            lines.append(std::move(line));
            continue;
        }
        LayoutLine& cur = lines.last();
        const double tol = (std::max)(2.0, (std::min)(cur.avgFontSize, f.fontSize) * 0.45);
        if (std::fabs(f.y - cur.y) <= tol) {
            const int prevN = cur.items.size();
            cur.items.append(f);
            cur.avgFontSize = (cur.avgFontSize * prevN + f.fontSize) / (prevN + 1);
        } else {
            LayoutLine line;
            line.y = f.y;
            line.avgFontSize = f.fontSize;
            line.items.append(f);
            lines.append(std::move(line));
        }
    }

    for (LayoutLine& line : lines) {
        std::sort(line.items.begin(), line.items.end(),
                  [](const PdfTextFragment& a, const PdfTextFragment& b) {
                      if (a.x != b.x) return a.x < b.x;
                      return a.streamOrder < b.streamOrder;
                  });
        line.minX = line.items.first().x;
        line.maxX = line.minX;
        for (const PdfTextFragment& item : std::as_const(line.items)) {
            const double endX = item.x + (std::max)(item.widthEstimate, item.fontSize * 0.35);
            if (endX > line.maxX) line.maxX = endX;
        }
    }
    return lines;
}

QString assembleLineText(const QVector<PdfTextFragment>& sortedItems)
{
    QString out;
    bool hasPrev = false;
    PdfTextFragment prev;
    double prevEndX = 0.0;

    for (const PdfTextFragment& cur : sortedItems) {
        if (cur.text.isEmpty()) continue;
        if (!hasPrev) {
            out.append(cur.text);
            prev = cur;
            prevEndX = cur.x + cur.widthEstimate;
            hasPrev = true;
            continue;
        }
        const double refSize = (std::max)(4.0, 0.5 * (prev.fontSize + cur.fontSize));
        // Skip simulated bold overprint duplicates drawn at nearly identical coordinates
        if (cur.text == prev.text
            && std::fabs(cur.x - prev.x) < refSize * 0.15
            && std::fabs(cur.y - prev.y) < refSize * 0.15) {
            continue;
        }

        const double gap = cur.x - prevEndX;
        if (gap >= refSize * 1.8) {
            while (out.endsWith(QLatin1Char(' '))) out.chop(1);
            if (!out.isEmpty() && !out.endsWith(QLatin1Char('\t'))) {
                out.append(QLatin1Char('\t'));
            }
            QString trimmedStart = cur.text;
            int lead = 0;
            while (lead < trimmedStart.size() && trimmedStart.at(lead) == QLatin1Char(' ')) ++lead;
            if (lead > 0) trimmedStart.remove(0, lead);
            out.append(trimmedStart);
        } else if (gap >= refSize * 0.22) {
            if (!out.isEmpty()
                && !out.endsWith(QLatin1Char(' '))
                && !out.endsWith(QLatin1Char('\t'))
                && !cur.text.startsWith(QLatin1Char(' '))
                && !cur.text.startsWith(QLatin1Char('\t'))) {
                out.append(QLatin1Char(' '));
            }
            out.append(cur.text);
        } else {
            out.append(cur.text);
        }

        prev = cur;
        prevEndX = (std::max)(prevEndX, cur.x + cur.widthEstimate);
    }

    while (out.endsWith(QLatin1Char(' ')) || out.endsWith(QLatin1Char('\t'))) {
        out.chop(1);
    }
    return out;
}

bool isNumericOrCodeToken(const QString& s)
{
    if (s.isEmpty()) return true;
    int digits = 0;
    int letters = 0;
    int cjk = 0;
    for (QChar ch : s) {
        if (ch.isDigit()) ++digits;
        else if (isWideCjkChar(ch)) ++cjk;
        else if (ch.isLetter()) ++letters;
    }
    if (cjk > 0) return false;
    return digits > 0 && letters == 0;
}

bool isShortTabularCell(const QString& textLine)
{
    const QString t = textLine.trimmed();
    if (t.isEmpty()) return true;
    if (isNumericOrCodeToken(t)) return true;

    int effLen = 0;
    int cjkCount = 0;
    bool hasSpace = false;
    for (QChar ch : t) {
        if (ch.isSpace()) {
            hasSpace = true;
        } else if (isWideCjkChar(ch)) {
            effLen += 2;
            ++cjkCount;
        } else {
            effLen += 1;
        }
    }
    if (cjkCount >= 6) return false;
    return effLen <= 10 && !hasSpace;
}

bool columnLooksLikeProse(const QVector<PdfTextFragment>& colFrags, double medianFontSize)
{
    const QVector<LayoutLine> lines = clusterIntoLines(colFrags);
    if (lines.size() < 2) return false;

    double sumWidth = 0.0;
    double maxWidth = 0.0;
    int shortCells = 0;
    int nonEmptyLines = 0;

    for (const LayoutLine& line : lines) {
        const QString assembled = assembleLineText(line.items).trimmed();
        if (assembled.isEmpty()) continue;
        ++nonEmptyLines;
        const double w = (std::max)(0.0, line.maxX - line.minX);
        sumWidth += w;
        if (w > maxWidth) maxWidth = w;
        if (isShortTabularCell(assembled)) ++shortCells;
    }
    if (nonEmptyLines < 2) return false;

    const double avgWidth = sumWidth / nonEmptyLines;
    return avgWidth >= 7.0 * medianFontSize
        && maxWidth >= 8.5 * medianFontSize
        && shortCells * 2 < nonEmptyLines;
}

struct XInterval {
    double start = 0.0;
    double end = 0.0;
};

QVector<double> findProseColumnGutters(const QVector<PdfTextFragment>& bandFrags,
                                       double medianFontSize)
{
    if (bandFrags.size() < 4) return {};
    QVector<XInterval> intervals;
    intervals.reserve(bandFrags.size());
    for (const PdfTextFragment& f : bandFrags) {
        if (f.text.trimmed().isEmpty()) continue;
        const double endX = f.x + (std::max)(f.widthEstimate, f.fontSize * 0.4);
        intervals.append(XInterval{f.x, endX});
    }
    if (intervals.size() < 4) return {};

    std::sort(intervals.begin(), intervals.end(), [](const XInterval& a, const XInterval& b) {
        return a.start != b.start ? (a.start < b.start) : (a.end < b.end);
    });

    QVector<XInterval> merged;
    merged.append(intervals.first());
    for (int i = 1; i < intervals.size(); ++i) {
        if (intervals.at(i).start <= merged.last().end) {
            if (intervals.at(i).end > merged.last().end) {
                merged.last().end = intervals.at(i).end;
            }
        } else {
            merged.append(intervals.at(i));
        }
    }
    if (merged.size() < 2) return {};

    const double minGutterWidth = (std::max)(10.0, medianFontSize * 1.2);
    struct GutterCand {
        double mid = 0.0;
        double width = 0.0;
    };
    QVector<GutterCand> candidates;
    for (int i = 0; i + 1 < merged.size(); ++i) {
        const double gap = merged.at(i + 1).start - merged.at(i).end;
        if (gap >= minGutterWidth) {
            candidates.append(GutterCand{0.5 * (merged.at(i).end + merged.at(i + 1).start), gap});
        }
    }
    if (candidates.isEmpty()) return {};

    // Try up to kMaxProseColumns - 1 widest gutters, preferring more columns when every column is prose
    std::sort(candidates.begin(), candidates.end(), [](const GutterCand& a, const GutterCand& b) {
        return a.width > b.width;
    });
    const int maxCuts = (std::min)(static_cast<int>(candidates.size()), kMaxProseColumns - 1);
    for (int numCuts = maxCuts; numCuts >= 1; --numCuts) {
        QVector<double> cuts;
        cuts.reserve(numCuts);
        for (int k = 0; k < numCuts; ++k) cuts.append(candidates.at(k).mid);
        std::sort(cuts.begin(), cuts.end());

        QVector<QVector<PdfTextFragment>> cols(numCuts + 1);
        for (const PdfTextFragment& f : bandFrags) {
            const double cx = f.x + 0.5 * f.widthEstimate;
            int colIdx = 0;
            while (colIdx < numCuts && cx > cuts.at(colIdx)) ++colIdx;
            cols[colIdx].append(f);
        }

        bool allProse = true;
        for (const QVector<PdfTextFragment>& col : std::as_const(cols)) {
            if (!columnLooksLikeProse(col, medianFontSize)) {
                allProse = false;
                break;
            }
        }
        if (allProse) return cuts;
    }
    return {};
}

QVector<double> findPageApproximateGutters(const QVector<LayoutLine>& lines,
                                           double pageMinX,
                                           double pageMaxX,
                                           double medianFontSize)
{
    const int totalLines = lines.size();
    const double pageWidth = pageMaxX - pageMinX;
    if (totalLines < 4 || pageWidth < medianFontSize * 14.0) return {};

    constexpr int kBins = 200;
    QVector<int> coverage(kBins, 0);
    const double binWidth = pageWidth / kBins;

    for (const LayoutLine& line : lines) {
        QVector<bool> hit(kBins, false);
        for (int i = 0; i < line.items.size(); ++i) {
            const PdfTextFragment& item = line.items.at(i);
            double x0 = item.x;
            double x1 = item.x + (std::max)(item.widthEstimate, item.fontSize * 0.4);
            // Also bridge normal word gaps on the same line so word spaces don't look like gutters
            if (i + 1 < line.items.size()) {
                const double nextX = line.items.at(i + 1).x;
                if (nextX - x1 < (std::max)(10.0, medianFontSize * 1.2)) {
                    x1 = (std::max)(x1, nextX);
                }
            }
            const int b0 = qBound(0, static_cast<int>((x0 - pageMinX) / binWidth), kBins - 1);
            const int b1 = qBound(0, static_cast<int>((x1 - pageMinX) / binWidth), kBins - 1);
            for (int b = b0; b <= b1; ++b) hit[b] = true;
        }
        for (int b = 0; b < kBins; ++b) {
            if (hit.at(b)) ++coverage[b];
        }
    }

    int peakCov = 0;
    for (int c : coverage) {
        if (c > peakCov) peakCov = c;
    }
    if (peakCov < 4) return {};

    const int maxCrossLines = (peakCov - 1) / 2;
    const double minGutterWidth = (std::max)(10.0, medianFontSize * 1.2);
    const int startBin = static_cast<int>(kBins * 0.15);
    const int endBin = static_cast<int>(kBins * 0.85);

    QVector<double> gutters;
    int b = startBin;
    while (b < endBin) {
        if (coverage.at(b) <= maxCrossLines) {
            const int runStart = b;
            int runMaxCov = coverage.at(b);
            while (b < endBin && coverage.at(b) <= maxCrossLines) {
                if (coverage.at(b) > runMaxCov) runMaxCov = coverage.at(b);
                ++b;
            }
            const int runEnd = b;
            const double runWidth = (runEnd - runStart) * binWidth;
            if (runWidth >= minGutterWidth) {
                int leftPeak = 0;
                for (int lb = 0; lb < runStart; ++lb) {
                    if (coverage.at(lb) > leftPeak) leftPeak = coverage.at(lb);
                }
                int rightPeak = 0;
                for (int rb = runEnd; rb < kBins; ++rb) {
                    if (coverage.at(rb) > rightPeak) rightPeak = coverage.at(rb);
                }
                if (leftPeak >= runMaxCov + 2 && rightPeak >= runMaxCov + 2) {
                    gutters.append(pageMinX + 0.5 * (runStart + runEnd) * binWidth);
                }
            }
        } else {
            ++b;
        }
    }
    return gutters;
}

bool lineCrossesAnyGutter(const LayoutLine& line,
                          const QVector<double>& gutters,
                          double medianFontSize)
{
    if (gutters.isEmpty()) return false;
    const double minGutterWidth = (std::max)(10.0, medianFontSize * 1.2);
    for (double gMid : gutters) {
        for (int i = 0; i < line.items.size(); ++i) {
            const PdfTextFragment& item = line.items.at(i);
            const double x0 = item.x;
            const double x1 = item.x + (std::max)(item.widthEstimate, item.fontSize * 0.4);
            if (x0 + 1.0 < gMid && x1 - 1.0 > gMid) return true;
            if (i + 1 < line.items.size()) {
                const double nextX = line.items.at(i + 1).x;
                if (x1 <= gMid && nextX >= gMid && (nextX - x1) < minGutterWidth) {
                    return true;
                }
            }
        }
    }
    return false;
}

void appendLineList(const QVector<LayoutLine>& lines, QString* out, int maxChars)
{
    for (const LayoutLine& line : lines) {
        if (out->size() >= maxChars) break;
        const QString assembled = assembleLineText(line.items);
        if (!assembled.trimmed().isEmpty()) {
            out->append(assembled);
            out->append(QLatin1Char('\n'));
        }
    }
}

void emitVerticalBand(const QVector<LayoutLine>& bandLines,
                      double medianFontSize,
                      QString* out,
                      int maxChars)
{
    if (bandLines.isEmpty() || out->size() >= maxChars) return;
    QVector<PdfTextFragment> bandFrags;
    for (const LayoutLine& line : bandLines) {
        bandFrags.append(line.items);
    }

    const QVector<double> cuts = findProseColumnGutters(bandFrags, medianFontSize);
    if (cuts.isEmpty()) {
        appendLineList(bandLines, out, maxChars);
        return;
    }

    QVector<QVector<PdfTextFragment>> cols(cuts.size() + 1);
    for (const PdfTextFragment& f : std::as_const(bandFrags)) {
        const double cx = f.x + 0.5 * f.widthEstimate;
        int colIdx = 0;
        while (colIdx < cuts.size() && cx > cuts.at(colIdx)) ++colIdx;
        cols[colIdx].append(f);
    }
    for (const QVector<PdfTextFragment>& col : std::as_const(cols)) {
        if (out->size() >= maxChars) break;
        appendLineList(clusterIntoLines(col), out, maxChars);
    }
}

} // namespace

QString reflowPdfPageFragments(const QVector<PdfTextFragment>& fragments, int maxChars)
{
    if (fragments.isEmpty() || maxChars <= 0) return QString();

    QVector<double> sizes;
    sizes.reserve(fragments.size());
    double pageMinX = fragments.first().x;
    double pageMaxX = fragments.first().x + fragments.first().widthEstimate;
    for (const PdfTextFragment& f : fragments) {
        sizes.append(f.fontSize);
        if (f.x < pageMinX) pageMinX = f.x;
        const double ex = f.x + (std::max)(f.widthEstimate, f.fontSize * 0.4);
        if (ex > pageMaxX) pageMaxX = ex;
    }
    std::nth_element(sizes.begin(), sizes.begin() + sizes.size() / 2, sizes.end());
    const double medianFontSize = (std::clamp)(sizes.at(sizes.size() / 2), 4.0, 200.0);

    const QVector<LayoutLine> lines = clusterIntoLines(fragments);
    if (lines.isEmpty()) return QString();

    const QVector<double> approxGutters = findPageApproximateGutters(
        lines, pageMinX, pageMaxX, medianFontSize);

    QString out;
    if (approxGutters.isEmpty()) {
        emitVerticalBand(lines, medianFontSize, &out, maxChars);
        return out;
    }

    QVector<LayoutLine> currentBand;
    for (const LayoutLine& line : lines) {
        if (out.size() >= maxChars) break;
        if (lineCrossesAnyGutter(line, approxGutters, medianFontSize)) {
            if (!currentBand.isEmpty()) {
                emitVerticalBand(currentBand, medianFontSize, &out, maxChars);
                currentBand.clear();
            }
            const QString assembled = assembleLineText(line.items);
            if (!assembled.trimmed().isEmpty()) {
                out.append(assembled);
                out.append(QLatin1Char('\n'));
            }
        } else {
            currentBand.append(line);
        }
    }
    if (!currentBand.isEmpty() && out.size() < maxChars) {
        emitVerticalBand(currentBand, medianFontSize, &out, maxChars);
    }
    return out;
}

} // namespace docext
} // namespace textcompare
