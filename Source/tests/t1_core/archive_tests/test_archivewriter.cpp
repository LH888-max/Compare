#include "archivecomparer.h"
#include "archivewriter.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>

namespace {

int g_failures = 0;

bool require(bool condition, const char* message)
{
    if (!condition) {
        ++g_failures;
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

QByteArray fileSha256(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!require(temp.isValid(), "temporary dir should be valid")) {
        return 1;
    }

    // 1. Path traversal (ZipSlip) rejection
    {
        QString norm, err;
        require(!archivewriter::validateEntryPath(QStringLiteral("../evil.txt"), &norm, &err),
                "ZipSlip .. path must be rejected");
        require(!archivewriter::validateEntryPath(QStringLiteral("C:/abs/file.txt"), &norm, &err),
                "Drive letter absolute path must be rejected");
        require(archivewriter::validateEntryPath(QStringLiteral("\\docs\\中文 报告.txt"), &norm, &err)
                    && norm == QStringLiteral("docs/中文 报告.txt"),
                "Backslashes and leading slash should normalize cleanly");
    }

    // 2. Create, add, replace, delete, and cross-archive copy with SHA-256 verification
    {
        const QString zipA = temp.filePath(QStringLiteral("left.zip"));
        const QString zipB = temp.filePath(QStringLiteral("right.zip"));
        const QString localDoc = temp.filePath(QStringLiteral("local.txt"));
        {
            QFile f(localDoc);
            require(f.open(QIODevice::WriteOnly) && f.write("hello-local-2026") == 16,
                    "write local file");
        }

        archivewriter::WriteOperation op1;
        op1.kind = archivewriter::WriteOperation::PutBytes;
        op1.entryPath = QStringLiteral("folder/中文配置.json");
        op1.payload = QByteArray("{\"k\":1,\"text\":\"你好世界\"}\n").repeated(120);

        archivewriter::WriteOperation op2;
        op2.kind = archivewriter::WriteOperation::PutBytes;
        op2.entryPath = QStringLiteral("keep/untouched.bin");
        op2.payload = QByteArray("UNTOUCHED-PAYLOAD-987654321");

        QString err;
        require(archivewriter::modifyArchive(zipA, {op1, op2}, &err),
                "create new zipA with two entries");
        require(archivewriter::addLocalFileToArchive(zipA, localDoc, QStringLiteral("added/local.txt"), &err),
                "add local file to zipA");

        QVector<archivecompare::ArchiveEntry> entriesA;
        require(archivecompare::listArchiveEntries(zipA, &entriesA, &err) && entriesA.size() == 3,
                "zipA should list 3 entries");

        // Copy entry from zipA into zipB
        if (!require(archivewriter::copyEntryBetweenArchives(
                         zipA, QStringLiteral("folder/中文配置.json"), zipB, QString(), &err),
                     "copy Chinese-named entry from zipA to zipB")) {
            std::cerr << "  detail: " << err.toStdString() << std::endl;
        }

        // Extract from zipB and verify exact payload byte equality
        const QString extractedB = temp.filePath(QStringLiteral("extracted_b.json"));
        err.clear();
        if (!require(archivecompare::extractEntry(
                         zipB, QStringLiteral("folder/中文配置.json"), extractedB, 10 * 1024 * 1024, &err),
                     "extract copied entry from zipB")) {
            std::cerr << "  detail: " << err.toStdString() << std::endl;
        }
        QFile eb(extractedB);
        require(eb.open(QIODevice::ReadOnly) && eb.readAll() == op1.payload,
                "extracted payload from zipB must match original bytes exactly");

        // Delete directory prefix 'folder' from zipA while preserving untouched entry CRC
        quint32 untouchedCrcBefore = 0;
        for (const auto& e : entriesA) {
            if (e.path == QLatin1String("keep/untouched.bin")) {
                untouchedCrcBefore = e.crc32;
            }
        }
        require(archivewriter::deleteEntryFromArchive(zipA, QStringLiteral("folder"), true, &err),
                "delete folder prefix from zipA");

        QVector<archivecompare::ArchiveEntry> entriesAfterDel;
        require(archivecompare::listArchiveEntries(zipA, &entriesAfterDel, &err)
                    && entriesAfterDel.size() == 2,
                "zipA should have 2 entries after deleting folder/");
        quint32 untouchedCrcAfter = 0;
        for (const auto& e : entriesAfterDel) {
            if (e.path == QLatin1String("keep/untouched.bin")) {
                untouchedCrcAfter = e.crc32;
            }
        }
        require(untouchedCrcBefore != 0 && untouchedCrcBefore == untouchedCrcAfter,
                "untouched passthrough entry must preserve exact CRC32");
    }

    // 3. Real complex samples validation (if present on local machine)
    {
        const QString realSamplesRoot = QStringLiteral("D:/software/CompareDev/_real_samples/08_archive");
        const QString encSrc = realSamplesRoot + QStringLiteral("/encrypted_aes256_pass123456.zip");
        if (QFileInfo::exists(encSrc)) {
            const QString encCopy = temp.filePath(QStringLiteral("enc_copy.zip"));
            require(QFile::copy(encSrc, encCopy), "copy encrypted zip sample");
            const QByteArray shaBefore = fileSha256(encCopy);
            QString err;
            require(!archivewriter::deleteEntryFromArchive(encCopy, QStringLiteral("any.txt"), false, &err)
                        && !err.isEmpty(),
                    "modifying encrypted archive must be safely rejected");
            require(fileSha256(encCopy) == shaBefore,
                    "rejected encrypted archive must remain byte-for-byte unchanged");
        }

        const QString gbkSrc = realSamplesRoot + QStringLiteral("/legacy_gbk_filenames_v1.zip");
        if (QFileInfo::exists(gbkSrc)) {
            const QString gbkCopy = temp.filePath(QStringLiteral("gbk_copy.zip"));
            require(QFile::copy(gbkSrc, gbkCopy), "copy legacy GBK zip sample");
            QVector<archivecompare::ArchiveEntry> beforeEntries;
            QString err;
            require(archivecompare::listArchiveEntries(gbkCopy, &beforeEntries, &err) && !beforeEntries.isEmpty(),
                    "list legacy GBK archive entries before edit");

            archivewriter::WriteOperation addOp;
            addOp.kind = archivewriter::WriteOperation::PutBytes;
            addOp.entryPath = QStringLiteral("v680_added/说明.txt");
            addOp.payload = QByteArray("GBK passthrough verification");
            require(archivewriter::modifyArchive(gbkCopy, {addOp}, &err),
                    "append UTF-8 entry into legacy GBK zip without corrupting existing GBK entries");

            QVector<archivecompare::ArchiveEntry> afterEntries;
            require(archivecompare::listArchiveEntries(gbkCopy, &afterEntries, &err)
                        && afterEntries.size() == beforeEntries.size() + 1,
                    "legacy GBK zip should preserve all original entries plus added entry");
        }
    }

    if (g_failures == 0) {
        std::cout << "All archive writer tests passed." << std::endl;
    }
    return g_failures == 0 ? 0 : 1;
}
