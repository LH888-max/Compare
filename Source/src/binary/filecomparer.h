#ifndef FILECOMPARER_H
#define FILECOMPARER_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bincompare {

struct DifferenceRange {
    DifferenceRange();

    std::uint64_t offsetA;
    std::uint64_t offsetB;
    std::uint64_t length;
    std::uint64_t lengthA;
    std::uint64_t lengthB;
    std::vector<unsigned char> sampleA;
    std::vector<unsigned char> sampleB;
};

struct CompareOptions {
    CompareOptions();

    std::uint64_t startOffsetA;
    std::uint64_t startOffsetB;
    std::uint64_t compareLength;
    std::size_t bufferSize;
    std::uint64_t progressIntervalBytes;
    std::size_t maxDifferences;
    bool stopAfterMaxDifferences;
    std::size_t sampleBytes;
    std::size_t alignmentWindow;
    std::size_t alignmentAnchorBytes;
    bool buildFullOverview;
};

struct CompareProgress {
    CompareProgress();

    std::uint64_t totalBytes;
    std::uint64_t bytesCompared;
    std::uint64_t differencesFound;
};

struct CompareResult {
    CompareResult();

    bool ok;
    bool canceled;
    bool equal;
    bool sizeDifferent;
    bool maxDifferencesReached;
    std::string error;
    std::uint64_t sizeA;
    std::uint64_t sizeB;
    std::uint64_t totalBytes;
    std::uint64_t bytesCompared;
    std::uint64_t readOperations;
    std::uint64_t peakBufferBytes;
    std::vector<DifferenceRange> differences;
    static constexpr std::size_t kOverviewBinCount = 512;
    std::vector<std::uint8_t> overviewBins;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const CompareProgress&)> ProgressCallback;

CompareResult compareFiles(const std::string& pathA,
                           const std::string& pathB,
                           const CompareOptions& options = CompareOptions(),
                           CancelCallback shouldCancel = CancelCallback(),
                           ProgressCallback onProgress = ProgressCallback());

} // namespace bincompare

#endif // FILECOMPARER_H
