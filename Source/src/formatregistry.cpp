#include "formatregistry.h"

#include <QDir>
#include <QFileInfo>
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
        {QStringLiteral("text"), QStringLiteral("文件格式"), QStringLiteral("文本（UTF-8 / UTF-16 / GB18030）"),
         {QStringLiteral("*")}, QStringLiteral("Text"), 20, true, true,
         QStringLiteral("手动指定：是；支持 UTF-8 / UTF-16 / GB18030 自动探测与无损回写；编辑总量 64 MiB；无 Word/PDF/RTF 转换。")},
        {QStringLiteral("table"), QStringLiteral("文件格式"), QStringLiteral("CSV / TSV / HTML / XLSX 表格"),
         {QStringLiteral("*.csv"), QStringLiteral("*.tsv"), QStringLiteral("*.tab"),
          QStringLiteral("*.txt"), QStringLiteral("*.html"), QStringLiteral("*.htm"),
          QStringLiteral("*.xlsx")},
         QStringLiteral("Table"), 30, true, true,
         QStringLiteral("手动指定：是；支持 CSV/TSV、HTML 多表、XLSX 工作表（含合并单元格与公式）、跨格式比较与外部排序。")},
        {QStringLiteral("picture"), QStringLiteral("文件格式"), QStringLiteral("图像（Qt 可解码）"),
         {QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
          QStringLiteral("*.bmp"), QStringLiteral("*.gif"), QStringLiteral("*.tif"),
          QStringLiteral("*.tiff"), QStringLiteral("*.webp")},
         QStringLiteral("Picture"), 40, true, true,
         QStringLiteral("手动指定：是；依赖 Qt 解码器；当前不承诺 PDF/RAW/PSD 等额外格式。")},
        {QStringLiteral("archive"), QStringLiteral("归档类型"), QStringLiteral("ZIP / ZIP64 / TAR / GZ / 7z / RAR"),
         {QStringLiteral("*.zip"), QStringLiteral("*.tar"), QStringLiteral("*.tar.gz"),
          QStringLiteral("*.tgz"), QStringLiteral("*.gz"), QStringLiteral("*.7z"),
          QStringLiteral("*.rar")},
         QStringLiteral("Archive"), 50, true, true,
         QStringLiteral("手动指定：是；只读比较与条目下钻（支持 ZIP/ZIP64、TAR、TAR.GZ/TGZ、GZ、7z、RAR）；不修改归档，不支持跨卷。")},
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

namespace {

QString classifySingleFile(const QString& path)
{
    const QFileInfo info(path);
    const QString fileName = info.fileName();
    const QString ext = info.suffix().toLower();
    if (ext == QLatin1String("xlsx") || ext == QLatin1String("csv")
        || ext == QLatin1String("tsv") || ext == QLatin1String("tab")
        || ext == QLatin1String("html") || ext == QLatin1String("htm")) {
        return QStringLiteral("table");
    }
    if (ext == QLatin1String("png") || ext == QLatin1String("jpg")
        || ext == QLatin1String("jpeg") || ext == QLatin1String("bmp")
        || ext == QLatin1String("gif") || ext == QLatin1String("tif")
        || ext == QLatin1String("tiff") || ext == QLatin1String("webp")) {
        return QStringLiteral("image");
    }
    const QString lowerName = fileName.toLower();
    if (ext == QLatin1String("zip") || ext == QLatin1String("tar")
        || ext == QLatin1String("tgz") || ext == QLatin1String("gz")
        || ext == QLatin1String("7z") || ext == QLatin1String("rar")
        || lowerName.endsWith(QLatin1String(".tar.gz"))
        || lowerName.endsWith(QLatin1String(".tar.bz2"))
        || lowerName.endsWith(QLatin1String(".tar.xz"))) {
        return QStringLiteral("archive");
    }
    if (ext == QLatin1String("exe") || ext == QLatin1String("dll")
        || ext == QLatin1String("sys") || ext == QLatin1String("ocx")
        || ext == QLatin1String("cpl")) {
        return QStringLiteral("executable");
    }
    if (ext == QLatin1String("mp3") || ext == QLatin1String("flac")
        || ext == QLatin1String("wav") || ext == QLatin1String("wave")
        || ext == QLatin1String("ogg") || ext == QLatin1String("opus")
        || ext == QLatin1String("mp4") || ext == QLatin1String("m4a")
        || ext == QLatin1String("m4b")) {
        return QStringLiteral("media");
    }
    if (ext == QLatin1String("reg")) {
        return QStringLiteral("registry");
    }
    static const QStringList kTextExts = {
        QStringLiteral("txt"), QStringLiteral("md"), QStringLiteral("markdown"),
        QStringLiteral("log"), QStringLiteral("ini"), QStringLiteral("cfg"),
        QStringLiteral("conf"), QStringLiteral("toml"), QStringLiteral("yaml"),
        QStringLiteral("yml"), QStringLiteral("json"), QStringLiteral("xml"),
        QStringLiteral("sql"), QStringLiteral("sh"), QStringLiteral("bat"),
        QStringLiteral("cmd"), QStringLiteral("ps1"), QStringLiteral("psm1"),
        QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cc"),
        QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("hpp"),
        QStringLiteral("hh"), QStringLiteral("cs"), QStringLiteral("java"),
        QStringLiteral("kt"), QStringLiteral("py"), QStringLiteral("js"),
        QStringLiteral("mjs"), QStringLiteral("cjs"), QStringLiteral("ts"),
        QStringLiteral("tsx"), QStringLiteral("jsx"), QStringLiteral("css"),
        QStringLiteral("scss"), QStringLiteral("less"), QStringLiteral("vue"),
        QStringLiteral("svelte"), QStringLiteral("go"), QStringLiteral("rs"),
        QStringLiteral("rb"), QStringLiteral("php"), QStringLiteral("swift"),
        QStringLiteral("lua"), QStringLiteral("qml"), QStringLiteral("qss"),
        QStringLiteral("cmake"), QStringLiteral("gradle"), QStringLiteral("properties"),
        QStringLiteral("env"), QStringLiteral("gitignore"), QStringLiteral("gitattributes"),
        QStringLiteral("editorconfig"), QStringLiteral("iss"), QStringLiteral("isl"),
        QStringLiteral("rc"), QStringLiteral("def")
    };
    static const QStringList kTextNames = {
        QStringLiteral("cmakelists.txt"), QStringLiteral("makefile"),
        QStringLiteral("dockerfile"), QStringLiteral("license"),
        QStringLiteral("readme")
    };
    if (kTextExts.contains(ext) || kTextNames.contains(fileName.toLower())) {
        return QStringLiteral("text");
    }
    return QStringLiteral("binary");
}

QString ruleIdForWorkflow(const QString& workflowId)
{
    if (workflowId == QLatin1String("image")) {
        return QStringLiteral("picture");
    }
    return workflowId;
}

} // namespace

QString routeWorkflow(const QString& leftPath, const QString& rightPath)
{
    const QString leftKind = classifySingleFile(leftPath);
    const QString rightKind = classifySingleFile(rightPath);
    if (leftKind == rightKind && leftKind != QLatin1String("binary")) {
        if (isEnabled(ruleIdForWorkflow(leftKind))) {
            return leftKind;
        }
    }
    return QStringLiteral("binary");
}

} // namespace formatregistry
