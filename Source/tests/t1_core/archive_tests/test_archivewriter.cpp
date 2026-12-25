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
        QDir probeDir(QCoreApplication::applicationDirPath());
        QString realSamplesRoot;
        for (int depth = 0; depth < 6; ++depth) {
            const QString candidate = probeDir.filePath(QStringLiteral("_real_samples/08_archive"));
            if (QFileInfo::exists(candidate)) {
                realSamplesRoot = candidate;
                break;
            }
            if (!probeDir.cdUp()) break;
        }
        const QString encSrc = realSamplesRoot.isEmpty()
            ? QString()
            : realSamplesRoot + QStringLiteral("/encrypted_aes256_pass123456.zip");
        if (!encSrc.isEmpty() && QFileInfo::exists(encSrc)) {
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

        const QString gbkSrc = realSamplesRoot.isEmpty()
            ? QString()
            : realSamplesRoot + QStringLiteral("/legacy_gbk_filenames_v1.zip");
        if (!gbkSrc.isEmpty() && QFileInfo::exists(gbkSrc)) {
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

    // 4. v7.0.0-1: Atomic TAR & TAR.GZ write (Chinese names, >100-byte GNU LongLink, delete, cross-format ZIP <-> TAR.GZ)
    {
        require(archivewriter::isWritableArchivePath(QStringLiteral("a.zip"))
                    && archivewriter::isWritableArchivePath(QStringLiteral("a.tar"))
                    && archivewriter::isWritableArchivePath(QStringLiteral("a.tar.gz"))
                    && archivewriter::isWritableArchivePath(QStringLiteral("a.tgz"))
                    && !archivewriter::isWritableArchivePath(QStringLiteral("a.7z")),
                "isWritableArchivePath should accept zip/tar/tar.gz/tgz and reject 7z");

        const QString tarPath = temp.filePath(QStringLiteral("sample.tar"));
        const QString tgzPath = temp.filePath(QStringLiteral("sample.tar.gz"));
        const QString longName = QStringLiteral("very/deep/nested/directory/structure/for/gnu/longlink/verification/")
                                 + QStringLiteral("long_filename_exceeding_one_hundred_bytes_中文报告_v700.txt");
        QString err;

        archivewriter::WriteOperation t1;
        t1.kind = archivewriter::WriteOperation::PutBytes;
        t1.entryPath = QStringLiteral("docs/中文说明.txt");
        t1.payload = QByteArray("hello tar chinese");
        archivewriter::WriteOperation t2;
        t2.kind = archivewriter::WriteOperation::PutBytes;
        t2.entryPath = longName;
        t2.payload = QByteArray("long path payload");

        require(archivewriter::modifyArchive(tarPath, {t1, t2}, &err),
                "create .tar with Chinese and >100-byte GNU LongLink entries");
        require(archivewriter::modifyArchive(tgzPath, {t1, t2}, &err),
                "create .tar.gz with Chinese and >100-byte GNU LongLink entries");

        QVector<archivecompare::ArchiveEntry> tgzEntries;
        require(archivecompare::listArchiveEntries(tgzPath, &tgzEntries, &err) && tgzEntries.size() == 2,
                "listArchiveEntries should read back both entries from .tar.gz");

        const QString extracted = temp.filePath(QStringLiteral("tgz_extracted.txt"));
        require(archivecompare::extractEntry(tgzPath, longName, extracted, 1024 * 1024, &err),
                "extract >100-byte GNU LongLink entry from .tar.gz");
        QFile ef(extracted);
        require(ef.open(QIODevice::ReadOnly) && ef.readAll() == QByteArray("long path payload"),
                "extracted .tar.gz entry payload must match byte-for-byte");

        // Cross-format copy: TAR.GZ -> ZIP
        const QString destZip = temp.filePath(QStringLiteral("from_tgz.zip"));
        require(archivewriter::copyEntryBetweenArchives(
                    tgzPath, QStringLiteral("docs/中文说明.txt"), destZip, QStringLiteral("copied/说明.txt"), &err),
                "cross-format copyEntryBetweenArchives(tar.gz -> zip) should succeed");

        // Delete entry from .tar.gz
        require(archivewriter::deleteEntryFromArchive(tgzPath, longName, false, &err),
                "deleteEntryFromArchive on .tar.gz should succeed");
        QVector<archivecompare::ArchiveEntry> afterDel;
        require(archivecompare::listArchiveEntries(tgzPath, &afterDel, &err) && afterDel.size() == 1,
                "remaining entry count in .tar.gz should be 1 after delete");

        // v7.0.0-4 regression: preserve ./-prefixed TAR entries and case-sensitive names
        const QString dotTarPath = temp.filePath(QStringLiteral("dot_prefix.tar"));
        {
            auto makeHeader = [](const char* name, quint64 size) {
                QByteArray hdr(512, '\0');
                const int n = static_cast<int>(strlen(name));
                memcpy(hdr.data(), name, static_cast<size_t>(n));
                memcpy(hdr.data() + 100, "0000644\0", 8);
                memcpy(hdr.data() + 108, "0000000\0", 8);
                memcpy(hdr.data() + 116, "0000000\0", 8);
                const QByteArray sz = QByteArray::number(size, 8).rightJustified(11, '0');
                memcpy(hdr.data() + 124, sz.constData(), 11);
                memcpy(hdr.data() + 136, "00000000000\0", 12);
                memset(hdr.data() + 148, ' ', 8);
                hdr[156] = '0';
                memcpy(hdr.data() + 257, "ustar", 6);
                hdr[263] = '0';
                hdr[264] = '0';
                quint64 sum = 0;
                for (int i = 0; i < 512; ++i) sum += static_cast<unsigned char>(hdr[i]);
                const QByteArray cs = QByteArray::number(sum, 8).rightJustified(6, '0');
                memcpy(hdr.data() + 148, cs.constData(), 6);
                hdr[154] = '\0';
                hdr[155] = ' ';
                return hdr;
            };
            QFile tf(dotTarPath);
            if (require(tf.open(QIODevice::WriteOnly), "create ./-prefixed tar fixture")) {
                const QByteArray p1("keep dot A");
                const QByteArray p2("keep dot B");
                const QByteArray p3("drop me");
                tf.write(makeHeader("./alpha.txt", static_cast<quint64>(p1.size())));
                tf.write(p1);
                tf.write(QByteArray(512 - p1.size(), '\0'));
                tf.write(makeHeader("./Alpha.txt", static_cast<quint64>(p2.size())));
                tf.write(p2);
                tf.write(QByteArray(512 - p2.size(), '\0'));
                tf.write(makeHeader("./remove.txt", static_cast<quint64>(p3.size())));
                tf.write(p3);
                tf.write(QByteArray(512 - p3.size(), '\0'));
                tf.write(QByteArray(1024, '\0'));
                tf.close();
            }
        }
        require(archivewriter::deleteEntryFromArchive(dotTarPath, QStringLiteral("remove.txt"), false, &err),
                "delete single entry from ./-prefixed TAR should succeed");
        QVector<archivecompare::ArchiveEntry> afterDotDel;
        require(archivecompare::listArchiveEntries(dotTarPath, &afterDotDel, &err) && afterDotDel.size() == 2,
                "./-prefixed and case-sensitive TAR entries must NOT be silently dropped");
    }

    if (g_failures == 0) {
        std::cout << "All archive writer tests passed." << std::endl;
    }
    return g_failures == 0 ? 0 : 1;
}
