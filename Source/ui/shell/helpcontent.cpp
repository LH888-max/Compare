#include "helpcontent.h"

#include "appversion.h"
#include "i18n.h"

#include <QFile>
#include <QRegularExpression>
#include <QtGlobal>

namespace helpcontent {

namespace {

void ensureHelpResourcesInitialized()
{
    static const bool initialized = []() {
        Q_INIT_RESOURCE(compare_help);
        return true;
    }();
    Q_UNUSED(initialized);
}

QColor withAlpha(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return color;
}

QString hexRgb(const QColor& color)
{
    return color.name(QColor::HexRgb);
}

QString displayAuthor()
{
    return i18n::isEnglish()
        ? QStringLiteral("Li Hao")
        : QString::fromUtf8(BINARY_FILE_COMPARER_AUTHOR);
}

QString loadResourceHtml(const QString& langCode, const QString& topicId)
{
    ensureHelpResourcesInitialized();
    const QString path = QStringLiteral(":/help/%1/%2.html").arg(langCode, topicId);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    constexpr qint64 kMaxHelpTopicBytes = 512 * 1024;
    return QString::fromUtf8(file.read(kMaxHelpTopicBytes));
}

QString substituteTokens(QString html, bool dark)
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    html.replace(QStringLiteral("{{VERSION}}"),
                 QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    html.replace(QStringLiteral("{{AUTHOR}}"), displayAuthor());
    html.replace(QStringLiteral("{{BUILD_TIME}}"), formattedBuildTime());
    html.replace(QStringLiteral("{{REPO_URL}}"), repositoryUrl());
    html.replace(QStringLiteral("{{SWATCH_EQUAL}}"),
                 hexRgb(apptheme::diffColor(apptheme::DiffColorRole::Equal, dark)));
    html.replace(QStringLiteral("{{SWATCH_DIFF}}"),
                 hexRgb(apptheme::diffColor(apptheme::DiffColorRole::Different, dark)));
    html.replace(QStringLiteral("{{SWATCH_LEFT}}"),
                 hexRgb(apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark)));
    html.replace(QStringLiteral("{{SWATCH_RIGHT}}"),
                 hexRgb(apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark)));
    html.replace(QStringLiteral("{{SWATCH_CONFLICT}}"),
                 hexRgb(apptheme::diffColor(apptheme::DiffColorRole::Conflict, dark)));
    html.replace(QStringLiteral("{{SWATCH_MINOR}}"),
                 hexRgb(apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark)));
    html.replace(QStringLiteral("{{SWATCH_MOVED}}"),
                 hexRgb(apptheme::diffColor(apptheme::DiffColorRole::Moved, dark)));
    html.replace(QStringLiteral("{{SWATCH_BOOKMARK}}"),
                 hexRgb(apptheme::bookmarkColor(dark)));
    html.replace(QStringLiteral("{{SWATCH_ACCENT}}"), hexRgb(tk.accent));
    html.replace(QStringLiteral("{{SWATCH_DANGER}}"), hexRgb(tk.danger));
    return html;
}

} // namespace

QString repositoryUrl()
{
    return QStringLiteral("https://github.com/LH888-max/Compare");
}

QString formattedBuildTime()
{
    const QString build = QString::fromLatin1(BINARY_FILE_COMPARER_BUILD);
    if (build.size() == 15 && build.at(8) == QLatin1Char('_')) {
        return QStringLiteral("%1-%2-%3 %4:%5:%6")
            .arg(build.mid(0, 4), build.mid(4, 2), build.mid(6, 2),
                 build.mid(9, 2), build.mid(11, 2), build.mid(13, 2));
    }
    return build;
}

