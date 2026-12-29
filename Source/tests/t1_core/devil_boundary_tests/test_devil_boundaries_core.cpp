#include "archivecomparer.h"
#include "archivewriter.h"
#include "atomicdocumentwriter.h"
#include "filecomparer.h"
#include "foldercomparer.h"
#include "folderoperation.h"
#include "foldersync.h"
#include "pagedtextindex.h"
#include "pagedtextpatch.h"
#include "structured_merge.h"
#include "tablecomparer.h"
#include "textcomparer.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <cstring>
#include <memory>
#include <vector>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#include <accctrl.h>
#include <aclapi.h>
#ifdef CopyFile
#undef CopyFile
#endif
#endif

namespace {

QByteArray sha256OfFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    QCryptographicHash h(QCryptographicHash::Sha256);
    while (!f.atEnd()) {
        h.addData(f.read(64 * 1024));
    }
    return h.result();
}

bool writeFileBytes(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && f.write(data) == data.size();
}

QStringList findTempResidueFiles(const QString& rootDir)
{
    QStringList leftovers;
    QDirIterator it(rootDir, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString name = it.fileName().toLower();
        if (name.endsWith(QStringLiteral(".tmp"))
            || name.endsWith(QStringLiteral(".part"))
            || name.contains(QStringLiteral(".bfc_tmp"))
            || name.contains(QStringLiteral(".qsavefile"))
            || name.endsWith(QStringLiteral(".new"))) {
            leftovers.append(it.filePath());
        }
    }
    return leftovers;
}

#ifdef Q_OS_WIN

std::wstring toExtendedWinPath(const QString& path)
{
    QString native = QDir::toNativeSeparators(path);
    while (native.size() > 3 && native.endsWith(QLatin1Char('\\'))) {
        native.chop(1);
    }
    if (native.startsWith(QStringLiteral("\\\\?\\"))) {
        return native.toStdWString();
    }
    if (native.startsWith(QStringLiteral("\\\\"))) {
        return (QStringLiteral("\\\\?\\UNC\\") + native.mid(2)).toStdWString();
    }
    return (QStringLiteral("\\\\?\\") + native).toStdWString();
}

class ScopedWinHandle final {
public:
    ScopedWinHandle() = default;
    explicit ScopedWinHandle(HANDLE h) noexcept : handle_(h) {}
    ~ScopedWinHandle() noexcept { reset(); }
    ScopedWinHandle(const ScopedWinHandle&) = delete;
    ScopedWinHandle& operator=(const ScopedWinHandle&) = delete;

    bool isValid() const noexcept
    {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }
    HANDLE get() const noexcept { return handle_; }
    void reset(HANDLE h = INVALID_HANDLE_VALUE) noexcept
    {
        if (isValid()) {
            CloseHandle(handle_);
        }
        handle_ = h;
    }

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

bool createLongDirectoryTree(const QString& absDir)
{
    const QString native = QDir::toNativeSeparators(absDir);
    const QStringList parts = native.split(QLatin1Char('\\'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return false;
    }
    QString cur = parts.first();
    for (int i = 1; i < parts.size(); ++i) {
        cur += QLatin1Char('\\') + parts.at(i);
        const std::wstring wcur = toExtendedWinPath(cur);
        if (!CreateDirectoryW(wcur.c_str(), nullptr)) {
            const DWORD err = GetLastError();
            if (err != ERROR_ALREADY_EXISTS) {
                return false;
            }
        }
    }
    return true;
}

bool writeLongPathFile(const QString& absPath, const QByteArray& data)
{
    const QString native = QDir::toNativeSeparators(absPath);
    const qsizetype slash = native.lastIndexOf(QLatin1Char('\\'));
    if (slash > 2 && !createLongDirectoryTree(native.left(slash))) {
        return false;
    }
    const std::wstring wp = toExtendedWinPath(native);
    ScopedWinHandle h(CreateFileW(
        wp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!h.isValid()) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok = data.isEmpty()
        ? TRUE
        : WriteFile(h.get(), data.constData(), static_cast<DWORD>(data.size()), &written, nullptr);
    return ok && written == static_cast<DWORD>(data.size());
}

void removeLongTreeRecursive(const std::wstring& wdir)
{
    const std::wstring pattern = wdir + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE find = FindFirstFileW(pattern.c_str(), &fd);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
                continue;
            }
            const std::wstring child = wdir + L"\\" + fd.cFileName;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
                RemoveDirectoryW(child.c_str());
                DeleteFileW(child.c_str());
            } else if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                SetFileAttributesW(child.c_str(), FILE_ATTRIBUTE_NORMAL);
                removeLongTreeRecursive(child);
            } else {
                SetFileAttributesW(child.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(child.c_str());
            }
        } while (FindNextFileW(find, &fd));
        FindClose(find);
    }
    SetFileAttributesW(wdir.c_str(), FILE_ATTRIBUTE_NORMAL);
    RemoveDirectoryW(wdir.c_str());
}

struct ScopedLongTreeCleanup {
    QString root;
    ~ScopedLongTreeCleanup()
    {
        if (!root.isEmpty()) {
            removeLongTreeRecursive(toExtendedWinPath(root));
        }
    }
};

