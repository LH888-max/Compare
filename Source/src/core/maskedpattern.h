#ifndef MASKEDPATTERN_H
#define MASKEDPATTERN_H

#include <QByteArray>

namespace binpattern {

inline int maskBitCount(unsigned char value)
{
    int count = 0;
    while (value != 0) {
        count += value & 1u;
        value >>= 1;
    }
    return count;
}

inline bool isExact(const QByteArray& mask)
{
    if (mask.isEmpty()) return true;
    for (int i = 0; i < mask.size(); ++i) {
        if (static_cast<unsigned char>(mask.at(i)) != 0xFFu) return false;
    }
    return true;
}

inline bool matchesAt(const QByteArray& data,
                      int position,
                      const QByteArray& pattern,
                      const QByteArray& mask)
{
    if (mask.isEmpty()) return data.mid(position, pattern.size()) == pattern;
    for (int i = 0; i < pattern.size(); ++i) {
        const unsigned char maskByte = static_cast<unsigned char>(mask.at(i));
        const unsigned char dataByte = static_cast<unsigned char>(data.at(position + i));
        const unsigned char patternByte = static_cast<unsigned char>(pattern.at(i));
        if ((dataByte & maskByte) != (patternByte & maskByte)) return false;
    }
    return true;
}

inline int strongestAnchor(const QByteArray& mask)
{
    int anchor = 0;
    int strongest = -1;
    for (int i = 0; i < mask.size(); ++i) {
        const int bits = maskBitCount(static_cast<unsigned char>(mask.at(i)));
        if (bits >= strongest) {
            strongest = bits;
            anchor = i;
        }
    }
    return anchor;
}

inline int findForward(const QByteArray& data,
                       const QByteArray& pattern,
                       const QByteArray& mask,
                       int from,
                       int startLimit)
{
    if (from < 0) from = 0;
    if (from >= startLimit) return -1;
    if (isExact(mask)) {
        const int match = data.indexOf(pattern, from);
        return match >= 0 && match < startLimit ? match : -1;
    }

    const int anchor = strongestAnchor(mask);
    const unsigned char anchorMask = static_cast<unsigned char>(mask.at(anchor));
    const unsigned char anchorValue = static_cast<unsigned char>(pattern.at(anchor));
    for (int candidate = from; candidate < startLimit; ++candidate) {
        const unsigned char dataValue = static_cast<unsigned char>(data.at(candidate + anchor));
        if ((dataValue & anchorMask) == (anchorValue & anchorMask)
                && matchesAt(data, candidate, pattern, mask)) {
            return candidate;
        }
    }
    return -1;
}

inline int findBackward(const QByteArray& data,
                        const QByteArray& pattern,
                        const QByteArray& mask,
                        int maxStart)
{
    if (maxStart < 0) return -1;
    if (isExact(mask)) return data.lastIndexOf(pattern, maxStart);

    const int anchor = strongestAnchor(mask);
    const unsigned char anchorMask = static_cast<unsigned char>(mask.at(anchor));
    const unsigned char anchorValue = static_cast<unsigned char>(pattern.at(anchor));
    for (int candidate = maxStart; candidate >= 0; --candidate) {
        const unsigned char dataValue = static_cast<unsigned char>(data.at(candidate + anchor));
        if ((dataValue & anchorMask) == (anchorValue & anchorMask)
                && matchesAt(data, candidate, pattern, mask)) {
            return candidate;
        }
    }
    return -1;
}

} // namespace binpattern

#endif // MASKEDPATTERN_H
