#ifndef BFC_TEXTMERGEDIALOG_INTERNAL_H
#define BFC_TEXTMERGEDIALOG_INTERNAL_H

#include <QByteArray>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>

namespace textmergedialog_detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline bool hasConflictMarker(const QByteArray& data)
{
    const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (line.startsWith(QStringLiteral("<<<<<<< "))
            || line.startsWith(QStringLiteral("||||||| "))
            || line == QStringLiteral("=======")
            || line.startsWith(QStringLiteral(">>>>>>> "))) {
            return true;
        }
    }
    return false;
}

inline QString normalizeNewlinesToLf(const QByteArray& utf8)
{
    QString s = QString::fromUtf8(utf8);
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    s.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return s;
}

inline bool rangeContainsConflictMarkers(QTextDocument* doc, int startPos, int endPos)
{
    if (!doc || startPos < 0 || endPos <= startPos || endPos > doc->characterCount()) {
        return false;
    }
    QTextCursor cur(doc);
    cur.setPosition(startPos);
    cur.setPosition(endPos, QTextCursor::KeepAnchor);
    const QString snippet = cur.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    const QStringList lines = snippet.split(QLatin1Char('\n'));
    bool hasStart = false;
    bool hasMid = false;
    bool hasEnd = false;
    for (const QString& ln : lines) {
        if (ln.startsWith(QStringLiteral("<<<<<<< "))) hasStart = true;
        else if (ln == QStringLiteral("=======")) hasMid = true;
        else if (ln.startsWith(QStringLiteral(">>>>>>> "))) hasEnd = true;
    }
    return hasStart && hasMid && hasEnd;
}

inline QVector<QPair<int, int> > scanConflictMarkerRanges(QTextDocument* doc)
{
    QVector<QPair<int, int> > ranges;
    if (!doc) return ranges;
    int startPos = -1;
    bool sawEq = false;
    for (QTextBlock b = doc->firstBlock(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (startPos < 0) {
            if (t.startsWith(QStringLiteral("<<<<<<< "))) {
                startPos = b.position();
                sawEq = false;
            }
        } else {
            if (t == QStringLiteral("=======")) {
                sawEq = true;
            } else if (sawEq && t.startsWith(QStringLiteral(">>>>>>> "))) {
                int endPos = b.position() + b.length();
                if (endPos > doc->characterCount() - 1) {
                    endPos = doc->characterCount() - 1;
                }
                if (endPos > startPos) {
                    ranges.append(qMakePair(startPos, endPos));
                }
                startPos = -1;
                sawEq = false;
            }
        }
    }
    return ranges;
}

inline bool parseConflictMarkerBlock(const QString& blockText,
                                     QString* leftBody,
                                     QString* baseBody,
                                     QString* rightBody,
                                     bool* hasBaseMarker)
{
    const QStringList lines = blockText.split(QLatin1Char('\n'));
    enum State { Before, InLeft, InBase, InRight, Done } state = Before;
    QStringList leftLines;
    QStringList baseLines;
    QStringList rightLines;
    bool sawBase = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString& ln = lines.at(i);
        if (state == Before) {
            if (ln.startsWith(QStringLiteral("<<<<<<< "))) state = InLeft;
        } else if (state == InLeft) {
            if (ln.startsWith(QStringLiteral("||||||| "))) {
                sawBase = true;
                state = InBase;
            } else if (ln == QStringLiteral("=======")) {
                state = InRight;
            } else {
                leftLines.append(ln);
            }
        } else if (state == InBase) {
            if (ln == QStringLiteral("=======")) state = InRight;
            else baseLines.append(ln);
        } else if (state == InRight) {
            if (ln.startsWith(QStringLiteral(">>>>>>> "))) {
                state = Done;
                break;
            }
            rightLines.append(ln);
        }
    }
    if (state != Done) return false;
    const auto joinSection = [](const QStringList& list) -> QString {
        if (list.isEmpty()) return QString();
        return list.join(QLatin1Char('\n')) + QLatin1Char('\n');
    };
    if (leftBody) *leftBody = joinSection(leftLines);
    if (baseBody) *baseBody = joinSection(baseLines);
    if (rightBody) *rightBody = joinSection(rightLines);
    if (hasBaseMarker) *hasBaseMarker = sawBase;
    return true;
}

inline int effectiveDocumentLineCount(const QTextDocument* doc)
{
    if (!doc) return 0;
    const int count = doc->blockCount();
    if (count <= 0) return 0;
    if (count == 1) return doc->firstBlock().text().isEmpty() ? 0 : 1;
    return doc->lastBlock().text().isEmpty() ? (count - 1) : count;
}

} // namespace textmergedialog_detail

#endif // BFC_TEXTMERGEDIALOG_INTERNAL_H
