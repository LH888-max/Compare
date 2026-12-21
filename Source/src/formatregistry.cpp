#include "formatregistry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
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

QString masksKey(const QString& id)
{
    return QStringLiteral("formats/masks/") + id;
}

QStringList normalizeMaskList(const QStringList& raw)
{
    QStringList out;
    QSet<QString> seen;
    for (const QString& token : raw) {
        QString norm = token.trimmed().toLower();
        if (norm.isEmpty()) continue;
        if (norm.startsWith(QLatin1Char('.')) && norm.size() > 1) {
            norm.prepend(QLatin1Char('*'));
        }
        if (!seen.contains(norm)) {
            seen.insert(norm);
            out.append(norm);
        }
    }
    return out;
}

bool matchesAnyWildcardMask(const QString& fileName, const QStringList& masks)
{
    for (const QString& mask : masks) {
        const QString m = mask.trimmed();
        if (m.isEmpty() || m == QLatin1String("*") || m == QLatin1String("*.*")) {
            continue;
        }
        const QRegularExpression re(
            QRegularExpression::wildcardToRegularExpression(m),
            QRegularExpression::CaseInsensitiveOption);
        if (re.isValid() && re.match(fileName).hasMatch()) {
            return true;
        }
    }
    return false;
}

QString workflowIdForRule(const QString& ruleId)
{
    if (ruleId == QLatin1String("picture")) {
        return QStringLiteral("image");
    }
    return ruleId;
}

} // namespace