struct ScopedReadOnlyGuard {
    QString path;
    bool active = false;
    bool apply(const QString& p)
    {
        path = p;
        const std::wstring wp = toExtendedWinPath(p);
        const DWORD attrs = GetFileAttributesW(wp.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            return false;
        }
        active = SetFileAttributesW(wp.c_str(), attrs | FILE_ATTRIBUTE_READONLY) != FALSE;
        return active;
    }
    ~ScopedReadOnlyGuard()
    {
        if (active) {
            const std::wstring wp = toExtendedWinPath(path);
            const DWORD attrs = GetFileAttributesW(wp.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES) {
                SetFileAttributesW(wp.c_str(), attrs & ~FILE_ATTRIBUTE_READONLY);
            }
        }
    }
};

struct ScopedDirAclDenyGuard {
    std::wstring path;
    PACL oldDacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    bool active = false;

    bool denyCurrentUser(const QString& dirPath, DWORD denyMask)
    {
        path = QDir::toNativeSeparators(dirPath).toStdWString();
        if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                                  nullptr, nullptr, &oldDacl, nullptr, &sd) != ERROR_SUCCESS) {
            return false;
        }
        WCHAR userName[256] = {};
        DWORD userLen = 256;
        if (!GetUserNameW(userName, &userLen)) {
            return false;
        }
        EXPLICIT_ACCESSW ea{};
        ea.grfAccessPermissions = denyMask;
        ea.grfAccessMode = DENY_ACCESS;
        ea.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        ea.Trustee.TrusteeForm = TRUSTEE_IS_NAME;
        ea.Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea.Trustee.ptstrName = userName;
        PACL newDacl = nullptr;
        if (SetEntriesInAclW(1, &ea, oldDacl, &newDacl) != ERROR_SUCCESS) {
            return false;
        }
        const DWORD res = SetNamedSecurityInfoW(
            path.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
            nullptr, nullptr, newDacl, nullptr);
        LocalFree(newDacl);
        active = (res == ERROR_SUCCESS);
        return active;
    }

    ~ScopedDirAclDenyGuard()
    {
        if (active && oldDacl) {
            SetNamedSecurityInfoW(
                path.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                nullptr, nullptr, oldDacl, nullptr);
        }
        if (sd) {
            LocalFree(sd);
        }
    }
};

#ifndef REPARSE_DATA_BUFFER_HEADER_SIZE
struct ReparseMountPointHeader {
    ULONG ReparseTag;
    USHORT ReparseDataLength;
    USHORT Reserved;
    USHORT SubstituteNameOffset;
    USHORT SubstituteNameLength;
    USHORT PrintNameOffset;
    USHORT PrintNameLength;
    WCHAR PathBuffer[1];
};
#endif

bool createNtfsJunction(const QString& junctionDir, const QString& targetDir)
{
    const std::wstring wJunc = QDir::toNativeSeparators(junctionDir).toStdWString();
    if (!CreateDirectoryW(wJunc.c_str(), nullptr)) {
        if (GetLastError() != ERROR_ALREADY_EXISTS) {
            return false;
        }
    }
    ScopedWinHandle h(CreateFileW(
        wJunc.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
        nullptr));
    if (!h.isValid()) {
        RemoveDirectoryW(wJunc.c_str());
        return false;
    }

    const std::wstring printName = QDir::toNativeSeparators(targetDir).toStdWString();
    const std::wstring substName = L"\\??\\" + printName;
    const USHORT substBytes = static_cast<USHORT>(substName.size() * sizeof(WCHAR));
    const USHORT printBytes = static_cast<USHORT>(printName.size() * sizeof(WCHAR));
    const size_t pathBytes = substBytes + sizeof(WCHAR) + printBytes + sizeof(WCHAR);
    const size_t totalSize = offsetof(ReparseMountPointHeader, PathBuffer) + pathBytes;

    std::vector<unsigned char> buf(totalSize, 0);
    auto* hdr = reinterpret_cast<ReparseMountPointHeader*>(buf.data());
    hdr->ReparseTag = IO_REPARSE_TAG_MOUNT_POINT;
    hdr->ReparseDataLength = static_cast<USHORT>(
        (offsetof(ReparseMountPointHeader, PathBuffer) - 8) + pathBytes);
    hdr->Reserved = 0;
    hdr->SubstituteNameOffset = 0;
    hdr->SubstituteNameLength = substBytes;
    hdr->PrintNameOffset = static_cast<USHORT>(substBytes + sizeof(WCHAR));
    hdr->PrintNameLength = printBytes;
    std::memcpy(hdr->PathBuffer, substName.c_str(), substBytes);
    std::memcpy(reinterpret_cast<unsigned char*>(hdr->PathBuffer) + hdr->PrintNameOffset,
                printName.c_str(), printBytes);

    DWORD bytesReturned = 0;
    const BOOL ok = DeviceIoControl(
        h.get(),
        FSCTL_SET_REPARSE_POINT,
        buf.data(),
        static_cast<DWORD>(totalSize),
        nullptr,
        0,
        &bytesReturned,
        nullptr);
    if (!ok) {
        h.reset();
        RemoveDirectoryW(wJunc.c_str());
        return false;
    }
    return true;
}

