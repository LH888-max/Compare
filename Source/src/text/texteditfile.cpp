#include "texteditfile.h"
#include "textcomparer.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <limits>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QByteArray readBoundedText(const QString& path, quint64 maxBytes, QString* error)
{
    QByteArray data;
    QString readErr;
    const qint64 clampedMax = static_cast<qint64>(
        (std::min)(maxBytes, static_cast<quint64>((std::numeric_limits<qint64>::max)())));
    if (!atomicwriter::readBoundedFile(path, clampedMax, &data, &readErr)) {
        if (error) {
            *error = readErr.isEmpty()
                ? text("无法读取文本文件。请检查读取权限或关闭占用文件的程序。")
                : readErr;
        }
        return QByteArray();
    }
    return data;
}

QByteArray encode(const textedit::TextDocumentSnapshot& snapshot,
                  const QString& value)
{
    textcodec::Encoding enc = snapshot.encoding;
    bool bom = snapshot.hasBom;
    if (enc == textcodec::Encoding::Utf8 && snapshot.utf8Bom) {
        enc = textcodec::Encoding::Utf8Bom;
        bom = true;
    } else if (enc == textcodec::Encoding::Utf8Bom && !snapshot.utf8Bom) {
        enc = textcodec::Encoding::Utf8;
        bom = false;
    }
    return textcodec::encodeText(value, enc, bom, snapshot.lineEnding);
}

} // namespace

namespace textedit {

TextDocumentSnapshot::TextDocumentSnapshot()
    : utf8Bom(false)
{
    size = 0;
    lineEnding.clear();
}

bool loadTextDocument(const QString& path,
                      quint64 maxBytes,
                      TextDocumentSnapshot* snapshot,
                      QString* error,
                      const QString& encodingOverride)
{
    if (!snapshot || maxBytes == 0) {
        if (error) *error = text("文本编辑参数无效。");
        return false;
    }
    QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0) {
        if (error) *error = text("所选文本文件不存在。");
        return false;
    }
    if (static_cast<quint64>(info.size()) > maxBytes) {
        if (error) *error = text("文本文件超过编辑内存上限。");
        return false;
    }
    if (textcompare::isDocumentTextPath(path)) {
        QString extracted;
        QString docError;
        if (!textcompare::extractDocumentText(path, &extracted, &docError)) {
            if (error) *error = docError;
            return false;
        }
        snapshot->path = info.absoluteFilePath();
        snapshot->size = info.size();
        snapshot->modified = info.lastModified();
        snapshot->encoding = textcodec::Encoding::Utf8;
        snapshot->hasBom = false;
        snapshot->utf8Bom = false;
        snapshot->lineEnding = QByteArray("\n");
        snapshot->text = extracted;
        snapshot->sha256 = QCryptographicHash::hash(extracted.toUtf8(), QCryptographicHash::Sha256);
        snapshot->valid = true;
        return true;
    }
    QString readError;
    QByteArray data = readBoundedText(path, maxBytes, &readError);
    if (!readError.isEmpty()) {
        if (error) *error = readError;
        return false;
    }
    if (data.size() != info.size()) {
        if (error) *error = text("读取期间文本文件发生变化，请重新加载。");
        return false;
    }
    QString decoded;
    textcodec::Encoding enc = textcodec::Encoding::Utf8;
    bool bom = false;
    textcodec::Encoding forcedEnc = textcodec::Encoding::Utf8;
    if (textcodec::parseEncodingName(encodingOverride, &forcedEnc)) {
        enc = forcedEnc;
        if (!textcodec::decodeBytesWithEncoding(data, forcedEnc, &decoded, &bom, error)) {
            return false;
        }
    } else if (!textcodec::decodeBytes(data, &decoded, &enc, &bom, error)) {
        return false;
    }
    snapshot->path = path;
    snapshot->text = decoded;
    snapshot->lineEnding = textcodec::detectLineEnding(decoded);
    snapshot->sha256 = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    snapshot->size = info.size();
    snapshot->modified = info.lastModified();
    snapshot->encoding = enc;
    snapshot->hasBom = bom;
    snapshot->utf8Bom = (enc == textcodec::Encoding::Utf8Bom);
    snapshot->valid = true;
    return true;
}

bool documentMatchesSnapshot(const TextDocumentSnapshot& snapshot,
                             QString* error)
{
    atomicwriter::FileSnapshot check = snapshot;
    check.valid = true;
    if (check.path.isEmpty()) {
        if (error) *error = text("文本文件已被删除或替换，请重新加载。");
        return false;
    }
    return atomicwriter::verifySnapshotUnchanged(check, error);
}

bool saveTextDocument(TextDocumentSnapshot* snapshot,
                      const QString& value,
                      QString* error)
{
    if (!snapshot || snapshot->path.isEmpty()) {
        if (error) *error = text("没有可保存的文本文件。");
        return false;
    }
    if (textcompare::isDocumentTextPath(snapshot->path)) {
        if (error) *error = text("办公文档/PDF 提取内容仅支持只读浏览或另存为文本文件，不支持覆盖原文档。");
        return false;
    }
    if (!documentMatchesSnapshot(*snapshot, error)) return false;
    return saveTextDocumentAs(snapshot->path, snapshot, value, error);
}

bool saveTextDocumentAs(const QString& path,
                        TextDocumentSnapshot* snapshot,
                        const QString& value,
                        QString* error)
{
    if (!snapshot || path.trimmed().isEmpty()) {
        if (error) *error = text("没有可保存的目标文本路径。");
        return false;
    }
    if (snapshot->lineEnding.isEmpty()) {
        snapshot->lineEnding = QByteArray("\n");
    }
    textcodec::Encoding effEnc = snapshot->encoding;
    if (effEnc == textcodec::Encoding::Utf8 && snapshot->utf8Bom) {
        effEnc = textcodec::Encoding::Utf8Bom;
    } else if (effEnc == textcodec::Encoding::Utf8Bom && !snapshot->utf8Bom) {
        effEnc = textcodec::Encoding::Utf8;
    }
    QChar badChar;
    if (!textcodec::canEncodeLosslessly(value, effEnc, &badChar)) {
        if (error) {
            *error = text("当前文件编码（%1）无法无损表示字符「%2」（U+%3），为防止丢字已阻止写入；请先切换或另存为 UTF-8 编码。")
                         .arg(textcodec::encodingName(effEnc))
                         .arg(badChar)
                         .arg(QString::number(badChar.unicode(), 16).toUpper().rightJustified(4, QLatin1Char('0')));
        }
        return false;
    }
    const QByteArray data = encode(*snapshot, value);
    atomicwriter::FileSnapshot refreshed = *snapshot;
    if (!atomicwriter::writeBytes(path, data, nullptr, &refreshed, error)) {
        return false;
    }
    static_cast<atomicwriter::FileSnapshot&>(*snapshot) = refreshed;
    snapshot->path = path;
    snapshot->text = value;
    return true;
}

} // namespace textedit
