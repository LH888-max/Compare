#ifndef TEXTREPORT_H
#define TEXTREPORT_H

#include "textcomparer.h"

#include <QString>
#include <QVector>

namespace textcompare {

bool saveTextReportCsv(const QString& path,
                       const QString& leftPath,
                       const QString& rightPath,
                       const TextCompareOptions& options,
                       quint64 differencesFound,
                       bool maxDifferencesReached,
                       const QVector<TextDifference>& differences,
                       QString* error);

QString buildTextReportHtml(const QString& leftPath,
                            const QString& rightPath,
                            const TextCompareOptions& options,
                            quint64 differencesFound,
                            bool maxDifferencesReached,
                            const QVector<TextDifference>& differences);

bool saveTextReportHtml(const QString& path,
                        const QString& leftPath,
                        const QString& rightPath,
                        const TextCompareOptions& options,
                        quint64 differencesFound,
                        bool maxDifferencesReached,
                        const QVector<TextDifference>& differences,
                        QString* error);

} // namespace textcompare

#endif // TEXTREPORT_H