QString softwareInformationText()
{
    return i18n::tr("软件名称：Compare 对比大师\n"
                    "主要用途：本地文件与文件夹对比、合并与同步工具。\n"
                    "作者：%1\n"
                    "适用平台：Windows 10 / 11（64 位）\n"
                    "当前版本：%2\n"
                    "构建时间：%3（北京时间）\n"
                    "开源许可：GNU GPLv3（详情见 LICENSE 与 THIRD_PARTY_NOTICES.md）\n"
                    "项目主页：%4")
        .arg(displayAuthor(),
             QString::fromLatin1(BINARY_FILE_COMPARER_VERSION),
             formattedBuildTime(),
             repositoryUrl());
}

QVector<Volume> volumes()
{
    return {
        {QStringLiteral("vol_getting_started"), i18n::tr("入门与工作区"), apptheme::IconId::Home},
        {QStringLiteral("vol_workflows"), i18n::tr("核心对比与合并"), apptheme::IconId::FolderCompare},
        {QStringLiteral("vol_rules_settings"), i18n::tr("规则、设置与状态图例"), apptheme::IconId::Rules},
        {QStringLiteral("vol_automation"), i18n::tr("自动化、集成与排错"), apptheme::IconId::Keyboard}
    };
}

QVector<Topic> topics()
{
    return {
        // Volume 1: Getting Started & Workspace (4)
        {0, QStringLiteral("quick_start"), QStringLiteral("vol_getting_started"),
         i18n::tr("快速上手与智能路由"),
         i18n::tr("认识 Compare 对比大师支持的全部对比类型、拖放智能路由与开箱即用工作流。"),
         {i18n::tr("入门"), i18n::tr("主页"), i18n::tr("剪贴板"), i18n::tr("智能路由"), QStringLiteral("F5"), QStringLiteral("Ctrl+K")},
         apptheme::IconId::Home},
        {1, QStringLiteral("workspace_tabs"), QStringLiteral("vol_getting_started"),
         i18n::tr("工作区、标签页与双栏分屏"),
         i18n::tr("多标签管理、标签撕离独立窗口、双栏分屏与文件夹子会话连续切换。"),
         {i18n::tr("标签页"), i18n::tr("分屏"), i18n::tr("子会话"), i18n::tr("静默关闭"), QStringLiteral("Ctrl+M"), QStringLiteral("Alt+Up")},
         apptheme::IconId::Sessions},
        {2, QStringLiteral("sessions_portable"), QStringLiteral("vol_getting_started"),
         i18n::tr("会话、默认模板与便携模式"),
         i18n::tr("保存单会话与完整工作区、沉淀默认规则模板以及真零注册表绿色便携模式。"),
         {i18n::tr("会话"), i18n::tr("模板"), i18n::tr("便携模式"), QStringLiteral("portable.flag"), QStringLiteral("Compare.ini")},
         apptheme::IconId::Save},
        {3, QStringLiteral("shortcuts_menu"), QStringLiteral("vol_getting_started"),
         i18n::tr("快捷键、命令面板与经典菜单"),
         i18n::tr("39 项可自定义快捷键总表、Ctrl+K 全局命令面板与经典菜单栏切换。"),
         {i18n::tr("快捷键"), i18n::tr("命令面板"), i18n::tr("经典菜单"), QStringLiteral("Ctrl+K"), QStringLiteral("F1"), QStringLiteral("F7"), QStringLiteral("F8")},
         apptheme::IconId::Keyboard},

        // Volume 2: Compare & Merge Workflows (9)
        {4, QStringLiteral("folder_compare"), QStringLiteral("vol_workflows"),
         i18n::tr("文件夹比较与右键对齐"),
         i18n::tr("目录结构比对、与…对齐、仅对选中项按内容比较、高级过滤与批量重命名。"),
         {i18n::tr("文件夹"), i18n::tr("对齐"), i18n::tr("平铺"), i18n::tr("批量重命名"), i18n::tr("回收站"), QStringLiteral("Align With")},
         apptheme::IconId::FolderCompare},
        {5, QStringLiteral("folder_sync"), QStringLiteral("vol_workflows"),
         i18n::tr("文件夹同步与动作预览"),
         i18n::tr("更新右侧/镜像/双向同步、逐项勾选动作预览、CRC32 冲突检测与自动备份。"),
         {i18n::tr("同步"), i18n::tr("镜像"), i18n::tr("双向"), i18n::tr("冲突"), i18n::tr("备份"), QStringLiteral("CRC32")},
         apptheme::IconId::Sync},
        {6, QStringLiteral("folder_merge"), QStringLiteral("vol_workflows"),
         i18n::tr("三方文件夹合并"),
         i18n::tr("基于共同基准目录自动识别单侧变更、双侧冲突与拒访目录保护。"),
         {i18n::tr("三方文件夹合并"), i18n::tr("基准"), i18n::tr("冲突"), QStringLiteral("ReadError")},
         apptheme::IconId::FolderMerge},
        {7, QStringLiteral("text_compare"), QStringLiteral("vol_workflows"),
         i18n::tr("文本比较与语法/重要度规则"),
         i18n::tr("源码编辑、行内高亮、可视化重要度与替换、>64 MiB 分页流式写盘与文档只读对比。"),
         {i18n::tr("文本"), i18n::tr("编码"), i18n::tr("重要度"), i18n::tr("替换"), i18n::tr("分页"), QStringLiteral("PDF"), QStringLiteral("DOCX"), QStringLiteral("Patch")},
         apptheme::IconId::TextCompare},
        {8, QStringLiteral("text_merge"), QStringLiteral("vol_workflows"),
         i18n::tr("三方文本合并与结构化合并"),
         i18n::tr("三窗格来源对比、差异/冲突双导航、不重要规则与 JSON/YAML/XML/TOML/INI 树级合并。"),
         {i18n::tr("三方合并"), i18n::tr("冲突"), i18n::tr("差异导航"), i18n::tr("结构化合并"), QStringLiteral("JSON"), QStringLiteral("YAML")},
         apptheme::IconId::TextMerge},
        {9, QStringLiteral("table_compare"), QStringLiteral("vol_workflows"),
         i18n::tr("表格比较与可视化列规则"),
         i18n::tr("CSV/Excel/SQLite/HTML 跨格式对比、可视化列管理面板、单列容差与孤立行合并。"),
         {i18n::tr("表格"), i18n::tr("关键列"), i18n::tr("孤立行"), i18n::tr("容差"), QStringLiteral("CSV"), QStringLiteral("Excel"), QStringLiteral("XLSX"), QStringLiteral("SQLite")},
         apptheme::IconId::TableCompare},
        {10, QStringLiteral("binary_compare"), QStringLiteral("vol_workflows"),
         i18n::tr("二进制 / 十六进制比较与补丁"),
         i18n::tr("百 GB 流式对比、掩码十六进制查找替换、虚拟空隙对齐、偏移书签与 .bfcpatch 补丁。"),
         {i18n::tr("二进制"), i18n::tr("十六进制"), i18n::tr("补丁"), i18n::tr("书签"), QStringLiteral("Hex"), QStringLiteral(".bfcpatch")},
         apptheme::IconId::Binary},
        {11, QStringLiteral("image_compare"), QStringLiteral("vol_workflows"),
         i18n::tr("图像比较（卷帘/叠透/容差）"),
         i18n::tr("并排/差异图/卷帘/洋葱皮/异或/闪烁模式、感知色差容差、通道选择与超大图保护。"),
         {i18n::tr("图像"), i18n::tr("卷帘"), i18n::tr("叠透"), i18n::tr("闪烁"), i18n::tr("吸管"), QStringLiteral("EXIF")},
         apptheme::IconId::ImageCompare},
        {12, QStringLiteral("special_viewers"), QStringLiteral("vol_workflows"),
         i18n::tr("压缩包、程序、媒体与注册表"),
         i18n::tr("ZIP/TAR/ZSTD/LZ4/7z/RAR 归档对比、PE 版本与离线签名、音频标签封面与只读注册表快照。"),
         {i18n::tr("压缩包"), i18n::tr("程序"), i18n::tr("媒体"), i18n::tr("注册表"), QStringLiteral("ZSTD"), QStringLiteral("LZ4"), QStringLiteral("ZIP"), QStringLiteral("7z"), QStringLiteral("EXE"), QStringLiteral("MP3"), QStringLiteral(".reg")},
         apptheme::IconId::ArchiveCompare},

        // Volume 3: Rules, Settings & Status Legend (3)
        {13, QStringLiteral("session_rules"), QStringLiteral("vol_rules_settings"),
         i18n::tr("全部 11 类会话规则弹窗详解"),
         i18n::tr("逐项说明全部 11 个工作流规则弹窗的每个选项卡、开关含义与“同时设为以后默认”机制。"),
         {i18n::tr("会话规则"), i18n::tr("默认模板"), i18n::tr("重要度"), i18n::tr("容差"), QStringLiteral("SessionRulesDialog")},
         apptheme::IconId::Rules},
        {14, QStringLiteral("global_settings"), QStringLiteral("vol_rules_settings"),
         i18n::tr("全局设置、主题与双语切换"),
         i18n::tr("详解设置窗口全部 6 个分组：浅/深主题、中英一键无损重启、字体、路由、快捷键与集成。"),
         {i18n::tr("设置"), i18n::tr("主题"), i18n::tr("语言"), i18n::tr("字体"), i18n::tr("调色盘"), i18n::tr("配置包")},
         apptheme::IconId::Settings},
        {15, QStringLiteral("status_legend"), QStringLiteral("vol_rules_settings"),
         i18n::tr("状态色块图例（全工作流）"),
         i18n::tr("实时映射当前浅/深主题与自定义调色盘的文件夹、文本、合并、表格与二进制颜色图例。"),
         {i18n::tr("图例"), i18n::tr("颜色"), i18n::tr("色块"), i18n::tr("状态"), i18n::tr("冲突"), i18n::tr("次要差异")},
         apptheme::IconId::Sun},

        // Volume 4: Automation, Integration & Troubleshooting (6)
        {16, QStringLiteral("cookbook_filters"), QStringLiteral("vol_automation"),
         i18n::tr("配方：过滤通配符、日志正则与替换"),
         i18n::tr("即拷即用的目录排除通配符、时间戳/UUID 正则忽略、等价替换与规则预设配方。"),
         {i18n::tr("通配符"), i18n::tr("正则"), i18n::tr("时间戳"), i18n::tr("替换"), i18n::tr("预设"), QStringLiteral("Regex"), QStringLiteral("UUID")},
         apptheme::IconId::Search},
        {17, QStringLiteral("cookbook_tables"), QStringLiteral("vol_automation"),
         i18n::tr("配方：表格关键列、容差与结构化格式"),
         i18n::tr("复合主键对齐、列重命名映射、浮点/时间容差以及 JSON/YAML/XML/SQLite 实战技巧。"),
         {i18n::tr("复合键"), i18n::tr("列映射"), i18n::tr("容差"), i18n::tr("结构化"), QStringLiteral("SQLite"), QStringLiteral("JSON"), QStringLiteral("YAML")},
         apptheme::IconId::TableCompare},
        {18, QStringLiteral("tool_integration"), QStringLiteral("vol_automation"),
         i18n::tr("Git / SVN / TortoiseGit / VS Code 与右键"),
         i18n::tr("一键集成资源管理器传统/Win11 一级右键菜单、Git 差异/合并及主流开发工具配置。"),
         {i18n::tr("右键菜单"), i18n::tr("集成"), QStringLiteral("Git"), QStringLiteral("SVN"), QStringLiteral("TortoiseGit"), QStringLiteral("VS Code"), QStringLiteral("Win11")},
         apptheme::IconId::Settings},
        {19, QStringLiteral("cli_scripting"), QStringLiteral("vol_automation"),
         i18n::tr("命令行（Compare.com）与 @script.txt 脚本"),
         i18n::tr("终端同步输出、标准返回码、NDJSON 高速批处理管道与自动化脚本全指令参考。"),
         {i18n::tr("命令行"), i18n::tr("脚本"), i18n::tr("返回码"), QStringLiteral("Compare.com"), QStringLiteral("CLI"), QStringLiteral("@script.txt"), QStringLiteral("PATH")},
         apptheme::IconId::Keyboard},
        {20, QStringLiteral("faq_troubleshooting"), QStringLiteral("vol_automation"),
         i18n::tr("痛点 FAQ 与诊断报告排错"),
         i18n::tr("解决乱码、>64 MiB 超大文件、加密归档、Win11 右键菜单、便携模式与诊断报告导出。"),
         {i18n::tr("常见问题"), i18n::tr("乱码"), i18n::tr("超大文件"), i18n::tr("加密"), i18n::tr("诊断报告"), QStringLiteral("FAQ")},
         apptheme::IconId::Help},
        {21, QStringLiteral("about_licenses"), QStringLiteral("vol_automation"),
         i18n::tr("关于、隐私声明与开源许可"),
         i18n::tr("版本信息、纯本地零上传隐私承诺、GitHub 项目主页、GPLv3 / Qt LGPLv3 与第三方组件声明。"),
         {i18n::tr("关于"), i18n::tr("版本"), i18n::tr("隐私"), i18n::tr("开源"), i18n::tr("许可"), QStringLiteral("GitHub"), QStringLiteral("GPLv3"), QStringLiteral("LGPLv3"), QStringLiteral("libarchive"), QStringLiteral("SQLite")},
         apptheme::IconId::Info}
    };
}

