#include "filecomparer_internal.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <unordered_map>

namespace bincompare {
namespace detail {

namespace {

struct AlignmentCandidate {
    bool found = false;
    std::size_t shift = 0;
    std::size_t matched = 0;
};

constexpr std::size_t kAmbiguousPos = (std::numeric_limits<std::size_t>::max)();
constexpr std::size_t kMaxModifiedPrefix = 4096u;
constexpr std::size_t kShortInPlaceProbe = 64u;

std::uint64_t rollingHash(const unsigned char* bytes, std::size_t length)
{
    std::uint64_t hash = 0;
    for (std::size_t i = 0; i < length; ++i) {
        hash = hash * 257ull + static_cast<std::uint64_t>(bytes[i]) + 1ull;
    }
    return hash;
}

std::uint64_t rollingPower(std::size_t anchorBytes)
{
    std::uint64_t highPower = 1;
    for (std::size_t i = 1; i < anchorBytes; ++i) {
        highPower *= 257ull;
    }
    return highPower;
}

AlignmentCandidate findUniqueAlignment(const unsigned char* shiftedSide,
                                       std::size_t shiftedSize,
                                       const unsigned char* fixedSide,
                                       std::size_t fixedSize,
                                       std::size_t window,
                                       std::size_t anchorBytes)
{
    AlignmentCandidate candidate;
    if (anchorBytes == 0 || fixedSize < anchorBytes || shiftedSize <= anchorBytes) {
        return candidate;
    }

    const std::size_t maximumShift = (std::min)(window, shiftedSize - anchorBytes);
    if (maximumShift == 0) {
        return candidate;
    }

    const std::uint64_t targetHash = rollingHash(fixedSide, anchorBytes);
    const std::uint64_t highPower = rollingPower(anchorBytes);
    std::uint64_t windowHash = rollingHash(shiftedSide + 1, anchorBytes);
    std::size_t matchShift = 0;
    for (std::size_t shift = 1; shift <= maximumShift; ++shift) {
        if (windowHash == targetHash
            && std::memcmp(shiftedSide + shift, fixedSide, anchorBytes) == 0) {
            if (matchShift != 0) {
                return candidate;
            }
            matchShift = shift;
        }
        if (shift < maximumShift) {
            windowHash -= (static_cast<std::uint64_t>(shiftedSide[shift]) + 1ull) * highPower;
            windowHash *= 257ull;
            windowHash += static_cast<std::uint64_t>(shiftedSide[shift + anchorBytes]) + 1ull;
        }
    }
    if (matchShift == 0) {
        return candidate;
    }

    candidate.found = true;
    candidate.shift = matchShift;
    const std::size_t comparable = (std::min)(shiftedSize - candidate.shift, fixedSize);
    while (candidate.matched < comparable
           && shiftedSide[candidate.shift + candidate.matched] == fixedSide[candidate.matched]) {
        ++candidate.matched;
    }
    return candidate;
}

bool findModifiedShiftAlignment(const unsigned char* dataA,
                                std::size_t sizeA,
                                const unsigned char* dataB,
                                std::size_t sizeB,
                                std::size_t window,
                                std::size_t anchorBytes,
                                std::uint64_t* lengthA,
                                std::uint64_t* lengthB)
{
    if (anchorBytes == 0 || sizeA <= anchorBytes || sizeB <= anchorBytes) {
        return false;
    }
    const std::size_t maxB = (std::min)(window, sizeB - anchorBytes);
    const std::size_t maxA = (std::min)(window, sizeA - anchorBytes);
    const std::size_t prefixA = (std::min)(maxA, kMaxModifiedPrefix);
    if (prefixA == 0 || maxB == 0) {
        return false;
    }

    const std::size_t stride = (maxB <= kMaxModifiedPrefix)
        ? 1u
        : (std::max)(std::size_t(1), anchorBytes / 4u);

    std::unordered_map<std::uint64_t, std::size_t> indexB;
    indexB.reserve((maxB / stride) + 16u);
    const std::uint64_t highPower = rollingPower(anchorBytes);
    std::uint64_t hashB = rollingHash(dataB + 1, anchorBytes);
    for (std::size_t posB = 1; posB <= maxB; ++posB) {
        if ((posB - 1u) % stride == 0) {
            auto it = indexB.find(hashB);
            if (it == indexB.end()) {
                indexB.emplace(hashB, posB);
            } else {
                it->second = kAmbiguousPos;
            }
        }
        if (posB < maxB) {
            hashB -= (static_cast<std::uint64_t>(dataB[posB]) + 1ull) * highPower;
            hashB *= 257ull;
            hashB += static_cast<std::uint64_t>(dataB[posB + anchorBytes]) + 1ull;
        }
    }

    // Track duplicate hashes in A's scanned prefix so repetitive bytes cannot falsely align.
    std::unordered_map<std::uint64_t, std::size_t> seenA;
    seenA.reserve(prefixA + 16u);
    std::unordered_map<std::int64_t, std::size_t> evaluatedDiagEndA;
    evaluatedDiagEndA.reserve(64u);
    std::size_t totalScanWork = 0;
    constexpr std::size_t kMaxScanWork = 262144u;
    std::uint64_t hashA = rollingHash(dataA + 1, anchorBytes);
    bool found = false;
    std::size_t bestA = 0;
    std::size_t bestB = 0;
    std::size_t bestMatched = 0;

    for (std::size_t posA = 1; posA <= prefixA; ++posA) {
        auto seenIt = seenA.find(hashA);
        const bool dupA = (seenIt != seenA.end());
        if (!dupA) {
            seenA.emplace(hashA, posA);
        } else {
            seenIt->second = kAmbiguousPos;
        }
        if (!dupA && totalScanWork < kMaxScanWork) {
            const auto itB = indexB.find(hashA);
            if (itB != indexB.end() && itB->second != kAmbiguousPos) {
                std::size_t candA = posA;
                std::size_t candB = itB->second;
                const std::int64_t diag = static_cast<std::int64_t>(candB)
                    - static_cast<std::int64_t>(candA);
                const auto diagIt = evaluatedDiagEndA.find(diag);
                const bool alreadyCovered = (diagIt != evaluatedDiagEndA.end() && posA < diagIt->second);
                if (!alreadyCovered && candA != candB
                    && std::memcmp(dataA + candA, dataB + candB, anchorBytes) == 0) {
                    while (candA > 0 && candB > 0
                           && dataA[candA - 1] == dataB[candB - 1]) {
                        --candA;
                        --candB;
                    }
                    if (candA != candB && candA <= window && candB <= window) {
                        const std::size_t comparable = (std::min)(sizeA - candA, sizeB - candB);
                        const std::size_t stepBudget = kMaxScanWork - totalScanWork;
                        const std::size_t scanLimit = (std::min)(comparable, (std::max)(anchorBytes, stepBudget));
                        std::size_t matched = 0;
                        while (matched < scanLimit
                               && dataA[candA + matched] == dataB[candB + matched]) {
                            ++matched;
                        }
                        totalScanWork += matched + anchorBytes;
                        evaluatedDiagEndA[diag] = candA + matched;
                        if (matched >= anchorBytes) {
                            const bool better = !found
                                || matched > bestMatched
                                || (matched == bestMatched && (candA + candB) < (bestA + bestB));
                            if (better) {
                                found = true;
                                bestA = candA;
                                bestB = candB;
                                bestMatched = matched;
                            }
                        }
                    }
                }
            }
        }
        if (posA < prefixA) {
            hashA -= (static_cast<std::uint64_t>(dataA[posA]) + 1ull) * highPower;
            hashA *= 257ull;
            hashA += static_cast<std::uint64_t>(dataA[posA + anchorBytes]) + 1ull;
        }
    }

    if (!found) {
        return false;
    }
    // Verify the chosen anchor in A was not repeated later in prefixA.
    const std::uint64_t verifyHash = rollingHash(dataA + bestA, anchorBytes);
    const auto verifyIt = seenA.find(verifyHash);
    if (verifyIt != seenA.end() && verifyIt->second == kAmbiguousPos) {
        return false;
    }
    *lengthA = bestA;
    *lengthB = bestB;
    return true;
}

} // namespace

bool hasShortInPlaceResync(const unsigned char* sliceA,
                           const unsigned char* sliceB,
                           std::size_t length,
                           std::size_t anchorBytes)
{
    if (anchorBytes == 0 || length <= anchorBytes) {
        return false;
    }
    const std::size_t maxDiff = (std::min)(kShortInPlaceProbe, length - anchorBytes);
    std::size_t diffRun = 0;
    while (diffRun < maxDiff && sliceA[diffRun] != sliceB[diffRun]) {
        ++diffRun;
    }
    if (diffRun == 0 || diffRun > maxDiff) {
        return false;
    }
    return std::memcmp(sliceA + diffRun, sliceB + diffRun, anchorBytes) == 0;
}

bool findAlignmentInSlices(const unsigned char* dataA,
                           std::size_t sizeA,
                           const unsigned char* dataB,
                           std::size_t sizeB,
                           std::size_t window,
                           std::size_t anchorBytes,
                           std::uint64_t* lengthA,
                           std::uint64_t* lengthB)
{
    *lengthA = 0;
    *lengthB = 0;
    if (window == 0 || anchorBytes == 0
        || window > (std::numeric_limits<std::size_t>::max)() - anchorBytes) {
        return false;
    }

    const AlignmentCandidate advanceA = findUniqueAlignment(
        dataA, sizeA, dataB, sizeB, window, anchorBytes);
    const AlignmentCandidate advanceB = findUniqueAlignment(
        dataB, sizeB, dataA, sizeA, window, anchorBytes);
    if (advanceA.found || advanceB.found) {
        if (advanceA.found && advanceB.found) {
            if (advanceA.matched == advanceB.matched && advanceA.shift == advanceB.shift) {
                return false;
            }
            if (advanceA.matched != advanceB.matched) {
                if (advanceA.matched > advanceB.matched) {
                    *lengthA = advanceA.shift;
                } else {
                    *lengthB = advanceB.shift;
                }
                return true;
            }
            if (advanceA.shift < advanceB.shift) {
                *lengthA = advanceA.shift;
            } else if (advanceB.shift < advanceA.shift) {
                *lengthB = advanceB.shift;
            } else {
                return false;
            }
            return true;
        }
        if (advanceA.found) {
            *lengthA = advanceA.shift;
        } else {
            *lengthB = advanceB.shift;
        }
        return true;
    }

    return findModifiedShiftAlignment(
        dataA, sizeA, dataB, sizeB, window, anchorBytes, lengthA, lengthB);
}

} // namespace detail

} // namespace bincompare
