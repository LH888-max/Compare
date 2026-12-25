#ifndef MASKEDPATTERN_H
#define MASKEDPATTERN_H

#include <QByteArray>

namespace binpattern {

int maskBitCount(unsigned char value);
bool isExact(const QByteArray& mask);
bool matchesAt(const QByteArray& data,
               int position,
               const QByteArray& pattern,
               const QByteArray& mask);
int strongestAnchor(const QByteArray& mask);
int findForward(const QByteArray& data,
                const QByteArray& pattern,
                const QByteArray& mask,
                int from,
                int startLimit);
int findBackward(const QByteArray& data,
                 const QByteArray& pattern,
                 const QByteArray& mask,
                 int maxStart);

} // namespace binpattern

#endif // MASKEDPATTERN_H
