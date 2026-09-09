#include "demscanner.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>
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

namespace dem {

const unsigned char kSyncHeader[kSyncHeaderSize] = {
    0x77, 0xC5, 0xB4, 0x47, 0x41, 0xCA, 0x86, 0xEA, 0x2C, 0xDC
};

namespace {

const std::size_t kDefaultBufferSize = 64u * 1024u * 1024u;
const std::size_t kDefaultOutputBufferSize = 64u * 1024u * 1024u;
const std::uint64_t kDefaultProgressInterval = 256ull * 1024ull * 1024ull;
const std::size_t kNotFound = static_cast<std::size_t>(-1);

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
struct FileIdentity {
    DWORD volumeSerialNumber;
    DWORD fileIndexHigh;
    DWORD fileIndexLow;
};

std::wstring utf8ToWide(const std::string& text)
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
    const std::wstring widePath = utf8ToWide(path);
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

std::FILE* openOutputFile(const std::string& path)
{
    const std::wstring widePath = utf8ToWide(path);
    if (widePath.empty()) {
        return 0;
    }

    HANDLE handle = CreateFileW(widePath.c_str(),
                                GENERIC_WRITE,
                                0,
                                0,
                                CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                                0);
    return fileFromHandle(handle, _O_WRONLY | _O_BINARY, "wb");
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

bool getFileIdentity(HANDLE file, FileIdentity* identity)
{
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(file, &info)) {
        return false;
    }

    identity->volumeSerialNumber = info.dwVolumeSerialNumber;
    identity->fileIndexHigh = info.nFileIndexHigh;
    identity->fileIndexLow = info.nFileIndexLow;
    return true;
}

bool getOpenFileIdentity(std::FILE* file, FileIdentity* identity)
{
    const int descriptor = _fileno(file);
    if (descriptor < 0) {
        return false;
    }

    const intptr_t osHandle = _get_osfhandle(descriptor);
    if (osHandle == -1) {
        return false;
    }

    return getFileIdentity(reinterpret_cast<HANDLE>(osHandle), identity);
}

bool getExistingPathIdentity(const std::string& path, FileIdentity* identity)
{
    const std::wstring widePath = utf8ToWide(path);
    if (widePath.empty()) {
        return false;
    }

    HANDLE file = CreateFileW(widePath.c_str(),
                              FILE_READ_ATTRIBUTES,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              0,
                              OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL,
                              0);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    const bool ok = getFileIdentity(file, identity);
    CloseHandle(file);
    return ok;
}

bool sameIdentity(const FileIdentity& left, const FileIdentity& right)
{
    return left.volumeSerialNumber == right.volumeSerialNumber
        && left.fileIndexHigh == right.fileIndexHigh
        && left.fileIndexLow == right.fileIndexLow;
}

bool outputAlreadyPointsToInput(std::FILE* input, const std::string& outputPath)
{
    FileIdentity inputIdentity;
    FileIdentity outputIdentity;
    return getOpenFileIdentity(input, &inputIdentity)
        && getExistingPathIdentity(outputPath, &outputIdentity)
        && sameIdentity(inputIdentity, outputIdentity);
}
#else
std::FILE* openInputFile(const std::string& path)
{
    return std::fopen(path.c_str(), "rb");
}

std::FILE* openOutputFile(const std::string& path)
{
    return std::fopen(path.c_str(), "wb");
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

bool outputAlreadyPointsToInput(std::FILE*, const std::string&)
{
    return false;
}
#endif

std::string normalizePathForCompare(const std::string& path)
{
    std::string normalized = path;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    for (std::size_t i = 0; i < normalized.size(); ++i) {
        normalized[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(normalized[i])));
    }
    return normalized;
}

bool addOverflows(std::uint64_t left, std::uint64_t right, std::uint64_t* value)
{
    *value = left + right;
    return *value < left;
}

bool toSize(std::uint64_t value, std::size_t* result)
{
    if (value > static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        return false;
    }
    *result = static_cast<std::size_t>(value);
    return true;
}

std::size_t findPattern(const std::vector<unsigned char>& buffer,
                        std::size_t start,
                        const std::vector<unsigned char>& pattern)
{
    if (pattern.empty() || buffer.size() < pattern.size() || start > buffer.size() - pattern.size()) {
        return kNotFound;
    }

    const unsigned char* base = buffer.data();
    std::size_t index = start;
    const std::size_t last = buffer.size() - pattern.size();

    while (index <= last) {
        const void* found = std::memchr(base + index, pattern[0], last - index + 1);
        if (found == 0) {
            return kNotFound;
        }

        index = static_cast<const unsigned char*>(found) - base;
        if (std::memcmp(base + index, pattern.data(), pattern.size()) == 0) {
            return index;
        }
        ++index;
    }

    return kNotFound;
}

std::string validateRule(const ExtractRule& rule)
{
    if (rule.extractLength == 0) {
        return "Extract length must be greater than 0";
    }

    std::uint64_t extractEnd = 0;
    if (addOverflows(rule.extractOffset, rule.extractLength, &extractEnd)) {
        return "Extract range is too large";
    }

    if (rule.mode == ExtractModeSearchSync || rule.mode == ExtractModeFixedFrameWithSync) {
        if (rule.syncHeader.empty()) {
            return "Sync header is empty";
        }

        std::uint64_t syncEnd = 0;
        if (addOverflows(rule.syncOffset, static_cast<std::uint64_t>(rule.syncHeader.size()), &syncEnd)) {
            return "Sync header range is too large";
        }

        if (rule.mode == ExtractModeFixedFrameWithSync && syncEnd > rule.frameLength) {
            return "Sync header range exceeds frame length";
        }
    }

    if (rule.mode == ExtractModeFixedFrameWithSync || rule.mode == ExtractModeFixedFrameNoSync) {
        if (rule.frameLength == 0) {
            return "Frame length must be greater than 0";
        }
        if (extractEnd > rule.frameLength) {
            return "Extract range exceeds frame length";
        }
    } else if (rule.mode != ExtractModeSearchSync) {
        return "Invalid extract mode";
    }

    std::size_t unused = 0;
    std::uint64_t required = extractEnd;
    if (rule.mode != ExtractModeFixedFrameNoSync) {
        std::uint64_t syncEnd = 0;
        if (addOverflows(rule.syncOffset, static_cast<std::uint64_t>(rule.syncHeader.size()), &syncEnd)) {
            return "Sync header range is too large";
        }
        required = (std::max)(extractEnd, syncEnd);
    }
    if (!toSize(required, &unused) || !toSize(rule.extractLength, &unused)) {
        return "Configured ranges are too large for this build";
    }

    return std::string();
}

void copyResultProgress(const ExtractResult& result, ExtractProgress* progress)
{
    progress->totalBytes = result.totalBytes;
    progress->bytesScanned = result.bytesScanned;
    progress->framesExtracted = result.framesExtracted;
    progress->bytesWritten = result.bytesWritten;
}

} // namespace

ExtractRule::ExtractRule()
    : mode(ExtractModeSearchSync),
      startOffset(0),
      frameLength(0),
      syncOffset(0),
      syncHeader(kSyncHeader, kSyncHeader + kSyncHeaderSize),
      extractOffset(kProtocolHeaderSize),
      extractLength(kDemPayloadSize)
{
}

ExtractOptions::ExtractOptions()
    : bufferSize(kDefaultBufferSize),
      outputBufferSize(kDefaultOutputBufferSize),
      progressIntervalBytes(kDefaultProgressInterval)
{
}

ExtractProgress::ExtractProgress()
    : totalBytes(0),
      bytesScanned(0),
      framesExtracted(0),
      bytesWritten(0)
{
}

ExtractResult::ExtractResult()
    : ok(false),
      canceled(false),
      totalBytes(0),
      bytesScanned(0),
      framesExtracted(0),
      bytesWritten(0)
{
}

ExtractResult extractData(const std::string& inputPath,
                          const std::string& outputPath,
                          const ExtractRule& rule,
                          const ExtractOptions& options,
                          CancelCallback shouldCancel,
                          ProgressCallback onProgress)
{
    ExtractResult result;

    if (inputPath.empty()) {
        result.error = "Input path is empty";
        return result;
    }
    if (outputPath.empty()) {
        result.error = "Output path is empty";
        return result;
    }
    if (normalizePathForCompare(inputPath) == normalizePathForCompare(outputPath)) {
        result.error = "Input and output paths must be different";
        return result;
    }

    const std::string ruleError = validateRule(rule);
    if (!ruleError.empty()) {
        result.error = ruleError;
        return result;
    }

    FileHandle input(openInputFile(inputPath));
    if (!input.isOpen()) {
        result.error = "Cannot open input file";
        return result;
    }

    result.totalBytes = getFileSize(input.get());

    if (rule.startOffset > result.totalBytes) {
        result.error = "Start offset exceeds input file size";
        return result;
    }

    if (outputAlreadyPointsToInput(input.get(), outputPath)) {
        result.error = "Input and output paths point to the same file";
        return result;
    }

    std::vector<char> outputStreamBuffer;
    FileHandle output(openOutputFile(outputPath));
    if (!output.isOpen()) {
        result.error = "Cannot open output file";
        return result;
    }

    const std::size_t outputBufferSize = options.outputBufferSize == 0
        ? kDefaultOutputBufferSize
        : options.outputBufferSize;

    outputStreamBuffer.resize(outputBufferSize);
    std::setvbuf(output.get(), outputStreamBuffer.data(), _IOFBF, outputStreamBuffer.size());

    if (!seekFile(input.get(), rule.startOffset)) {
        result.error = "Cannot seek to start offset";
        return result;
    }

    const std::size_t chunkSize = options.bufferSize == 0 ? kDefaultBufferSize : options.bufferSize;
    const std::uint64_t progressInterval = options.progressIntervalBytes == 0
        ? kDefaultProgressInterval
        : options.progressIntervalBytes;

    std::uint64_t extractEnd = 0;
    addOverflows(rule.extractOffset, rule.extractLength, &extractEnd);

    std::uint64_t syncEnd = 0;
    if (rule.mode != ExtractModeFixedFrameNoSync) {
        addOverflows(rule.syncOffset, static_cast<std::uint64_t>(rule.syncHeader.size()), &syncEnd);
    }

    const std::uint64_t required64 = rule.mode == ExtractModeFixedFrameNoSync
        ? extractEnd
        : (std::max)(extractEnd, syncEnd);

    std::size_t requiredBytes = 0;
    std::size_t extractOffsetSize = 0;
    std::size_t extractLengthSize = 0;
    std::size_t syncOffsetSize = 0;
    std::size_t retainBytes = 0;

    toSize(required64, &requiredBytes);
    toSize(rule.extractOffset, &extractOffsetSize);
    toSize(rule.extractLength, &extractLengthSize);
    if (rule.mode != ExtractModeFixedFrameNoSync) {
        toSize(rule.syncOffset, &syncOffsetSize);
        if (syncEnd > 0) {
            toSize(syncEnd - 1, &retainBytes);
        }
    }

    std::vector<unsigned char> buffer;
    const std::size_t reserveExtra = (std::max)(requiredBytes, retainBytes);
    if (reserveExtra < (std::numeric_limits<std::size_t>::max)() - chunkSize) {
        buffer.reserve(chunkSize + reserveExtra);
    }

    bool eof = false;
    std::uint64_t bufferFileOffset = rule.startOffset;
    std::size_t scanPos = 0;
    result.bytesScanned = rule.startOffset;
    std::uint64_t nextProgressAt = result.bytesScanned + progressInterval;

    const auto publishProgress = [&](std::uint64_t scanned, bool force) {
        if (scanned > result.totalBytes && result.totalBytes != 0) {
            scanned = result.totalBytes;
        }
        if (scanned > result.bytesScanned) {
            result.bytesScanned = scanned;
        }
        if (onProgress && (force || result.bytesScanned >= nextProgressAt)) {
            ExtractProgress progress;
            copyResultProgress(result, &progress);
            onProgress(progress);
            nextProgressAt = result.bytesScanned + progressInterval;
        }
    };

    const auto readMore = [&]() -> bool {
        if (eof) {
            return true;
        }

        const std::size_t oldSize = buffer.size();
        buffer.resize(oldSize + chunkSize);

        const std::size_t got = std::fread(buffer.data() + oldSize, 1, chunkSize, input.get());
        buffer.resize(oldSize + got);

        if (got < chunkSize && std::ferror(input.get())) {
            result.error = "Error while reading input file";
            return false;
        }
        if (got < chunkSize) {
            eof = true;
        }
        return true;
    };

    if (!readMore()) {
        return result;
    }

    if (rule.mode == ExtractModeFixedFrameWithSync || rule.mode == ExtractModeFixedFrameNoSync) {
        while (true) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                result.error = "Canceled";
                publishProgress(bufferFileOffset + scanPos, true);
                return result;
            }

            if (buffer.empty()) {
                if (eof) {
                    break;
                }
                if (!readMore()) {
                    return result;
                }
                continue;
            }

            if (buffer.size() - scanPos < requiredBytes) {
                if (eof) {
                    publishProgress(result.totalBytes, true);
                    buffer.clear();
                    break;
                }

                if (scanPos > 0) {
                    buffer.erase(buffer.begin(), buffer.begin() + scanPos);
                    bufferFileOffset += scanPos;
                    publishProgress(bufferFileOffset, false);
                    scanPos = 0;
                }

                if (!readMore()) {
                    return result;
                }
                continue;
            }

            bool extractFrame = true;
            if (rule.mode == ExtractModeFixedFrameWithSync) {
                extractFrame = std::memcmp(buffer.data() + scanPos + syncOffsetSize,
                                           rule.syncHeader.data(),
                                           rule.syncHeader.size()) == 0;
            }

            if (extractFrame) {
                const std::size_t written = std::fwrite(buffer.data() + scanPos + extractOffsetSize,
                                                       1,
                                                       extractLengthSize,
                                                       output.get());
                if (written != extractLengthSize) {
                    result.error = "Error while writing output file";
                    return result;
                }

                ++result.framesExtracted;
                result.bytesWritten += rule.extractLength;
            }

            const std::uint64_t frameStart = bufferFileOffset + scanPos;
            std::uint64_t nextFrame = 0;
            if (addOverflows(frameStart, rule.frameLength, &nextFrame)) {
                result.error = "Frame offset overflow";
                return result;
            }

            publishProgress(nextFrame, false);

            const std::uint64_t bufferEnd = bufferFileOffset + buffer.size();
            if (nextFrame <= bufferEnd) {
                scanPos = static_cast<std::size_t>(nextFrame - bufferFileOffset);
            } else {
                if (result.totalBytes > 0 && nextFrame >= result.totalBytes) {
                    buffer.clear();
                    bufferFileOffset = result.totalBytes;
                    scanPos = 0;
                    break;
                }
                if (!seekFile(input.get(), nextFrame)) {
                    result.error = "Cannot seek to next frame";
                    return result;
                }
                buffer.clear();
                bufferFileOffset = nextFrame;
                scanPos = 0;
                eof = false;
            }

            if (scanPos > chunkSize || scanPos == buffer.size()) {
                buffer.erase(buffer.begin(), buffer.begin() + scanPos);
                bufferFileOffset += scanPos;
                scanPos = 0;
            }
        }
    } else {
        while (true) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                result.error = "Canceled";
                publishProgress(bufferFileOffset + scanPos, true);
                return result;
            }

            if (buffer.empty()) {
                if (eof) {
                    break;
                }
                if (!readMore()) {
                    return result;
                }
                continue;
            }

            const std::size_t found = findPattern(buffer, scanPos, rule.syncHeader);
            if (found == kNotFound) {
                if (eof) {
                    publishProgress(result.totalBytes, true);
                    buffer.clear();
                    break;
                }

                const std::size_t keepBytes = (std::min)(buffer.size(), retainBytes);
                const std::size_t keepFrom = buffer.size() - keepBytes;

                if (keepFrom > 0) {
                    buffer.erase(buffer.begin(), buffer.begin() + keepFrom);
                    bufferFileOffset += keepFrom;
                    scanPos = 0;
                    publishProgress(bufferFileOffset, false);
                }

                if (!readMore()) {
                    return result;
                }
                continue;
            }

            const std::uint64_t foundAbsolute = bufferFileOffset + found;
            if (foundAbsolute < rule.syncOffset) {
                scanPos = found + 1;
                continue;
            }

            const std::uint64_t frameStartAbsolute = foundAbsolute - rule.syncOffset;
            if (frameStartAbsolute < rule.startOffset || frameStartAbsolute < bufferFileOffset) {
                scanPos = found + 1;
                continue;
            }

            const std::size_t frameStart = static_cast<std::size_t>(frameStartAbsolute - bufferFileOffset);
            if (buffer.size() - frameStart < requiredBytes) {
                if (eof) {
                    publishProgress(result.totalBytes, true);
                    buffer.clear();
                    break;
                }

                if (frameStart > 0) {
                    buffer.erase(buffer.begin(), buffer.begin() + frameStart);
                    bufferFileOffset += frameStart;
                    scanPos = syncOffsetSize;
                    publishProgress(bufferFileOffset, false);
                }

                if (!readMore()) {
                    return result;
                }
                continue;
            }

            const std::size_t written = std::fwrite(buffer.data() + frameStart + extractOffsetSize,
                                                   1,
                                                   extractLengthSize,
                                                   output.get());
            if (written != extractLengthSize) {
                result.error = "Error while writing output file";
                return result;
            }

            ++result.framesExtracted;
            result.bytesWritten += rule.extractLength;

            scanPos = frameStart + requiredBytes;
            publishProgress(bufferFileOffset + scanPos, false);

            if (scanPos > chunkSize || scanPos == buffer.size()) {
                buffer.erase(buffer.begin(), buffer.begin() + scanPos);
                bufferFileOffset += scanPos;
                scanPos = 0;
            }
        }
    }

    if (std::fflush(output.get()) != 0) {
        result.error = "Error while flushing output file";
        return result;
    }

    publishProgress(result.totalBytes, true);
    result.ok = true;
    return result;
}

ExtractResult extractDem(const std::string& inputPath,
                         const std::string& outputPath,
                         const ExtractOptions& options,
                         CancelCallback shouldCancel,
                         ProgressCallback onProgress)
{
    return extractData(inputPath, outputPath, ExtractRule(), options, shouldCancel, onProgress);
}

} // namespace dem
