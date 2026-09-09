#include "filecomparer.h"
#include "appversion.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStorageInfo>
#include <QSysInfo>
#include <QThread>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

namespace {

const qint64 kMiB = 1024ll * 1024ll;

QByteArray patternBlock(bool inverted)
{
    QByteArray block(static_cast<int>(kMiB), Qt::Uninitialized);
    quint32 value = 0x6D2B79F5u;
    for (int i = 0; i < block.size(); ++i) {
        value ^= value << 13;
        value ^= value >> 17;
        value ^= value << 5;
        const unsigned char byte = static_cast<unsigned char>(value & 0xffu);
        block[i] = static_cast<char>(inverted ? ~byte : byte);
    }
    return block;
}

bool writePatternFile(const QString& path, quint64 bytes, bool inverted, QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *error = file.errorString();
        return false;
    }
    const QByteArray block = patternBlock(inverted);
    quint64 written = 0;
    while (written < bytes) {
        const qint64 count = static_cast<qint64>(qMin<quint64>(bytes - written,
                                                               static_cast<quint64>(block.size())));
        if (file.write(block.constData(), count) != count) {
            *error = file.errorString();
            file.cancelWriting();
            return false;
        }
        written += static_cast<quint64>(count);
    }
    if (!file.commit()) {
        *error = file.errorString();
        return false;
    }
    return true;
}

bool copyFile(const QString& source, const QString& destination, QString* error)
{
    QFile::remove(destination);
    if (!QFile::copy(source, destination)) {
        *error = QStringLiteral("Cannot copy benchmark file: %1").arg(destination);
        return false;
    }
    return true;
}

bool patchByte(const QString& path, quint64 offset, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadWrite) || !file.seek(static_cast<qint64>(offset))) {
        *error = file.errorString();
        return false;
    }
    char value = 0;
    if (file.read(&value, 1) != 1 || !file.seek(static_cast<qint64>(offset))) {
        *error = file.errorString();
        return false;
    }
    value = static_cast<char>(static_cast<unsigned char>(value) ^ 0x5au);
    if (file.write(&value, 1) != 1 || !file.flush()) {
        *error = file.errorString();
        return false;
    }
    return true;
}

bool createInsertedFile(const QString& source,
                        const QString& destination,
                        quint64 insertAt,
                        QString* error)
{
    QFile input(source);
    QSaveFile output(destination);
    if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) {
        *error = input.isOpen() ? output.errorString() : input.errorString();
        return false;
    }
    QByteArray buffer(static_cast<int>(kMiB), Qt::Uninitialized);
    quint64 copied = 0;
    bool inserted = false;
    while (!input.atEnd()) {
        if (!inserted && copied == insertAt) {
            const char marker = static_cast<char>(0x7f);
            if (output.write(&marker, 1) != 1) {
                *error = output.errorString();
                output.cancelWriting();
                return false;
            }
            inserted = true;
        }
        const quint64 beforeInsert = inserted ? static_cast<quint64>(buffer.size())
                                               : insertAt - copied;
        const qint64 wanted = static_cast<qint64>(qMin<quint64>(
            static_cast<quint64>(buffer.size()), beforeInsert));
        const qint64 read = input.read(buffer.data(), wanted);
        if (read < 0 || (read == 0 && !input.atEnd())) {
            *error = input.errorString();
            output.cancelWriting();
            return false;
        }
        if (read > 0 && output.write(buffer.constData(), read) != read) {
            *error = output.errorString();
            output.cancelWriting();
            return false;
        }
        copied += static_cast<quint64>(read);
    }
    if (!inserted) {
        const char marker = static_cast<char>(0x7f);
        if (output.write(&marker, 1) != 1) {
            *error = output.errorString();
            output.cancelWriting();
            return false;
        }
    }
    if (!output.commit()) {
        *error = output.errorString();
        return false;
    }
    return true;
}

#ifdef Q_OS_WIN
struct ProcessMemorySample {
    quint64 workingSetBytes = 0;
    quint64 privateBytes = 0;
};

