#include "texteditfile.h"
#include "textcomparer.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QByteArray readAll(const QString& path, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开文本文件。请检查读取权限或关闭占用文件的程序。");
        return QByteArray();
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFile::NoError) {
        if (error) *error = text("读取文本文件失败，请重新加载。");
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
    : size(0), utf8Bom(false), encoding(textcodec::Encoding::Utf8), hasBom(false)
{
}

bool loadTextDocument(const QString& path,
                      quint64 maxBytes,
                      TextDocumentSnapshot* snapshot,
                      QString* error)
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
        return true;
    }
    QString readError;
    QByteArray data = readAll(path, &readError);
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
    if (!textcodec::decodeBytes(data, &decoded, &enc, &bom, error)) {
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
    return true;
}

bool documentMatchesSnapshot(const TextDocumentSnapshot& snapshot,
                             QString* error)
{
    QFileInfo info(snapshot.path);
    if (!info.exists() || !info.isFile() || info.size() < 0) {
        if (error) *error = text("文本文件已被删除或替换，请重新加载。");
        return false;
    }
    if (info.size() != snapshot.size) {
        if (error) *error = text("文本文件已在外部发生变化，请重新加载。");
        return false;
    }
    QString readError;
    const QByteArray data = readAll(snapshot.path, &readError);
    if (!readError.isEmpty()) {
        if (error) *error = readError;
        return false;
    }
    if (QCryptographicHash::hash(data, QCryptographicHash::Sha256) != snapshot.sha256) {
        if (error) *error = text("文本文件已在外部发生变化，请重新加载。");
        return false;
    }
    return true;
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
        if (error) *error = text("Word/PDF 提取内容仅支持只读浏览或另存为文本文件，不支持覆盖原文档。");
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
    const QByteArray data = encode(*snapshot, value);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(data) != data.size()
        || !file.commit()) {
        if (error) *error = text("无法保存文本文件。请检查写入权限或关闭占用文件的程序后重试。");
        return false;
    }
    QFileInfo info(path);
    snapshot->path = path;
    snapshot->text = value;
    snapshot->sha256 = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    snapshot->size = data.size();
    snapshot->modified = info.lastModified();
    return true;
}

} // namespace textedit