struct ScopedJunctionCleanup {
    QStringList paths;
    ~ScopedJunctionCleanup()
    {
        for (const QString& p : std::as_const(paths)) {
            const std::wstring wp = QDir::toNativeSeparators(p).toStdWString();
            RemoveDirectoryW(wp.c_str());
        }
    }
};

#endif // Q_OS_WIN

} // namespace

class DevilBoundariesCoreTests : public QObject {
    Q_OBJECT

private slots:
    void longPathsBeyond260AcrossEngines();
    void rareUnicodeEmojiAndSpecialWhitespace();
    void exclusiveLockedFilesGracefulDegradation();
    void readOnlyFilesAndPermissionDeniedDirs();
    void ntfsJunctionLoopsAndBrokenJunctions();
    void writebackFourInvariantsUnderMidFlightCancel();
};

void DevilBoundariesCoreTests::longPathsBeyond260AcrossEngines()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
#ifdef Q_OS_WIN
    ScopedLongTreeCleanup cleaner{temp.path()};
    const QString seg = QStringLiteral("deep_segment_0123456789_abcdef_");
    const QString deepRel = seg + QStringLiteral("1/")
        + seg + QStringLiteral("2/")
        + seg + QStringLiteral("3/")
        + seg + QStringLiteral("4/")
        + seg + QStringLiteral("5/")
        + seg + QStringLiteral("6/");
    const QString leftRoot = temp.filePath(QStringLiteral("left"));
    const QString rightRoot = temp.filePath(QStringLiteral("right"));
    const QString leftTxt = leftRoot + QLatin1Char('/') + deepRel + QStringLiteral("doc_long_name.txt");
    const QString rightTxt = rightRoot + QLatin1Char('/') + deepRel + QStringLiteral("doc_long_name.txt");
    const QString leftCsv = leftRoot + QLatin1Char('/') + deepRel + QStringLiteral("sheet_long_name.csv");
    const QString rightCsv = rightRoot + QLatin1Char('/') + deepRel + QStringLiteral("sheet_long_name.csv");
    const QString leftBin = leftRoot + QLatin1Char('/') + deepRel + QStringLiteral("blob_long_name.bin");
    const QString rightBin = rightRoot + QLatin1Char('/') + deepRel + QStringLiteral("blob_long_name.bin");

    QVERIFY2(leftTxt.size() > 280, qPrintable(QStringLiteral("path len=%1").arg(leftTxt.size())));
    QVERIFY(writeLongPathFile(leftTxt, "line1\nalpha_old\nline3\n"));
    QVERIFY(writeLongPathFile(rightTxt, "line1\nalpha_new\nline3\n"));
    QVERIFY(writeLongPathFile(leftCsv, "id,name,val\n1,a,10\n2,b,20\n"));
    QVERIFY(writeLongPathFile(rightCsv, "id,name,val\n1,a,10\n2,b,99\n"));
    QVERIFY(writeLongPathFile(leftBin, QByteArray(1024, 'A')));
    QVERIFY(writeLongPathFile(rightBin, QByteArray(1024, 'B')));

    // 1. Folder compare on >280-char paths
    foldercompare::FolderCompareOptions fOpt;
    fOpt.compareContent = true;
    const foldercompare::FolderCompareResult fRes =
        foldercompare::compareFolders(leftRoot, rightRoot, fOpt);
    QVERIFY2(fRes.ok, qPrintable(fRes.error));
    QCOMPARE(fRes.readErrorCount, 0);
    int diffFiles = 0;
    for (const auto& entry : fRes.entries) {
        if (!entry.isDirectory && foldercompare::isDifferentStatus(entry.status)) {
            ++diffFiles;
        }
    }
    QCOMPARE(diffFiles, 3);

    // 2. Text compare on >280-char paths
    const textcompare::TextCompareResult tRes = textcompare::compareTextFiles(leftTxt, rightTxt);
    QVERIFY2(tRes.ok, qPrintable(tRes.error));
    QCOMPARE(tRes.differences.size(), 1);

    // 3. Table compare on >280-char paths
    const tablecompare::TableCompareResult tblRes = tablecompare::compareTables(leftCsv, rightCsv);
    QVERIFY2(tblRes.ok, qPrintable(tblRes.error));
    int modifiedTblRows = 0;
    for (const auto& d : tblRes.differences) {
        if (d.kind == tablecompare::Modified) {
            ++modifiedTblRows;
        }
    }
    QCOMPARE(modifiedTblRows, 1);

    // 4. Binary compare on >280-char paths
    const bincompare::CompareResult binRes =
        bincompare::compareFiles(leftBin.toStdString(), rightBin.toStdString());
    QVERIFY2(binRes.ok, binRes.error.c_str());
    QVERIFY(!binRes.equal);

    // 5. PagedTextIndex open on >280-char path
    auto idx = std::make_shared<textwindow::PagedTextIndex>();
    QString idxErr;
    QVERIFY2(idx->buildIndex(leftTxt, QString(), nullptr, &idxErr), qPrintable(idxErr));
    QCOMPARE(idx->totalLines(), quint64(3));