namespace formatregistry {

QVector<Rule> defaultRules()
{
    return {
        {QStringLiteral("binary"), QStringLiteral("文件格式"), QStringLiteral("二进制 / 十六进制"),
         {QStringLiteral("*")}, QStringLiteral("二进制 / 十六进制"), 10, true, true,
         QStringLiteral("支持超大文件逐字节比较、偏移定位、查找替换与字节编辑。")},
        {QStringLiteral("text"), QStringLiteral("文件格式"), QStringLiteral("文本（UTF-8 / UTF-16 / GB18030）"),
         {QStringLiteral("*")}, QStringLiteral("文本比较"), 20, true, true,
         QStringLiteral("自动识别 UTF-8 / UTF-16 / GB18030 编码并原样保存，支持语法高亮与双栏编辑。")},
        {QStringLiteral("table"), QStringLiteral("文件格式"), QStringLiteral("CSV / TSV / JSONL / HTML / XLSX / XLSM / ODS / SQLite 表格"),
         {QStringLiteral("*.csv"), QStringLiteral("*.tsv"), QStringLiteral("*.tab"),
          QStringLiteral("*.txt"), QStringLiteral("*.jsonl"), QStringLiteral("*.ndjson"),
          QStringLiteral("*.html"), QStringLiteral("*.htm"),
          QStringLiteral("*.xlsx"), QStringLiteral("*.xlsm"), QStringLiteral("*.ods"),
          QStringLiteral("*.sqlite"), QStringLiteral("*.sqlite3"), QStringLiteral("*.db")},
         QStringLiteral("表格比较"), 30, true, true,
         QStringLiteral("支持 CSV/TSV、JSONL/NDJSON、HTML 表格、XLSX/XLSM/ODS 工作簿、SQLite 多表只读直比与跨格式关键列比较。")},
        {QStringLiteral("picture"), QStringLiteral("文件格式"), QStringLiteral("常见图像格式"),
         {QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
          QStringLiteral("*.bmp"), QStringLiteral("*.gif"), QStringLiteral("*.tif"),
          QStringLiteral("*.tiff"), QStringLiteral("*.webp"), QStringLiteral("*.svg")},
         QStringLiteral("图像比较"), 40, true, true,
         QStringLiteral("逐像素比较，支持通道容差、Alpha 通道、EXIF 方向校正与差异图导出。")},
        {QStringLiteral("archive"), QStringLiteral("归档类型"), QStringLiteral("ZIP / TAR / GZ / 7z / RAR 压缩包"),
         {QStringLiteral("*.zip"), QStringLiteral("*.tar"), QStringLiteral("*.tar.gz"),
          QStringLiteral("*.tgz"), QStringLiteral("*.gz"), QStringLiteral("*.7z"),
          QStringLiteral("*.rar")},
         QStringLiteral("压缩包比较"), 50, true, true,
         QStringLiteral("支持 ZIP/ZIP64、TAR、TAR.GZ/TGZ、GZ、7z、RAR 只读比较与条目下钻查看（不支持跨卷）。")},
        {QStringLiteral("executable"), QStringLiteral("文件格式"), QStringLiteral("Windows 程序 / 动态库（EXE / DLL）"),
         {QStringLiteral("*.exe"), QStringLiteral("*.dll"), QStringLiteral("*.sys"),
          QStringLiteral("*.ocx"), QStringLiteral("*.cpl")},
         QStringLiteral("版本信息比较"), 60, true, true,
         QStringLiteral("比较文件版本、产品信息、签名与 PE 头元数据。")},
        {QStringLiteral("media"), QStringLiteral("文件格式"), QStringLiteral("音视频媒体标签"),
         {QStringLiteral("*.mp3"), QStringLiteral("*.flac"), QStringLiteral("*.wav"),
          QStringLiteral("*.wave"), QStringLiteral("*.ogg"), QStringLiteral("*.opus"),
          QStringLiteral("*.mp4"), QStringLiteral("*.m4a"), QStringLiteral("*.m4b"),
          QStringLiteral("*.mov"), QStringLiteral("*.mkv"), QStringLiteral("*.webm")},
         QStringLiteral("媒体标签比较"), 70, true, true,
         QStringLiteral("比较音视频元数据标签、轨道流信息与封面哈希。")},
        {QStringLiteral("registry"), QStringLiteral("文件格式"), QStringLiteral("注册表导出（.reg）"),
         {QStringLiteral("*.reg")}, QStringLiteral("注册表比较"), 80, true, true,
         QStringLiteral("仅读取本地 .reg 导出文件进行键值比较，不读写系统注册表。")}
    };
}

QVector<Rule> rules()
{
    QVector<Rule> result = defaultRules();
    QSettings settings = compareSettings();
    for (Rule& rule : result) {
        rule.enabled = settings.value(enabledKey(rule.id), rule.defaultEnabled).toBool();
        const QVariant savedMasks = settings.value(masksKey(rule.id));
        if (savedMasks.isValid()) {
            const QStringList normalized = normalizeMaskList(savedMasks.toStringList());
            if (!normalized.isEmpty()) {
                rule.masks = normalized;
            }
        }
    }
    return result;
}

QStringList defaultMasks(const QString& id)
{
    for (const Rule& rule : defaultRules()) {
        if (rule.id == id) {
            return rule.masks;
        }
    }
    return {};
}

QStringList parseMaskString(const QString& raw)
{
    const QStringList parts = raw.split(QRegularExpression(QStringLiteral("[\\s,;]+")),
                                        Qt::SkipEmptyParts);
    return normalizeMaskList(parts);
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

void setMasks(const QString& id, const QStringList& masks)
{
    if (id == QLatin1String("binary")) {
        return;
    }
    for (const Rule& rule : defaultRules()) {
        if (rule.id == id) {
            QSettings settings = compareSettings();
            const QStringList normalized = normalizeMaskList(masks);
            if (normalized.isEmpty() || normalized == rule.masks) {
                settings.remove(masksKey(id));
            } else {
                settings.setValue(masksKey(id), normalized);
            }
            settings.sync();
            return;
        }
    }
}

void resetMasks()
{
    QSettings settings = compareSettings();
    settings.remove(QStringLiteral("formats/masks"));
    settings.sync();
}

void reset()
{
    QSettings settings = compareSettings();
    settings.remove(QStringLiteral("formats"));
    settings.sync();
}

QString fileDialogFilter(const QString& id)
{
    for (const Rule& rule : rules()) {
        if (rule.id == id) {
            return rule.name + QStringLiteral(" (") + rule.masks.join(QLatin1Char(' '))
                + QStringLiteral(");;所有文件 (*)");
        }
    }
    return QStringLiteral("所有文件 (*)");
}

namespace {

bool isPlainTextTableExt(const QString& ext)
{
    return ext == QLatin1String("csv")
        || ext == QLatin1String("tsv")
        || ext == QLatin1String("tab");
}

bool isKnownBinaryExt(const QString& ext)
{
    static const QStringList kBinaryExts = {
        QStringLiteral("bin"), QStringLiteral("dat"), QStringLiteral("raw"),
        QStringLiteral("o"), QStringLiteral("obj"), QStringLiteral("lib"),
        QStringLiteral("a"), QStringLiteral("so"), QStringLiteral("dylib"),
        QStringLiteral("pdb"), QStringLiteral("iso"), QStringLiteral("img"),
        QStringLiteral("class"), QStringLiteral("pyc"), QStringLiteral("wasm"),
        QStringLiteral("doc"),
        QStringLiteral("xls"), QStringLiteral("ppt"), QStringLiteral("pptx")
    };
    return kBinaryExts.contains(ext);
}

bool looksLikeLocalTextFile(const QString& path)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() <= 0) {
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray sample = file.read(4096);
    if (sample.isEmpty()) {
        return false;
    }
    // UTF-16 BOM counts as text.
    if (sample.size() >= 2) {
        const unsigned char b0 = static_cast<unsigned char>(sample[0]);
        const unsigned char b1 = static_cast<unsigned char>(sample[1]);
        if ((b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF)) {
            return true;
        }
    }
    int controlBytes = 0;
    for (char ch : sample) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u == 0) {
            return false;
        }
        if (u < 0x20 && u != '\t' && u != '\n' && u != '\r' && u != '\f') {
            ++controlBytes;
        }
    }
    return controlBytes * 20 <= sample.size();
}

