#include "executablereport.h"

#include "atomicdocumentwriter.h"

#include <QIODevice>
#include <QSet>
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

} // namespace

namespace executablecompare {

bool saveExecutableReportCsv(const QString& path,
                             const ExecutableCompareResult& result,
                             QString* error)
{
    if (!result.ok) {
        if (error) {
            *error = text("没有可导出的可执行文件比较结果。");
        }
        return false;
    }
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        path,
        [&result](QIODevice& output, QString* streamErr) {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            stream << QChar(0xFEFF);
            stream << csvField(text("左侧文件")) << ',' << csvField(result.left.path) << '\n';
            stream << csvField(text("右侧文件")) << ',' << csvField(result.right.path) << '\n';
            stream << csvField(text("结果")) << ','
                   << csvField(result.equal ? text("版本信息相同") : text("版本信息不同"))
                   << "\n\n";
            stream << csvField(text("属性")) << ','
                   << csvField(text("左侧值")) << ','
                   << csvField(text("右侧值")) << ','
                   << csvField(text("状态")) << '\n';
            QSet<QString> fieldSet;
            for (auto it = result.left.fields.constBegin(); it != result.left.fields.constEnd(); ++it) {
                fieldSet.insert(it.key());
            }
            for (auto it = result.right.fields.constBegin(); it != result.right.fields.constEnd(); ++it) {
                fieldSet.insert(it.key());
            }
            QStringList fields = fieldSet.values();
            fields.sort(Qt::CaseInsensitive);
            for (const QString& field : fields) {
                const bool hasLeft = result.left.fields.contains(field);
                const bool hasRight = result.right.fields.contains(field);
                const QString leftValue = result.left.fields.value(field);
                const QString rightValue = result.right.fields.value(field);
                stream << csvField(field) << ','
                       << csvField(!hasLeft ? text("(缺失)")
                                            : leftValue.isEmpty() ? text("(空)") : leftValue) << ','
                       << csvField(!hasRight ? text("(缺失)")
                                             : rightValue.isEmpty() ? text("(空)") : rightValue) << ','
                       << csvField(hasLeft == hasRight && leftValue == rightValue
                                       ? text("相同") : text("不同")) << '\n';
            }
            for (const SymbolDifference& s : result.exportDifferences) {
                stream << csvField(text("导出符号: ") + s.symbol) << ','
                       << csvField(s.leftValue.isEmpty() ? text("(缺失)") : s.leftValue) << ','
                       << csvField(s.rightValue.isEmpty() ? text("(缺失)") : s.rightValue) << ','
                       << csvField(text("不同")) << '\n';
            }
            for (const SymbolDifference& s : result.importDifferences) {
                stream << csvField(text("导入函数 [") + s.group + text("]: ") + s.symbol) << ','
                       << csvField(s.leftValue.isEmpty() ? text("(缺失)") : s.leftValue) << ','
                       << csvField(s.rightValue.isEmpty() ? text("(缺失)") : s.rightValue) << ','
                       << csvField(text("不同")) << '\n';
            }
            stream.flush();
            if (stream.status() != QTextStream::Ok) {
                if (streamErr) *streamErr = text("写入流失败。");
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!ok) {
        if (error) *error = text("无法保存可执行文件报告：") + writeErr;
        return false;
    }
    return true;
}

} // namespace executablecompare