const Topic* findTopic(const QVector<Topic>& list, const QString& topicId)
{
    for (const Topic& t : list) {
        if (t.id == topicId) {
            return &t;
        }
    }
    return nullptr;
}

QString volumeTitleForId(const QVector<Volume>& volumeList, const QString& volumeId)
{
    for (const Volume& v : volumeList) {
        if (v.id == volumeId) {
            return v.title;
        }
    }
    return {};
}

QString loadTopicBodyHtml(const QString& topicId)
{
    const QString primaryLang = i18n::isEnglish() ? QStringLiteral("en") : QStringLiteral("zh");
    QString html = loadResourceHtml(primaryLang, topicId);
    if (html.isEmpty() && primaryLang != QLatin1String("zh")) {
        html = loadResourceHtml(QStringLiteral("zh"), topicId);
    }
    return html;
}

QString plainTextForSearch(const Topic& topic)
{
    QString body = substituteTokens(loadTopicBodyHtml(topic.id), false);
    static const QRegularExpression tagRe(QStringLiteral("<[^>]+>"));
    body.replace(tagRe, QStringLiteral(" "));
    body.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    body.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    body.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    body.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    body.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    return topic.title + QLatin1Char(' ') + topic.subtitle + QLatin1Char(' ')
        + topic.keywords.join(QLatin1Char(' ')) + QLatin1Char(' ') + body;
}

