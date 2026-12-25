#include "texteditfile.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) std::cerr << "FAILED: " << message << std::endl;
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) return 1;
    const QString path = directory.filePath(QString::fromUtf8("文本 编辑.txt"));
    int failures = 0;

    const QByteArray bom("\xEF\xBB\xBF", 3);
    failures += !require(writeFile(path, bom + QByteArray("第一行\r\n第二行\r\n")),
                         "BOM CRLF fixture should be written");
    textedit::TextDocumentSnapshot snapshot;
    QString error;
    failures += !require(textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && snapshot.utf8Bom
                         && snapshot.lineEnding == QByteArray("\r\n")
                         && snapshot.text == QString::fromUtf8("第一行\r\n第二行\r\n"),
                         "loader should preserve UTF-8 BOM and CRLF metadata");
    failures += !require(textedit::saveTextDocument(
                             &snapshot, QString::fromUtf8("第一行\n已修改\n"), &error)
                         && readFile(path) == bom + QByteArray("第一行\r\n已修改\r\n"),
                         "atomic save should restore the original BOM and line ending style");

    failures += !require(writeFile(path, QByteArray("external\n")),
                         "external replacement should be written");
    failures += !require(!textedit::saveTextDocument(
                             &snapshot, QStringLiteral("must not overwrite"), &error)
                         && error.contains(QString::fromUtf8("外部发生变化"))
                         && readFile(path) == QByteArray("external\n"),
                         "external changes should be rejected without overwriting them");

    failures += !require(!textedit::loadTextDocument(path, 1, &snapshot, &error)
                         && error.contains(QString::fromUtf8("内存上限")),
                         "editing byte limit should be enforced before reading");

    failures += !require(writeFile(path, QByteArray("bounded\n"))
                         && textedit::loadTextDocument(path, 1024, &snapshot, &error),
                         "bounded external-growth fixture should load");
    QFile grown(path);
    failures += !require(grown.open(QIODevice::ReadWrite)
                         && grown.resize(2 * 1024 * 1024),
                         "external file should grow beyond the editing limit");
    grown.close();
    failures += !require(!textedit::saveTextDocument(
                             &snapshot, QStringLiteral("must not read or overwrite"), &error)
                         && error.contains(QString::fromUtf8("外部发生变化"))
                         && QFileInfo(path).size() == 2 * 1024 * 1024,
                         "external size growth should be rejected before readAll");

    // GB18030 lossless load and atomic save round-trip
    const QString gbText = QString::fromUtf8("中文配置=开启\r\n第二行=测试\r\n");
    const QByteArray gbBytes = textcodec::encodeText(
        gbText, textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
    failures += !require(writeFile(path, gbBytes)
                         && textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && snapshot.encoding == textcodec::Encoding::Gb18030
                         && !snapshot.utf8Bom
                         && snapshot.lineEnding == QByteArray("\r\n")
                         && snapshot.text == gbText,
                         "loader should decode GB18030 files and preserve metadata");
    const QString gbEdited = QString::fromUtf8("中文配置=关闭\n第二行=测试\n");
    const QByteArray gbEditedExpected = textcodec::encodeText(
        gbEdited, textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
    failures += !require(textedit::saveTextDocument(&snapshot, gbEdited, &error)
                         && readFile(path) == gbEditedExpected,
                         "atomic save should preserve GB18030 encoding and CRLF");

    // UTF-16 LE BOM lossless load and atomic save round-trip
    const QString u16LeText = QString::fromUtf8("标题\r\n内容\r\n");
    const QByteArray u16LeBytes = textcodec::encodeText(
        u16LeText, textcodec::Encoding::Utf16Le, true, QByteArray("\r\n"));
    failures += !require(writeFile(path, u16LeBytes)
                         && textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && snapshot.encoding == textcodec::Encoding::Utf16Le
                         && snapshot.hasBom
                         && snapshot.lineEnding == QByteArray("\r\n")
                         && snapshot.text == u16LeText,
                         "loader should decode UTF-16 LE BOM files");
    const QString u16LeEdited = QString::fromUtf8("标题\n更新\n");
    failures += !require(textedit::saveTextDocument(&snapshot, u16LeEdited, &error)
                         && readFile(path) == textcodec::encodeText(
                             u16LeEdited, textcodec::Encoding::Utf16Le, true, QByteArray("\r\n")),
                         "atomic save should preserve UTF-16 LE BOM and CRLF");

    // UTF-16 BE BOM lossless load and save round-trip
    const QString u16BeText = QString::fromUtf8("头部\n正文\n");
    const QByteArray u16BeBytes = textcodec::encodeText(
        u16BeText, textcodec::Encoding::Utf16Be, true, QByteArray("\n"));
    failures += !require(writeFile(path, u16BeBytes)
                         && textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && snapshot.encoding == textcodec::Encoding::Utf16Be
                         && snapshot.hasBom
                         && snapshot.text == u16BeText,
                         "loader should decode UTF-16 BE BOM files");

    // V5.8-2: Cross-encoding & line-ending conversion save (UTF-8 -> GB18030 + CRLF -> UTF-16LE + LF)
    {
        const QString convPath = directory.filePath(QStringLiteral("convert.txt"));
        textedit::TextDocumentSnapshot convSnap;
        convSnap.encoding = textcodec::Encoding::Gb18030;
        convSnap.hasBom = false;
        convSnap.utf8Bom = false;
        convSnap.lineEnding = QByteArray("\r\n");
        const QString sample = QString::fromUtf8("编码转换测试\n第二行\n");
        failures += !require(textedit::saveTextDocumentAs(convPath, &convSnap, sample, &error)
                             && readFile(convPath) == textcodec::encodeText(
                                 sample, textcodec::Encoding::Gb18030, false, QByteArray("\r\n")),
                             "saveTextDocumentAs should convert to GB18030 + CRLF");
        convSnap.encoding = textcodec::Encoding::Utf16Le;
        convSnap.hasBom = true;
        convSnap.lineEnding = QByteArray("\n");
        failures += !require(textedit::saveTextDocumentAs(convPath, &convSnap, sample, &error)
                             && readFile(convPath) == textcodec::encodeText(
                                 sample, textcodec::Encoding::Utf16Le, true, QByteArray("\n")),
                             "saveTextDocumentAs should convert to UTF-16LE BOM + LF");
    }

    // Invalid binary / truncated bytes must still be rejected in Chinese without data loss
    const QByteArray binaryBytes("\x00\x01\x02\x80\xFF", 5);
    failures += !require(writeFile(path, binaryBytes)
                         && !textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && error.contains(QString::fromUtf8("编码"))
                         && readFile(path) == binaryBytes,
                         "binary bytes should be rejected with a Chinese encoding message");

    const QByteArray oddUtf16("\xFF\xFE\x41", 3);
    failures += !require(writeFile(path, oddUtf16)
                         && !textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && error.contains(QString::fromUtf8("编码"))
                         && readFile(path) == oddUtf16,
                         "truncated odd-length UTF-16 should be rejected without losing bytes");

    const QByteArray loneTrail("\x41\xE4", 2);
    failures += !require(writeFile(path, loneTrail)
                         && !textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && error.contains(QString::fromUtf8("编码"))
                         && readFile(path) == loneTrail,
                         "truncated trailing multi-byte sequence should be rejected without losing bytes");

    // v7.9.0 Batch 2A: Extended encodings (Shift-JIS, Big5, EUC-KR, ISO-8859-1, UTF-32 LE/BE)
    // and safe lossless writeback for Windows-1252 (with lossy-char guard)
    {
        struct EncRoundtrip {
            const char* key;
            textcodec::Encoding expectedEnc;
            QString sample;
        };
        const QVector<EncRoundtrip> cases = {
            {"shift-jis", textcodec::Encoding::ShiftJis, QString::fromUtf8("日本語テスト\nShift-JIS 123\n")},
            {"big5", textcodec::Encoding::Big5, QString::fromUtf8("繁體中文測試\nBig5 456\n")},
            {"euc-kr", textcodec::Encoding::EucKr, QString::fromUtf8("한국어 테스트\nEUC-KR 789\n")},
            {"iso-8859-1", textcodec::Encoding::Iso8859_1, QString::fromUtf8("café résumé\nLatin1\n")},
            {"utf-32le", textcodec::Encoding::Utf32Le, QString::fromUtf8("UTF-32 LE 你好 😀\n")},
            {"utf-32be", textcodec::Encoding::Utf32Be, QString::fromUtf8("UTF-32 BE 世界 🚀\n")},
        };
        for (const auto& c : cases) {
            const bool isUtf32 = (c.expectedEnc == textcodec::Encoding::Utf32Le
                                  || c.expectedEnc == textcodec::Encoding::Utf32Be);
            const QByteArray raw = textcodec::encodeText(c.sample, c.expectedEnc, isUtf32, QByteArray("\n"));
            const QString encPath = directory.filePath(QStringLiteral("rt_%1.txt").arg(QString::fromLatin1(c.key)));
            failures += !require(writeFile(encPath, raw), "extended encoding fixture write");
            textedit::TextDocumentSnapshot rtSnap;
            QString rtErr;
            const QString overrideKey = isUtf32 ? QString() : QString::fromLatin1(c.key);
            failures += !require(textedit::loadTextDocument(encPath, 4096, &rtSnap, &rtErr, overrideKey)
                                     && rtSnap.encoding == c.expectedEnc
                                     && rtSnap.text == c.sample,
                                 "extended encoding should load and decode accurately (including auto-detected UTF-32 BOM)");
            const QString edited = c.sample + QStringLiteral("tail\n");
            failures += !require(textedit::saveTextDocument(&rtSnap, edited, &rtErr)
                                     && readFile(encPath) == textcodec::encodeText(edited, c.expectedEnc, isUtf32, QByteArray("\n")),
                                 "extended encoding should save back losslessly preserving original encoding");
        }

        // Windows-1252 lossless edit + unrepresentable character rejection
        const QString winPath = directory.filePath(QStringLiteral("win1252_edit.txt"));
        const QString winOriginal = QString::fromUtf8("Price: €100 — naïve\r\n");
        const QByteArray winRaw = textcodec::encodeText(winOriginal, textcodec::Encoding::Windows1252, false, QByteArray("\r\n"));
        failures += !require(writeFile(winPath, winRaw), "write Windows-1252 fixture");
        textedit::TextDocumentSnapshot winSnap;
        QString winErr;
        failures += !require(textedit::loadTextDocument(winPath, 4096, &winSnap, &winErr, QStringLiteral("windows-1252"))
                                 && winSnap.encoding == textcodec::Encoding::Windows1252
                                 && winSnap.text == winOriginal,
                             "Windows-1252 file should load cleanly for editing");
        const QString winEdited = QString::fromUtf8("Price: €250 — résumé\r\n");
        failures += !require(textedit::saveTextDocument(&winSnap, winEdited, &winErr)
                                 && readFile(winPath) == textcodec::encodeText(winEdited, textcodec::Encoding::Windows1252, false, QByteArray("\r\n")),
                             "Windows-1252 lossless edit must save back preserving CP1252 bytes and CRLF");
        const QByteArray beforeBadSave = readFile(winPath);
        QString lossyErr;
        failures += !require(!textedit::saveTextDocument(&winSnap, winEdited + QString::fromUtf8("中文不可表示"), &lossyErr)
                                 && lossyErr.contains(QString::fromUtf8("无法无损表示"))
                                 && readFile(winPath) == beforeBadSave,
                             "Windows-1252 save must reject unrepresentable CJK characters without corrupting file");
    }

    if (failures == 0) std::cout << "All text edit file tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
