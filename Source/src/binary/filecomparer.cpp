#include "filecomparer.h"
#include "winhandle.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#endif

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

namespace {

const std::size_t kDefaultBufferSize = 64u * 1024u * 1024u;
const std::uint64_t kDefaultProgressInterval = 64ull * 1024ull * 1024ull;
const std::size_t kDefaultMaxDifferences = 2000;
const std::size_t kDefaultSampleBytes = 64;
const std::size_t kDefaultAlignmentWindow = 64u * 1024u;
const std::size_t kAlignAnchorBytes = 32;
const std::size_t kEqualScanBlock = 64u * 1024u;

std::size_t equalPrefixLength(const unsigned char* left,
                              const unsigned char* right,
                              std::size_t length)
{
    std::size_t prefix = 0;
    while (length - prefix >= kEqualScanBlock
           && std::memcmp(left + prefix, right + prefix,
                          kEqualScanBlock) == 0) {
        prefix += kEqualScanBlock;
    }
    while (prefix < length && left[prefix] == right[prefix]) {
        ++prefix;
    }
    return prefix;
}

class FileHandle {
public:
    explicit FileHandle(std::FILE* file)
        : file_(file)
    {
    }

    ~FileHandle()
    {
        if (file_) {
            std::fclose(file_);
        }
    }

    std::FILE* get() const
    {
        return file_;
    }

    bool isOpen() const
    {
        return file_ != 0;
    }

private:
    FileHandle(const FileHandle&);
    FileHandle& operator=(const FileHandle&);

    std::FILE* file_;
};

#ifdef _WIN32
std::wstring toWide(const std::string& text)
{
    if (text.empty()) {
        return std::wstring();
    }

    const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, 0, 0);
    if (length <= 0) {
        return std::wstring();
    }

