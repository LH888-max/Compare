#include "textreport.h"

#include <QSaveFile>
#include <QStringConverter>
#include <QTextStream>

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

QString yesNo(bool value)
{
    return value ? text("是") : text("否");
}

QString optionalNumber(quint64 line, quint64 value)
{
    return line == 0 ? QString() : QString::number(value);
}

} // namespace

namespace textcompare {

bool saveTextReportCsv(const QString& path,
                       const QString& leftPath,
                       const QString& rightPath,
                       const TextCompareOptions& options,
                       quint64 differencesFound,
                       bool maxDifferencesReached,
                       const QVector<TextDifference>& differences,
                       QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = text("无法写入文本比较报告。请检查输出目录和写入权限。");
        }
        return false;
    }

    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QChar(0xFEFF);
    stream << csvField(text("项目")) << ',' << csvField(text("值")) << '\n';
    stream << csvField(text("左侧文件")) << ',' << csvField(leftPath) << '\n';
    stream << csvField(text("右侧文件")) << ',' << csvField(rightPath) << '\n';
    stream << csvField(text("忽略空白")) << ',' << csvField(yesNo(options.ignoreWhitespace)) << '\n';
    stream << csvField(text("忽略大小写")) << ',' << csvField(yesNo(options.ignoreCase)) << '\n';
    stream << csvField(text("忽略注释")) << ',' << csvField(yesNo(options.ignoreComments)) << '\n';
    stream << csvField(text("对齐算法")) << ',' << csvField(alignModeLabel(options.alignMode)) << '\n';
    stream << csvField(text("发现差异数")) << ',' << differencesFound << '\n';
    stream << csvField(text("导出差异数")) << ',' << differences.size() << '\n';
    stream << csvField(text("达到差异上限")) << ','
           << csvField(yesNo(maxDifferencesReached)) << '\n';
    stream << csvField(text("扫描完整性")) << ','
           << csvField(maxDifferencesReached && options.stopAfterMaxDifferences
                           ? text("达到保留上限后提前停止，后续内容未扫描")
                           : text("已完整扫描输入范围")) << "\n\n";
    stream << csvField(text("类型")) << ','
           << csvField(text("A 行")) << ','
           << csvField(text("B 行")) << ','
           << csvField(text("A 字节偏移")) << ','
           << csvField(text("B 字节偏移")) << ','
           << csvField(text("左侧预览")) << ','
           << csvField(text("右侧预览")) << '\n';
    for (int i = 0; i < differences.size(); ++i) {
        const TextDifference& difference = differences.at(i);
        const QString kindLabel = difference.minor
            ? differenceKindName(difference.kind) + text("（次要）")
            : differenceKindName(difference.kind);
        stream << csvField(kindLabel) << ','
               << csvField(optionalNumber(difference.lineA, difference.lineA)) << ','
               << csvField(optionalNumber(difference.lineB, difference.lineB)) << ','
               << csvField(optionalNumber(difference.lineA, difference.offsetA)) << ','
               << csvField(optionalNumber(difference.lineB, difference.offsetB)) << ','
               << csvField(difference.textA) << ','
               << csvField(difference.textB) << '\n';
    }
    stream.flush();
    if (stream.status() != QTextStream::Ok || !file.commit()) {
        if (error) {
            *error = text("无法保存文本比较报告。请检查可用空间和文件占用情况。");
        }
        return false;
    }
    return true;
}

} // namespace textcompare