quint64 processCpu100ns()
{
    FILETIME creation = {}, exit = {}, kernel = {}, user = {};
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return 0;
    ULARGE_INTEGER k = {}, u = {};
    k.LowPart = kernel.dwLowDateTime;
    k.HighPart = kernel.dwHighDateTime;
    u.LowPart = user.dwLowDateTime;
    u.HighPart = user.dwHighDateTime;
    return k.QuadPart + u.QuadPart;
}

ProcessMemorySample processMemorySample()
{
    PROCESS_MEMORY_COUNTERS_EX counters = {};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(),
                              reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              sizeof(counters))) return {};
    return {static_cast<quint64>(counters.WorkingSetSize),
            static_cast<quint64>(counters.PrivateUsage)};
}

quint64 physicalMemoryBytes()
{
    MEMORYSTATUSEX status = {};
    status.dwLength = sizeof(status);
    return GlobalMemoryStatusEx(&status) ? static_cast<quint64>(status.ullTotalPhys) : 0;
}
#else
quint64 processCpu100ns() { return 0; }
struct ProcessMemorySample {
    quint64 workingSetBytes = 0;
    quint64 privateBytes = 0;
};
ProcessMemorySample processMemorySample() { return {}; }
quint64 physicalMemoryBytes() { return 0; }
#endif

