#include "tablefixedwidth.h"

#include "textcodec.h"

#include <QFile>
#include <QRegularExpression>
#include <QStringList>

namespace tablecompare {

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

bool isWhitespaceRune(QChar ch)
{
    return ch == QLatin1Char(' ') || ch == QLatin1Char('\t');
}

} // namespace

QVector<int> parseFixedWidthsSpec(const QString& spec, QString* error)
{
    QVector<int> widths;
    const QString trimmed = spec.trimmed();
    if (trimmed.isEmpty()) {
        return widths;
    }
    const QStringList parts = trimmed.split(QRegularExpression(QStringLiteral("[,;\\s]+")),
                                            Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        bool ok = false;
        const int w = part.toInt(&ok);
        if (!ok || w <= 0 || w > 4096) {
            if (error) {
                *error = text("固定列宽参数无效（需为 1–4096 的正整数，以逗号分隔）：") + part;
            }
            return {};
        }
        widths.append(w);
        if (widths.size() > 512) {
            if (error) {
                *error = text("固定列宽最多支持 512 列。");
            }
            return {};
        }
    }
    return widths;
}

QString formatFixedWidthsSpec(const QVector<int>& widths)
{
    QStringList parts;
    parts.reserve(widths.size());
    for (int w : widths) {
        if (w > 0) {
            parts.append(QString::number(w));
        }
    }
    return parts.join(QStringLiteral(", "));
}

QVector<int> detectFixedWidthColumns(const QString& filePath, int maxSampleLines)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray raw = file.read(256 * 1024);
    if (raw.isEmpty()) {
        return {};
    }
    QString decoded;
    if (!textcodec::decodeBytes(raw, &decoded, nullptr, nullptr, nullptr)) {
        decoded = QString::fromUtf8(raw);
    }

    QStringList lines;
    const QStringList all = decoded.split(QLatin1Char('\n'));
    int maxLen = 0;
    for (const QString& rawLine : all) {
        QString line = rawLine;
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        if (line.trimmed().isEmpty()) {
            continue;
        }
        lines.append(line);
        if (line.size() > maxLen) {
            maxLen = line.size();
        }
        if (lines.size() >= maxSampleLines) {
            break;
        }
    }
    if (lines.isEmpty() || maxLen <= 1) {
        return {};
    }

    // For each character column position, check whether every non-empty sample line
    // has whitespace (or ended) at that position, and at least one line has content after it.
    QVector<bool> isGap(maxLen, true);
    QVector<bool> hasContentAt(maxLen, false);
    for (const QString& line : lines) {
        for (int c = 0; c < line.size(); ++c) {
            if (!isWhitespaceRune(line.at(c))) {
                isGap[c] = false;
                hasContentAt[c] = true;
            }
        }
    }

    // Find start indices of each column (transition from gap -> non-gap).
    QVector<int> starts;
    bool prevGap = true;
    for (int c = 0; c < maxLen; ++c) {
        const bool curGap = isGap.at(c);
        if (prevGap && !curGap && hasContentAt.at(c)) {
            starts.append(c);
        }
        prevGap = curGap;
    }

    if (starts.size() <= 1) {
        return {maxLen};
    }

    QVector<int> widths;
    widths.reserve(starts.size());
    int prevStart = 0;
    for (int i = 1; i < starts.size(); ++i) {
        const int w = starts.at(i) - prevStart;
        if (w > 0) {
            widths.append(w);
            prevStart = starts.at(i);
        }
    }
    const int lastW = maxLen - prevStart;
    if (lastW > 0) {
        widths.append(lastW);
    }
    return widths;
}

QVector<QByteArray> splitFixedWidthLine(const QByteArray& utf8Line,
                                        const QVector<int>& widths,
                                        bool trimCells)
{
    QVector<QByteArray> fields;
    if (widths.isEmpty()) {
        fields.append(trimCells ? utf8Line.trimmed() : utf8Line);
        return fields;
    }
    const QString line = QString::fromUtf8(utf8Line);
    fields.reserve(widths.size());
    int pos = 0;
    for (int i = 0; i < widths.size(); ++i) {
        const int w = widths.at(i);
        if (pos >= line.size()) {
            fields.append(QByteArray());
            continue;
        }
        QString cell;
        if (i + 1 == widths.size()) {
            // Last configured column absorbs remaining characters on the line so data is never lost.
            cell = line.mid(pos);
            pos = line.size();
        } else {
            cell = line.mid(pos, w);
            pos += w;
        }
        if (trimCells) {
            cell = cell.trimmed();
        }
        fields.append(cell.toUtf8());
    }
    return fields;
}

} // namespace tablecompare