bool looksLikeSqliteFile(const QString& path)
{
    const QFileInfo info(path);
    if (!info.exists()) {
        // Non-existent paths (e.g. rule probes) keep extension-based routing.
        return true;
    }
    if (!info.isFile() || info.size() < 16) {
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    static const QByteArray kSqliteMagic("SQLite format 3\0", 16);
    return file.read(16) == kSqliteMagic;
}

QString classifySingleFile(const QString& path,
                           const QVector<formatregistry::Rule>& configuredRules,
                           const QVector<formatregistry::Rule>& defaults)
{
    const QFileInfo info(path);
    const QString fileName = info.fileName();
    const QString ext = info.suffix().toLower();
    const QString lowerName = fileName.toLower();

    // 1. Honor user-added custom masks first (excluding wildcard "*")
    QSet<QString> suppressedWorkflows;
    for (int i = 0; i < configuredRules.size() && i < defaults.size(); ++i) {
        const formatregistry::Rule& cur = configuredRules.at(i);
        const formatregistry::Rule& def = defaults.at(i);
        if (cur.masks == def.masks) continue;
        QSet<QString> defLower;
        for (const QString& m : def.masks) defLower.insert(m.trimmed().toLower());
        QSet<QString> curLower;
        for (const QString& m : cur.masks) curLower.insert(m.trimmed().toLower());
        QStringList added;
        for (const QString& m : cur.masks) {
            if (!defLower.contains(m.trimmed().toLower())) added.append(m);
        }
        if (cur.enabled && matchesAnyWildcardMask(fileName, added)) {
            return workflowIdForRule(cur.id);
        }
        QStringList removed;
        for (const QString& m : def.masks) {
            if (!curLower.contains(m.trimmed().toLower())) removed.append(m);
        }
        if (matchesAnyWildcardMask(fileName, removed)) {
            suppressedWorkflows.insert(workflowIdForRule(cur.id));
        }
    }

    if (!suppressedWorkflows.contains(QStringLiteral("table"))
        && (ext == QLatin1String("xlsx") || ext == QLatin1String("xlsm")
            || ext == QLatin1String("ods") || ext == QLatin1String("csv")
            || ext == QLatin1String("tsv") || ext == QLatin1String("tab")
            || ext == QLatin1String("jsonl") || ext == QLatin1String("ndjson")
            || ((ext == QLatin1String("sqlite") || ext == QLatin1String("sqlite3")
                 || ext == QLatin1String("db"))
                && looksLikeSqliteFile(path)))) {
        return QStringLiteral("table");
    }
    if (!suppressedWorkflows.contains(QStringLiteral("image"))
        && (ext == QLatin1String("png") || ext == QLatin1String("jpg")
            || ext == QLatin1String("jpeg") || ext == QLatin1String("bmp")
            || ext == QLatin1String("gif") || ext == QLatin1String("tif")
            || ext == QLatin1String("tiff") || ext == QLatin1String("webp")
            || ext == QLatin1String("svg"))) {
        return QStringLiteral("image");
    }
    if (!suppressedWorkflows.contains(QStringLiteral("archive"))
        && (ext == QLatin1String("zip") || ext == QLatin1String("tar")
            || ext == QLatin1String("tgz") || ext == QLatin1String("gz")
            || ext == QLatin1String("7z") || ext == QLatin1String("rar")
            || lowerName.endsWith(QLatin1String(".tar.gz"))
            || lowerName.endsWith(QLatin1String(".tar.bz2"))
            || lowerName.endsWith(QLatin1String(".tar.xz")))) {
        return QStringLiteral("archive");
    }
    if (!suppressedWorkflows.contains(QStringLiteral("executable"))
        && (ext == QLatin1String("exe") || ext == QLatin1String("dll")
            || ext == QLatin1String("sys") || ext == QLatin1String("ocx")
            || ext == QLatin1String("cpl"))) {
        return QStringLiteral("executable");
    }
    if (!suppressedWorkflows.contains(QStringLiteral("media"))
        && (ext == QLatin1String("mp3") || ext == QLatin1String("flac")
            || ext == QLatin1String("wav") || ext == QLatin1String("wave")
            || ext == QLatin1String("ogg") || ext == QLatin1String("opus")
            || ext == QLatin1String("mp4") || ext == QLatin1String("m4a")
            || ext == QLatin1String("m4b") || ext == QLatin1String("mov")
            || ext == QLatin1String("mkv") || ext == QLatin1String("webm"))) {
        return QStringLiteral("media");
    }
    if (!suppressedWorkflows.contains(QStringLiteral("registry"))
        && ext == QLatin1String("reg")) {
        return QStringLiteral("registry");
    }
    static const QStringList kTextExts = {
        QStringLiteral("txt"), QStringLiteral("md"), QStringLiteral("markdown"),
        QStringLiteral("html"), QStringLiteral("htm"), QStringLiteral("xhtml"),
        QStringLiteral("docx"), QStringLiteral("pdf"), QStringLiteral("log"),
        QStringLiteral("ini"), QStringLiteral("cfg"), QStringLiteral("conf"),
        QStringLiteral("toml"), QStringLiteral("yaml"), QStringLiteral("yml"),
        QStringLiteral("json"), QStringLiteral("jsonc"),
        QStringLiteral("xml"), QStringLiteral("sql"), QStringLiteral("sh"),
        QStringLiteral("bash"), QStringLiteral("zsh"), QStringLiteral("bat"),
        QStringLiteral("cmd"), QStringLiteral("ps1"), QStringLiteral("psm1"),
        QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cc"),
        QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("hpp"),
        QStringLiteral("hh"), QStringLiteral("hxx"), QStringLiteral("inl"),
        QStringLiteral("ipp"), QStringLiteral("tpp"), QStringLiteral("cs"),
        QStringLiteral("java"), QStringLiteral("kt"), QStringLiteral("py"),
        QStringLiteral("js"), QStringLiteral("mjs"), QStringLiteral("cjs"),
        QStringLiteral("ts"), QStringLiteral("tsx"), QStringLiteral("jsx"),
        QStringLiteral("css"), QStringLiteral("scss"), QStringLiteral("less"),
        QStringLiteral("vue"), QStringLiteral("svelte"), QStringLiteral("go"),
        QStringLiteral("rs"), QStringLiteral("rb"), QStringLiteral("php"),
        QStringLiteral("swift"), QStringLiteral("lua"), QStringLiteral("qml"),
        QStringLiteral("qss"), QStringLiteral("cmake"), QStringLiteral("gradle"),
        QStringLiteral("properties"), QStringLiteral("env"), QStringLiteral("gitignore"),
        QStringLiteral("gitattributes"), QStringLiteral("editorconfig"),
        QStringLiteral("iss"), QStringLiteral("isl"), QStringLiteral("rc"),
        QStringLiteral("def"), QStringLiteral("pro"), QStringLiteral("pri"),
        QStringLiteral("qrc"), QStringLiteral("ui"), QStringLiteral("csproj"),
        QStringLiteral("sln"), QStringLiteral("vcxproj"), QStringLiteral("props"),
        QStringLiteral("targets"), QStringLiteral("plist"), QStringLiteral("proto"),
        QStringLiteral("graphql"), QStringLiteral("diff"), QStringLiteral("patch"),
        QStringLiteral("rst"), QStringLiteral("tex"), QStringLiteral("inf"),
        QStringLiteral("manifest"), QStringLiteral("dart"), QStringLiteral("zig"),
        QStringLiteral("scala"), QStringLiteral("groovy"), QStringLiteral("pl"),
        QStringLiteral("r"), QStringLiteral("m"), QStringLiteral("mm"),
        QStringLiteral("asm"), QStringLiteral("s")
    };
    static const QStringList kTextNames = {
        QStringLiteral("cmakelists.txt"), QStringLiteral("makefile"),
        QStringLiteral("dockerfile"), QStringLiteral("license"),
        QStringLiteral("readme")
    };
    if (kTextExts.contains(ext) || kTextNames.contains(lowerName)) {
        return QStringLiteral("text");
    }
    if (!isKnownBinaryExt(ext) && looksLikeLocalTextFile(path)) {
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
    const QVector<Rule> configured = rules();
    const QVector<Rule> defaults = defaultRules();
    const QString leftKind = classifySingleFile(leftPath, configured, defaults);
    const QString rightKind = classifySingleFile(rightPath, configured, defaults);
    if (leftKind == rightKind && leftKind != QLatin1String("binary")) {
        if (isEnabled(ruleIdForWorkflow(leftKind))) {
            return leftKind;
        }
    }
    // Cross-extension table pair (e.g. .xlsx vs .csv/.tsv/.html)
    const QString leftExt = QFileInfo(leftPath).suffix().toLower();
    const QString rightExt = QFileInfo(rightPath).suffix().toLower();
    const auto isHtmlExt = [](const QString& ext) {
        return ext == QLatin1String("html") || ext == QLatin1String("htm");
    };
    if (((leftKind == QLatin1String("table") && (rightKind == QLatin1String("table") || isHtmlExt(rightExt)))
         || (rightKind == QLatin1String("table") && isHtmlExt(leftExt)))
        && isEnabled(QStringLiteral("table"))) {
        return QStringLiteral("table");
    }
    // Cross-extension plain-text pair (e.g. .txt vs .csv/.tsv, or .html vs .txt)
    const bool leftTextLike = (leftKind == QLatin1String("text"))
        || (leftKind == QLatin1String("table") && isPlainTextTableExt(leftExt))
        || (leftKind == QLatin1String("registry"));
    const bool rightTextLike = (rightKind == QLatin1String("text"))
        || (rightKind == QLatin1String("table") && isPlainTextTableExt(rightExt))
        || (rightKind == QLatin1String("registry"));
    if (leftTextLike && rightTextLike && isEnabled(QStringLiteral("text"))) {
        return QStringLiteral("text");
    }
    return QStringLiteral("binary");
}

} // namespace formatregistry
