#include "formatregistry.h"

#include <QSettings>

namespace {

QSettings compareSettings()
{
    return QSettings(QSettings::defaultFormat(),
                     QSettings::UserScope,
                     QStringLiteral("LiHao"),
                     QStringLiteral("Compare"));
}

QString enabledKey(const QString& id)
{
    return QStringLiteral("formats/enabled/") + id;
}

} // namespace

namespace formatregistry {

QVector<Rule> defaultRules()
{
    return {
        {QStringLiteral("binary"), QStringLiteral("文件格式"), QStringLiteral("二进制 / 十六进制"),
         {QStringLiteral("*")}, QStringLiteral("Binary / Hex"), 10, true, true,
         QStringLiteral("手动指定：是；64 位偏移和有界流式读取；无内容转换。")},
        {QStringLiteral("text"), QStringLiteral("文件格式"), QStringLiteral("文本（UTF-8）"),
         {QStringLiteral("*")}, QStringLiteral("Text"), 20, true, true,
         QStringLiteral("手动指定：是；UTF-8/兼容文本；编辑总量 64 MiB；无 Word/PDF/RTF 转换。")},
        {QStringLiteral("table"), QStringLiteral("文件格式"), QStringLiteral("CSV / TSV / HTML / XLSX 表格"),
         {QStringLiteral("*.csv"), QStringLiteral("*.tsv"), QStringLiteral("*.tab"),
          QStringLiteral("*.txt"), QStringLiteral("*.html"), QStringLiteral("*.htm"),
          QStringLiteral("*.xlsx")},
         QStringLiteral("Table"), 30, true, true,
         QStringLiteral("手动指定：是；支持分隔文本、HTML 单表、XLSX 工作表和外部排序；XLSX 不计算公式且不支持合并单元格。")},
        {QStringLiteral("picture"), QStringLiteral("文件格式"), QStringLiteral("图像（Qt 可解码）"),
         {QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
          QStringLiteral("*.bmp"), QStringLiteral("*.gif"), QStringLiteral("*.tif"),
          QStringLiteral("*.tiff"), QStringLiteral("*.webp")},
         QStringLiteral("Picture"), 40, true, true,
         QStringLiteral("手动指定：是；依赖 Qt 解码器；当前不承诺 PDF/RAW/PSD 等额外格式。")},
        {QStringLiteral("archive"), QStringLiteral("归档类型"), QStringLiteral("ZIP / ZIP64"),
         {QStringLiteral("*.zip")}, QStringLiteral("Archive"), 50, true, true,
         QStringLiteral("手动指定：是；读取中央目录、只读条目比较；不展开为文件夹，不支持跨卷、7z、RAR、TAR。")},
        {QStringLiteral("executable"), QStringLiteral("文件格式"), QStringLiteral("Windows PE 文件"),
         {QStringLiteral("*.exe"), QStringLiteral("*.dll"), QStringLiteral("*.sys"),
          QStringLiteral("*.ocx"), QStringLiteral("*.cpl")},
         QStringLiteral("PE 元数据"), 60, true, true,
         QStringLiteral("手动指定：是；读取版本资源和 PE 头元数据；不比较完整程序字节。")},
        {QStringLiteral("media"), QStringLiteral("文件格式"), QStringLiteral("音频媒体"),
         {QStringLiteral("*.mp3"), QStringLiteral("*.flac"), QStringLiteral("*.wav"),
          QStringLiteral("*.wave"), QStringLiteral("*.ogg"), QStringLiteral("*.opus"),
          QStringLiteral("*.mp4"), QStringLiteral("*.m4a"), QStringLiteral("*.m4b")},
         QStringLiteral("Media"), 70, true, true,
         QStringLiteral("手动指定：是；比较标签和流信息；不比较波形或完整编码数据。")},
        {QStringLiteral("registry"), QStringLiteral("文件格式"), QStringLiteral("注册表导出"),
         {QStringLiteral("*.reg")}, QStringLiteral("Registry"), 80, true, true,
         QStringLiteral("手动指定：是；只读取 .reg 导出；不连接、读取或修改系统注册表。")}
    };
}

QVector<Rule> rules()
{
    QVector<Rule> result = defaultRules();
    QSettings settings = compareSettings();
    for (Rule& rule : result) {
        rule.enabled = settings.value(enabledKey(rule.id), rule.defaultEnabled).toBool();
    }
    return result;
}

bool isEnabled(const QString& id)
{
    const QVector<Rule> configured = rules();
    for (const Rule& rule : configured) {
        if (rule.id == id) {
            return rule.enabled;
        }
    }
    return false;
}

void setEnabled(const QString& id, bool enabled)
{
    for (const Rule& rule : defaultRules()) {
        if (rule.id == id) {
            QSettings settings = compareSettings();
            settings.setValue(enabledKey(id), enabled);
            settings.sync();
            return;
        }
    }
}

void reset()
{
    QSettings settings = compareSettings();
    settings.remove(QStringLiteral("formats"));
    settings.sync();
}

QString fileDialogFilter(const QString& id)
{
    for (const Rule& rule : defaultRules()) {
        if (rule.id == id) {
            return rule.name + QStringLiteral(" (") + rule.masks.join(QLatin1Char(' '))
                + QStringLiteral(");;所有文件 (*)");
        }
    }
    return QStringLiteral("所有文件 (*)");
}

} // namespace formatregistry
