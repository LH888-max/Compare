#ifndef BFC_TABLEFIXEDWIDTH_H
#define BFC_TABLEFIXEDWIDTH_H

#include <QByteArray>
#include <QString>
#include <QVector>

namespace tablecompare {

// Parse comma/semicolon/whitespace separated positive column widths, e.g. "10, 16, 12".
QVector<int> parseFixedWidthsSpec(const QString& spec, QString* error = nullptr);

QString formatFixedWidthsSpec(const QVector<int>& widths);

// Auto-detect fixed-width column widths from up to maxSampleLines lines of a text file
// by identifying consistent whitespace gutter columns across non-empty lines.
QVector<int> detectFixedWidthColumns(const QString& filePath, int maxSampleLines = 128);

// Split a single UTF-8 encoded line into trimmed UTF-8 fields according to character column widths.
// Preserves trailing remainder beyond the sum of widths as an extra column (or part of the last
// column if the last width is 0) so no data is silently dropped.
QVector<QByteArray> splitFixedWidthLine(const QByteArray& utf8Line,
                                        const QVector<int>& widths,
                                        bool trimCells = true);

} // namespace tablecompare

#endif // BFC_TABLEFIXEDWIDTH_H