QString renderTopicHtml(const Topic& topic,
                        const QString& volumeTitle,
                        bool dark,
                        bool forPrint,
                        qreal baseFontPt)
{
    const bool renderDark = forPrint ? false : dark;
    const apptheme::Tokens tk = apptheme::tokens(renderDark);
    const qreal clampedPt = forPrint ? 10.0 : qBound(7.0, baseFontPt, 18.0);
    const auto ptStr = [](qreal pt) { return QString::number(pt, 'f', 1) + QStringLiteral("pt"); };

    const QString canvas = hexRgb(tk.canvas);
    const QString surface = hexRgb(tk.surface);
    const QString altRow = hexRgb(tk.altRow);
    const QString sunken = hexRgb(apptheme::blendOver(
        withAlpha(tk.sunken, renderDark ? 200 : 180), renderDark ? tk.surface : tk.canvas));
    const QString border = hexRgb(apptheme::blendOver(
        withAlpha(tk.border, renderDark ? 210 : 175), renderDark ? tk.canvas : tk.surface));
    const QString textPrimary = hexRgb(tk.textPrimary);
    const QString textSecondary = hexRgb(tk.textSecondary);
    const QString accent = hexRgb(tk.accent);
    const QString noteBg = hexRgb(apptheme::blendOver(withAlpha(tk.accent, renderDark ? 26 : 14), tk.surface));
    const QString noteAccent = hexRgb(apptheme::blendOver(withAlpha(tk.accent, renderDark ? 165 : 140), tk.surface));
    const QString fontStack = i18n::isEnglish()
        ? QStringLiteral("'Segoe UI Variable Text','Segoe UI','Microsoft YaHei UI',sans-serif")
        : QStringLiteral("'Microsoft YaHei UI','Segoe UI Variable Text','Segoe UI',sans-serif");

    const QString body = substituteTokens(loadTopicBodyHtml(topic.id), renderDark);

    const QString css = QStringLiteral(
        "body{background:%1;color:%2;font-family:%10;font-size:%11;line-height:1.72;margin:0;}"
        "a{color:%3;text-decoration:none;}"
        "p.breadcrumb{color:%5;font-size:%12;margin:0 0 6px 0;}"
        "h1{color:%2;font-size:%13;font-weight:600;margin:0 0 8px 0;}"
        "p.lead{color:%5;font-size:%14;margin:0 0 16px 0;line-height:1.65;}"
        "p.toc{background:%9;border:1px solid %4;padding:10px 14px;margin:0 0 16px 0;font-size:%15;}"
        "h2{color:%2;font-size:%16;font-weight:600;margin:22px 0 9px 0;padding-bottom:6px;border-bottom:1px solid %4;}"
        "h3{color:%5;font-size:%17;font-weight:600;margin:16px 0 6px 0;}"
        "p{margin:7px 0;}"
        "ol,ul{margin-top:6px;margin-bottom:12px;padding-left:22px;}"
        "li{margin:4px 0;}"
        "code{font-family:'Cascadia Mono','JetBrains Mono',Consolas,monospace;font-size:%18;background:%6;color:%2;border:1px solid %4;padding:1px 5px;}"
        "pre{font-family:'Cascadia Mono','JetBrains Mono',Consolas,monospace;font-size:%18;background:%6;color:%2;border:1px solid %4;padding:11px 14px;margin:10px 0;white-space:pre-wrap;}"
        "pre code{background:transparent;border:none;padding:0;}"
        "table{border-collapse:collapse;width:100%;margin:10px 0 14px 0;background:%9;color:%2;border:1px solid %4;}"
        "th{text-align:left;font-size:%15;font-weight:600;color:%5;background:%19;padding:8px 10px;border-bottom:1px solid %4;}"
        "td{color:%2;padding:8px 10px;vertical-align:top;border-bottom:1px solid %4;}"
        ".note-box{background:%7;border:0;border-left:3px solid %8;margin:14px 0;}"
        ".note-cell{color:%2;background:%7;border:none;padding:10px 14px;}"
        ".swatch{border:1px solid %4;font-family:monospace;}"
        ".see-also{margin-top:20px;padding-top:12px;border-top:1px solid %4;}")
        .arg(canvas, textPrimary, accent, border, textSecondary,
             sunken, noteBg, noteAccent, surface, fontStack)
        .arg(ptStr(clampedPt),
             ptStr(clampedPt * 0.85),
             ptStr(clampedPt * 1.72),
             ptStr(clampedPt * 0.98),
             ptStr(clampedPt * 0.92),
             ptStr(clampedPt * 1.22),
             ptStr(clampedPt * 1.05),
             ptStr(clampedPt * 0.88),
             altRow);

    const QString breadcrumb = volumeTitle.isEmpty()
        ? topic.title
        : QStringLiteral("%1 &nbsp;&rsaquo;&nbsp; %2").arg(volumeTitle.toHtmlEscaped(), topic.title.toHtmlEscaped());

    return QStringLiteral(
        "<html><head><style>%1</style></head><body>"
        "<p class='breadcrumb'>%2</p>"
        "<h1>%3</h1>"
        "<p class='lead'>%4</p>"
        "%5"
        "</body></html>")
        .arg(css, breadcrumb, topic.title.toHtmlEscaped(), topic.subtitle.toHtmlEscaped(), body);
}