#endif
}

void DevilBoundariesCoreTests::rareUnicodeEmojiAndSpecialWhitespace()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftDir = temp.filePath(QStringLiteral("left_🚀对比"));
    const QString rightDir = temp.filePath(QStringLiteral("right_🚀对比"));
    QDir().mkpath(leftDir);
    QDir().mkpath(rightDir);

    // CJK Ext-B (U+20000 𠀀), Emoji (🚀🔥), accented (café), Hebrew RTL (שלום), embedded spaces
    const QString exoticName = QString::fromUtf8(" 🚀_对比_𠀀𠀁_café_שלום _v1");
    const QString leftTxt = leftDir + QLatin1Char('/') + exoticName + QStringLiteral(".txt");
    const QString rightTxt = rightDir + QLatin1Char('/') + exoticName + QStringLiteral(".txt");
    const QString leftJson = leftDir + QLatin1Char('/') + exoticName + QStringLiteral(".json");
    const QString rightJson = rightDir + QLatin1Char('/') + exoticName + QStringLiteral(".json");
    const QString leftCsv = leftDir + QLatin1Char('/') + exoticName + QStringLiteral(".csv");
    const QString rightCsv = rightDir + QLatin1Char('/') + exoticName + QStringLiteral(".csv");

    QVERIFY(writeFileBytes(leftTxt, QByteArray("第一行 🚀 𠀀\n第二行 café\n")));
    QVERIFY(writeFileBytes(rightTxt, QByteArray("第一行 🚀 𠀀\n第二行 naïve 🔥\n")));
    QVERIFY(writeFileBytes(leftJson, QByteArray("{\"🚀键\":\"𠀀值\",\"n\":1}")));
    QVERIFY(writeFileBytes(rightJson, QByteArray("{\"n\":1,\"🚀键\":\"𠀀值\"}")));
    QVERIFY(writeFileBytes(leftCsv, QByteArray("id,名称🚀\n1,𠀀旧值\n2,שלום\n")));
    QVERIFY(writeFileBytes(rightCsv, QByteArray("id,名称🚀\n1,𠀀新值🔥\n2,שלום\n")));

    foldercompare::FolderCompareOptions fOpt;
    fOpt.compareContent = true;
    const auto fRes = foldercompare::compareFolders(leftDir, rightDir, fOpt);
    QVERIFY2(fRes.ok, qPrintable(fRes.error));
    QCOMPARE(fRes.readErrorCount, 0);

    const auto tRes = textcompare::compareTextFiles(leftTxt, rightTxt);
    QVERIFY2(tRes.ok, qPrintable(tRes.error));
    QCOMPARE(tRes.differences.size(), 1);

    textcompare::TextCompareOptions jOpt;
    jOpt.structuredFormat = textcompare::StructuredFormat::Json;
    const auto jRes = textcompare::compareTextFiles(leftJson, rightJson, jOpt);
    QVERIFY2(jRes.ok, qPrintable(jRes.error));
    QCOMPARE(jRes.differences.size(), 0); // key-order immune even with Emoji/Ext-B keys

    const auto tblRes = tablecompare::compareTables(leftCsv, rightCsv);
    QVERIFY2(tblRes.ok, qPrintable(tblRes.error));
    int modifiedTbl = 0;
    for (const auto& d : tblRes.differences) {
        if (d.kind == tablecompare::Modified) {
            ++modifiedTbl;
        }
    }
    QCOMPARE(modifiedTbl, 1);

    // ZIP round-trip with Unicode/Emoji entry names
    const QString zipA = temp.filePath(QStringLiteral("unicode_🚀_A.zip"));
    const QString zipB = temp.filePath(QStringLiteral("unicode_🚀_B.zip"));
    archivewriter::WriteOperation opA;
    opA.kind = archivewriter::WriteOperation::PutBytes;
    opA.entryPath = QString::fromUtf8("目录🚀/𠀀_café.txt");
    opA.payload = QByteArray("payload-A-🚀");
    QString zErr;
    QVERIFY2(archivewriter::modifyArchive(zipA, {opA}, &zErr), qPrintable(zErr));
    opA.payload = QByteArray("payload-B-🔥");
    QVERIFY2(archivewriter::modifyArchive(zipB, {opA}, &zErr), qPrintable(zErr));
    const auto aRes = archivecompare::compareArchives(zipA, zipB);
    QVERIFY2(aRes.ok, qPrintable(aRes.error));
    QCOMPARE(aRes.differences.size(), 1);
    QCOMPARE(aRes.differences.first().status, archivecompare::Different);
}

void DevilBoundariesCoreTests::exclusiveLockedFilesGracefulDegradation()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString leftDir = temp.filePath(QStringLiteral("left"));
    const QString rightDir = temp.filePath(QStringLiteral("right"));
    const QString lockedLeft = leftDir + QStringLiteral("/locked.csv");
    const QString normalRight = rightDir + QStringLiteral("/locked.csv");
    const QString siblingLeft = leftDir + QStringLiteral("/sibling.txt");
    const QString siblingRight = rightDir + QStringLiteral("/sibling.txt");

    QVERIFY(writeFileBytes(lockedLeft, "id,val\n1,original\n"));
    QVERIFY(writeFileBytes(normalRight, "id,val\n1,modified\n"));
    QVERIFY(writeFileBytes(siblingLeft, "same-sibling\n"));
    QVERIFY(writeFileBytes(siblingRight, "same-sibling\n"));
    const QByteArray origHash = sha256OfFile(lockedLeft);
    QVERIFY(!origHash.isEmpty());

