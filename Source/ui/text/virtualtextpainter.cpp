#include "virtualtextpainter.h"
#include "virtualtextpane.h"
#include "apptheme_tokens.h"
#include "pagedtextindex.h"

#include <QFontMetrics>
#include <QGlyphRun>
#include <QPainter>
#include <QScrollBar>

#include <algorithm>
#include <cmath>

namespace virtualtext {

namespace {

enum ColorBucket : int {
    BucketLineNum = 0,
    BucketLineNumCurrent = 1,
    BucketText = 2,
    BucketDiffInlineFg = 3,
    BucketMinorInlineFg = 4,
    BucketSelectedFg = 5
};

struct FallbackTextRun {
    qreal x = 0.0;
    qreal endX = 0.0;
    qreal y = 0.0;
    int bucket = BucketText;
    QString text;
};

struct SpanRange {
    int start = 0;
    int end = 0;
};

bool colInSpans(int col, const QVector<SpanRange>& spans)
{
    for (const SpanRange& s : spans) {
        if (col >= s.start && col < s.end) return true;
        if (col < s.start) break;
    }
    return false;
}

QColor diffLineBackground(const LineDiffTag& tag, bool dark)
{
    if (tag.moved) {
        return apptheme::diffColor(apptheme::DiffColorRole::Moved, dark);
    }
    if (tag.minor) {
        return apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
    }
    if (tag.kind == textcompare::LeftOnly) {
        return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
    }
    if (tag.kind == textcompare::RightOnly) {
        return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
    }
    QColor c = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    c.setAlpha(dark ? 145 : 115);
    return c;
}

QColor diffGutterBarColor(const LineDiffTag& tag, bool dark)
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    if (tag.moved) return tk.accentHover;
    if (tag.minor) return tk.accent;
    if (tag.kind == textcompare::LeftOnly) return tk.success;
    if (tag.kind == textcompare::RightOnly) return tk.warning;
    return tk.danger;
}

QColor inlineHighlightBg(bool minor, bool dark)
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    if (!dark) {
        const QColor tint = minor ? tk.accent : tk.danger;
        return apptheme::blendOver(QColor(tint.red(), tint.green(), tint.blue(), minor ? 44 : 50), tk.surface);
    }
    const QColor base = apptheme::diffColor(
        minor ? apptheme::DiffColorRole::MinorDiff : apptheme::DiffColorRole::Different, true);
    const QColor tint = minor ? tk.accent : tk.danger;
    return apptheme::blendOver(QColor(tint.red(), tint.green(), tint.blue(), minor ? 40 : 46), base);
}

QColor inlineHighlightFg(bool minor, bool dark)
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    return minor ? (dark ? tk.accentText : tk.accentFill) : tk.dangerText;
}

const textcompare::InlineDifference* resolveInlineDiff(PainterCache* cache,
                                                       const VirtualTextPane* pane,
                                                       int diffRow)
{
    if (!cache || !pane || diffRow < 0) return nullptr;
    const auto* diffs = pane->differences();
    if (!diffs || diffRow >= diffs->size()) return nullptr;
    const auto& d = diffs->at(diffRow);
    if (d.kind != textcompare::Modified || d.textA.isEmpty() || d.textB.isEmpty()) {
        return nullptr;
    }
    auto it = cache->inlineCache.constFind(diffRow);
    if (it != cache->inlineCache.constEnd()) {
        return &it.value();
    }
    if (cache->inlineCache.size() >= PainterCache::kMaxInlineCacheEntries) {
        cache->inlineCache.clear();
    }
    textcompare::InlineDifference computed =
        textcompare::compareInlineText(d.textA, d.textB, pane->compareOptions());
    auto inserted = cache->inlineCache.insert(diffRow, std::move(computed));
    return &inserted.value();
}

