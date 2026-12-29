#include "registryreport.h"

#include "atomicdocumentwriter.h"
#include "i18n.h"

#include <QIODevice>
#include <QStringConverter>
#include <QTextStream>

namespace {


QString csvField(QString value)
{
    value.replace(QLatin1Char('"'), i18n::tr("\"\""));
    return QLatin1Char('"') + value + QLatin1Char('"');
}

} // namespace

namespace registrycompare {

bool saveRegistryReportCsv(const QString& path,
                           const RegistryCompareResult& result,
                           QString* error)
{
    if (!result.ok) {
        if (error) *error = i18n::tr("没有可导出的注册表比较结果。");
        return false;
    }
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        path,
        [&result](QIODevice& output, QString* streamErr) {
            QTextStream stream(&output);
            stream.setEncoding(QStringConverter::Utf8);
            stream << QChar(0xfeff);
            stream << csvField(i18n::tr("左侧文件")) << ',' << csvField(result.pathA) << '\n';
            stream << csvField(i18n::tr("右侧文件")) << ',' << csvField(result.pathB) << '\n';
            stream << csvField(i18n::tr("左侧条目")) << ',' << result.progress.entriesA << '\n';
            stream << csvField(i18n::tr("右侧条目")) << ',' << result.progress.entriesB << '\n';
            stream << csvField(i18n::tr("结果")) << ','
                   << csvField(result.equal ? i18n::tr("注册表相同") : i18n::tr("注册表不同")) << "\n\n";
            stream << csvField(i18n::tr("键路径 / 值名")) << ',' << csvField(i18n::tr("左侧")) << ','
                   << csvField(i18n::tr("右侧")) << ',' << csvField(i18n::tr("状态")) << '\n';
            for (const RegistryDifference& difference : result.differences) {
                const QString displayPath = !difference.keyPath.isEmpty()
                    ? (!difference.valueName.isEmpty()
                           ? (difference.keyPath + QLatin1Char('\\') + difference.valueName)
                           : (difference.identity.startsWith(QStringLiteral("D:"))
                                  ? (difference.keyPath + i18n::tr("\\（默认值）"))
                                  : difference.keyPath))
                    : difference.identity;
                stream << csvField(displayPath) << ',' << csvField(difference.previewA) << ','
                       << csvField(difference.previewB) << ','
                       << csvField(differenceKindName(difference.kind)) << '\n';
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
        if (error) *error = i18n::tr("无法保存注册表报告：") + writeErr;
        return false;
    }
    return true;
}

} // namespace registrycompare
