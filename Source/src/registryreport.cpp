#include "registryreport.h"

#include <QSaveFile>
#include <QStringConverter>
#include <QTextStream>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString csvField(QString value)
{
    value.replace(QLatin1Char('"'), text("\"\""));
    return QLatin1Char('"') + value + QLatin1Char('"');
}

} // namespace

namespace registrycompare {

bool saveRegistryReportCsv(const QString& path,
                           const RegistryCompareResult& result,
                           QString* error)
{
    if (!result.ok) {
        if (error) *error = text("没有可导出的注册表比较结果。");
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = text("无法写入注册表报告：") + file.errorString();
        return false;
    }
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QChar(0xfeff);
    stream << csvField(text("左侧文件")) << ',' << csvField(result.pathA) << '\n';
    stream << csvField(text("右侧文件")) << ',' << csvField(result.pathB) << '\n';
    stream << csvField(text("左侧条目")) << ',' << result.progress.entriesA << '\n';
    stream << csvField(text("右侧条目")) << ',' << result.progress.entriesB << '\n';
    stream << csvField(text("结果")) << ','
           << csvField(result.equal ? text("注册表相同") : text("注册表不同")) << "\n\n";
    stream << csvField(text("身份")) << ',' << csvField(text("左侧")) << ','
           << csvField(text("右侧")) << ',' << csvField(text("状态")) << '\n';
    for (int i = 0; i < result.differences.size(); ++i) {
        const RegistryDifference& difference = result.differences.at(i);
        stream << csvField(difference.identity) << ',' << csvField(difference.previewA) << ','
               << csvField(difference.previewB) << ','
               << csvField(differenceKindName(difference.kind)) << '\n';
    }
    stream.flush();
    if (stream.status() != QTextStream::Ok || !file.commit()) {
        if (error) *error = text("无法保存注册表报告：") + file.errorString();
        return false;
    }
    return true;
}

} // namespace registrycompare
