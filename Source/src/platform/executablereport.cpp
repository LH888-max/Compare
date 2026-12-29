#include "executablereport.h"

#include "atomicdocumentwriter.h"
#include "i18n.h"

#include <QIODevice>
#include <QSet>
#include <QStringConverter>
#include <QTextStream>

namespace {


QString csvField(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), i18n::tr("\"\""));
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
            *error = i18n::tr("没有可导出的可执行文件比较结果。");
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
            stream << csvField(i18n::tr("左侧文件")) << ',' << csvField(result.left.path) << '\n';
            stream << csvField(i18n::tr("右侧文件")) << ',' << csvField(result.right.path) << '\n';
            stream << csvField(i18n::tr("结果")) << ','
                   << csvField(result.equal ? i18n::tr("版本信息相同") : i18n::tr("版本信息不同"))
                   << "\n\n";
            stream << csvField(i18n::tr("属性")) << ','
                   << csvField(i18n::tr("左侧值")) << ','
                   << csvField(i18n::tr("右侧值")) << ','
                   << csvField(i18n::tr("状态")) << '\n';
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
                       << csvField(!hasLeft ? i18n::tr("(缺失)")
                                            : leftValue.isEmpty() ? i18n::tr("(空)") : leftValue) << ','
                       << csvField(!hasRight ? i18n::tr("(缺失)")
                                             : rightValue.isEmpty() ? i18n::tr("(空)") : rightValue) << ','
                       << csvField(hasLeft == hasRight && leftValue == rightValue
                                       ? i18n::tr("相同") : i18n::tr("不同")) << '\n';
            }
            for (const SymbolDifference& s : result.exportDifferences) {
                stream << csvField(i18n::tr("导出符号: ") + s.symbol) << ','
                       << csvField(s.leftValue.isEmpty() ? i18n::tr("(缺失)") : s.leftValue) << ','
                       << csvField(s.rightValue.isEmpty() ? i18n::tr("(缺失)") : s.rightValue) << ','
                       << csvField(i18n::tr("不同")) << '\n';
            }
            for (const SymbolDifference& s : result.importDifferences) {
                stream << csvField(i18n::tr("导入函数 [") + s.group + i18n::tr("]: ") + s.symbol) << ','
                       << csvField(s.leftValue.isEmpty() ? i18n::tr("(缺失)") : s.leftValue) << ','
                       << csvField(s.rightValue.isEmpty() ? i18n::tr("(缺失)") : s.rightValue) << ','
                       << csvField(i18n::tr("不同")) << '\n';
            }
            stream.flush();
            if (stream.status() != QTextStream::Ok) {
                if (streamErr) *streamErr = i18n::tr("写入流失败。");
                return false;
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!ok) {
        if (error) *error = i18n::tr("无法保存可执行文件报告：") + writeErr;
        return false;
    }
    return true;
}

} // namespace executablecompare