void drawLineNumberGlyphs(PainterCache* cache,
                          quint64 lineNumber1,
                          int gutterRightX,
                          qreal baselineY,
                          int bucket,
                          bool useGlyphRuns,
                          QPainter& painter,
                          const QColor& color,
                          int rowY,
                          int lineHeight)
{
    char digits[32];
    int count = 0;
    quint64 v = lineNumber1;
    do {
        digits[count++] = static_cast<char>('0' + (v % 10));
        v /= 10;
    } while (v > 0 && count < 31);

    if (useGlyphRuns) {
        qreal totalW = 0.0;
        for (int i = 0; i < count; ++i) {
            totalW += cache->asciiAdvance[static_cast<unsigned char>(digits[i])];
        }
        qreal x = static_cast<qreal>(gutterRightX) - totalW;
        auto& b = cache->buckets[static_cast<size_t>(bucket)];
        for (int i = count - 1; i >= 0; --i) {
            const unsigned char ch = static_cast<unsigned char>(digits[i]);
            b.glyphs.append(cache->asciiGlyph[ch]);
            b.positions.append(QPointF(x, baselineY));
            x += cache->asciiAdvance[ch];
        }
    } else {
        QString s;
        s.reserve(count);
        for (int i = count - 1; i >= 0; --i) {
            s.append(QLatin1Char(digits[i]));
        }
        painter.setPen(color);
        painter.drawText(QRect(4, rowY, (std::max)(1, gutterRightX - 4), lineHeight),
                         Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
                         s);
    }
}

} // namespace

void PainterCache::ensureMetrics(const QFont& f)
{
    if (metricsValid && font == f) {
        return;
    }
    font = f;
    const QFontMetrics fm(f);
    fontDpi = fm.fontDpi();
    charWidth = (std::max)(1, fm.horizontalAdvance(QLatin1Char('0')));
    lineHeight = (std::max)(18, fm.height() + 3);
    ascent = fm.ascent();
    descent = fm.descent();
    metricsValid = true;

    glyphsValid = false;
    asciiGlyph.fill(0);
    asciiAdvance.fill(static_cast<qreal>(charWidth));

    rawFont = QRawFont::fromFont(f);
    if (!rawFont.isValid()) {
        return;
    }
    QList<quint32> gids;
    QList<int> chars;
    gids.reserve(95);
    chars.reserve(95);
    for (int ch = 32; ch <= 126; ++ch) {
        const QList<quint32> ids = rawFont.glyphIndexesForString(QString(QChar(ch)));
        if (ids.size() == 1 && ids.at(0) != 0) {
            asciiGlyph[static_cast<size_t>(ch)] = ids.at(0);
            gids.append(ids.at(0));
            chars.append(ch);
        }
    }
    const QList<QPointF> advs = rawFont.advancesForGlyphIndexes(gids);
    if (advs.size() == gids.size()) {
        for (int i = 0; i < chars.size(); ++i) {
            const qreal adv = advs.at(i).x();
            if (adv > 0.0) {
                asciiAdvance[static_cast<size_t>(chars.at(i))] = adv;
            }
        }
    }
    bool digitsOk = true;
    for (int ch = '0'; ch <= '9'; ++ch) {
        if (asciiGlyph[static_cast<size_t>(ch)] == 0) {
            digitsOk = false;
            break;
        }
    }
    glyphsValid = digitsOk && asciiGlyph[static_cast<size_t>(' ')] != 0;
}

void PainterCache::invalidateMetrics()
{
    metricsValid = false;
}

void PainterCache::invalidateInlineCache()
{
    inlineCache.clear();
}

qreal PainterCache::columnXOffset(const QString& lineText, int column) const
{
    const int limit = qBound(0, column, lineText.size());
    const QFontMetrics fm(font);
    const qreal spaceAdv = asciiAdvance[static_cast<size_t>(' ')] > 0.0
        ? asciiAdvance[static_cast<size_t>(' ')] : static_cast<qreal>(charWidth);
    qreal x = 0.0;
    int visualCol = 0;
    for (int i = 0; i < limit; ++i) {
        const QChar qc = lineText.at(i);
        if (qc == QLatin1Char('\t')) {
            const int spaces = tabWidth - (visualCol % tabWidth);
            x += static_cast<qreal>(spaces) * spaceAdv;
            visualCol += spaces;
            continue;
        }
        const ushort uc = qc.unicode();
        if (uc >= 32 && uc <= 126 && glyphsValid && asciiGlyph[uc] != 0) {
            x += asciiAdvance[uc];
            ++visualCol;
        } else {
            x += static_cast<qreal>(fm.horizontalAdvance(qc));
            ++visualCol;
        }
    }
    return x;
}

