#include "filecomparer.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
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

namespace {

const std::size_t kDefaultBufferSize = 64u * 1024u * 1024u;
const std::uint64_t kDefaultProgressInterval = 64ull * 1024ull * 1024ull;
const std::size_t kDefaultMaxDifferences = 2000;
const std::size_t kDefaultSampleBytes = 64;
const std::size_t kDefaultAlignmentWindow = 64u * 1024u;
const std::size_t kAlignAnchorBytes = 32;
const std::size_t kAlignFailLimit = 4u;
const std::size_t kAlignShortLimit = 8u;
const std::size_t kAlignmentRangeSuppressionThreshold = 64u;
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

std::FILE* fileFromHandle(HANDLE handle, int flags, const char* mode)
{
    if (handle == INVALID_HANDLE_VALUE) {
        return 0;
    }

    const int descriptor = _open_osfhandle(reinterpret_cast<intptr_t>(handle), flags);
    if (descriptor < 0) {
        CloseHandle(handle);
        return 0;
    }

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

    HANDLE handle = CreateFileW(widePath.c_str(),
                                GENERIC_READ,
                                FILE_SHARE_READ,
                                0,
                                OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                                0);
    return fileFromHandle(handle, _O_RDONLY | _O_BINARY, "rb");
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

struct AlignmentCandidate {
    AlignmentCandidate()
        : found(false), shift(0), matched(0)
    {
    }

    bool found;
    std::size_t shift;
    std::size_t matched;
};

std::uint64_t rollingHash(const unsigned char* bytes, std::size_t length)
{
    std::uint64_t hash = 0;
    for (std::size_t i = 0; i < length; ++i) {
        hash = hash * 257ull + static_cast<std::uint64_t>(bytes[i]) + 1ull;
    }
    return hash;
}

AlignmentCandidate findUniqueAlignment(const std::vector<unsigned char>& shiftedSide,
                                       const std::vector<unsigned char>& fixedSide,
                                       std::size_t window,
                                       std::size_t anchorBytes)
{
    AlignmentCandidate candidate;
    if (anchorBytes == 0 || fixedSide.size() < anchorBytes
        || shiftedSide.size() <= anchorBytes) {
        return candidate;
    }

    const std::size_t maximumShift = (std::min)(
        window, shiftedSide.size() - anchorBytes);
    if (maximumShift == 0) {
        return candidate;
    }

    const std::uint64_t targetHash = rollingHash(fixedSide.data(), anchorBytes);
    const std::uint64_t base = 257ull;
    std::uint64_t highPower = 1;
    for (std::size_t i = 1; i < anchorBytes; ++i) highPower *= base;
    std::uint64_t windowHash = rollingHash(shiftedSide.data() + 1, anchorBytes);
    std::size_t matchShift = 0;
    for (std::size_t shift = 1; shift <= maximumShift; ++shift) {
        if (windowHash == targetHash
            && std::memcmp(shiftedSide.data() + shift, fixedSide.data(), anchorBytes) == 0) {
            if (matchShift != 0) return candidate;
            matchShift = shift;
        }
        if (shift < maximumShift) {
            windowHash -= (static_cast<std::uint64_t>(shiftedSide[shift]) + 1ull) * highPower;
            windowHash *= base;
            windowHash += static_cast<std::uint64_t>(shiftedSide[shift + anchorBytes]) + 1ull;
        }
    }
    if (matchShift == 0) return candidate;

    candidate.found = true;
    candidate.shift = matchShift;
    const std::size_t comparable = (std::min)(
        shiftedSide.size() - candidate.shift, fixedSide.size());
    while (candidate.matched < comparable
           && shiftedSide[candidate.shift + candidate.matched]
               == fixedSide[candidate.matched]) {
        ++candidate.matched;
    }
    return candidate;
}

bool findAlignment(std::FILE* fileA,
                   std::FILE* fileB,
                   std::uint64_t offsetA,
                   std::uint64_t offsetB,
                   std::uint64_t endA,
                   std::uint64_t endB,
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

    std::vector<unsigned char> lookaheadA;
    std::vector<unsigned char> lookaheadB;
    const std::size_t wanted = window + anchorBytes;
    if (!readAt(fileA, offsetA, endA, wanted, &lookaheadA)
        || !readAt(fileB, offsetB, endB, wanted, &lookaheadB)) {
        *readError = true;
        return false;
    }

    const AlignmentCandidate advanceA = findUniqueAlignment(
        lookaheadA, lookaheadB, window, anchorBytes);
    const AlignmentCandidate advanceB = findUniqueAlignment(
        lookaheadB, lookaheadA, window, anchorBytes);
    if (!advanceA.found && !advanceB.found) {
        return false;
    }
    if (advanceA.found && advanceB.found) {
        if (advanceA.matched == advanceB.matched
            && advanceA.shift == advanceB.shift) {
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
      alignmentAnchorBytes(kAlignAnchorBytes)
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
        result.error = "File A path is empty";
        return result;
    }
    if (pathB.empty()) {
        result.error = "File B path is empty";
        return result;
    }

    FileHandle fileA(openInputFile(pathA));
    if (!fileA.isOpen()) {
        result.error = "Cannot open file A";
        return result;
    }

    FileHandle fileB(openInputFile(pathB));
    if (!fileB.isOpen()) {
        result.error = "Cannot open file B";
        return result;
    }

    result.sizeA = getFileSize(fileA.get());
    result.sizeB = getFileSize(fileB.get());

    if (options.startOffsetA > result.sizeA) {
        result.error = "File A start offset exceeds file size";
        return result;
    }
    if (options.startOffsetB > result.sizeB) {
        result.error = "File B start offset exceeds file size";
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
            result.error = "Compare range exceeds file size";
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
    bool alignmentSuppressed = false;
    std::size_t alignmentFailureCount = 0;
    std::size_t alignmentShortAttemptCount = 0;
    std::size_t closedDifferenceRangeCount = 0;
    bool coalesceAfterLimit = false;
    std::size_t equalRun = 0;
    std::uint64_t nextProgressAt = progressInterval;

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
        if (options.maxDifferences == 0 || result.differences.size() < options.maxDifferences) {
            result.differences.push_back(currentRange);
        }

        inRange = false;
        currentRange = DifferenceRange();
        closedDifferenceRangeCount = (std::min)(
            kAlignmentRangeSuppressionThreshold,
            closedDifferenceRangeCount + 1u);
        if (closedDifferenceRangeCount >= kAlignmentRangeSuppressionThreshold) {
            alignmentSuppressed = true;
            alignmentReady = false;
        }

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
            result.error = "Canceled";
            publishProgress(true);
            return result;
        }

        const std::uint64_t remaining = (std::min)(endA - positionA, endB - positionB);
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

        if (coalesceAfterLimit) {
            positionA += want;
            positionB += want;
            updateBytesCompared();
            publishProgress(false);
            continue;
        }

        if (std::memcmp(sliceA, sliceB, want) == 0) {
            closeRange();
            positionA += want;
            positionB += want;
            equalRun = (std::min)(options.alignmentAnchorBytes,
                                  equalRun + want);
            if (!alignmentSuppressed && equalRun >= options.alignmentAnchorBytes) {
                alignmentReady = true;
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
            if (!alignmentSuppressed && equalRun >= options.alignmentAnchorBytes) {
                alignmentReady = true;
            }
            updateBytesCompared();
            publishProgress(false);
            if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
                break;
            }
            continue;
        }

        if (!inRange && alignmentReady && !alignmentSuppressed) {
            std::uint64_t skippedA = 0;
            std::uint64_t skippedB = 0;
            bool alignmentReadError = false;
            if (findAlignment(fileA.get(), fileB.get(), positionA, positionB,
                              endA, endB, options.alignmentWindow,
                              options.alignmentAnchorBytes, &skippedA, &skippedB,
                              &alignmentReadError)) {
                currentRange = DifferenceRange();
                currentRange.offsetA = positionA;
                currentRange.offsetB = positionB;
                currentRange.lengthA = skippedA;
                currentRange.lengthB = skippedB;
                if (skippedA > 0) {
                    currentRange.sampleA = readSample(
                        fileA.get(), positionA, skippedA, sampleBytes);
                    positionA += skippedA;
                } else {
                    currentRange.sampleB = readSample(
                        fileB.get(), positionB, skippedB, sampleBytes);
                    positionB += skippedB;
                }
                inRange = true;
                closeRange();
                equalRun = 0;
                alignmentFailureCount = 0;
                alignmentShortAttemptCount = (std::min)(
                    kAlignShortLimit,
                    alignmentShortAttemptCount + 1u);
                if (alignmentShortAttemptCount
                    >= kAlignShortLimit) {
                    alignmentSuppressed = true;
                    alignmentReady = false;
                }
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
            alignmentFailureCount = (std::min)(
                kAlignFailLimit,
                alignmentFailureCount + 1u);
            alignmentShortAttemptCount = (std::min)(
                kAlignShortLimit,
                alignmentShortAttemptCount + 1u);
            if (alignmentFailureCount >= kAlignFailLimit) {
                alignmentSuppressed = true;
            }
            if (alignmentShortAttemptCount
                >= kAlignShortLimit) {
                alignmentSuppressed = true;
            }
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
            if (!alignmentSuppressed && equalRun >= options.alignmentAnchorBytes) {
                alignmentReady = true;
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