    std::wstring wide(static_cast<std::size_t>(length - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wide[0], length);
    return wide;
}

std::FILE* fileFromHandle(winraii::ScopedWinHandle&& handle, int flags, const char* mode)
{
    if (!handle) {
        return 0;
    }

    const int descriptor = _open_osfhandle(reinterpret_cast<intptr_t>(handle.get()), flags);
    if (descriptor < 0) {
        return 0;
    }
    (void)handle.release();

    std::FILE* file = _fdopen(descriptor, mode);
    if (!file) {
        _close(descriptor);
        return 0;
    }

    return file;
}

std::FILE* openInputFile(const std::string& path)
{
    const std::wstring widePath = toWide(path);
    if (widePath.empty()) {
        return 0;
    }

    winraii::ScopedWinHandle handle(CreateFileW(widePath.c_str(),
                                                GENERIC_READ,
                                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                                0,
                                                OPEN_EXISTING,
                                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                                                0));
    return fileFromHandle(std::move(handle), _O_RDONLY | _O_BINARY, "rb");
}

std::uint64_t getFileSize(std::FILE* file)
{
    const __int64 current = _ftelli64(file);
    if (_fseeki64(file, 0, SEEK_END) != 0) {
        return 0;
    }
    const __int64 end = _ftelli64(file);
    _fseeki64(file, current < 0 ? 0 : current, SEEK_SET);
    return end > 0 ? static_cast<std::uint64_t>(end) : 0;
}

bool seekFile(std::FILE* file, std::uint64_t offset)
{
    if (offset > static_cast<std::uint64_t>((std::numeric_limits<__int64>::max)())) {
        return false;
    }
    return _fseeki64(file, static_cast<__int64>(offset), SEEK_SET) == 0;
}
#else
std::FILE* openInputFile(const std::string& path)
{
    return std::fopen(path.c_str(), "rb");
}

std::uint64_t getFileSize(std::FILE* file)
{
    const long current = std::ftell(file);
    if (std::fseek(file, 0, SEEK_END) != 0) {
        return 0;
    }
    const long end = std::ftell(file);
    std::fseek(file, current < 0 ? 0 : current, SEEK_SET);
    return end > 0 ? static_cast<std::uint64_t>(end) : 0;
}

bool seekFile(std::FILE* file, std::uint64_t offset)
{
    if (offset > static_cast<std::uint64_t>((std::numeric_limits<long>::max)())) {
        return false;
    }
    return std::fseek(file, static_cast<long>(offset), SEEK_SET) == 0;
}
#endif

bool addOverflows(std::uint64_t left, std::uint64_t right, std::uint64_t* value)
{
    *value = left + right;
    return *value < left;
}

std::uint64_t remainingBytes(std::uint64_t size, std::uint64_t offset)
{
    return offset <= size ? size - offset : 0;
}

void copyProgress(const CompareResult& result, bool currentRangeOpen, CompareProgress* progress)
{
    progress->totalBytes = result.totalBytes;
    progress->bytesCompared = result.bytesCompared;
    progress->differencesFound = static_cast<std::uint64_t>(
        result.differences.size() + (currentRangeOpen ? 1u : 0u));
}

void appendSampleBytes(std::vector<unsigned char>* sample,
                       const unsigned char* bytes,
                       std::size_t length,
                       std::size_t sampleBytes)
{
    const std::size_t available = sampleBytes > sample->size()
        ? sampleBytes - sample->size()
        : 0;
    const std::size_t count = (std::min)(available, length);
    if (count > 0) {
        sample->insert(sample->end(), bytes, bytes + count);
    }
}

bool readAt(std::FILE* file,
            std::uint64_t offset,
            std::uint64_t endOffset,
            std::size_t maximumBytes,
            std::vector<unsigned char>* bytes)
{
    bytes->clear();
    if (offset >= endOffset || maximumBytes == 0) {
        return true;
    }
    const std::size_t wanted = static_cast<std::size_t>((std::min)(
        endOffset - offset, static_cast<std::uint64_t>(maximumBytes)));
    bytes->resize(wanted);
    if (!seekFile(file, offset)) {
        return false;
    }
    const std::size_t read = std::fread(bytes->data(), 1, wanted, file);
    if (read != wanted) {
        bytes->clear();
        return false;
    }
    return true;
}

bool findAlignment(std::FILE* fileA,
                   std::FILE* fileB,
                   std::uint64_t offsetA,
                   std::uint64_t offsetB,
                   std::uint64_t endA,
                   std::uint64_t endB,
                   const unsigned char* cachedA,
                   std::size_t cachedLenA,
                   const unsigned char* cachedB,
                   std::size_t cachedLenB,
                   std::size_t window,
                   std::size_t anchorBytes,
                   std::uint64_t* lengthA,
                   std::uint64_t* lengthB,
                   bool* readError)
{
    *lengthA = 0;
    *lengthB = 0;
    *readError = false;
    if (window == 0 || anchorBytes == 0
        || window > (std::numeric_limits<std::size_t>::max)() - anchorBytes) {
        return false;
    }

    const std::size_t wanted = window + anchorBytes;
    const std::size_t availA = static_cast<std::size_t>((std::min)(
        endA - offsetA, static_cast<std::uint64_t>(wanted)));
    const std::size_t availB = static_cast<std::size_t>((std::min)(
        endB - offsetB, static_cast<std::uint64_t>(wanted)));
    if (cachedA && cachedB && cachedLenA >= availA && cachedLenB >= availB) {
        return detail::findAlignmentInSlices(
            cachedA, availA, cachedB, availB, window, anchorBytes, lengthA, lengthB);
    }

    std::vector<unsigned char> lookaheadA;
    std::vector<unsigned char> lookaheadB;
    if (!readAt(fileA, offsetA, endA, wanted, &lookaheadA)
        || !readAt(fileB, offsetB, endB, wanted, &lookaheadB)) {
        *readError = true;
        return false;
    }
    return detail::findAlignmentInSlices(
        lookaheadA.data(), lookaheadA.size(),
        lookaheadB.data(), lookaheadB.size(),
        window, anchorBytes, lengthA, lengthB);
}

std::vector<unsigned char> readSample(std::FILE* file,
                                      std::uint64_t offset,
                                      std::uint64_t length,
                                      std::size_t sampleBytes)
{
    std::vector<unsigned char> sample;
    if (length == 0 || sampleBytes == 0 || !seekFile(file, offset)) {
        return sample;
    }

    const std::size_t want = static_cast<std::size_t>(
        (std::min)(length, static_cast<std::uint64_t>(sampleBytes)));
    sample.resize(want);
    const std::size_t got = std::fread(sample.data(), 1, want, file);
    sample.resize(got);
    return sample;
}

} // namespace

