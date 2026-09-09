#include "demscanner.h"

#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

std::vector<unsigned char> makePayload(unsigned char seed)
{
    std::vector<unsigned char> payload(dem::kDemPayloadSize);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<unsigned char>((seed + i) & 0xff);
    }
    return payload;
}

std::vector<unsigned char> makeFrame(const std::vector<unsigned char>& payload)
{
    std::vector<unsigned char> frame;
    frame.insert(frame.end(), dem::kSyncHeader, dem::kSyncHeader + dem::kSyncHeaderSize);
    frame.resize(dem::kProtocolHeaderSize, 0xaa);
    frame.insert(frame.end(), payload.begin(), payload.end());
    return frame;
}

void writeFile(const std::string& path, const std::vector<unsigned char>& data)
{
    std::ofstream out(path.c_str(), std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

std::vector<unsigned char> readFile(const std::string& path)
{
    std::ifstream in(path.c_str(), std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(in)),
                                      std::istreambuf_iterator<char>());
}

std::string tempPath(const char* name)
{
    return std::string("test_") + name + ".bin";
}

void removeFile(const std::string& path)
{
    std::remove(path.c_str());
}

void requireTrue(bool value, const char* message)
{
    if (!value) {
        std::cerr << "FAIL: " << message << std::endl;
        std::exit(1);
    }
}

void requireEqual(const std::vector<unsigned char>& actual,
                  const std::vector<unsigned char>& expected,
                  const char* message)
{
    if (actual != expected) {
        std::cerr << "FAIL: " << message
                  << " expected " << expected.size()
                  << " bytes, got " << actual.size() << " bytes" << std::endl;
        std::exit(1);
    }
}

void testExtractsSingleFramePayload()
{
    const std::string input = tempPath("single_input");
    const std::string output = tempPath("single_output");
    const std::vector<unsigned char> payload = makePayload(3);

    std::vector<unsigned char> data(7, 0x11);
    const std::vector<unsigned char> frame = makeFrame(payload);
    data.insert(data.end(), frame.begin(), frame.end());
    data.insert(data.end(), 100, 0x55);

    writeFile(input, data);

    dem::ExtractOptions options;
    options.bufferSize = 128;
    const dem::ExtractResult result = dem::extractDem(input, output, options);

    requireTrue(result.ok, "single frame extraction should succeed");
    requireTrue(result.framesExtracted == 1, "single frame count should be 1");
    requireEqual(readFile(output), payload, "single frame payload should match");

    removeFile(input);
    removeFile(output);
}

void testMergesFramesAndSkipsSyncInsidePayload()
{
    const std::string input = tempPath("multi_input");
    const std::string output = tempPath("multi_output");
    std::vector<unsigned char> payload1 = makePayload(10);
    const std::vector<unsigned char> payload2 = makePayload(90);

    for (std::size_t i = 0; i < dem::kSyncHeaderSize; ++i) {
        payload1[200 + i] = dem::kSyncHeader[i];
    }

    const std::vector<unsigned char> frame1 = makeFrame(payload1);
    const std::vector<unsigned char> frame2 = makeFrame(payload2);

    std::vector<unsigned char> data;
    data.insert(data.end(), frame1.begin(), frame1.end());
    data.insert(data.end(), 1333, 0x00);
    data.insert(data.end(), frame2.begin(), frame2.end());

    writeFile(input, data);

    dem::ExtractOptions options;
    options.bufferSize = 257;
    const dem::ExtractResult result = dem::extractDem(input, output, options);

    std::vector<unsigned char> expected = payload1;
    expected.insert(expected.end(), payload2.begin(), payload2.end());

    requireTrue(result.ok, "multi-frame extraction should succeed");
    requireTrue(result.framesExtracted == 2, "multi-frame count should be 2");
    requireEqual(readFile(output), expected, "merged payload should skip sync inside DEM");

    removeFile(input);
    removeFile(output);
}

void testFindsSyncAcrossBufferBoundary()
{
    const std::string input = tempPath("split_input");
    const std::string output = tempPath("split_output");
    const std::vector<unsigned char> payload = makePayload(40);

    std::vector<unsigned char> data(13, 0x66);
    const std::vector<unsigned char> frame = makeFrame(payload);
    data.insert(data.end(), frame.begin(), frame.end());

    writeFile(input, data);

    dem::ExtractOptions options;
    options.bufferSize = 17;
    const dem::ExtractResult result = dem::extractDem(input, output, options);

    requireTrue(result.ok, "split sync extraction should succeed");
    requireTrue(result.framesExtracted == 1, "split sync frame count should be 1");
    requireEqual(readFile(output), payload, "split sync payload should match");

    removeFile(input);
    removeFile(output);
}

void testIgnoresIncompleteTrailingFrame()
{
    const std::string input = tempPath("incomplete_input");
    const std::string output = tempPath("incomplete_output");
    const std::vector<unsigned char> payload = makePayload(70);

    std::vector<unsigned char> data;
    const std::vector<unsigned char> frame = makeFrame(payload);
    data.insert(data.end(), frame.begin(), frame.end());
    data.insert(data.end(), 200, 0x22);
    data.insert(data.end(), dem::kSyncHeader, dem::kSyncHeader + dem::kSyncHeaderSize);
    data.insert(data.end(), 100, 0x99);

    writeFile(input, data);

    dem::ExtractOptions options;
    options.bufferSize = 64;
    const dem::ExtractResult result = dem::extractDem(input, output, options);

    requireTrue(result.ok, "incomplete trailing frame should not make extraction fail");
    requireTrue(result.framesExtracted == 1, "only complete frame should be extracted");
    requireEqual(readFile(output), payload, "incomplete trailing frame should be ignored");

    removeFile(input);
    removeFile(output);
}

void testRejectsSameFileThroughRelativeAlias()
{
    const std::string input = tempPath("same_file_alias");
    const std::string output = std::string(".\\") + input;
    const std::vector<unsigned char> payload = makePayload(11);
    const std::vector<unsigned char> frame = makeFrame(payload);

    writeFile(input, frame);

    dem::ExtractOptions options;
    options.bufferSize = 64;
    const dem::ExtractResult result = dem::extractDem(input, output, options);

    requireTrue(!result.ok, "same file through relative alias should be rejected");
    requireTrue(readFile(input) == frame, "same file rejection should not truncate input");

    removeFile(input);
}

void testFixedFrameWithoutSyncExtractsEveryFrame()
{
    const std::string input = tempPath("fixed_no_sync_input");
    const std::string output = tempPath("fixed_no_sync_output");

    std::vector<unsigned char> data(5, 0x99);
    std::vector<unsigned char> expected;
    for (unsigned char frameIndex = 0; frameIndex < 3; ++frameIndex) {
        std::vector<unsigned char> frame(16, static_cast<unsigned char>(0x10 + frameIndex));
        frame[4] = static_cast<unsigned char>(0x80 + frameIndex);
        frame[5] = static_cast<unsigned char>(0x90 + frameIndex);
        frame[6] = static_cast<unsigned char>(0xa0 + frameIndex);
        data.insert(data.end(), frame.begin(), frame.end());
        expected.insert(expected.end(), frame.begin() + 4, frame.begin() + 7);
    }
    data.insert(data.end(), 6, 0xee);

    writeFile(input, data);

    dem::ExtractRule rule;
    rule.mode = dem::ExtractModeFixedFrameNoSync;
    rule.startOffset = 5;
    rule.frameLength = 16;
    rule.extractOffset = 4;
    rule.extractLength = 3;

    dem::ExtractOptions options;
    options.bufferSize = 11;
    const dem::ExtractResult result = dem::extractData(input, output, rule, options);

    requireTrue(result.ok, "fixed frame without sync should succeed");
    requireTrue(result.framesExtracted == 3, "fixed frame without sync count should be 3");
    requireEqual(readFile(output), expected, "fixed frame without sync payload should match");

    removeFile(input);
    removeFile(output);
}

void testFixedFrameWithSyncSkipsMismatchedFrame()
{
    const std::string input = tempPath("fixed_sync_input");
    const std::string output = tempPath("fixed_sync_output");
    const unsigned char sync[] = {0xde, 0xad, 0xbe};

    std::vector<unsigned char> data(3, 0x44);
    std::vector<unsigned char> expected;
    for (unsigned char frameIndex = 0; frameIndex < 3; ++frameIndex) {
        std::vector<unsigned char> frame(20, static_cast<unsigned char>(0x20 + frameIndex));
        if (frameIndex != 1) {
            frame[2] = sync[0];
            frame[3] = sync[1];
            frame[4] = sync[2];
            expected.insert(expected.end(), frame.begin() + 9, frame.begin() + 13);
        }
        data.insert(data.end(), frame.begin(), frame.end());
    }

    writeFile(input, data);

    dem::ExtractRule rule;
    rule.mode = dem::ExtractModeFixedFrameWithSync;
    rule.startOffset = 3;
    rule.frameLength = 20;
    rule.syncOffset = 2;
    rule.syncHeader.assign(sync, sync + 3);
    rule.extractOffset = 9;
    rule.extractLength = 4;

    dem::ExtractOptions options;
    options.bufferSize = 13;
    const dem::ExtractResult result = dem::extractData(input, output, rule, options);

    requireTrue(result.ok, "fixed frame with sync should succeed");
    requireTrue(result.framesExtracted == 2, "fixed frame with sync should skip bad frame");
    requireEqual(readFile(output), expected, "fixed frame with sync payload should match");

    removeFile(input);
    removeFile(output);
}

void testSearchSyncUsesSyncOffsetAndStartOffset()
{
    const std::string input = tempPath("search_sync_offset_input");
    const std::string output = tempPath("search_sync_offset_output");
    const unsigned char sync[] = {0x12, 0x34, 0x56};

    std::vector<unsigned char> data(5, 0x00);
    std::vector<unsigned char> expected;
    for (unsigned char frameIndex = 0; frameIndex < 2; ++frameIndex) {
        data.insert(data.end(), 7, 0x77);

        std::vector<unsigned char> frame(10, 0xaa);
        frame[4] = sync[0];
        frame[5] = sync[1];
        frame[6] = sync[2];
        frame.push_back(static_cast<unsigned char>(0x30 + frameIndex));
        frame.push_back(static_cast<unsigned char>(0x40 + frameIndex));
        frame.push_back(static_cast<unsigned char>(0x50 + frameIndex));
        frame.push_back(static_cast<unsigned char>(0x60 + frameIndex));

        data.insert(data.end(), frame.begin(), frame.end());
        expected.insert(expected.end(), frame.begin() + 10, frame.end());
    }

    writeFile(input, data);

    dem::ExtractRule rule;
    rule.mode = dem::ExtractModeSearchSync;
    rule.startOffset = 5;
    rule.syncOffset = 4;
    rule.syncHeader.assign(sync, sync + 3);
    rule.extractOffset = 10;
    rule.extractLength = 4;

    dem::ExtractOptions options;
    options.bufferSize = 9;
    const dem::ExtractResult result = dem::extractData(input, output, rule, options);

    requireTrue(result.ok, "search sync with offset should succeed");
    requireTrue(result.framesExtracted == 2, "search sync with offset count should be 2");
    requireEqual(readFile(output), expected, "search sync with offset payload should match");

    removeFile(input);
    removeFile(output);
}

void runBenchmarkIfRequested()
{
    const char* benchMbText = std::getenv("DEM_BENCH_MB");
    if (!benchMbText) {
        return;
    }

    const unsigned long benchMb = std::strtoul(benchMbText, 0, 10);
    if (benchMb == 0) {
        return;
    }

    const std::string input = tempPath("benchmark_input");
    const std::string output = tempPath("benchmark_output");
    const std::vector<unsigned char> payload = makePayload(123);
    const std::vector<unsigned char> frame = makeFrame(payload);
    const std::vector<unsigned char> filler(1536, 0x00);
    const std::uint64_t targetBytes = static_cast<std::uint64_t>(benchMb) * 1024ull * 1024ull;

    std::ofstream out(input.c_str(), std::ios::binary);
    std::uint64_t written = 0;
    while (written < targetBytes) {
        out.write(reinterpret_cast<const char*>(frame.data()), static_cast<std::streamsize>(frame.size()));
        out.write(reinterpret_cast<const char*>(filler.data()), static_cast<std::streamsize>(filler.size()));
        written += static_cast<std::uint64_t>(frame.size() + filler.size());
    }
    out.close();

    dem::ExtractOptions options;
    unsigned long bufferMb = 64;
    const char* bufferMbText = std::getenv("DEM_BENCH_BUFFER_MB");
    if (bufferMbText) {
        const unsigned long parsed = std::strtoul(bufferMbText, 0, 10);
        if (parsed > 0) {
            bufferMb = parsed;
        }
    }
    options.bufferSize = static_cast<std::size_t>(bufferMb) * 1024u * 1024u;
    options.outputBufferSize = options.bufferSize;
    options.progressIntervalBytes = 1024ull * 1024ull * 1024ull;

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    const dem::ExtractResult result = dem::extractDem(input, output, options);
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();

    requireTrue(result.ok, "benchmark extraction should succeed");

    const double seconds = std::chrono::duration<double>(end - start).count();
    const double scannedMb = result.totalBytes / 1024.0 / 1024.0;
    const double speed = scannedMb / seconds;

    std::cout << "Benchmark scanned " << scannedMb << " MB in "
              << seconds << " s, speed " << speed << " MB/s, frames "
              << result.framesExtracted << ", buffer " << bufferMb << " MB" << std::endl;

    removeFile(input);
    removeFile(output);
}

}

int main()
{
    requireTrue(dem::kProtocolHeaderSize == 96, "protocol header size should be 96");
    testExtractsSingleFramePayload();
    testMergesFramesAndSkipsSyncInsidePayload();
    testFindsSyncAcrossBufferBoundary();
    testIgnoresIncompleteTrailingFrame();
    testRejectsSameFileThroughRelativeAlias();
    testFixedFrameWithoutSyncExtractsEveryFrame();
    testFixedFrameWithSyncSkipsMismatchedFrame();
    testSearchSyncUsesSyncOffsetAndStartOffset();
    std::cout << "All dem scanner tests passed" << std::endl;
    runBenchmarkIfRequested();
    return 0;
}
