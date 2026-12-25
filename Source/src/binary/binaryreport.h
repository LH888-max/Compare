#ifndef BINARYREPORT_H
#define BINARYREPORT_H

#include "filecomparer.h"

#include <QDateTime>
#include <QString>
#include <QVector>

namespace binaryreport {

enum Status {
    Running,
    CompletedEqual,
    CompletedDifferent,
    StoppedAtLimit,
    Canceled,
    Failed
};

struct Data {
    Data();

    QString reportId;
    QDateTime generatedAt;
    QString leftPath;
    QString rightPath;
    QDateTime modifiedA;
    QDateTime modifiedB;
    QString error;
    Status status;
    quint64 sizeA;
    quint64 sizeB;
    quint64 totalBytes;
    quint64 bytesCompared;
    quint64 elapsedMs;
    bool sizeDifferent;
    bool maxDifferencesReached;
    bincompare::CompareOptions options;
    QVector<bincompare::DifferenceRange> differences;
};

QString statusName(Status status);
QString completenessWarning(const Data& data);
QString buildHtml(const Data& data);
bool saveHtml(const QString& path, const Data& data, QString* error);
bool saveJson(const QString& path, const Data& data, QString* error);
bool saveCsv(const QString& path, const Data& data, QString* error);

} // namespace binaryreport

#endif // BINARYREPORT_H