QJsonObject runScenario(const QString& name,
                        const QString& left,
                         const QString& right,
                         int bufferMiB,
                         bool requestCancel,
                         quint64 cancelAfterBytes = 16ull * 1024ull * 1024ull,
                         int maxDifferences = 2000,
                         bool stopAfterMaxDifferences = false,
                         bool includeErrorDetails = true)
{
    bincompare::CompareOptions options;
    options.bufferSize = static_cast<std::size_t>(bufferMiB) * 1024u * 1024u;
    options.progressIntervalBytes = static_cast<std::uint64_t>(options.bufferSize);
    options.maxDifferences = static_cast<std::size_t>(maxDifferences);
    options.stopAfterMaxDifferences = stopAfterMaxDifferences;

    std::atomic_bool stopSampler(false);
    std::atomic_bool cancel(false);
    const ProcessMemorySample initialMemory = processMemorySample();
    std::atomic<quint64> peakWorkingSet(initialMemory.workingSetBytes);
    std::atomic<quint64> peakPrivateBytes(initialMemory.privateBytes);
    std::thread sampler([&]() {
        while (!stopSampler.load()) {
            const ProcessMemorySample current = processMemorySample();
            quint64 peak = peakWorkingSet.load();
            while (current.workingSetBytes > peak
                   && !peakWorkingSet.compare_exchange_weak(peak, current.workingSetBytes)) {}
            peak = peakPrivateBytes.load();
            while (current.privateBytes > peak
                   && !peakPrivateBytes.compare_exchange_weak(peak, current.privateBytes)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });

    QElapsedTimer timer;
    timer.start();
    const quint64 cpuStart = processCpu100ns();
    qint64 firstDifferenceMs = -1;
    qint64 cancelRequestedMs = -1;
    const bincompare::CompareResult result = bincompare::compareFiles(
        left.toUtf8().constData(), right.toUtf8().constData(), options,
        [&]() { return cancel.load(); },
        [&](const bincompare::CompareProgress& progress) {
            if (firstDifferenceMs < 0 && progress.differencesFound > 0) {
                firstDifferenceMs = timer.elapsed();
            }
            if (requestCancel && !cancel.load()
                && progress.bytesCompared >= cancelAfterBytes) {
                cancelRequestedMs = timer.elapsed();
                cancel.store(true);
            }
        });
    const qint64 elapsedMs = timer.elapsed();
    const quint64 cpuEnd = processCpu100ns();
    stopSampler.store(true);
    sampler.join();

    const double seconds = elapsedMs > 0 ? static_cast<double>(elapsedMs) / 1000.0 : 0.0;
    const double throughput = seconds > 0.0
        ? static_cast<double>(result.bytesCompared) / static_cast<double>(kMiB) / seconds
        : 0.0;
    const quint64 cpuMs = (cpuEnd - cpuStart) / 10000ull;
    const int logicalProcessors = qMax(1, QThread::idealThreadCount());
    const double averageCpuPercent = elapsedMs > 0
        ? static_cast<double>(cpuMs) * 100.0
            / static_cast<double>(elapsedMs) / static_cast<double>(logicalProcessors)
        : 0.0;
    QJsonObject json;
    json.insert(QStringLiteral("scenario"), name);
    json.insert(QStringLiteral("ok"), result.ok);
    json.insert(QStringLiteral("canceled"), result.canceled);
    json.insert(QStringLiteral("equal"), result.equal);
    json.insert(QStringLiteral("sizeDifferent"), result.sizeDifferent);
    json.insert(QStringLiteral("maxDifferencesReached"), result.maxDifferencesReached);
    json.insert(QStringLiteral("totalBytes"), QString::number(result.totalBytes));
    json.insert(QStringLiteral("bytesCompared"), QString::number(result.bytesCompared));
    json.insert(QStringLiteral("readOperations"), QString::number(result.readOperations));
    json.insert(QStringLiteral("peakBufferBytes"), QString::number(result.peakBufferBytes));
    json.insert(QStringLiteral("differencesRetained"), static_cast<int>(result.differences.size()));
    json.insert(QStringLiteral("elapsedMs"), QString::number(elapsedMs));
    json.insert(QStringLiteral("cpuMs"), QString::number(cpuMs));
    json.insert(QStringLiteral("averageCpuPercent"), averageCpuPercent);
    json.insert(QStringLiteral("peakWorkingSetBytes"), QString::number(peakWorkingSet.load()));
    json.insert(QStringLiteral("peakPrivateBytes"), QString::number(peakPrivateBytes.load()));
    json.insert(QStringLiteral("throughputMiBPerSecond"), throughput);
    json.insert(QStringLiteral("firstDifferenceMs"), QString::number(firstDifferenceMs));
    json.insert(QStringLiteral("cancelLatencyMs"),
                QString::number(cancelRequestedMs >= 0 ? elapsedMs - cancelRequestedMs : -1));
    if (!result.differences.empty()) {
        const bincompare::DifferenceRange& first = result.differences.front();
        json.insert(QStringLiteral("firstDifferenceOffsetA"), QString::number(first.offsetA));
        json.insert(QStringLiteral("firstDifferenceOffsetB"), QString::number(first.offsetB));
        json.insert(QStringLiteral("firstDifferenceLengthA"), QString::number(first.lengthA));
        json.insert(QStringLiteral("firstDifferenceLengthB"), QString::number(first.lengthB));
    } else {
        json.insert(QStringLiteral("firstDifferenceOffsetA"), QStringLiteral("-1"));
        json.insert(QStringLiteral("firstDifferenceOffsetB"), QStringLiteral("-1"));
        json.insert(QStringLiteral("firstDifferenceLengthA"), QStringLiteral("0"));
        json.insert(QStringLiteral("firstDifferenceLengthB"), QStringLiteral("0"));
    }
    if (!result.error.empty()) {
        json.insert(QStringLiteral("errorCategory"), QStringLiteral("comparison-error"));
        if (includeErrorDetails) {
            json.insert(QStringLiteral("error"), QString::fromUtf8(result.error.c_str()));
        }
    }
    return json;
}

bool writeJsonReport(const QString& path, const QJsonObject& report)
{
    const QByteArray json = QJsonDocument(report).toJson(QJsonDocument::Indented);
    QSaveFile reportFile(path);
    return reportFile.open(QIODevice::WriteOnly)
        && reportFile.write(json) == json.size()
        && reportFile.commit();
}

bool resultMatchesExpectation(const QJsonObject& result, const QString& expected)
{
    if (expected == QStringLiteral("same")) {
        return result.value(QStringLiteral("ok")).toBool()
            && result.value(QStringLiteral("equal")).toBool();
    }
    if (expected == QStringLiteral("different")) {
        return result.value(QStringLiteral("ok")).toBool()
            && !result.value(QStringLiteral("equal")).toBool();
    }
    if (expected == QStringLiteral("canceled")) {
        return result.value(QStringLiteral("canceled")).toBool();
    }
    return result.value(QStringLiteral("ok")).toBool()
        || result.value(QStringLiteral("canceled")).toBool();
}

QJsonObject runCustomerValidation(const QString& left,
                                  const QString& right,
                                  const QString& scenario,
                                  const QString& cacheState,
                                  const QString& diskLayout,
                                  const QString& expected,
                                  int bufferMiB,
                                  int maxDifferences,
                                  bool stopAfterMaxDifferences,
                                  quint64 cancelAfterBytes)
{
    const QFileInfo leftBefore(left);
    const QFileInfo rightBefore(right);
    QStorageInfo leftStorage(leftBefore.absolutePath());
    QStorageInfo rightStorage(rightBefore.absolutePath());
    leftStorage.refresh();
    rightStorage.refresh();

    QJsonObject result = runScenario(
        scenario, left, right, bufferMiB, cancelAfterBytes > 0, cancelAfterBytes,
        maxDifferences, stopAfterMaxDifferences, false);
    const QFileInfo leftAfter(left);
    const QFileInfo rightAfter(right);
    const bool metadataUnchanged = leftBefore.size() == leftAfter.size()
        && rightBefore.size() == rightAfter.size()
        && leftBefore.lastModified() == leftAfter.lastModified()
        && rightBefore.lastModified() == rightAfter.lastModified();

    QJsonObject report;
    report.insert(QStringLiteral("schemaVersion"), 2);
    report.insert(QStringLiteral("evidenceState"),
                  QStringLiteral("Customer validation conditions captured; review required before claiming validation"));
    report.insert(QStringLiteral("privacyBoundary"),
                  QStringLiteral("Local comparison only; report contains no file paths, names, hashes, samples, or contents and performs no upload"));
    report.insert(QStringLiteral("toolVersion"), QStringLiteral(BINARY_FILE_COMPARER_VERSION));
    report.insert(QStringLiteral("toolBuild"), QStringLiteral(BINARY_FILE_COMPARER_BUILD));
    report.insert(QStringLiteral("capturedAtUtc"),
                  QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    report.insert(QStringLiteral("os"), QSysInfo::prettyProductName());
    report.insert(QStringLiteral("cpuArchitecture"), QSysInfo::currentCpuArchitecture());
    report.insert(QStringLiteral("logicalProcessorCount"), qMax(1, QThread::idealThreadCount()));
    report.insert(QStringLiteral("physicalMemoryBytes"), QString::number(physicalMemoryBytes()));
    report.insert(QStringLiteral("scenario"), scenario);
    report.insert(QStringLiteral("cacheState"), cacheState);
    report.insert(QStringLiteral("diskLayout"), diskLayout);
    report.insert(QStringLiteral("expectedResult"), expected);
    report.insert(QStringLiteral("leftSizeBytes"), QString::number(leftBefore.size()));
    report.insert(QStringLiteral("rightSizeBytes"), QString::number(rightBefore.size()));
    report.insert(QStringLiteral("leftFileSystem"),
                  QString::fromLatin1(leftStorage.fileSystemType()));
    report.insert(QStringLiteral("rightFileSystem"),
                  QString::fromLatin1(rightStorage.fileSystemType()));
    report.insert(QStringLiteral("sameVolume"),
                  !leftStorage.device().isEmpty()
                      && leftStorage.device() == rightStorage.device());
    report.insert(QStringLiteral("bufferMiB"), bufferMiB);
    report.insert(QStringLiteral("maxDifferences"), maxDifferences);
    report.insert(QStringLiteral("stopAfterMaxDifferences"), stopAfterMaxDifferences);
    report.insert(QStringLiteral("cancelAfterBytes"), QString::number(cancelAfterBytes));
    report.insert(QStringLiteral("inputMetadataUnchanged"), metadataUnchanged);
    report.insert(QStringLiteral("resultValid"), resultMatchesExpectation(result, expected));
    report.insert(QStringLiteral("result"), result);
    return report;
}

bool prepareScenario(const QString& name,
                     const QString& base,
                     const QString& right,
                     quint64 bytes,
                     QString* error)
{
    if (name == QStringLiteral("dense")) {
        return writePatternFile(right, bytes, true, error);
    }
    if (name == QStringLiteral("insertion")) {
        QFile::remove(right);
        return createInsertedFile(base, right, bytes / 2, error);
    }
    if (!copyFile(base, right, error)) return false;
    if (name == QStringLiteral("head")) return patchByte(right, 0, error);
    if (name == QStringLiteral("middle")) return patchByte(right, bytes / 2, error);
    if (name == QStringLiteral("tail")) return patchByte(right, bytes - 1, error);
    if (name == QStringLiteral("sparse")) {
        return patchByte(right, bytes / 4, error)
            && patchByte(right, bytes / 2, error)
            && patchByte(right, bytes * 3 / 4, error);
    }
    if (name == QStringLiteral("length")) {
        QFile file(right);
        if (!file.open(QIODevice::Append) || file.write("\x5a", 1) != 1 || !file.flush()) {
            *error = file.errorString();
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Compare performance benchmark"));
    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption sizeOption(QStringLiteral("size-mib"), QStringLiteral("Benchmark size per file in MiB"),
                                  QStringLiteral("MiB"), QStringLiteral("256"));
    QCommandLineOption bufferOption(QStringLiteral("buffer-mib"), QStringLiteral("Comparison buffer size in MiB"),
                                    QStringLiteral("MiB"), QStringLiteral("128"));
    QCommandLineOption outputOption(QStringLiteral("output"), QStringLiteral("Data and report directory"),
                                    QStringLiteral("directory"), QStringLiteral("performance_output"));
    QCommandLineOption scenariosOption(
        QStringLiteral("scenarios"),
        QStringLiteral("Comma-separated scenarios: same,head,middle,tail,sparse,dense,length,insertion,cancel"),
        QStringLiteral("names"),
        QStringLiteral("same,head,middle,tail,sparse,dense,length,insertion,cancel"));
    QCommandLineOption keepOption(QStringLiteral("keep-data"), QStringLiteral("Keep generated data files"));
    QCommandLineOption leftFileOption(QStringLiteral("left-file"),
                                      QStringLiteral("Existing left input for customer validation"),
                                      QStringLiteral("path"));
    QCommandLineOption rightFileOption(QStringLiteral("right-file"),
                                       QStringLiteral("Existing right input for customer validation"),
                                       QStringLiteral("path"));
    QCommandLineOption scenarioOption(QStringLiteral("scenario"),
                                      QStringLiteral("Customer scenario: same,sparse,dense,length,custom,cancel"),
                                      QStringLiteral("name"), QStringLiteral("custom"));
    QCommandLineOption cacheStateOption(QStringLiteral("cache-state"),
                                        QStringLiteral("Cache state: first-run,repeat-run,unknown"),
                                        QStringLiteral("state"), QStringLiteral("unknown"));
    QCommandLineOption diskLayoutOption(QStringLiteral("disk-layout"),
                                        QStringLiteral("Disk layout: same-disk,cross-disk,network,unknown"),
                                        QStringLiteral("layout"), QStringLiteral("unknown"));
    QCommandLineOption expectedOption(QStringLiteral("expected"),
                                      QStringLiteral("Expected result: same,different,canceled,any"),
                                      QStringLiteral("result"), QStringLiteral("any"));
    QCommandLineOption cancelAfterOption(QStringLiteral("cancel-after-mib"),
                                         QStringLiteral("Request cancellation after compared MiB; 0 disables"),
                                         QStringLiteral("MiB"), QStringLiteral("0"));
    QCommandLineOption maxDifferencesOption(QStringLiteral("max-differences"),
                                            QStringLiteral("Maximum retained difference ranges"),
                                            QStringLiteral("count"), QStringLiteral("2000"));
    QCommandLineOption stopAfterLimitOption(QStringLiteral("stop-after-limit"),
                                            QStringLiteral("Stop scanning after the difference limit"));
    parser.addOption(sizeOption);
    parser.addOption(bufferOption);
    parser.addOption(outputOption);
    parser.addOption(scenariosOption);
    parser.addOption(keepOption);
    parser.addOption(leftFileOption);
    parser.addOption(rightFileOption);
    parser.addOption(scenarioOption);
    parser.addOption(cacheStateOption);
    parser.addOption(diskLayoutOption);
    parser.addOption(expectedOption);
    parser.addOption(cancelAfterOption);
    parser.addOption(maxDifferencesOption);
    parser.addOption(stopAfterLimitOption);
    parser.process(app);

    bool sizeOk = false;
    bool bufferOk = false;
    const int sizeMiB = parser.value(sizeOption).toInt(&sizeOk);
    const int bufferMiB = parser.value(bufferOption).toInt(&bufferOk);
    const bool customerMode = parser.isSet(leftFileOption) || parser.isSet(rightFileOption);
    if (!bufferOk || bufferMiB < 1 || bufferMiB > 512
        || (!customerMode
            && (!sizeOk || sizeMiB < 32 || sizeMiB > 1048576 || sizeMiB <= bufferMiB))) {
        qCritical("size-mib must be 32..1048576, buffer-mib must be 1..512, and size-mib must be greater than buffer-mib");
        return 2;
    }

    QDir output(QFileInfo(parser.value(outputOption)).absoluteFilePath());

    if (customerMode) {
        if (!parser.isSet(leftFileOption) || !parser.isSet(rightFileOption)) {
            qCritical("left-file and right-file must be provided together");
            return 2;
        }
        const QString left = QFileInfo(parser.value(leftFileOption)).absoluteFilePath();
        const QString right = QFileInfo(parser.value(rightFileOption)).absoluteFilePath();
        const QFileInfo leftInfo(left);
        const QFileInfo rightInfo(right);
        if (!leftInfo.exists() || !leftInfo.isFile()
            || !rightInfo.exists() || !rightInfo.isFile()) {
            qCritical("Both customer validation inputs must be existing files");
            return 2;
        }

        bool cancelAfterOk = false;
        bool maxDifferencesOk = false;
        const int cancelAfterMiB = parser.value(cancelAfterOption).toInt(&cancelAfterOk);
        const int maxDifferences = parser.value(maxDifferencesOption).toInt(&maxDifferencesOk);
        const QString scenario = parser.value(scenarioOption).trimmed().toLower();
        const QString cacheState = parser.value(cacheStateOption).trimmed().toLower();
        const QString diskLayout = parser.value(diskLayoutOption).trimmed().toLower();
        const QString expected = parser.value(expectedOption).trimmed().toLower();
        const QStringList customerScenarios = QStringList()
            << QStringLiteral("same") << QStringLiteral("sparse")
            << QStringLiteral("dense") << QStringLiteral("length")
            << QStringLiteral("custom") << QStringLiteral("cancel");
        const QStringList cacheStates = QStringList()
            << QStringLiteral("first-run") << QStringLiteral("repeat-run")
            << QStringLiteral("unknown");
        const QStringList diskLayouts = QStringList()
            << QStringLiteral("same-disk") << QStringLiteral("cross-disk")
            << QStringLiteral("network") << QStringLiteral("unknown");
        const QStringList expectedResults = QStringList()
            << QStringLiteral("same") << QStringLiteral("different")
            << QStringLiteral("canceled") << QStringLiteral("any");
        if (!cancelAfterOk || cancelAfterMiB < 0 || cancelAfterMiB > 1048576
            || !maxDifferencesOk || maxDifferences < 1 || maxDifferences > 1000000
            || !customerScenarios.contains(scenario)
            || !cacheStates.contains(cacheState)
            || !diskLayouts.contains(diskLayout)
            || !expectedResults.contains(expected)) {
            qCritical("Invalid customer validation option");
            return 2;
        }
        if (expected == QStringLiteral("canceled") && cancelAfterMiB == 0) {
            qCritical("expected canceled requires cancel-after-mib greater than 0");
            return 2;
        }
        if (!output.exists() && !output.mkpath(QStringLiteral("."))) {
            qCritical("Cannot create customer validation output directory");
            return 2;
        }

        const QJsonObject report = runCustomerValidation(
            left, right, scenario, cacheState, diskLayout, expected, bufferMiB,
            maxDifferences, parser.isSet(stopAfterLimitOption),
            static_cast<quint64>(cancelAfterMiB) * static_cast<quint64>(kMiB));
        if (!writeJsonReport(output.filePath(QStringLiteral("customer_validation.json")), report)) {
            qCritical("Cannot save customer validation report");
            return 2;
        }
        const QByteArray json = QJsonDocument(report).toJson(QJsonDocument::Indented);
        fwrite(json.constData(), 1, static_cast<std::size_t>(json.size()), stdout);
        return report.value(QStringLiteral("resultValid")).toBool()
                && report.value(QStringLiteral("inputMetadataUnchanged")).toBool()
            ? 0 : 1;
    }

    const QStringList availableScenarios = QStringList()
        << QStringLiteral("same") << QStringLiteral("head") << QStringLiteral("middle")
        << QStringLiteral("tail") << QStringLiteral("sparse") << QStringLiteral("dense")
        << QStringLiteral("length") << QStringLiteral("insertion") << QStringLiteral("cancel");
    QStringList scenarios;
    const QStringList requestedScenarios = parser.value(scenariosOption).split(
        QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& requested : requestedScenarios) {
        const QString scenario = requested.trimmed().toLower();
        if (!availableScenarios.contains(scenario) || scenarios.contains(scenario)) {
            qCritical("scenarios must contain unique supported names");
            return 2;
        }
        scenarios.append(scenario);
    }
    if (scenarios.isEmpty()) {
        qCritical("scenarios must contain at least one supported name");
        return 2;
    }

    if (!output.exists() && !output.mkpath(QStringLiteral("."))) {
        qCritical("Cannot create benchmark output directory");
        return 2;
    }

    const QString left = output.filePath(QStringLiteral("baseline_left.bin"));
    const QString right = output.filePath(QStringLiteral("baseline_right.bin"));
    const quint64 bytes = static_cast<quint64>(sizeMiB) * static_cast<quint64>(kMiB);
    QString error;
    if (!writePatternFile(left, bytes, false, &error)) {
        qCritical("Cannot create left benchmark file: %s", qPrintable(error));
        return 2;
    }

    QJsonArray results;
    bool allValid = true;
    for (const QString& scenario : scenarios) {
        if (!prepareScenario(scenario, left, right, bytes, &error)) {
            qCritical("Cannot create scenario %s: %s", qPrintable(scenario), qPrintable(error));
            return 2;
        }
        const QJsonObject result = runScenario(scenario, left, right, bufferMiB,
                                               scenario == QStringLiteral("cancel"));
        const bool expected = scenario == QStringLiteral("cancel")
            ? result.value(QStringLiteral("canceled")).toBool()
            : scenario == QStringLiteral("same")
                ? result.value(QStringLiteral("ok")).toBool()
                    && result.value(QStringLiteral("equal")).toBool()
                : result.value(QStringLiteral("ok")).toBool()
                    && !result.value(QStringLiteral("equal")).toBool();
        QJsonObject withValidation = result;
        withValidation.insert(QStringLiteral("resultValid"), expected);
        results.append(withValidation);
        allValid = allValid && expected;
    }

    QJsonObject report;
    report.insert(QStringLiteral("schemaVersion"), 1);
    report.insert(QStringLiteral("evidenceBoundary"),
                  QStringLiteral("Repeatable local benchmark; not a real 300GB customer-hardware validation"));
    report.insert(QStringLiteral("os"), QSysInfo::prettyProductName());
    report.insert(QStringLiteral("cpuArchitecture"), QSysInfo::currentCpuArchitecture());
    report.insert(QStringLiteral("physicalMemoryBytes"), QString::number(physicalMemoryBytes()));
    report.insert(QStringLiteral("volumeRoot"), QStorageInfo(output.absolutePath()).rootPath());
    report.insert(QStringLiteral("fileSizeMiB"), sizeMiB);
    report.insert(QStringLiteral("bufferMiB"), bufferMiB);
    report.insert(QStringLiteral("allResultsValid"), allValid);
    report.insert(QStringLiteral("scenarios"), results);
    const QByteArray json = QJsonDocument(report).toJson(QJsonDocument::Indented);
    QSaveFile reportFile(output.filePath(QStringLiteral("performance_baseline.json")));
    if (!reportFile.open(QIODevice::WriteOnly) || reportFile.write(json) != json.size()
        || !reportFile.commit()) {
        qCritical("Cannot save performance report");
        return 2;
    }
    fwrite(json.constData(), 1, static_cast<std::size_t>(json.size()), stdout);

    if (!parser.isSet(keepOption)) {
        QFile::remove(left);
        QFile::remove(right);
    }
    return allValid ? 0 : 1;
}