int PainterCache::columnAtXOffset(const QString& lineText, qreal targetX) const
{
    if (targetX <= 0.0 || lineText.isEmpty()) return 0;
    const QFontMetrics fm(font);
    const qreal spaceAdv = asciiAdvance[static_cast<size_t>(' ')] > 0.0
        ? asciiAdvance[static_cast<size_t>(' ')] : static_cast<qreal>(charWidth);
    qreal x = 0.0;
    int visualCol = 0;
    for (int i = 0; i < lineText.size(); ++i) {
        const QChar qc = lineText.at(i);
        qreal adv = 0.0;
        int colStep = 1;
        if (qc == QLatin1Char('\t')) {
            colStep = tabWidth - (visualCol % tabWidth);
            adv = static_cast<qreal>(colStep) * spaceAdv;
        } else {
            const ushort uc = qc.unicode();
            if (uc >= 32 && uc <= 126 && glyphsValid && asciiGlyph[uc] != 0) {
                adv = asciiAdvance[uc];
            } else {
                adv = static_cast<qreal>(fm.horizontalAdvance(qc));
            }
        }
        if (targetX < x + adv * 0.5) {
            return i;
        }
        x += adv;
        visualCol += colStep;
    }
    return lineText.size();
}

void paintVirtualTextPane(VirtualTextPane* pane, QPaintEvent* event)
{
    Q_UNUSED(event);
    if (!pane || !pane->viewport()) return;

    QPainter painter(pane->viewport());
    const QRect vpRect = pane->viewport()->rect();
    const QPalette pal = pane->viewport()->palette();
    const QColor baseBg = pal.color(QPalette::Base);
    const bool dark = apptheme::isDarkColor(baseBg);
    const apptheme::Tokens tk = apptheme::tokens(dark);

    painter.fillRect(vpRect, baseBg);
    painter.setFont(pane->font());

    PainterCache* cache = pane->painterCache();
    cache->ensureMetrics(pane->font());

    const auto src = pane->source();
    if (!src || !src->isOpen()) {
        painter.setPen(tk.textMuted);
        painter.drawText(vpRect.adjusted(16, 16, -16, -16),
                         Qt::AlignLeft | Qt::AlignTop,
                         pane->placeholderText());
        return;
    }

    const int lineHeight = cache->lineHeight;
    const int gutterW = pane->gutterWidth();
    const int textLeftX = gutterW + 8;
    const int scrollX = pane->horizontalScrollBar() ? pane->horizontalScrollBar()->value() : 0;
    const int visibleRows = (std::max)(1, (vpRect.height() + lineHeight - 1) / lineHeight + 1);
    const quint64 firstLine = pane->firstVisibleLine();
    const quint64 totalLines = pane->displayTotalLines();

    // Paint line number gutter background and right divider
    painter.fillRect(QRect(0, 0, gutterW, vpRect.height()), tk.canvas);
    painter.setPen(tk.border);
    painter.drawLine(gutterW - 1, 0, gutterW - 1, vpRect.height());

    const bool useGlyphRuns = cache->glyphsValid
        && painter.device() != nullptr
        && painter.device()->logicalDpiY() == cache->fontDpi;
    if (useGlyphRuns) {
        for (auto& b : cache->buckets) {
            b.glyphs.clear();
            b.positions.clear();
        }
    }

    const qreal vCenterOffset = static_cast<qreal>(lineHeight + cache->ascent - cache->descent) * 0.5;
    const qreal spaceAdv = cache->asciiAdvance[static_cast<size_t>(' ')] > 0.0
        ? cache->asciiAdvance[static_cast<size_t>(' ')] : static_cast<qreal>(cache->charWidth);
    const QColor selBg(tk.accent.red(), tk.accent.green(), tk.accent.blue(), dark ? 110 : 68);
    const QColor searchBg = apptheme::blendOver(
        QColor(tk.warning.red(), tk.warning.green(), tk.warning.blue(), dark ? 96 : 64), tk.surface);
    const QColor currentFocusEdge(tk.accent.red(), tk.accent.green(), tk.accent.blue(), 170);

    const auto& diffTags = pane->lineDiffTags();
    auto tagIt = std::lower_bound(
        diffTags.constBegin(), diffTags.constEnd(), firstLine,
        [](const LineDiffTag& t, quint64 line) { return t.lineIndex0 < line; });

    const bool hasSel = pane->hasSelection();
    quint64 selStartLine = 0, selEndLine = 0;
    int selStartCol = 0, selEndCol = 0;
    if (hasSel) {
        pane->normalizedSelection(&selStartLine, &selStartCol, &selEndLine, &selEndCol);
    }

    const bool hasSearch = pane->hasSearchHighlight();
    const quint64 searchLine = pane->searchHighlightLine();
    const int searchCol = pane->searchHighlightCol();
    const int searchLen = pane->searchHighlightLen();
    const int currentDiffRow = pane->currentDiffRow();
    const quint64 cursorLine = pane->cursorLine();
    const int cursorCol = pane->cursorCol();
    const bool showCursor = pane->hasFocus();

    QVector<FallbackTextRun> fallbackRuns;
    fallbackRuns.reserve(32);
    QVector<SpanRange> inlineSpans;
    const QFontMetrics fm(pane->font());
    textwindow::PagedLineInfo info;

    const QRect textClipRect(gutterW, 0, (std::max)(0, vpRect.width() - gutterW), vpRect.height());
    const qreal clipRight = static_cast<qreal>(vpRect.width() + cache->charWidth * 2);

    for (int row = 0; row < visibleRows; ++row) {
        const quint64 lineIdx = firstLine + static_cast<quint64>(row);
        if (lineIdx >= totalLines) break;
        if (!pane->readDisplayLine(lineIdx, &info)) break;
        const bool isPatchedLine = pane->isDisplayLinePatched(lineIdx);

        while (tagIt != diffTags.constEnd() && tagIt->lineIndex0 < lineIdx) {
            ++tagIt;
        }
        const LineDiffTag* tag = (!isPatchedLine && tagIt != diffTags.constEnd() && tagIt->lineIndex0 == lineIdx)
            ? &(*tagIt) : nullptr;
        const bool isCurrentDiff = tag && currentDiffRow >= 0 && tag->diffRow == currentDiffRow;
        const int rowY = row * lineHeight;
        const qreal baselineY = static_cast<qreal>(rowY) + vCenterOffset;

        // 1. Diff / patched / current row background + gutter bar
        if (isPatchedLine) {
            painter.fillRect(QRect(gutterW, rowY, vpRect.width() - gutterW, lineHeight),
                             QColor(tk.success.red(), tk.success.green(), tk.success.blue(), dark ? 34 : 24));
            painter.fillRect(QRect(0, rowY, 3, lineHeight), tk.success);
        } else if (tag) {
            const QColor rowBg = diffLineBackground(*tag, dark);
            painter.fillRect(QRect(gutterW, rowY, vpRect.width() - gutterW, lineHeight), rowBg);
            painter.fillRect(QRect(0, rowY, 3, lineHeight), diffGutterBarColor(*tag, dark));
            if (isCurrentDiff) {
                painter.setPen(currentFocusEdge);
                painter.drawLine(gutterW, rowY, vpRect.width(), rowY);
                painter.drawLine(gutterW, rowY + lineHeight - 1, vpRect.width(), rowY + lineHeight - 1);
            }
        } else if (lineIdx == cursorLine) {
            painter.fillRect(QRect(gutterW, rowY, vpRect.width() - gutterW, lineHeight),
                             QColor(tk.accent.red(), tk.accent.green(), tk.accent.blue(), dark ? 24 : 14));
        }

        // 2. Line number
        drawLineNumberGlyphs(cache, info.lineNumber1, gutterW - 8, baselineY,
                             (isCurrentDiff || lineIdx == cursorLine) ? BucketLineNumCurrent : BucketLineNum,
                             useGlyphRuns, painter,
                             (isCurrentDiff || lineIdx == cursorLine) ? tk.accent : tk.textMuted,
                             rowY, lineHeight);

        // 3. Inline diff spans for visible modified diff lines
        inlineSpans.clear();
        if (tag && tag->kind == textcompare::Modified) {
            if (const auto* inl = resolveInlineDiff(cache, pane, tag->diffRow)) {
                const auto& rawRanges = pane->isRightSide() ? inl->rangesB : inl->rangesA;
                inlineSpans.reserve(rawRanges.size());
                for (const auto& r : rawRanges) {
                    if (r.length > 0) {
                        inlineSpans.append({r.start, r.start + r.length});
                    }
                }
            }
        }

        // 4. Selection span on this line
        int lineSelStart = -1, lineSelEnd = -1;
        if (hasSel && lineIdx >= selStartLine && lineIdx <= selEndLine) {
            lineSelStart = (lineIdx == selStartLine) ? selStartCol : 0;
            lineSelEnd = (lineIdx == selEndLine) ? selEndCol : info.text.size();
            if (lineSelEnd < lineSelStart) std::swap(lineSelStart, lineSelEnd);
        }

        // Paint text-area highlights and collect glyph runs clipped to textClipRect
        painter.save();
        painter.setClipRect(textClipRect);

        const qreal originX = static_cast<qreal>(textLeftX - scrollX);
        const QString& lineText = info.text;
        const int lineLen = lineText.size();

        // Inline diff background rectangles
        if (!inlineSpans.isEmpty()) {
            const QColor inlBg = inlineHighlightBg(tag->minor, dark);
            for (const SpanRange& sr : inlineSpans) {
                if (sr.start >= lineLen) break;
                const qreal x0 = originX + cache->columnXOffset(lineText, sr.start);
                const qreal x1 = originX + cache->columnXOffset(lineText, (std::min)(sr.end, lineLen));
                if (x1 > gutterW && x0 < clipRight && x1 > x0) {
                    painter.fillRect(QRectF(x0, rowY, x1 - x0, lineHeight), inlBg);
                }
            }
        }

        // Search hit background rectangle
        if (hasSearch && searchLine == lineIdx && searchLen > 0) {
            const qreal x0 = originX + cache->columnXOffset(lineText, searchCol);
            const qreal x1 = originX + cache->columnXOffset(lineText, searchCol + searchLen);
            if (x1 > gutterW && x0 < clipRight && x1 > x0) {
                painter.fillRect(QRectF(x0, rowY, x1 - x0, lineHeight), searchBg);
            }
        }

        // Selection background rectangle
        if (lineSelStart >= 0 && lineSelEnd > lineSelStart) {
            const qreal x0 = originX + cache->columnXOffset(lineText, lineSelStart);
            const qreal x1 = originX + cache->columnXOffset(lineText, lineSelEnd);
            if (x1 > gutterW && x0 < clipRight && x1 > x0) {
                painter.fillRect(QRectF(x0, rowY, x1 - x0, lineHeight), selBg);
            }
        }

        // Cursor caret
        if (showCursor && lineIdx == cursorLine) {
            const qreal cx = originX + cache->columnXOffset(lineText, cursorCol);
            if (cx >= gutterW && cx <= clipRight) {
                painter.fillRect(QRectF(cx, rowY + 1, 1.5, lineHeight - 2), tk.accent);
            }
        }

        // Characters -> QGlyphRun buckets (ASCII fast path) + fallback runs (CJK/Unicode)
        qreal x = originX;
        int visualCol = 0;
        const int defaultInlineBucket = (tag && tag->minor) ? BucketMinorInlineFg : BucketDiffInlineFg;
        for (int i = 0; i < lineLen; ++i) {
            const QChar qc = lineText.at(i);
            if (qc == QLatin1Char('\t')) {
                const int spaces = cache->tabWidth - (visualCol % cache->tabWidth);
                x += static_cast<qreal>(spaces) * spaceAdv;
                visualCol += spaces;
                if (x > clipRight) break;
                continue;
            }
            const ushort uc = qc.unicode();
            const bool isAsciiGlyph = useGlyphRuns && uc >= 32 && uc <= 126 && cache->asciiGlyph[uc] != 0;
            const qreal adv = isAsciiGlyph
                ? cache->asciiAdvance[uc]
                : static_cast<qreal>(fm.horizontalAdvance(qc));
            if (x + adv < static_cast<qreal>(gutterW)) {
                x += adv;
                ++visualCol;
                continue;
            }
            if (x > clipRight) {
                break;
            }

            int bucket = BucketText;
            if (lineSelStart >= 0 && i >= lineSelStart && i < lineSelEnd) {
                bucket = BucketSelectedFg;
            } else if (!inlineSpans.isEmpty() && colInSpans(i, inlineSpans)) {
                bucket = defaultInlineBucket;
            }

            if (isAsciiGlyph) {
                if (uc != ' ') {
                    auto& b = cache->buckets[static_cast<size_t>(bucket)];
                    b.glyphs.append(cache->asciiGlyph[uc]);
                    b.positions.append(QPointF(x, baselineY));
                }
            } else {
                if (!fallbackRuns.isEmpty()
                    && fallbackRuns.last().bucket == bucket
                    && std::abs(fallbackRuns.last().y - baselineY) < 0.5
                    && std::abs(fallbackRuns.last().endX - x) < 1.5) {
                    fallbackRuns.last().text.append(qc);
                    fallbackRuns.last().endX += adv;
                } else {
                    fallbackRuns.append({x, x + adv, baselineY, bucket, QString(qc)});
                }
            }
            x += adv;
            ++visualCol;
        }

        painter.restore();
    }

    // Flush batched QGlyphRuns (<= 6 drawGlyphRun calls total per frame!)
    const std::array<QColor, PainterCache::kColorBucketCount> bucketColors = {
        tk.textMuted,
        tk.accent,
        tk.textPrimary,
        inlineHighlightFg(false, dark),
        inlineHighlightFg(true, dark),
        tk.textPrimary
    };

    if (useGlyphRuns) {
        // Line numbers (buckets 0..1) outside textClipRect
        for (int bi = 0; bi <= BucketLineNumCurrent; ++bi) {
            const auto& b = cache->buckets[static_cast<size_t>(bi)];
            if (b.glyphs.isEmpty()) continue;
            QGlyphRun run;
            run.setRawFont(cache->rawFont);
            run.setGlyphIndexes(b.glyphs);
            run.setPositions(b.positions);
            painter.setPen(bucketColors[static_cast<size_t>(bi)]);
            painter.drawGlyphRun(QPointF(0.0, 0.0), run);
        }

        // Body text (buckets 2..5) clipped to textClipRect
        painter.save();
        painter.setClipRect(textClipRect);
        for (int bi = BucketText; bi < PainterCache::kColorBucketCount; ++bi) {
            const auto& b = cache->buckets[static_cast<size_t>(bi)];
            if (b.glyphs.isEmpty()) continue;
            QGlyphRun run;
            run.setRawFont(cache->rawFont);
            run.setGlyphIndexes(b.glyphs);
            run.setPositions(b.positions);
            painter.setPen(bucketColors[static_cast<size_t>(bi)]);
            painter.drawGlyphRun(QPointF(0.0, 0.0), run);
        }
        painter.restore();
    }

    // Flush non-ASCII / Unicode fallback runs
    if (!fallbackRuns.isEmpty()) {
        painter.save();
        painter.setClipRect(textClipRect);
        for (const FallbackTextRun& fr : fallbackRuns) {
            painter.setPen(bucketColors[static_cast<size_t>(fr.bucket)]);
            painter.drawText(QPointF(fr.x, fr.y), fr.text);
        }
        painter.restore();
    }
}

} // namespace virtualtext