HelpTarget targetForWorkflow(const QString& workflowId)
{
    const QString id = workflowId.trimmed().toLower();
    if (id == QLatin1String("folder")) return {QStringLiteral("folder_compare"), QString()};
    if (id == QLatin1String("folder_sync")) return {QStringLiteral("folder_sync"), QString()};
    if (id == QLatin1String("folder_merge")) return {QStringLiteral("folder_merge"), QString()};
    if (id == QLatin1String("text") || id == QLatin1String("clipboard")) return {QStringLiteral("text_compare"), QString()};
    if (id == QLatin1String("text_merge")) return {QStringLiteral("text_merge"), QString()};
    if (id == QLatin1String("table")) return {QStringLiteral("table_compare"), QString()};
    if (id == QLatin1String("binary")) return {QStringLiteral("binary_compare"), QString()};
    if (id == QLatin1String("image") || id == QLatin1String("picture")) return {QStringLiteral("image_compare"), QString()};
    if (id == QLatin1String("archive")) return {QStringLiteral("special_viewers"), QStringLiteral("archive")};
    if (id == QLatin1String("executable")) return {QStringLiteral("special_viewers"), QStringLiteral("executable")};
    if (id == QLatin1String("media")) return {QStringLiteral("special_viewers"), QStringLiteral("media")};
    if (id == QLatin1String("registry")) return {QStringLiteral("special_viewers"), QStringLiteral("registry")};
    if (id == QLatin1String("shortcuts")) return {QStringLiteral("shortcuts_menu"), QString()};
    if (id == QLatin1String("cli")) return {QStringLiteral("cli_scripting"), QString()};
    if (id == QLatin1String("settings")) return {QStringLiteral("global_settings"), QString()};
    if (id == QLatin1String("rules")) return {QStringLiteral("session_rules"), QString()};
    if (id == QLatin1String("legend")) return {QStringLiteral("status_legend"), QString()};
    if (id == QLatin1String("faq")) return {QStringLiteral("faq_troubleshooting"), QString()};
    if (id == QLatin1String("about")) return {QStringLiteral("about_licenses"), QStringLiteral("about")};
    return {QStringLiteral("quick_start"), QString()};
}

HelpTarget targetForRulesWorkflow(const QString& workflowId)
{
    const QString id = workflowId.trimmed().toLower();
    if (id.isEmpty()) {
        return {QStringLiteral("session_rules"), QString()};
    }
    return {QStringLiteral("session_rules"), QStringLiteral("rules_") + id};
}

HelpTarget targetForSettingsTab(int tabIndex)
{
    static const char* kAnchors[] = {
        "settings_appearance",
        "settings_font",
        "settings_startup",
        "settings_formats",
        "settings_shortcuts",
        "settings_integration"
    };
    const QString anchor = (tabIndex >= 0 && tabIndex < 6)
        ? QString::fromLatin1(kAnchors[tabIndex])
        : QStringLiteral("settings_appearance");
    return {QStringLiteral("global_settings"), anchor};
}

} // namespace helpcontent
