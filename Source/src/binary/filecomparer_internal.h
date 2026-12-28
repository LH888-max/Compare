#ifndef BFC_FILECOMPARER_INTERNAL_H
#define BFC_FILECOMPARER_INTERNAL_H

#include <cstddef>
#include <cstdint>

namespace bincompare {
namespace detail {

bool hasShortInPlaceResync(const unsigned char* sliceA,
                           const unsigned char* sliceB,
                           std::size_t length,
                           std::size_t anchorBytes);

bool findAlignmentInSlices(const unsigned char* dataA,
                           std::size_t sizeA,
                           const unsigned char* dataB,
                           std::size_t sizeB,
                           std::size_t window,
                           std::size_t anchorBytes,
                           std::uint64_t* lengthA,
                           std::uint64_t* lengthB);

} // namespace detail
} // namespace bincompare

#endif // BFC_FILECOMPARER_INTERNAL_H