#ifdef Q_OS_WIN
    {
        const std::wstring wLocked = toExtendedWinPath(lockedLeft);
        ScopedWinHandle exclLock(CreateFileW(
            wLocked.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0, // Exclusive lock: no read/write/delete sharing
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr));
        QVERIFY2(exclLock.isValid(), "Failed to acquire Win32 exclusive lock");

        // Folder compare: must not crash, must report read error on locked file & still compare sibling
        foldercompare::FolderCompareOptions fOpt;
        fOpt.compareContent = true;
        const auto fRes = foldercompare::compareFolders(leftDir, rightDir, fOpt);
        QVERIFY(fRes.ok);
        QVERIFY(fRes.readErrorCount >= 1);
        bool siblingEqual = false;
        bool lockedReadErr = false;
        for (const auto& e : fRes.entries) {
            if (e.relativePath == QStringLiteral("sibling.txt") && e.status == foldercompare::Equal) {
                siblingEqual = true;
            }
            if (e.relativePath == QStringLiteral("locked.csv") && e.status == foldercompare::ReadError) {
                lockedReadErr = true;
            }
        }
        QVERIFY(siblingEqual);
        QVERIFY(lockedReadErr);

        // Text / Table / Binary compare on locked file: clean failure with non-empty diagnostic
        const auto tRes = textcompare::compareTextFiles(lockedLeft, normalRight);
        QVERIFY(!tRes.ok);
        QVERIFY(!tRes.error.trimmed().isEmpty());

        const auto tblRes = tablecompare::compareTables(lockedLeft, normalRight);
        QVERIFY(!tblRes.ok);
        QVERIFY(!tblRes.error.trimmed().isEmpty());

        const auto bRes = bincompare::compareFiles(lockedLeft.toStdString(), normalRight.toStdString());
        QVERIFY(!bRes.ok);
        QVERIFY(!bRes.error.empty());

        // Atomic writeback to exclusively locked file must fail cleanly with zero temp residue
        QString writeErr;
        QVERIFY(!atomicwriter::writeBytes(lockedLeft, QByteArray("corrupt?"), &writeErr));
        QVERIFY(!writeErr.trimmed().isEmpty());
        QVERIFY2(findTempResidueFiles(leftDir).isEmpty(),
                 qPrintable(findTempResidueFiles(leftDir).join(QStringLiteral(", "))));
    }
    // After unlock: original file SHA-256 100% untouched
    QCOMPARE(sha256OfFile(lockedLeft), origHash);
#endif
}

