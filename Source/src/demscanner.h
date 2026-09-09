#ifndef DEMSCANNER_H
#define DEMSCANNER_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace dem {

const std::size_t kSyncHeaderSize = 10;
const std::size_t kProtocolHeaderSize = 96;
const std::size_t kDemPayloadSize = 4096;
const std::size_t kFrameDataSize = kProtocolHeaderSize + kDemPayloadSize;

extern const unsigned char kSyncHeader[kSyncHeaderSize];

enum ExtractMode {
    ExtractModeSearchSync = 0,
    ExtractModeFixedFrameWithSync = 1,
    ExtractModeFixedFrameNoSync = 2
};

struct ExtractRule {
    ExtractRule();

    ExtractMode mode;
    std::uint64_t startOffset;
    std::uint64_t frameLength;
    std::uint64_t syncOffset;
    std::vector<unsigned char> syncHeader;
    std::uint64_t extractOffset;
    std::uint64_t extractLength;
};

struct ExtractOptions {
    ExtractOptions();

    std::size_t bufferSize;
    std::size_t outputBufferSize;
    std::uint64_t progressIntervalBytes;
};

struct ExtractProgress {
    ExtractProgress();

    std::uint64_t totalBytes;
    std::uint64_t bytesScanned;
    std::uint64_t framesExtracted;
    std::uint64_t bytesWritten;
};

struct ExtractResult {
    ExtractResult();

    bool ok;
    bool canceled;
    std::string error;
    std::uint64_t totalBytes;
    std::uint64_t bytesScanned;
    std::uint64_t framesExtracted;
    std::uint64_t bytesWritten;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const ExtractProgress&)> ProgressCallback;

ExtractResult extractData(const std::string& inputPath,
                          const std::string& outputPath,
                          const ExtractRule& rule,
                          const ExtractOptions& options = ExtractOptions(),
                          CancelCallback shouldCancel = CancelCallback(),
                          ProgressCallback onProgress = ProgressCallback());

ExtractResult extractDem(const std::string& inputPath,
                         const std::string& outputPath,
                         const ExtractOptions& options = ExtractOptions(),
                         CancelCallback shouldCancel = CancelCallback(),
                         ProgressCallback onProgress = ProgressCallback());

} // namespace dem

#endif // DEMSCANNER_H