DifferenceRange::DifferenceRange()
    : offsetA(0),
      offsetB(0),
      length(0),
      lengthA(0),
      lengthB(0)
{
}

CompareOptions::CompareOptions()
    : startOffsetA(0),
      startOffsetB(0),
      compareLength(0),
      bufferSize(kDefaultBufferSize),
      progressIntervalBytes(kDefaultProgressInterval),
      maxDifferences(kDefaultMaxDifferences),
      stopAfterMaxDifferences(true),
      sampleBytes(kDefaultSampleBytes),
      alignmentWindow(kDefaultAlignmentWindow),
      alignmentAnchorBytes(kAlignAnchorBytes),
      buildFullOverview(false)
{
}

CompareProgress::CompareProgress()
    : totalBytes(0),
      bytesCompared(0),
      differencesFound(0)
{
}

CompareResult::CompareResult()
    : ok(false),
      canceled(false),
      equal(false),
      sizeDifferent(false),
      maxDifferencesReached(false),
      sizeA(0),
      sizeB(0),
      totalBytes(0),
      bytesCompared(0),
      readOperations(0),
      peakBufferBytes(0)
{
}

CompareResult compareFiles(const std::string& pathA,
                           const std::string& pathB,
                           const CompareOptions& options,
                           CancelCallback shouldCancel,
                           ProgressCallback onProgress)
{
    CompareResult result;

    if (pathA.empty()) {
        result.error = "左侧文件路径为空。";
        return result;
    }
    if (pathB.empty()) {
        result.error = "右侧文件路径为空。";
        return result;
    }

    FileHandle fileA(openInputFile(pathA));
    if (!fileA.isOpen()) {
        result.error = "无法打开左侧文件。";
        return result;
    }

    FileHandle fileB(openInputFile(pathB));
    if (!fileB.isOpen()) {
        result.error = "无法打开右侧文件。";
        return result;
    }

    result.sizeA = getFileSize(fileA.get());
    result.sizeB = getFileSize(fileB.get());

    if (options.startOffsetA > result.sizeA) {
        result.error = "左侧起始偏移超出文件大小。";
        return result;
    }
    if (options.startOffsetB > result.sizeB) {
        result.error = "右侧起始偏移超出文件大小。";
        return result;
    }

    const std::uint64_t remainA = remainingBytes(result.sizeA, options.startOffsetA);
    const std::uint64_t remainB = remainingBytes(result.sizeB, options.startOffsetB);
    if (options.compareLength == 0) {
        result.totalBytes = (std::min)(remainA, remainB);
        result.sizeDifferent = remainA != remainB;
    } else {
        std::uint64_t endA = 0;
        std::uint64_t endB = 0;
        if (addOverflows(options.startOffsetA, options.compareLength, &endA)
            || addOverflows(options.startOffsetB, options.compareLength, &endB)
            || endA > result.sizeA
            || endB > result.sizeB) {
            result.error = "比较范围超出文件大小。";
            return result;
        }
        result.totalBytes = options.compareLength;
    }

    const std::size_t bufferSize = options.bufferSize == 0
        ? kDefaultBufferSize
        : options.bufferSize;
    const std::uint64_t progressInterval = options.progressIntervalBytes == 0
        ? kDefaultProgressInterval
        : options.progressIntervalBytes;
    const std::size_t sampleBytes = options.sampleBytes == 0
        ? kDefaultSampleBytes
        : options.sampleBytes;

    const std::uint64_t endA = options.startOffsetA
        + (options.compareLength == 0 ? remainA : options.compareLength);
    const std::uint64_t endB = options.startOffsetB
        + (options.compareLength == 0 ? remainB : options.compareLength);
    std::uint64_t positionA = options.startOffsetA;
    std::uint64_t positionB = options.startOffsetB;
    std::vector<unsigned char> bufferA;
    std::vector<unsigned char> bufferB;
    DifferenceRange currentRange;
    bool inRange = false;
    bool alignmentReady = true;
    std::uint64_t alignCooldownBytes = 0;
    std::size_t consecutiveAlignMisses = 0;
    bool coalesceAfterLimit = false;
    std::size_t equalRun = 0;
    std::uint64_t nextProgressAt = progressInterval;
    result.overviewBins.assign(CompareResult::kOverviewBinCount, 0);

    const auto markOverviewRange = [&](std::uint64_t offsetA,
                                       std::uint64_t lengthA,
                                       std::uint8_t level) {
        if (result.totalBytes == 0 || result.overviewBins.empty()) {
            return;
        }
        const std::size_t binCount = result.overviewBins.size();
        const std::uint64_t relStart = offsetA >= options.startOffsetA
            ? offsetA - options.startOffsetA : 0;
        if (relStart >= result.totalBytes) {
            result.overviewBins[binCount - 1] = (std::max)(result.overviewBins[binCount - 1], level);
            return;
        }
        const std::uint64_t span = lengthA == 0 ? 1 : lengthA;
        const std::uint64_t relEnd = (std::min)(result.totalBytes,
                                                relStart + (std::min)(span, result.totalBytes - relStart));
        const std::size_t b0 = static_cast<std::size_t>(
            static_cast<long double>(relStart) * binCount / result.totalBytes);
        const std::size_t b1 = static_cast<std::size_t>(
            static_cast<long double>(relEnd > 0 ? relEnd - 1 : 0) * binCount / result.totalBytes);
        const std::size_t hi = (std::min)(b1, binCount - 1);
        for (std::size_t b = (std::min)(b0, hi); b <= hi; ++b) {
            if (result.overviewBins[b] < level) {
                result.overviewBins[b] = level;
            }
        }
    };

    const auto updateBytesCompared = [&]() {
        const std::uint64_t consumedA = positionA - options.startOffsetA;
        const std::uint64_t consumedB = positionB - options.startOffsetB;
        result.bytesCompared = (std::min)(result.totalBytes,
                                            (std::max)(consumedA, consumedB));
    };

    const auto publishProgress = [&](bool force) {
        if (onProgress && (force || result.bytesCompared >= nextProgressAt)) {
            CompareProgress progress;
            copyProgress(result, inRange, &progress);
            onProgress(progress);
            nextProgressAt = result.bytesCompared + progressInterval;
        }
    };

    const auto closeRange = [&]() {
        if (!inRange) {
            return;
        }

        currentRange.length = (std::max)(currentRange.lengthA, currentRange.lengthB);
        markOverviewRange(currentRange.offsetA, currentRange.lengthA, 1);
        if (options.maxDifferences == 0 || result.differences.size() < options.maxDifferences) {
            result.differences.push_back(currentRange);
        }

        inRange = false;
        currentRange = DifferenceRange();

        if (options.maxDifferences > 0
            && result.differences.size() >= options.maxDifferences) {
            result.maxDifferencesReached = true;
            if (!options.stopAfterMaxDifferences) {
                coalesceAfterLimit = true;
            }
        }
    };

    std::uint64_t bufPosA = 0;
    std::size_t bufLenA = 0;
    std::uint64_t bufPosB = 0;
    std::size_t bufLenB = 0;

    while (positionA < endA && positionB < endB) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            result.error = "比较已取消。";
            publishProgress(true);
            return result;
        }

        const std::uint64_t remaining = (std::min)(endA - positionA, endB - positionB);
        if (coalesceAfterLimit) {
            if (!options.buildFullOverview) {
                positionA += remaining;
                positionB += remaining;
                updateBytesCompared();
                publishProgress(true);
                break;
            }
            // Fast bounded streaming sweep for full-file overview map (0%-100%)
            const std::uint64_t scanChunk = (std::min)(
                remaining,
                (std::min)(static_cast<std::uint64_t>(bufferSize), progressInterval));
            if (!readAt(fileA.get(), positionA, endA, static_cast<std::size_t>(scanChunk), &bufferA)
                || !readAt(fileB.get(), positionB, endB, static_cast<std::size_t>(scanChunk), &bufferB)) {
                result.error = "读取输入文件时发生错误";
                return result;
            }
            const std::size_t got = (std::min)(bufferA.size(), bufferB.size());
            result.readOperations += 2;
            if (got == 0) {
                break;
            }
            const std::size_t subStep = (std::max)(std::size_t(4096), got / 32);
            for (std::size_t off = 0; off < got; off += subStep) {
                const std::size_t len = (std::min)(subStep, got - off);
                if (std::memcmp(bufferA.data() + off, bufferB.data() + off, len) != 0) {
                    markOverviewRange(positionA + off, len, 2);
                }
            }
            positionA += got;
            positionB += got;
            updateBytesCompared();
            publishProgress(false);
            continue;
        }
        const std::uint64_t chunkLimit = (std::min)(
            static_cast<std::uint64_t>(bufferSize), progressInterval);
        const bool hasCachedA = bufLenA > 0 && positionA >= bufPosA
            && positionA < bufPosA + bufLenA;
        const bool hasCachedB = bufLenB > 0 && positionB >= bufPosB
            && positionB < bufPosB + bufLenB;
        if (!hasCachedA) {
            const std::size_t wantA = static_cast<std::size_t>(
                (std::min)(endA - positionA, chunkLimit));
            if (!readAt(fileA.get(), positionA, endA, wantA, &bufferA)) {
                result.error = "读取输入文件时发生错误";
                return result;
            }
            bufPosA = positionA;
            bufLenA = bufferA.size();
            ++result.readOperations;
        }
        if (!hasCachedB) {
            const std::size_t wantB = static_cast<std::size_t>(
                (std::min)(endB - positionB, chunkLimit));
            if (!readAt(fileB.get(), positionB, endB, wantB, &bufferB)) {
                result.error = "读取输入文件时发生错误";
                return result;
            }
            bufPosB = positionB;
            bufLenB = bufferB.size();
            ++result.readOperations;
        }
        result.peakBufferBytes = (std::max)(result.peakBufferBytes,
                                            static_cast<std::uint64_t>(bufferA.size() + bufferB.size()));
        const std::size_t offA = static_cast<std::size_t>(positionA - bufPosA);
        const std::size_t offB = static_cast<std::size_t>(positionB - bufPosB);
        const std::size_t want = static_cast<std::size_t>(
            (std::min)(remaining,
                       static_cast<std::uint64_t>((std::min)(bufLenA - offA, bufLenB - offB))));
        const unsigned char* sliceA = bufferA.data() + offA;
        const unsigned char* sliceB = bufferB.data() + offB;

        if (std::memcmp(sliceA, sliceB, want) == 0) {
            closeRange();
            positionA += want;
            positionB += want;
            equalRun = (std::min)(options.alignmentAnchorBytes,
                                  equalRun + want);
            if (equalRun >= options.alignmentAnchorBytes) {
                alignmentReady = true;
                alignCooldownBytes = 0;
                consecutiveAlignMisses = 0;
            }
            updateBytesCompared();
            publishProgress(false);
            if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
                break;
            }
            continue;
        }

        const std::size_t prefix = equalPrefixLength(sliceA, sliceB, want);
        if (prefix > 0) {
            closeRange();
            positionA += prefix;
            positionB += prefix;
            equalRun = (std::min)(options.alignmentAnchorBytes,
                                  equalRun + prefix);
            if (equalRun >= options.alignmentAnchorBytes) {
                alignmentReady = true;
                alignCooldownBytes = 0;
                consecutiveAlignMisses = 0;
            }
            updateBytesCompared();
            publishProgress(false);
            if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
                break;
            }
            continue;
        }

        if (!inRange && alignmentReady && alignCooldownBytes == 0
            && !detail::hasShortInPlaceResync(sliceA, sliceB, want, options.alignmentAnchorBytes)) {
            std::uint64_t skippedA = 0;
            std::uint64_t skippedB = 0;
            bool alignmentReadError = false;
            if (findAlignment(fileA.get(), fileB.get(), positionA, positionB,
                              endA, endB,
                              sliceA, bufLenA - offA, sliceB, bufLenB - offB,
                              options.alignmentWindow, options.alignmentAnchorBytes,
                              &skippedA, &skippedB, &alignmentReadError)) {
                currentRange = DifferenceRange();
                currentRange.offsetA = positionA;
                currentRange.offsetB = positionB;
                currentRange.lengthA = skippedA;
                currentRange.lengthB = skippedB;
                if (skippedA > 0) {
                    currentRange.sampleA = readSample(
                        fileA.get(), positionA, skippedA, sampleBytes);
                    positionA += skippedA;
                }
                if (skippedB > 0) {
                    currentRange.sampleB = readSample(
                        fileB.get(), positionB, skippedB, sampleBytes);
                    positionB += skippedB;
                }
                inRange = true;
                closeRange();
                equalRun = 0;
                alignCooldownBytes = 0;
                consecutiveAlignMisses = 0;
                updateBytesCompared();
                publishProgress(false);
                if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
                    break;
                }
                continue;
            }
            if (alignmentReadError) {
                result.error = "读取对齐窗口时发生错误";
                return result;
            }
            alignmentReady = false;
            const std::size_t shiftFactor = (std::min)(consecutiveAlignMisses, std::size_t(2));
            alignCooldownBytes = static_cast<std::uint64_t>(options.alignmentWindow) << shiftFactor;
            ++consecutiveAlignMisses;
        }

        std::size_t differentBytes = 0;
        while (differentBytes < want
               && sliceA[differentBytes] != sliceB[differentBytes]) {
            ++differentBytes;
        }
        if (!inRange) {
            currentRange = DifferenceRange();
            currentRange.offsetA = positionA;
            currentRange.offsetB = positionB;
            inRange = true;
        }
        currentRange.lengthA += differentBytes;
        currentRange.lengthB += differentBytes;
        appendSampleBytes(&currentRange.sampleA, sliceA, differentBytes, sampleBytes);
        appendSampleBytes(&currentRange.sampleB, sliceB, differentBytes, sampleBytes);
        positionA += differentBytes;
        positionB += differentBytes;
        if (alignCooldownBytes > differentBytes) {
            alignCooldownBytes -= differentBytes;
        } else {
            alignCooldownBytes = 0;
        }
        equalRun = 0;

        const std::size_t equalSuffix = equalPrefixLength(
            sliceA + differentBytes,
            sliceB + differentBytes,
            want - differentBytes);
        if (equalSuffix > 0) {
            closeRange();
            positionA += equalSuffix;
            positionB += equalSuffix;
            equalRun = (std::min)(options.alignmentAnchorBytes, equalSuffix);
            if (equalRun >= options.alignmentAnchorBytes) {
                alignmentReady = true;
                alignCooldownBytes = 0;
                consecutiveAlignMisses = 0;
            }
        }
        updateBytesCompared();
        publishProgress(false);
        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            break;
        }
    }

    closeRange();

    if (!(result.maxDifferencesReached && options.stopAfterMaxDifferences)
        && (positionA < endA || positionB < endB)) {
        const std::uint64_t extraA = endA - positionA;
        const std::uint64_t extraB = endB - positionB;
        if (options.maxDifferences == 0
            || result.differences.size() < options.maxDifferences) {
            DifferenceRange tailRange;
            tailRange.offsetA = positionA;
            tailRange.offsetB = positionB;
            tailRange.lengthA = extraA;
            tailRange.lengthB = extraB;
            tailRange.length = (std::max)(extraA, extraB);
            tailRange.sampleA = readSample(fileA.get(), positionA, extraA, sampleBytes);
            tailRange.sampleB = readSample(fileB.get(), positionB, extraB, sampleBytes);
            result.differences.push_back(tailRange);
        } else {
            result.maxDifferencesReached = true;
        }
        markOverviewRange(positionA, extraA, 2);
        positionA = endA;
        positionB = endB;
        updateBytesCompared();
    }

    result.equal = !result.sizeDifferent && result.differences.empty();
    result.ok = true;
    publishProgress(true);
    return result;
}

} // namespace bincompare