void DevilBoundariesCoreTests::readOnlyFilesAndPermissionDeniedDirs()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
#ifdef Q_OS_WIN
    // 1. Read-only target file: atomic writeback & PagedTextPatch must fail cleanly without corruption
    const QString roFile = temp.filePath(QStringLiteral("readonly.txt"));
    QVERIFY(writeFileBytes(roFile, "lineA\r\nlineB\r\n"));
    const QByteArray origHash = sha256OfFile(roFile);

    auto idx = std::make_shared<textwindow::PagedTextIndex>();
    QVERIFY(idx->buildIndex(roFile));
    atomicwriter::FileSnapshot snap;
    QVERIFY(atomicwriter::captureSnapshot(roFile, &snap));
    textwindow::PagedTextPatch patch;
    patch.reset(idx, snap);
    QVERIFY(patch.replaceLineRange(0, 1, {QStringLiteral("lineA_patched")}));

    {
        ScopedReadOnlyGuard roGuard;
        QVERIFY(roGuard.apply(roFile));

        QString err;
        QVERIFY(!atomicwriter::writeBytes(roFile, QByteArray("overwrite"), &err));
        QVERIFY(!err.trimmed().isEmpty());

        QString patchErr;
        QVERIFY(!patch.writeAtomically(roFile, nullptr, &patchErr));
        QVERIFY(!patchErr.trimmed().isEmpty());
        // Core P1-2 / UI P0-2 regression: failed commit must NOT destroy base_ or lose patches
        QVERIFY(patch.isOpen());
        QVERIFY(patch.isDirty());
        textwindow::PagedLineInfo afterFailLine;
        QVERIFY(patch.readLine(0, &afterFailLine));
        QCOMPARE(afterFailLine.text, QStringLiteral("lineA_patched"));

        QVERIFY2(findTempResidueFiles(temp.path()).isEmpty(),
                 qPrintable(findTempResidueFiles(temp.path()).join(QStringLiteral(", "))));
    }
    QCOMPARE(sha256OfFile(roFile), origHash);
    // Retry save after clearing read-only attribute must succeed cleanly
    QString retryErr;
    QVERIFY2(patch.writeAtomically(roFile, nullptr, &retryErr), qPrintable(retryErr));
    QFile retried(roFile);
    QVERIFY(retried.open(QIODevice::ReadOnly));
    QCOMPARE(retried.readAll(), QByteArray("lineA_patched\r\nlineB\r\n"));

    // 2. Permission-denied subdirectory during FolderCompare (graceful error, readable siblings succeed)
    const QString leftRoot = temp.filePath(QStringLiteral("acl_left"));
    const QString rightRoot = temp.filePath(QStringLiteral("acl_right"));
    const QString secretLeft = leftRoot + QStringLiteral("/no_access");
    QDir().mkpath(secretLeft);
    QDir().mkpath(rightRoot + QStringLiteral("/no_access"));
    QVERIFY(writeFileBytes(secretLeft + QStringLiteral("/hidden.txt"), "topsecret"));
    QVERIFY(writeFileBytes(leftRoot + QStringLiteral("/ok.txt"), "hello"));
    QVERIFY(writeFileBytes(rightRoot + QStringLiteral("/ok.txt"), "world"));

    {
        ScopedDirAclDenyGuard denyRead;
        QVERIFY(denyRead.denyCurrentUser(secretLeft, FILE_LIST_DIRECTORY | FILE_TRAVERSE | GENERIC_READ));

        foldercompare::FolderCompareOptions fOpt;
        fOpt.compareContent = true;
        const auto fRes = foldercompare::compareFolders(leftRoot, rightRoot, fOpt);
        QVERIFY(fRes.ok);
        bool okCompared = false;
        for (const auto& e : fRes.entries) {
            if (e.relativePath == QStringLiteral("ok.txt") && e.status == foldercompare::Different) {
                okCompared = true;
            }
        }
        QVERIFY(okCompared);
    }

    // 3. Write-denied target directory for atomicwriter & folderoperation
    const QString writeDeniedDir = temp.filePath(QStringLiteral("write_denied"));
    QDir().mkpath(writeDeniedDir);
    const QString srcFile = temp.filePath(QStringLiteral("src_copy.txt"));
    QVERIFY(writeFileBytes(srcFile, "payload"));
    {
        ScopedDirAclDenyGuard denyWrite;
        QVERIFY(denyWrite.denyCurrentUser(writeDeniedDir, FILE_ADD_FILE | FILE_ADD_SUBDIRECTORY | GENERIC_WRITE));

        QString wErr;
        QVERIFY(!atomicwriter::writeBytes(writeDeniedDir + QStringLiteral("/out.txt"), "abc", &wErr));
        QVERIFY(!wErr.trimmed().isEmpty());

        folderoperation::Plan plan;
        folderoperation::Operation op;
        op.type = folderoperation::CopyFile;
        op.sourcePath = srcFile;
        op.destinationPath = writeDeniedDir + QStringLiteral("/copied.txt");
        op.relativePath = QStringLiteral("copied.txt");
        plan.operations.append(op);
        const QString journalFile = temp.filePath(QStringLiteral("op_journal.json"));
        const auto opRes = folderoperation::executePlan(&plan, journalFile, 64 * 1024);
        QVERIFY(!opRes.ok);
        QVERIFY(!opRes.error.trimmed().isEmpty());
    }
#endif
}

void DevilBoundariesCoreTests::ntfsJunctionLoopsAndBrokenJunctions()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
#ifdef Q_OS_WIN
    const QString leftRoot = temp.filePath(QStringLiteral("j_left"));
    const QString rightRoot = temp.filePath(QStringLiteral("j_right"));
    QDir().mkpath(leftRoot + QStringLiteral("/sub"));
    QDir().mkpath(rightRoot + QStringLiteral("/sub"));
    QVERIFY(writeFileBytes(leftRoot + QStringLiteral("/normal.txt"), "left-v1"));
    QVERIFY(writeFileBytes(rightRoot + QStringLiteral("/normal.txt"), "right-v2"));

    ScopedJunctionCleanup cleanup;
    const QString leftLoop = leftRoot + QStringLiteral("/sub/loop_back");
    const QString rightLoop = rightRoot + QStringLiteral("/sub/loop_back");
    const QString leftBroken = leftRoot + QStringLiteral("/broken_junc");
    const QString rightBroken = rightRoot + QStringLiteral("/broken_junc");
    cleanup.paths << leftLoop << rightLoop << leftBroken << rightBroken;

    QVERIFY2(createNtfsJunction(leftLoop, leftRoot), "Failed to create left NTFS junction loop");
    QVERIFY2(createNtfsJunction(rightLoop, rightRoot), "Failed to create right NTFS junction loop");
    QVERIFY2(createNtfsJunction(leftBroken, temp.filePath(QStringLiteral("does_not_exist_L"))),
             "Failed to create left broken junction");
    QVERIFY2(createNtfsJunction(rightBroken, temp.filePath(QStringLiteral("does_not_exist_R"))),
             "Failed to create right broken junction");

    for (bool compareSymlinks : {false, true}) {
        foldercompare::FolderCompareOptions opt;
        opt.compareContent = true;
        opt.compareSymlinks = compareSymlinks;

        QElapsedTimer timer;
        timer.start();
        const auto res = foldercompare::compareFolders(leftRoot, rightRoot, opt);
        QVERIFY2(timer.elapsed() < 5000, "Junction loop caused hang or excessive recursion");
        QVERIFY2(res.ok, qPrintable(res.error));
        QVERIFY2(res.entries.size() < 200, "Junction loop expanded unbounded entries");

        bool foundNormalDiff = false;
        for (const auto& e : res.entries) {
            if (e.relativePath == QStringLiteral("normal.txt")
                && foldercompare::isDifferentStatus(e.status)) {
                foundNormalDiff = true;
            }
        }
        QVERIFY(foundNormalDiff);
    }
