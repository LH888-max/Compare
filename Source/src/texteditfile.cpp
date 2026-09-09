#include "texteditfile.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextCodec>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QByteArray detectLineEnding(const QByteArray& data)
{
    const int lf = data.indexOf('\n');
    const int cr = data.indexOf('\r');
    if (lf >= 0 && (cr < 0 || lf < cr)) return QByteArray("\n");
    if (cr >= 0 && cr + 1 < data.size() && data.at(cr + 1) == '\n') {
        return QByteArray("\r\n");
    }
    if (cr >= 0) return QByteArray("\r");
    return QByteArray("\n");
}

QByteArray readAll(const QString& path, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开文本文件：") + path;
        return QByteArray();
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFile::NoError) {
        if (error) *error = text("读取文本文件失败：") + path;
        return QByteArray();
    }
    return data;
}

QByteArray encode(const textedit::TextDocumentSnapshot& snapshot,
                  const QString& value)
{
    QString normalized = value;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QChar('\r'), QChar('\n'));
    QByteArray data = normalized.toUtf8();
    if (snapshot.lineEnding == QByteArray("\r\n")) data.replace("\n", "\r\n");
    else if (snapshot.lineEnding == QByteArray("\r")) data.replace("\n", "\r");
    if (snapshot.utf8Bom) data.prepend(QByteArray("\xEF\xBB\xBF", 3));
    return data;
}

} // namespace

namespace textedit {

TextDocumentSnapshot::TextDocumentSnapshot()
    : size(0), utf8Bom(false)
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
        if (error) *error = text("文本文件不存在：") + path;
        return false;
    }
    if (static_cast<quint64>(info.size()) > maxBytes) {
        if (error) *error = text("文本文件超过编辑内存上限：") + path;
        return false;
    }
    QString readError;
    QByteArray data = readAll(path, &readError);
    if (!readError.isEmpty()) {
        if (error) *error = readError;
        return false;
    }
    if (data.size() != info.size()) {
        if (error) *error = text("读取期间文本文件发生变化：") + path;
        return false;
    }
    const bool bom = data.startsWith(QByteArray("\xEF\xBB\xBF", 3));
    const QByteArray payload = bom ? data.mid(3) : data;
    QTextCodec::ConverterState state;
    const QString decoded = QTextCodec::codecForName("UTF-8")->toUnicode(
        payload.constData(), payload.size(), &state);
    if (state.invalidChars != 0) {
        if (error) *error = text("文本不是有效 UTF-8：") + path;
        return false;
    }
    snapshot->path = path;
    snapshot->text = decoded;
    snapshot->lineEnding = detectLineEnding(payload);
    snapshot->sha256 = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    snapshot->size = info.size();
    snapshot->modified = info.lastModified();
    snapshot->utf8Bom = bom;
    return true;
}

bool documentMatchesSnapshot(const TextDocumentSnapshot& snapshot,
                             QString* error)
{
    QFileInfo info(snapshot.path);
    if (!info.exists() || !info.isFile() || info.size() < 0) {
        if (error) *error = text("文本文件已被删除或替换：") + snapshot.path;
        return false;
    }
    if (info.size() != snapshot.size) {
        if (error) *error = text("文本文件已在外部发生变化，请重新加载：") + snapshot.path;
        return false;
    }
    QString readError;
    const QByteArray data = readAll(snapshot.path, &readError);
    if (!readError.isEmpty()) {
        if (error) *error = readError;
        return false;
    }
    if (QCryptographicHash::hash(data, QCryptographicHash::Sha256) != snapshot.sha256) {
        if (error) *error = text("文本文件已在外部发生变化，请重新加载：") + snapshot.path;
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
    if (!documentMatchesSnapshot(*snapshot, error)) return false;
    const QByteArray data = encode(*snapshot, value);
    QSaveFile file(snapshot->path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(data) != data.size()
        || !file.commit()) {
        if (error) *error = text("无法原子保存文本文件：") + snapshot->path;
        return false;
    }
    QFileInfo info(snapshot->path);
    snapshot->text = value;
    snapshot->sha256 = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    snapshot->size = data.size();
    snapshot->modified = info.lastModified();
    return true;
}

} // namespace textedit
