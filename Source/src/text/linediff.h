#ifndef BFC_LINEDIFF_H
#define BFC_LINEDIFF_H

#include <QByteArray>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace linediff {

struct MatchPair {
    int a = 0;
    int b = 0;
};

using CancelCallback = std::function<bool()>;

quint64 hashLine64(const QByteArray& data);

void histogramMatches(const QVector<QByteArray>& seqA,
                      int a0,
                      int a1,
                      const QVector<QByteArray>& seqB,
                      int b0,
                      int b1,
                      int maxSteps,
                      const CancelCallback& shouldCancel,
                      bool* canceled,
                      QVector<MatchPair>* out);

void myersMatches(const QVector<QByteArray>& seqA,
                  int a0,
                  int a1,
                  const QVector<QByteArray>& seqB,
                  int b0,
                  int b1,
                  int maxSteps,
                  const CancelCallback& shouldCancel,
                  bool* canceled,
                  QVector<MatchPair>* out);

void patienceMatches(const QVector<QByteArray>& seqA,
                     int a0,
                     int a1,
                     const QVector<QByteArray>& seqB,
                     int b0,
                     int b1,
                     int maxSteps,
                     const CancelCallback& shouldCancel,
                     bool* canceled,
                     QVector<MatchPair>* out);

} // namespace linediff

#endif // BFC_LINEDIFF_H
