#include "folderreport.h"

#include <QSaveFile>
#include <QStringConverter>
#include <QTextStream>
#include <QDateTime>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString csvField(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), text("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString sizeField(qint64 size)
{
    return size < 0 ? QString() : QString::number(size);
}

QString modifiedField(qint64 modifiedMs)
{
    return modifiedMs < 0
        ? QString()
        : QDateTime::fromMSecsSinceEpoch(modifiedMs, Qt::UTC)
              .toString(Qt::ISODateWithMs);
}

} // namespace

namespace foldercompare {

bool saveFolderReportCsv(const QString& path,
                         const QString& leftRoot,
                         const QString& rightRoot,
                         const QVector<FolderEntry>& entries,
                         QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = text("无法写入文件夹报告：") + file.errorString();
        }
        return false;
    }

    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QChar(0xFEFF);
    stream << csvField(text("项目")) << ',' << csvField(text("值")) << '\n';
    stream << csvField(text("左侧根目录")) << ',' << csvField(leftRoot) << '\n';
    stream << csvField(text("右侧根目录")) << ',' << csvField(rightRoot) << '\n';
    stream << csvField(text("导出条目数")) << ',' << entries.size() << "\n\n";
    stream << csvField(text("状态")) << ','
           << csvField(text("相对路径")) << ','
           << csvField(text("左侧路径")) << ','
           << csvField(text("右侧路径")) << ','
           << csvField(text("左侧字节数")) << ','
           << csvField(text("右侧字节数")) << ','
           << csvField(text("左侧修改时间 UTC")) << ','
           << csvField(text("右侧修改时间 UTC")) << ','
           << csvField(text("说明")) << '\n';
    for (int i = 0; i < entries.size(); ++i) {
        const FolderEntry& entry = entries.at(i);
        stream << csvField(statusName(entry.status)) << ','
               << csvField(entry.relativePath) << ','
               << csvField(entry.leftPath) << ','
               << csvField(entry.rightPath) << ','
               << csvField(sizeField(entry.leftSize)) << ','
               << csvField(sizeField(entry.rightSize)) << ','
               << csvField(modifiedField(entry.leftModifiedMs)) << ','
               << csvField(modifiedField(entry.rightModifiedMs)) << ','
               << csvField(entry.detail) << '\n';
    }
    stream.flush();
    if (stream.status() != QTextStream::Ok || !file.commit()) {
        if (error) {
            *error = text("无法保存文件夹报告：") + file.errorString();
        }
        return false;
    }
    return true;
}

} // namespace foldercompare
