#include "folderoperation.h"
#include "asynctaskhost.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QTemporaryDir>
#include <QTimer>
#include <QWaitCondition>

#include <atomic>
#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

folderoperation::Plan planFor(const QString& left, const QString& right)
{
    folderoperation::Plan plan;
    plan.leftRoot = left;
    plan.rightRoot = right;
    return plan;
}

folderoperation::Operation operation(folderoperation::OperationType type,
                                     const QString& source,
                                     const QString& destination,
                                     const QString& relativePath)
{
    folderoperation::Operation value;
    value.type = type;
    value.sourcePath = source;
    value.destinationPath = destination;
    value.relativePath = relativePath;
    return value;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    const QString left = directory.filePath(QStringLiteral("left"));
    const QString right = directory.filePath(QStringLiteral("right"));
    QDir().mkpath(left);
    QDir().mkpath(right);
    int failures = 0;

    const QString copySource = left + QStringLiteral("/copy.bin");
    const QString copyDestination = right + QStringLiteral("/copy.bin");
    failures += !require(writeFile(copySource, QByteArray("copy-data")),
                         "copy source should be written");
    folderoperation::Plan copyPlan = planFor(left, right);
    copyPlan.operations.append(operation(folderoperation::CopyFile,
                                         copySource,
                                         copyDestination,
                                         QStringLiteral("copy.bin")));
    QString error;
    failures += !require(folderoperation::preparePlan(&copyPlan, &error),
                         "copy plan should pass root and snapshot validation");
    const QString copyJournal = directory.filePath(QStringLiteral("copy-plan.json"));
    failures += !require(folderoperation::savePlan(copyJournal, copyPlan, &error),
                         "copy plan should be saved atomically");
    folderoperation::Plan loadedCopyPlan;
    failures += !require(folderoperation::loadPlan(copyJournal, &loadedCopyPlan, &error)
                             && loadedCopyPlan.operations.size() == 1
                             && loadedCopyPlan.operations.at(0).expectedSize == 9,
                         "saved plan should preserve operation snapshots");
    const folderoperation::Result copyResult = folderoperation::executePlan(
        &loadedCopyPlan, copyJournal, 3);
    failures += !require(copyResult.ok && !copyResult.canceled
                             && readFile(copyDestination) == QByteArray("copy-data")
                             && !QFileInfo::exists(copyJournal),
                         "copy operation should commit and remove its completed journal");

    const QString target = right + QStringLiteral("/appeared.bin");
    folderoperation::Plan preview = planFor(left, right);
    preview.operations.append(operation(folderoperation::CopyFile, copySource, target, "appeared.bin"));
    folderoperation::Plan resumed;
    failures += !require(folderoperation::preparePlan(&preview, &error)
                         && folderoperation::savePlan(copyJournal, preview, &error)
                         && folderoperation::loadPlan(copyJournal, &resumed, &error)
                         && writeFile(target, "new owner"), "prepare missing target and restore journal");
    failures += !require(!folderoperation::preparePlan(&preview, &error)
                         && error.contains(QStringLiteral("重新比较并预览")),
                         "accepting an old preview must not take a fresh snapshot");
    auto blocked = folderoperation::executePlan(&resumed, copyJournal, 2);
    failures += !require(!blocked.ok && blocked.error.contains(QStringLiteral("预览"))
                         && readFile(target) == "new owner" && QFileInfo::exists(copyJournal),
                         "a resumed plan must preserve a target created after preview");

    preview = planFor(left, right);
    preview.operations.append(operation(folderoperation::MoveFile, copySource, target, "appeared.bin"));
    failures += !require(folderoperation::preparePlan(&preview, &error)
                         && folderoperation::savePlan(copyJournal, preview, &error)
                         && folderoperation::loadPlan(copyJournal, &resumed, &error),
                         "persist the identity of an existing overwrite target");
    bool replaced = false;
    const QDateTime originalTime = QFileInfo(target).lastModified();
    blocked = folderoperation::executePlan(&resumed, copyJournal, 2, {}, {},
        [&](const folderoperation::Progress& progress) {
            if (replaced || !progress.bytesCompleted) return;
            QFile replacement(target);
            replaced = QFile::rename(target, target + ".old") && replacement.open(QIODevice::WriteOnly)
                && replacement.write("different") == 9 && replacement.flush()
                && replacement.setFileTime(originalTime, QFileDevice::FileModificationTime);
        });
    failures += !require(replaced && !blocked.ok && blocked.error.contains(QStringLiteral("预览"))
                         && readFile(target) == "different" && readFile(copySource) == "copy-data",
                         "recheck identity at commit and restore a staged move on conflict");

    QFile journal(copyJournal);
    failures += !require(journal.open(QIODevice::ReadOnly), "read journal for v1 rejection fixture");
    QJsonObject legacy = QJsonDocument::fromJson(journal.readAll()).object();
    journal.close();
    legacy.insert("formatVersion", 1);
    QJsonObject oldItem = legacy.value("operations").toArray().first().toObject();
    oldItem.remove("targetSize");
    oldItem.remove("targetModifiedMs");
    oldItem.remove("targetId");
    legacy.insert("operations", QJsonArray{oldItem});
    error.clear();
    failures += !require(writeFile(copyJournal, QJsonDocument(legacy).toJson())
                         && !folderoperation::loadPlan(copyJournal, &resumed, &error),
                         "v1 journals should be rejected");
    failures += !require(error.contains(QStringLiteral("不支持"))
                         && readFile(target) == "different",
                         "v1 journal rejection keeps target untouched");

    const QString moveSource = left + QStringLiteral("/move.bin");
    const QString moveDestination = right + QStringLiteral("/move.bin");
    failures += !require(writeFile(moveSource, QByteArray("moved"))
                             && writeFile(moveDestination, QByteArray("old")),
                         "move fixtures should be written");
    folderoperation::Plan movePlan = planFor(left, right);
    movePlan.operations.append(operation(folderoperation::MoveFile,
                                         moveSource,
                                         moveDestination,
                                         QStringLiteral("move.bin")));
    failures += !require(folderoperation::preparePlan(&movePlan, &error),
                         "move plan should allow an explicit overwrite target");
    const folderoperation::Result moveResult = folderoperation::executePlan(
        &movePlan, QString(), 2);
    failures += !require(moveResult.ok && !QFileInfo::exists(moveSource)
                             && readFile(moveDestination) == QByteArray("moved"),
                         "move should atomically replace the target before removing the source");

    const QString racedMoveSource = left + QStringLiteral("/raced-move.bin");
    const QString racedMoveDestination = right + QStringLiteral("/raced-move.bin");
    failures += !require(writeFile(racedMoveSource, QByteArray("moved")),
                         "raced move source should be written");
    folderoperation::Plan racedMovePlan = planFor(left, right);
    racedMovePlan.operations.append(operation(folderoperation::MoveFile,
                                              racedMoveSource,
                                              racedMoveDestination,
                                              QStringLiteral("raced-move.bin")));
    failures += !require(folderoperation::preparePlan(&racedMovePlan, &error),
                         "raced move plan should be prepared");
    bool racedSourceReplaced = false;
    const folderoperation::Result racedMoveResult = folderoperation::executePlan(
        &racedMovePlan,
        QString(),
        2,
        folderoperation::ContinueCallback(),
        folderoperation::CancelCallback(),
        [&racedSourceReplaced, &racedMoveSource](const folderoperation::Progress& progress) {
            if (!racedSourceReplaced && progress.bytesCompleted >= 5) {
                racedSourceReplaced = writeFile(racedMoveSource, QByteArray("other"));
            }
        });
    failures += !require(racedSourceReplaced && !racedMoveResult.ok
                             && QFileInfo::exists(racedMoveSource)
                             && readFile(racedMoveSource) == QByteArray("other")
                             && readFile(racedMoveDestination) == QByteArray("moved")
                             && (racedMoveResult.error.contains(QString::fromUtf8("发生变化"))
                                 || racedMoveResult.error.contains(QString::fromUtf8("替换"))),
                         "move should retain a source replaced during the copy");

    const QString oversizedJournal = directory.filePath(QStringLiteral("oversized-plan.json"));
    {
        QFile oversizedFile(oversizedJournal);
        failures += !require(oversizedFile.open(QIODevice::WriteOnly)
                                 && oversizedFile.resize(32ll * 1024ll * 1024ll + 1),
                             "oversized journal fixture should be written");
    }
    folderoperation::Plan ignoredPlan;
    failures += !require(!folderoperation::loadPlan(oversizedJournal, &ignoredPlan, &error)
                             && error.contains(QString::fromUtf8("32 MiB")),
                         "oversized recovery journals should be rejected before parsing");

    const QString renameSource = left + QStringLiteral("/before.bin");
    const QString renameDestination = left + QStringLiteral("/after.bin");
    failures += !require(writeFile(renameSource, QByteArray("renamed")),
                         "rename source should be written");
    folderoperation::Plan renamePlan = planFor(left, right);
    renamePlan.operations.append(operation(folderoperation::RenameFile,
                                           renameSource,
                                           renameDestination,
                                           QStringLiteral("before.bin")));
    failures += !require(folderoperation::preparePlan(&renamePlan, &error),
                         "single-file rename plan should be valid");
    const folderoperation::Result renameResult = folderoperation::executePlan(
        &renamePlan, QString(), 4);
    failures += !require(renameResult.ok && !QFileInfo::exists(renameSource)
                             && readFile(renameDestination) == QByteArray("renamed"),
                         "rename should move one file without overwriting an existing target");

    const QString deleteSource = right + QStringLiteral("/delete.bin");
    const QString deleteStash = directory.filePath(QStringLiteral("deleted.bin"));
    failures += !require(writeFile(deleteSource, QByteArray("deleted")),
                         "delete source should be written");
    folderoperation::Plan deletePlan = planFor(left, right);
    deletePlan.operations.append(operation(folderoperation::DeleteFile,
                                           deleteSource,
                                           QString(),
                                           QStringLiteral("delete.bin")));
    failures += !require(folderoperation::preparePlan(&deletePlan, &error),
                         "delete plan should be valid before execution");
    const folderoperation::Result deleteResult = folderoperation::executePlan(
        &deletePlan,
        QString(),
        4,
        folderoperation::ContinueCallback(),
        folderoperation::CancelCallback(),
        folderoperation::ProgressCallback(),
        [&deleteStash](const QString& path) {
            return QFile::rename(path, deleteStash);
        });
    failures += !require(deleteResult.ok && !QFileInfo::exists(deleteSource)
                             && readFile(deleteStash) == QByteArray("deleted"),
                         "delete execution should use the injected recoverable test backend");

    const QString changedSource = left + QStringLiteral("/changed.bin");
    failures += !require(writeFile(changedSource, QByteArray("one")),
                         "changed source should be written");
    folderoperation::Plan changedPlan = planFor(left, right);
    changedPlan.operations.append(operation(folderoperation::CopyFile,
                                            changedSource,
                                            right + QStringLiteral("/changed.bin"),
                                            QStringLiteral("changed.bin")));
    failures += !require(folderoperation::preparePlan(&changedPlan, &error)
                             && writeFile(changedSource, QByteArray("two-two")),
                         "source should be changed after plan acceptance");
    const folderoperation::Result changedResult = folderoperation::executePlan(
        &changedPlan, QString(), 4);
    failures += !require(!changedResult.ok
                             && changedResult.error.contains(QString::fromUtf8("大小发生变化"))
                             && !QFileInfo::exists(right + QStringLiteral("/changed.bin")),
                         "changed input should be rejected before target writes");

    folderoperation::Plan escapePlan = planFor(left, right);
    escapePlan.operations.append(operation(folderoperation::CopyFile,
                                           copySource,
                                           directory.filePath(QStringLiteral("outside.bin")),
                                           QStringLiteral("copy.bin")));
    failures += !require(!folderoperation::preparePlan(&escapePlan, &error)
                             && error.contains(QString::fromUtf8("超出左右根目录")),
                         "destination outside both roots should be rejected");

    folderoperation::Plan overlappingPlan = planFor(left, left);
    overlappingPlan.operations.append(operation(folderoperation::CopyFile,
                                                copySource,
                                                left + QStringLiteral("/copy-again.bin"),
                                                QStringLiteral("copy.bin")));
    failures += !require(!folderoperation::preparePlan(&overlappingPlan, &error)
                             && error.contains(QString::fromUtf8("不能相同")),
                         "same or nested operation roots should be rejected");

    const QString retrySource = left + QStringLiteral("/retry.bin");
    const QString blockedParent = right + QStringLiteral("/blocked");
    const QString retryDestination = blockedParent + QStringLiteral("/retry.bin");
    failures += !require(writeFile(retrySource, QByteArray("retry"))
                             && writeFile(blockedParent, QByteArray("not-a-directory")),
                         "retry fixtures should be written");
    folderoperation::Plan retryPlan = planFor(left, right);
    retryPlan.operations.append(operation(folderoperation::CopyFile,
                                          retrySource,
                                          retryDestination,
                                          QStringLiteral("blocked/retry.bin")));
    failures += !require(folderoperation::preparePlan(&retryPlan, &error),
                         "retry plan should validate before the write-time failure");
    const QString retryJournal = directory.filePath(QStringLiteral("retry-plan.json"));
    failures += !require(folderoperation::savePlan(retryJournal, retryPlan, &error),
                         "retry plan journal should be saved");
    const folderoperation::Result firstRetry = folderoperation::executePlan(
        &retryPlan, retryJournal, 4);
    failures += !require(!firstRetry.ok
                             && retryPlan.operations.at(0).state == folderoperation::Failed
                             && QFileInfo::exists(retryJournal),
                         "write-time failure should retain a failed journal item");
    QFile::remove(blockedParent);
    QDir().mkpath(blockedParent);
    const folderoperation::Result secondRetry = folderoperation::executePlan(
        &retryPlan, retryJournal, 4);
    failures += !require(secondRetry.ok
                             && readFile(retryDestination) == QByteArray("retry")
                             && !QFileInfo::exists(retryJournal),
                         "retry should execute only the remaining failed item");

    const QString recoveredSource = left + QStringLiteral("/recover.bin");
    const QString recoveredDestination = right + QStringLiteral("/recover.bin");
    failures += !require(writeFile(recoveredSource, QByteArray("recover")),
                         "recovery source should be written");
    folderoperation::Plan recoveredPlan = planFor(left, right);
    recoveredPlan.operations.append(operation(folderoperation::MoveFile,
                                              recoveredSource,
                                              recoveredDestination,
                                              QStringLiteral("recover.bin")));
    failures += !require(folderoperation::preparePlan(&recoveredPlan, &error),
                         "recovery plan should be prepared");
    const QString recoveredJournal = directory.filePath(QStringLiteral("recover-plan.json"));
    failures += !require(folderoperation::savePlan(recoveredJournal, recoveredPlan, &error)
                             && QFile::copy(recoveredSource, recoveredDestination)
                             && QFile::remove(recoveredSource),
                         "crash window should be simulated after filesystem commit");
    const folderoperation::Result recoveredResult = folderoperation::executePlan(
        &recoveredPlan, recoveredJournal, 4);
    failures += !require(recoveredResult.ok
                             && recoveredPlan.operations.at(0).state
                                    == folderoperation::Completed
                             && readFile(recoveredDestination) == QByteArray("recover"),
                         "resume should recognize an already committed move without repeating it");

    const QString pauseSourceA = left + QStringLiteral("/pause-a.bin");
    const QString pauseSourceB = left + QStringLiteral("/pause-b.bin");
    failures += !require(writeFile(pauseSourceA, QByteArray("a"))
                             && writeFile(pauseSourceB, QByteArray("b")),
                         "pause fixtures should be written");
    folderoperation::Plan pausePlan = planFor(left, right);
    pausePlan.operations.append(operation(folderoperation::CopyFile,
                                          pauseSourceA,
                                          right + QStringLiteral("/pause-a.bin"),
                                          QStringLiteral("pause-a.bin")));
    pausePlan.operations.append(operation(folderoperation::CopyFile,
                                          pauseSourceB,
                                          right + QStringLiteral("/pause-b.bin"),
                                          QStringLiteral("pause-b.bin")));
    failures += !require(folderoperation::preparePlan(&pausePlan, &error),
                         "pause plan should be prepared");
    const QString pauseJournal = directory.filePath(QStringLiteral("pause-plan.json"));
    failures += !require(folderoperation::savePlan(pauseJournal, pausePlan, &error),
                         "pause journal should be saved");
    comparetask::AsyncTaskHost pauseHost;
    QMutex pauseMutex;
    QWaitCondition pauseCondition;
    bool pauseRequested = true;
    bool sawPaused = false;
    bool sawResumed = false;
    bool threadCompleted = false;
    QEventLoop pauseLoop;
    pauseHost.start(
        [&](const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const folderoperation::Result opResult = folderoperation::executePlan(
                &pausePlan,
                pauseJournal,
                1,
                [&]() -> bool {
                    QMutexLocker lock(&pauseMutex);
                    if (!pauseRequested || canceled.load(std::memory_order_acquire)) {
                        return !canceled.load(std::memory_order_acquire);
                    }
                    sawPaused = true;
                    QTimer::singleShot(0, &app, [&]() {
                        QMutexLocker resumeLock(&pauseMutex);
                        pauseRequested = false;
                        sawResumed = true;
                        pauseCondition.wakeAll();
                    });
                    while (pauseRequested && !canceled.load(std::memory_order_acquire)) {
                        pauseCondition.wait(&pauseMutex);
                    }
                    return !canceled.load(std::memory_order_acquire);
                },
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            return comparetask::AsyncTaskOutcome{opResult.ok, opResult.canceled, opResult.error};
        },
        [&](const comparetask::AsyncTaskOutcome& out) {
            threadCompleted = out.ok && !out.canceled;
            pauseLoop.quit();
        });
    QTimer::singleShot(5000, &pauseLoop, &QEventLoop::quit);
    pauseLoop.exec();
    if (pauseHost.isRunning()) {
        {
            QMutexLocker lock(&pauseMutex);
            pauseRequested = false;
            pauseCondition.wakeAll();
        }
        pauseHost.cancelAndWait();
    }
    failures += !require(sawPaused && sawResumed && threadCompleted
                             && readFile(right + QStringLiteral("/pause-a.bin"))
                                    == QByteArray("a")
                             && readFile(right + QStringLiteral("/pause-b.bin"))
                                    == QByteArray("b"),
                         "operation task should pause at a file boundary and resume safely");

    // Fix-1 regressions: Windows case-only rename, MoveFile equal-size staged recovery, case-folded journalPath
    {
        const QString caseSrc = left + QStringLiteral("/CaseOnly.txt");
        const QString caseDst = left + QStringLiteral("/caseonly.txt");
        failures += !require(writeFile(caseSrc, QByteArray("case")),
                             "case-only rename fixture should be written");
        folderoperation::Plan casePlan = planFor(left, right);
        casePlan.operations.append(operation(folderoperation::RenameFile,
                                             caseSrc,
                                             caseDst,
                                             QStringLiteral("CaseOnly.txt")));
        QString caseErr;
        failures += !require(folderoperation::preparePlan(&casePlan, &caseErr),
                             "case-only rename plan should validate");
        const folderoperation::Result caseRes = folderoperation::executePlan(&casePlan, QString(), 4);
        failures += !require(caseRes.ok
                                 && QDir(left).entryList(QDir::Files).contains(QStringLiteral("caseonly.txt")),
                             "case-only rename should succeed and update filename casing");
    }
    {
        const QString moveSrc = left + QStringLiteral("/eqmove.bin");
        const QString moveDst = right + QStringLiteral("/eqmove.bin");
        failures += !require(writeFile(moveSrc, QByteArray("NEW!"))
                                 && writeFile(moveDst, QByteArray("OLD!")),
                             "equal-size move recovery fixtures should be written");
        folderoperation::Plan movePlan = planFor(left, right);
        movePlan.operations.append(operation(folderoperation::MoveFile,
                                             moveSrc,
                                             moveDst,
                                             QStringLiteral("eqmove.bin")));
        QString moveErr;
        failures += !require(folderoperation::preparePlan(&movePlan, &moveErr),
                             "equal-size move plan should prepare");
        const QString staged = moveSrc + QStringLiteral(".compare-move-test.pending");
        movePlan.operations[0].stagedSourcePath = staged;
        failures += !require(QFile::rename(moveSrc, staged),
                             "staged move source should be simulated");
        const QString moveJournal = directory.filePath(QStringLiteral("eqmove-plan.json"));
        failures += !require(folderoperation::savePlan(moveJournal, movePlan, &moveErr),
                             "equal-size move journal should save with stagedSourcePath");
        folderoperation::Plan reloaded;
        failures += !require(folderoperation::loadPlan(moveJournal, &reloaded, &moveErr)
                                 && reloaded.operations.at(0).stagedSourcePath == staged,
                             "reloaded move journal should preserve stagedSourcePath");
        const folderoperation::Result moveRes = folderoperation::executePlan(&reloaded, moveJournal, 4);
        failures += !require(moveRes.ok
                                 && !QFileInfo::exists(staged)
                                 && !QFileInfo::exists(moveSrc)
                                 && readFile(moveDst) == QByteArray("NEW!"),
                             "move recovery with equal-size old destination must restore staged source and overwrite destination");
    }
#ifdef Q_OS_WIN
    failures += !require(folderoperation::journalPath(left, right)
                             == folderoperation::journalPath(left.toUpper(), right.toUpper()),
                         "journalPath should be case-insensitive on Windows");
#endif

    // v9.1.0 Batch 2: Fault-tolerant batch queue (Retry / Skip / SkipAll / Abort)
    {
        const QString ftLeft = directory.filePath(QStringLiteral("ft_left"));
        const QString ftRight = directory.filePath(QStringLiteral("ft_right"));
        QDir().mkpath(ftLeft);
        QDir().mkpath(ftRight);
        const QString f1 = ftLeft + QStringLiteral("/f1.txt");
        const QString f2 = ftLeft + QStringLiteral("/f2.txt");
        const QString f3 = ftLeft + QStringLiteral("/f3.txt");
        const QString d1 = ftRight + QStringLiteral("/f1.txt");
        const QString d2 = ftRight + QStringLiteral("/f2.txt");
        const QString d3 = ftRight + QStringLiteral("/f3.txt");
        failures += !require(writeFile(f1, QByteArray("ONE"))
                                 && writeFile(f2, QByteArray("TWO"))
                                 && writeFile(f3, QByteArray("THREE")),
                             "fault-tolerant queue fixtures should be written");

        // 1. Skip single failing item (missing source after prepare) while still committing f1 & f3
        folderoperation::Plan skipPlan = planFor(ftLeft, ftRight);
        skipPlan.operations.append(operation(folderoperation::CopyFile, f1, d1, QStringLiteral("f1.txt")));
        skipPlan.operations.append(operation(folderoperation::CopyFile, f2, d2, QStringLiteral("f2.txt")));
        skipPlan.operations.append(operation(folderoperation::CopyFile, f3, d3, QStringLiteral("f3.txt")));
        QString prepErr;
        failures += !require(folderoperation::preparePlan(&skipPlan, &prepErr),
                             "fault-tolerant skip plan should prepare");
        // Simulate f2 becoming unreadable/missing right before execution
        failures += !require(QFile::remove(f2), "simulate missing f2 before execution");
        int errorPrompts = 0;
        const folderoperation::Result skipRes = folderoperation::executePlan(
            &skipPlan, directory.filePath(QStringLiteral("ft-skip.json")), 4,
            {}, {}, {}, {},
            [&errorPrompts](const folderoperation::Operation& op, int, const QString&) {
                ++errorPrompts;
                return op.relativePath == QStringLiteral("f2.txt")
                    ? folderoperation::ErrorResolution::Skip
                    : folderoperation::ErrorResolution::Abort;
            });
        failures += !require(skipRes.ok && skipRes.skippedCount == 1 && errorPrompts == 1
                                 && readFile(d1) == QByteArray("ONE")
                                 && !QFileInfo::exists(d2)
                                 && readFile(d3) == QByteArray("THREE"),
                             "ErrorResolution::Skip must skip f2 and still commit f1 and f3");

        // 2. Retry fixes a transient failure on second attempt
        const QString rSrc = ftLeft + QStringLiteral("/retry.txt");
        const QString rDst = ftRight + QStringLiteral("/retry.txt");
        failures += !require(writeFile(rSrc, QByteArray("RETRY_OK")), "write retry fixture");
        folderoperation::Plan retryPlan = planFor(ftLeft, ftRight);
        retryPlan.operations.append(operation(folderoperation::CopyFile, rSrc, rDst, QStringLiteral("retry.txt")));
        failures += !require(folderoperation::preparePlan(&retryPlan, &prepErr), "prepare retry plan");
        const QString tmpHold = ftLeft + QStringLiteral("/retry.hold");
        failures += !require(QFile::rename(rSrc, tmpHold), "simulate transient lock/missing");
        int retryCalls = 0;
        const folderoperation::Result retryRes = folderoperation::executePlan(
            &retryPlan, directory.filePath(QStringLiteral("ft-retry.json")), 4,
            {}, {}, {}, {},
            [&](const folderoperation::Operation&, int, const QString&) {
                ++retryCalls;
                if (retryCalls == 1) {
                    QFile::rename(tmpHold, rSrc);
                    return folderoperation::ErrorResolution::Retry;
                }
                return folderoperation::ErrorResolution::Abort;
            });
        failures += !require(retryRes.ok && retryCalls == 1 && retryRes.skippedCount == 0
                                 && readFile(rDst) == QByteArray("RETRY_OK"),
                             "ErrorResolution::Retry must re-run and commit once error clears");

        // 3. SkipAll skips multiple failing files with only 1 prompt while committing healthy file
        const QString b1 = ftLeft + QStringLiteral("/bad1.txt");
        const QString b2 = ftLeft + QStringLiteral("/bad2.txt");
        const QString g1 = ftLeft + QStringLiteral("/good1.txt");
        failures += !require(writeFile(b1, QByteArray("B1")) && writeFile(b2, QByteArray("B2"))
                                 && writeFile(g1, QByteArray("G1")),
                             "write skip-all fixtures");
        folderoperation::Plan skipAllPlan = planFor(ftLeft, ftRight);
        skipAllPlan.operations.append(operation(folderoperation::CopyFile, b1, ftRight + QStringLiteral("/bad1.txt"), QStringLiteral("bad1.txt")));
        skipAllPlan.operations.append(operation(folderoperation::CopyFile, b2, ftRight + QStringLiteral("/bad2.txt"), QStringLiteral("bad2.txt")));
        skipAllPlan.operations.append(operation(folderoperation::CopyFile, g1, ftRight + QStringLiteral("/good1.txt"), QStringLiteral("good1.txt")));
        failures += !require(folderoperation::preparePlan(&skipAllPlan, &prepErr), "prepare skip-all plan");
        QFile::remove(b1);
        QFile::remove(b2);
        int skipAllPrompts = 0;
        const folderoperation::Result skipAllRes = folderoperation::executePlan(
            &skipAllPlan, directory.filePath(QStringLiteral("ft-skipall.json")), 4,
            {}, {}, {}, {},
            [&skipAllPrompts](const folderoperation::Operation&, int, const QString&) {
                ++skipAllPrompts;
                return folderoperation::ErrorResolution::SkipAll;
            });
        failures += !require(skipAllRes.ok && skipAllRes.skippedCount == 2 && skipAllPrompts == 1
                                 && readFile(ftRight + QStringLiteral("/good1.txt")) == QByteArray("G1"),
                             "ErrorResolution::SkipAll must prompt once, skip both failures, and commit good1.txt");

        // v9.2.0 Batch 3: Dual progress (current file bytes) + failedOrSkippedOperations + buildRetryPlan
        failures += !require(skipAllRes.failedOrSkippedOperations.size() == 2
                                 && skipAllRes.failedOrSkippedOperations.at(0).relativePath == QStringLiteral("bad1.txt")
                                 && skipAllRes.failedOrSkippedOperations.at(1).relativePath == QStringLiteral("bad2.txt"),
                             "executePlan should record all skipped/failed operations for one-click retry");

        failures += !require(writeFile(b1, QByteArray(16, 'X'))
                                 && writeFile(b2, QByteArray(24, 'Y')),
                             "restore missing source files for retry plan");
        folderoperation::Plan retryFromIssues = folderoperation::buildRetryPlan(
            skipAllPlan, skipAllRes.failedOrSkippedOperations);
        failures += !require(folderoperation::preparePlan(&retryFromIssues, &prepErr),
                             "buildRetryPlan should prepare cleanly once files are restored");
        bool sawPartialCurrentFile = false;
        quint64 maxCurrentFileTotal = 0;
        const folderoperation::Result retriedRes = folderoperation::executePlan(
            &retryFromIssues, directory.filePath(QStringLiteral("ft-retry-issues.json")), 4,
            {}, {},
            [&](const folderoperation::Progress& p) {
                if (p.currentFileBytesTotal > maxCurrentFileTotal) {
                    maxCurrentFileTotal = p.currentFileBytesTotal;
                }
                if (p.currentFileBytesTotal > 4
                    && p.currentFileBytesCompleted > 0
                    && p.currentFileBytesCompleted < p.currentFileBytesTotal) {
                    sawPartialCurrentFile = true;
                }
            });
        failures += !require(retriedRes.ok
                                 && retriedRes.failedOrSkippedOperations.isEmpty()
                                 && sawPartialCurrentFile
                                 && maxCurrentFileTotal == 24
                                 && readFile(ftRight + QStringLiteral("/bad1.txt")) == QByteArray(16, 'X')
                                 && readFile(ftRight + QStringLiteral("/bad2.txt")) == QByteArray(24, 'Y'),
                             "buildRetryPlan should stream current-file progress and commit all retried files");

        // Regression (v9.2.0 P1-1): buildRetryPlan must recover detached MoveFile stagedSourcePath instead of orphaning it
        const QString moveSrc = ftLeft + QStringLiteral("/detached_move.txt");
        const QString moveStaged = moveSrc + QStringLiteral(".compare-move-test.pending");
        const QString moveDst = ftRight + QStringLiteral("/detached_move.txt");
        failures += !require(writeFile(moveStaged, QByteArray("DETACHED_PAYLOAD")),
                             "seed detached staged move source");
        folderoperation::Operation detachedOp;
        detachedOp.type = folderoperation::MoveFile;
        detachedOp.sourcePath = moveSrc;
        detachedOp.destinationPath = moveDst;
        detachedOp.relativePath = QStringLiteral("detached_move.txt");
        detachedOp.stagedSourcePath = moveStaged;
        detachedOp.state = folderoperation::Failed;
        folderoperation::Plan retryDetached = folderoperation::buildRetryPlan(skipAllPlan, {detachedOp});
        failures += !require(QFileInfo::exists(moveSrc) && !QFileInfo::exists(moveStaged)
                                 && folderoperation::preparePlan(&retryDetached, &prepErr),
                             "buildRetryPlan should restore detached MoveFile stagedSourcePath back to sourcePath");
        const folderoperation::Result detachedRes = folderoperation::executePlan(
            &retryDetached, directory.filePath(QStringLiteral("ft-retry-detached.json")), 4);
        failures += !require(detachedRes.ok
                                 && !QFileInfo::exists(moveSrc)
                                 && readFile(moveDst) == QByteArray("DETACHED_PAYLOAD"),
                             "retrying recovered detached MoveFile must deliver payload without data loss");
    }

    if (failures == 0) {
        std::cout << "All folder operation tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
