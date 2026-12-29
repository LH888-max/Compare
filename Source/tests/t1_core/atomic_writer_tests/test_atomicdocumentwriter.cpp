#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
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

QByteArray readAllBytes(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool writeRawBytes(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

QByteArray sha256Hex(const QByteArray& data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!require(temp.isValid(), "temporary dir should be valid")) {
        return 1;
    }

    // 1. Snapshot capture + tamper detection + atomic overwrite
    {
        const QString target = temp.filePath(QStringLiteral("doc.txt"));
        const QByteArray initial("alpha\r\nbeta\r\n");
        require(writeRawBytes(target, initial), "write initial fixture");

        atomicwriter::FileSnapshot snap;
        QString err;
        require(atomicwriter::captureSnapshot(target, &snap, &err) && snap.valid,
                "captureSnapshot should succeed");
        require(atomicwriter::verifySnapshotUnchanged(snap, &err),
                "fresh snapshot should verify unchanged");

        // External tamper must block writeBytes without modifying file
        const QByteArray externalChange("EXTERNAL-EDIT\r\n");
        require(writeRawBytes(target, externalChange), "simulate external modification");
        err.clear();
        require(!atomicwriter::verifySnapshotUnchanged(snap, &err) && !err.isEmpty(),
                "tampered snapshot must fail verification with Chinese error");
        require(!atomicwriter::writeBytes(target, QByteArray("STALE"), &snap, nullptr, &err),
                "writeBytes with stale snapshot must be rejected");
        require(readAllBytes(target) == externalChange,
                "rejected write must leave externally modified file untouched");

        // Re-capture and atomically replace
        atomicwriter::FileSnapshot fresh;
        require(atomicwriter::captureSnapshot(target, &fresh, &err), "re-capture snapshot");
        atomicwriter::FileSnapshot updated;
        const QByteArray nextData("new-content-2026\r\n");
        require(atomicwriter::writeBytes(target, nextData, &fresh, &updated, &err),
                "writeBytes with matching snapshot should succeed");
        require(readAllBytes(target) == nextData && updated.valid
                    && updated.size == nextData.size(),
                "atomic write should persist bytes and return updated snapshot");
    }

    // 2. Stream writer failure leaves original untouched with zero temp residue
    {
        const QString target = temp.filePath(QStringLiteral("stream.bin"));
        const QByteArray orig("ORIGINAL-STREAM-PAYLOAD-123456");
        require(writeRawBytes(target, orig), "write stream fixture");
        const QByteArray origHash = sha256Hex(orig);

        QString err;
        const bool ok = atomicwriter::writeStream(
            target,
            [](QIODevice& out, QString* writerErr) {
                out.write("PARTIAL-GARBAGE");
                if (writerErr) *writerErr = QString::fromUtf8("模拟中途失败");
                return false;
            },
            nullptr,
            &err);
        require(!ok && err.contains(QString::fromUtf8("模拟中途失败")),
                "failed stream write must return error");
        require(sha256Hex(readAllBytes(target)) == origHash,
                "failed stream write must preserve original SHA-256");

        const QStringList leftover = QDir(temp.path()).entryList(
            {QStringLiteral("*stream.bin*")}, QDir::Files | QDir::Hidden);
        require(leftover.size() == 1,
                "failed stream write must not leave stray temp files");
    }

    // 3. Encoding & line-ending preservation (UTF-8 BOM+CRLF, UTF-16 LE+BOM+CRLF, GB18030+LF)
    {
        const QString utf8BomPath = temp.filePath(QStringLiteral("utf8bom.txt"));
        const QByteArray utf8BomBytes = QByteArray("\xEF\xBB\xBF", 3) + QByteArray("标题\r\n第一行\r\n");
        require(writeRawBytes(utf8BomPath, utf8BomBytes), "write UTF-8 BOM fixture");

        atomicwriter::FileSnapshot snap;
        atomicwriter::FileSnapshot updated;
        QString err;
        require(atomicwriter::captureSnapshot(utf8BomPath, &snap, &err)
                    && snap.encoding == textcodec::Encoding::Utf8Bom
                    && snap.hasBom
                    && snap.lineEnding == QByteArray("\r\n"),
                "captureSnapshot should detect UTF-8 BOM + CRLF");
        require(atomicwriter::writeTextDocument(
                    utf8BomPath, QString::fromUtf8("标题\n修改后第二行\n"), &snap, &updated, &err),
                "writeTextDocument should succeed for UTF-8 BOM");
        const QByteArray saved = readAllBytes(utf8BomPath);
        require(saved.startsWith(QByteArray("\xEF\xBB\xBF", 3)) && saved.contains("\r\n"),
                "writeTextDocument must preserve UTF-8 BOM and CRLF");
        require(saved == QByteArray("\xEF\xBB\xBF", 3) + QByteArray("标题\r\n修改后第二行\r\n"),
                "UTF-8 BOM saved bytes must match exactly");

        // GB18030 + LF
        const QString gbPath = temp.filePath(QStringLiteral("gb.txt"));
        const QString gbText = QString::fromUtf8("中文配置=开启\n路径=目录\n");
        const QByteArray gbRaw = textcodec::encodeText(
            gbText, textcodec::Encoding::Gb18030, false, QByteArray("\n"));
        require(writeRawBytes(gbPath, gbRaw), "write GB18030 fixture");
        require(atomicwriter::captureSnapshot(gbPath, &snap, &err)
                    && snap.encoding == textcodec::Encoding::Gb18030
                    && !snap.hasBom
                    && snap.lineEnding == QByteArray("\n"),
                "captureSnapshot should detect GB18030 + LF");
        require(atomicwriter::writeTextDocument(
                    gbPath, QString::fromUtf8("中文配置=关闭\r\n路径=新目录\r\n"), &snap, &updated, &err),
                "writeTextDocument should succeed for GB18030");
        const QByteArray savedGb = readAllBytes(gbPath);
        require(!savedGb.contains('\r') && !textcodec::isValidUtf8(savedGb),
                "GB18030 save must preserve GB18030 encoding and LF");
        QString roundTrippedGb;
        require(textcodec::decodeBytes(savedGb, &roundTrippedGb, nullptr, nullptr, &err)
                    && roundTrippedGb == QString::fromUtf8("中文配置=关闭\n路径=新目录\n"),
                "GB18030 round-trip text must match exactly");

        // UTF-16 LE BOM + CRLF via writeTextWithEncoding
        const QString u16Path = temp.filePath(QStringLiteral("u16.txt"));
        require(atomicwriter::writeTextWithEncoding(
                    u16Path, QString::fromUtf8("行A\n行B\n"),
                    textcodec::Encoding::Utf16Le, true, QByteArray("\r\n"), &err),
                "writeTextWithEncoding should write UTF-16 LE BOM");
        const QByteArray u16Raw = readAllBytes(u16Path);
        require(u16Raw.startsWith(QByteArray("\xFF\xFE", 2)),
                "UTF-16 LE file must begin with FF FE BOM");
        QString u16Decoded;
        textcodec::Encoding u16Enc = textcodec::Encoding::Utf8;
        require(textcodec::decodeBytes(u16Raw, &u16Decoded, &u16Enc, nullptr, &err)
                    && u16Enc == textcodec::Encoding::Utf16Le
                    && u16Decoded == QString::fromUtf8("行A\r\n行B\r\n"),
                "UTF-16 LE round-trip must preserve BOM, encoding and CRLF");
    }

    // 4. Missing and 0-byte edge cases
    {
        const QString emptyPath = temp.filePath(QStringLiteral("empty.txt"));
        require(writeRawBytes(emptyPath, QByteArray()), "write 0-byte fixture");
        atomicwriter::FileSnapshot snap;
        QString err;
        require(atomicwriter::captureSnapshot(emptyPath, &snap, &err) && snap.valid && snap.size == 0,
                "0-byte file snapshot should succeed");
        require(atomicwriter::writeBytes(emptyPath, QByteArray("now-non-empty"), &snap, nullptr, &err),
                "0-byte file atomic replace should succeed");
        require(readAllBytes(emptyPath) == QByteArray("now-non-empty"),
                "0-byte replacement bytes must persist");

        const QString missingPath = temp.filePath(QStringLiteral("does-not-exist.txt"));
        require(!atomicwriter::captureSnapshot(missingPath, &snap, &err),
                "captureSnapshot on missing file must return false");
    }

    // 5. Bounded file reader enforces exact byte cap
    {
        const QString boundedPath = temp.filePath(QStringLiteral("bounded.bin"));
        const QByteArray payload(1024, 'X');
        require(writeRawBytes(boundedPath, payload), "write bounded fixture");
        QByteArray out;
        QString err;
        require(atomicwriter::readBoundedFile(boundedPath, 1024, &out, &err) && out == payload,
                "readBoundedFile at exact cap must succeed");
        err.clear();
        out.clear();
        require(!atomicwriter::readBoundedFile(boundedPath, 1023, &out, &err) && !err.isEmpty(),
                "readBoundedFile exceeding cap by 1 byte must fail with error");
    }

    // 6. v9.0.0 Bug 10 regression: >64 KiB pure ASCII prefix followed by GB18030 multibyte must NOT misdetect as UTF-8,
    // and writeTextDocument must enforce snapshot tamper guard through writeBytes
    {
        const QString deepGbPath = temp.filePath(QStringLiteral("deep_ascii_then_gb18030.txt"));
        QString deepText;
        deepText.reserve(72 * 1024);
        for (int i = 0; i < 1100; ++i) {
            deepText += QStringLiteral("ascii_header_line_0123456789_0123456789_0123456789_0123456789\r\n");
        }
        deepText += QString::fromUtf8("超过64KB后的GB18030中文内容\r\n");
        const QByteArray deepRaw = textcodec::encodeText(
            deepText, textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
        require(deepRaw.size() > 65536, "deep GB18030 fixture must exceed 64 KiB");
        require(writeRawBytes(deepGbPath, deepRaw), "write deep GB18030 fixture");

        atomicwriter::FileSnapshot deepSnap;
        QString err;
        require(atomicwriter::captureSnapshot(deepGbPath, &deepSnap, &err)
                    && deepSnap.valid
                    && deepSnap.encoding == textcodec::Encoding::Gb18030
                    && !deepSnap.hasBom
                    && deepSnap.lineEnding == QByteArray("\r\n"),
                "captureSnapshot must scan past 64 KiB ASCII prefix and detect GB18030 + CRLF");

        // External tamper must block writeTextDocument cleanly
        const QByteArray tampered("EXTERNAL_TAMPER\r\n");
        require(writeRawBytes(deepGbPath, tampered), "simulate external tamper");
        err.clear();
        require(!atomicwriter::writeTextDocument(deepGbPath, QString::fromUtf8("试图覆盖\n"), &deepSnap, nullptr, &err)
                    && !err.isEmpty()
                    && readAllBytes(deepGbPath) == tampered,
                "writeTextDocument must reject stale snapshot and preserve externally modified file");

        // Restore original, recapture, and verify writeTextDocument preserves GB18030 + updates snapshot
        require(writeRawBytes(deepGbPath, deepRaw), "restore deep GB18030 fixture");
        require(atomicwriter::captureSnapshot(deepGbPath, &deepSnap, &err), "recapture deep GB18030 snapshot");
        atomicwriter::FileSnapshot updatedDeep;
        require(atomicwriter::writeTextDocument(
                    deepGbPath, QString::fromUtf8("更新后的中文内容\n第二行\n"), &deepSnap, &updatedDeep, &err)
                    && updatedDeep.valid
                    && updatedDeep.encoding == textcodec::Encoding::Gb18030
                    && updatedDeep.lineEnding == QByteArray("\r\n"),
                "writeTextDocument must preserve detected GB18030+CRLF and refresh snapshot metadata");
        const QByteArray savedDeep = readAllBytes(deepGbPath);
        require(!textcodec::isValidUtf8(savedDeep) && savedDeep.contains("\r\n"),
                "saved deep GB18030 file must remain GB18030 with CRLF");
    }

    if (g_failures > 0) {
        std::cerr << "test_atomicdocumentwriter finished with " << g_failures << " failure(s)." << std::endl;
        return 1;
    }
    return 0;
}