#endif
}

void DevilBoundariesCoreTests::writebackFourInvariantsUnderMidFlightCancel()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    // 1. atomicwriter::writeStream aborted mid-stream preserves SHA-256 and leaves zero temp files
    const QString docPath = temp.filePath(QStringLiteral("stream_target.txt"));
    QVERIFY(writeFileBytes(docPath, "intact-original-content\r\nline2\r\n"));
    const QByteArray origDocHash = sha256OfFile(docPath);

    QString streamErr;
    const bool streamOk = atomicwriter::writeStream(
        docPath,
        [](QIODevice& out, QString* cbErr) {
            out.write("partial-corrupted-write");
            if (cbErr) {
                *cbErr = QStringLiteral("用户中途取消写入。");
            }
            return false;
        },
        nullptr,
        &streamErr);
    QVERIFY(!streamOk);
    QVERIFY(!streamErr.trimmed().isEmpty());
    QCOMPARE(sha256OfFile(docPath), origDocHash);
    QVERIFY(findTempResidueFiles(temp.path()).isEmpty());

    // 2. PagedTextPatch detects external modification via snapshot guard & refuses silent clobber
    auto idx = std::make_shared<textwindow::PagedTextIndex>();
    QVERIFY(idx->buildIndex(docPath));
    atomicwriter::FileSnapshot oldSnap;
    QVERIFY(atomicwriter::captureSnapshot(docPath, &oldSnap));
    textwindow::PagedTextPatch patch;
    patch.reset(idx, oldSnap);
    QVERIFY(patch.replaceLineRange(0, 1, {QStringLiteral("my-edit")}));
    idx->close();

    QVERIFY(writeFileBytes(docPath, "external-process-updated-this-file\r\nline2\r\n"));
    const QByteArray extHash = sha256OfFile(docPath);
    QVERIFY(extHash != origDocHash);

    QVERIFY(idx->buildIndex(docPath));
    QString conflictErr;
    QVERIFY(!patch.writeAtomically(docPath, nullptr, &conflictErr));
    QVERIFY(!conflictErr.trimmed().isEmpty());
    QCOMPARE(sha256OfFile(docPath), extHash);
    QVERIFY(findTempResidueFiles(temp.path()).isEmpty());

    // 3. ArchiveWriter rejects path traversal entry without corrupting existing archive
    const QString zipPath = temp.filePath(QStringLiteral("safe.zip"));
    archivewriter::WriteOperation goodOp;
    goodOp.kind = archivewriter::WriteOperation::PutBytes;
    goodOp.entryPath = QStringLiteral("ok/file.txt");
    goodOp.payload = QByteArray("hello-zip");
    QString zErr;
    QVERIFY2(archivewriter::modifyArchive(zipPath, {goodOp}, &zErr), qPrintable(zErr));
    const QByteArray origZipHash = sha256OfFile(zipPath);

    archivewriter::WriteOperation evilOp;
    evilOp.kind = archivewriter::WriteOperation::PutBytes;
    evilOp.entryPath = QStringLiteral("../../escape.txt");
    evilOp.payload = QByteArray("evil");
    QString evilErr;
    QVERIFY(!archivewriter::modifyArchive(zipPath, {evilOp}, &evilErr));
    QVERIFY(!evilErr.trimmed().isEmpty());
    QCOMPARE(sha256OfFile(zipPath), origZipHash);
    QVERIFY(findTempResidueFiles(temp.path()).isEmpty());

    // 4. Core P0-1 regression: UTF-8 BOM file patched via PagedTextPatch must NOT inject mid-file BOMs
    const QString bomPath = temp.filePath(QStringLiteral("utf8_bom.txt"));
    const QByteArray bomOrig = QByteArray("\xEF\xBB\xBFline0\r\nline1\r\nline2\r\n");
    QVERIFY(writeFileBytes(bomPath, bomOrig));
    auto bomIdx = std::make_shared<textwindow::PagedTextIndex>();
    QVERIFY(bomIdx->buildIndex(bomPath));
    atomicwriter::FileSnapshot bomSnap;
    QVERIFY(atomicwriter::captureSnapshot(bomPath, &bomSnap));
    textwindow::PagedTextPatch bomPatch;
    bomPatch.reset(bomIdx, bomSnap);
    QVERIFY(bomPatch.replaceLineRange(0, 1, {QStringLiteral("patched0"), QStringLiteral("inserted1")}));
    QString bomErr;
    QVERIFY2(bomPatch.writeAtomically(bomPath, nullptr, &bomErr), qPrintable(bomErr));
    QFile bomCheck(bomPath);
    QVERIFY(bomCheck.open(QIODevice::ReadOnly));
    const QByteArray bomSaved = bomCheck.readAll();
    QCOMPARE(bomSaved, QByteArray("\xEF\xBB\xBFpatched0\r\ninserted1\r\nline1\r\nline2\r\n"));
    QCOMPARE(bomSaved.count("\xEF\xBB\xBF"), 1);

    // 5. Core P1-1 regression: legacy Windows-1252 file refuses unrepresentable chars cleanly
    const QString w1252Path = temp.filePath(QStringLiteral("latin1.txt"));
    const QByteArray w1252Orig = QByteArray("caf\xE9\r\nline2\r\n");
    QVERIFY(writeFileBytes(w1252Path, w1252Orig));
    const QByteArray w1252Hash = sha256OfFile(w1252Path);
    auto wIdx = std::make_shared<textwindow::PagedTextIndex>();
    QVERIFY(wIdx->buildIndex(w1252Path, QStringLiteral("windows-1252")));
    atomicwriter::FileSnapshot wSnap;
    QVERIFY(atomicwriter::captureSnapshot(w1252Path, &wSnap));
    textwindow::PagedTextPatch wPatch;
    wPatch.reset(wIdx, wSnap);
    QVERIFY(wPatch.replaceLineRange(0, 1, {QString::fromUtf8("中文😀")}));
    QString lossyErr;
    QVERIFY(!wPatch.writeAtomically(w1252Path, nullptr, &lossyErr));
    QVERIFY(!lossyErr.trimmed().isEmpty());
    QCOMPARE(sha256OfFile(w1252Path), w1252Hash);

    // 6. Core P1-3 regression: multi-doc YAML 3-way merge dropping to 1 doc then restoring 2nd doc keeps '---'
    const QString yBase = QStringLiteral("kind: A\nname: one\n---\nkind: B\nname: two\nreplicas: 1\n");
    const QString yLeft = QStringLiteral("kind: A\nname: one\n");
    const QString yRight = QStringLiteral("kind: A\nname: one\n---\nkind: B\nname: two\nreplicas: 3\n");
    semantic::StructuredMergeOptions yOpt;
    yOpt.format = textcompare::StructuredFormat::Yaml;
    semantic::StructuredMergeResult yRes = semantic::mergeDocumentsThreeWay(yBase, yLeft, yRight, yOpt);
    QVERIFY2(yRes.ok, qPrintable(yRes.error));
    QVERIFY(yRes.conflictCount >= 1);
    QString yErr;
    QVERIFY2(semantic::applyChoiceToAllConflicts(&yRes, semantic::MergeChoice::Right, &yErr), qPrintable(yErr));
    QVERIFY2(yRes.mergedText.contains(QStringLiteral("---")), qPrintable(yRes.mergedText));
    QVERIFY2(yRes.mergedText.contains(QStringLiteral("replicas: 3")), qPrintable(yRes.mergedText));

    // 7. v9.0.0 Bug 5 regression: PagedTextPatch batch adoption reuses single read handle across thousands of lines
    {
        const QString bigPath = temp.filePath(QStringLiteral("adopt_batch_2500.txt"));
        QByteArray bigContent;
        bigContent.reserve(2500 * 32);
        for (int i = 0; i < 2500; ++i) {
            bigContent.append("row_");
            bigContent.append(QByteArray::number(i));
            bigContent.append("_payload_abcdef\n");
        }
        QVERIFY(writeFileBytes(bigPath, bigContent));
        auto bigIdx = std::make_shared<textwindow::PagedTextIndex>();
        QVERIFY(bigIdx->buildIndex(bigPath, QStringLiteral("utf-8")));
        atomicwriter::FileSnapshot bigSnap;
        QVERIFY(atomicwriter::captureSnapshot(bigPath, &bigSnap));
        textwindow::PagedTextPatch bigPatch;
        bigPatch.reset(bigIdx, bigSnap);
        QVERIFY(bigPatch.replaceLineRange(1000, 3, {QStringLiteral("PATCHED_A"), QStringLiteral("PATCHED_B")}));
        QVector<QString> adopted;
        QString adoptErr;
        QVERIFY2(bigPatch.readExactLinesForAdoption(100, 2000, &adopted, &adoptErr), qPrintable(adoptErr));
        QCOMPARE(adopted.size(), 2000);
        QCOMPARE(adopted.at(0), QStringLiteral("row_100_payload_abcdef"));
        QCOMPARE(adopted.at(899), QStringLiteral("row_999_payload_abcdef"));
        QCOMPARE(adopted.at(900), QStringLiteral("PATCHED_A"));
        QCOMPARE(adopted.at(901), QStringLiteral("PATCHED_B"));
        QCOMPARE(adopted.at(902), QStringLiteral("row_1003_payload_abcdef"));
        QCOMPARE(adopted.at(1999), QStringLiteral("row_2100_payload_abcdef"));
    }
}

QTEST_MAIN(DevilBoundariesCoreTests)
#include "test_devil_boundaries_core.moc"
