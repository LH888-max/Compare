#include "textsyntax.h"

#include <QFileInfo>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTextCharFormat>

namespace {

constexpr int kMaxHighlightLine = 8192;

QTextCharFormat makeFmt(const QColor& color, bool bold = false, bool italic = false)
{
    QTextCharFormat fmt;
    fmt.setForeground(color);
    if (bold) fmt.setFontWeight(QFont::Bold);
    if (italic) fmt.setFontItalic(true);
    return fmt;
}

void applyRegex(const QRegularExpression& rx,
                const QString& text,
                const QTextCharFormat& fmt,
                const std::function<void(int, int, const QTextCharFormat&)>& apply)
{
    QRegularExpressionMatchIterator it = rx.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        apply(m.capturedStart(), m.capturedLength(), fmt);
    }
}

void applySlashComment(const QString& text,
                       const QTextCharFormat& fmt,
                       const std::function<void(int, int, const QTextCharFormat&)>& apply)
{
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i + 1 < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch == QLatin1Char('\\') && (inSingle || inDouble)) {
            ++i;
            continue;
        }
        if (ch == QLatin1Char('"') && !inSingle) {
            inDouble = !inDouble;
        } else if (ch == QLatin1Char('\'') && !inDouble) {
            inSingle = !inSingle;
        } else if (!inSingle && !inDouble && ch == QLatin1Char('/') && text.at(i + 1) == QLatin1Char('/')) {
            apply(i, text.size() - i, fmt);
            return;
        }
    }
}

void applyHashComment(const QString& text,
                      const QTextCharFormat& fmt,
                      const std::function<void(int, int, const QTextCharFormat&)>& apply)
{
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch == QLatin1Char('\\') && (inSingle || inDouble)) {
            ++i;
            continue;
        }
        if (ch == QLatin1Char('"') && !inSingle) {
            inDouble = !inDouble;
        } else if (ch == QLatin1Char('\'') && !inDouble) {
            inSingle = !inSingle;
        } else if (!inSingle && !inDouble && ch == QLatin1Char('#')) {
            apply(i, text.size() - i, fmt);
            return;
        }
    }
}

} // namespace

TextSyntaxHighlighter::TextSyntaxHighlighter(QPlainTextEdit* preview)
    : QSyntaxHighlighter(preview->document()),
      preview_(preview),
      enabled_(true),
      lang_(SyntaxLang::Plain)
{
    setProperty("syntaxHighlightingEnabled", enabled_);
    setProperty("syntaxLanguage", langName(lang_));
}

void TextSyntaxHighlighter::setHighlightingEnabled(bool enabled)
{
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    setProperty("syntaxHighlightingEnabled", enabled_);
    rehighlight();
}

void TextSyntaxHighlighter::setFilePath(const QString& path)
{
    const SyntaxLang next = detectLang(path);
    if (lang_ == next) return;
    lang_ = next;
    setProperty("syntaxLanguage", langName(lang_));
    if (enabled_) {
        rehighlight();
    }
}

SyntaxLang TextSyntaxHighlighter::detectLang(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext.isEmpty()) return SyntaxLang::Plain;

    if (ext == QLatin1String("c") || ext == QLatin1String("cc")
        || ext == QLatin1String("cpp") || ext == QLatin1String("cxx")
        || ext == QLatin1String("h") || ext == QLatin1String("hh")
        || ext == QLatin1String("hpp") || ext == QLatin1String("hxx")
        || ext == QLatin1String("inl") || ext == QLatin1String("cs")
        || ext == QLatin1String("java") || ext == QLatin1String("go")
        || ext == QLatin1String("rs") || ext == QLatin1String("swift")
        || ext == QLatin1String("kt")) {
        return SyntaxLang::Cpp;
    }
    if (ext == QLatin1String("js") || ext == QLatin1String("jsx")
        || ext == QLatin1String("mjs") || ext == QLatin1String("cjs")
        || ext == QLatin1String("ts") || ext == QLatin1String("tsx")
        || ext == QLatin1String("mts") || ext == QLatin1String("cts")
        || ext == QLatin1String("qml")) {
        return SyntaxLang::Js;
    }
    if (ext == QLatin1String("py") || ext == QLatin1String("pyw")
        || ext == QLatin1String("pyi")) {
        return SyntaxLang::Python;
    }
    if (ext == QLatin1String("json") || ext == QLatin1String("jsonc")
        || ext == QLatin1String("bfcworkspace") || ext == QLatin1String("bfcsession")) {
        return SyntaxLang::Json;
    }
    if (ext == QLatin1String("xml") || ext == QLatin1String("html")
        || ext == QLatin1String("htm") || ext == QLatin1String("xhtml")
        || ext == QLatin1String("svg") || ext == QLatin1String("ui")
        || ext == QLatin1String("qrc") || ext == QLatin1String("csproj")
        || ext == QLatin1String("vcxproj") || ext == QLatin1String("props")
        || ext == QLatin1String("targets") || ext == QLatin1String("plist")) {
        return SyntaxLang::Xml;
    }
    if (ext == QLatin1String("md") || ext == QLatin1String("markdown")
        || ext == QLatin1String("mdown")) {
        return SyntaxLang::Markdown;
    }
    if (ext == QLatin1String("ini") || ext == QLatin1String("cfg")
        || ext == QLatin1String("conf") || ext == QLatin1String("toml")
        || ext == QLatin1String("yaml") || ext == QLatin1String("yml")
        || ext == QLatin1String("properties") || ext == QLatin1String("reg")
        || ext == QLatin1String("iss") || ext == QLatin1String("cmake")
        || ext == QLatin1String("ps1") || ext == QLatin1String("sh")) {
        return SyntaxLang::Ini;
    }
    if (ext == QLatin1String("pas") || ext == QLatin1String("pp")
        || ext == QLatin1String("dpr") || ext == QLatin1String("dpk")
        || ext == QLatin1String("inc")) {
        return SyntaxLang::Pascal;
    }
    if (ext == QLatin1String("sql")) {
        return SyntaxLang::Sql;
    }
    return SyntaxLang::Plain;
}

QString TextSyntaxHighlighter::langName(SyntaxLang lang)
{
    switch (lang) {
    case SyntaxLang::Cpp: return QStringLiteral("cpp");
    case SyntaxLang::Js: return QStringLiteral("js");
    case SyntaxLang::Python: return QStringLiteral("python");
    case SyntaxLang::Json: return QStringLiteral("json");
    case SyntaxLang::Xml: return QStringLiteral("xml");
    case SyntaxLang::Markdown: return QStringLiteral("markdown");
    case SyntaxLang::Ini: return QStringLiteral("ini");
    case SyntaxLang::Pascal: return QStringLiteral("pascal");
    case SyntaxLang::Sql: return QStringLiteral("sql");
    case SyntaxLang::Plain: default: return QStringLiteral("plain");
    }
}

QColor TextSyntaxHighlighter::keywordColor(bool dark)
{
    return dark ? QColor(125, 211, 252) : QColor(29, 78, 216);
}

QColor TextSyntaxHighlighter::typeColor(bool dark)
{
    return dark ? QColor(94, 234, 212) : QColor(15, 118, 110);
}

QColor TextSyntaxHighlighter::stringColor(bool dark)
{
    return dark ? QColor(134, 239, 172) : QColor(21, 128, 61);
}

QColor TextSyntaxHighlighter::numberColor(bool dark)
{
    return dark ? QColor(252, 211, 77) : QColor(180, 83, 9);
}

QColor TextSyntaxHighlighter::commentColor(bool dark)
{
    return dark ? QColor(148, 163, 184) : QColor(100, 116, 139);
}

QColor TextSyntaxHighlighter::accentTokenColor(bool dark)
{
    return dark ? QColor(196, 181, 253) : QColor(124, 58, 237);
}

void TextSyntaxHighlighter::highlightBlock(const QString& value)
{
    if (!enabled_ || value.isEmpty() || value.size() > kMaxHighlightLine) return;

    const bool dark = preview_ && preview_->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QTextCharFormat kwFmt = makeFmt(keywordColor(dark), true);
    const QTextCharFormat typeFmt = makeFmt(typeColor(dark));
    const QTextCharFormat strFmt = makeFmt(stringColor(dark));
    const QTextCharFormat numFmt = makeFmt(numberColor(dark));
    const QTextCharFormat cmtFmt = makeFmt(commentColor(dark), false, true);
    const QTextCharFormat accFmt = makeFmt(accentTokenColor(dark), true);

    const auto apply = [this](int start, int length, const QTextCharFormat& fmt) {
        if (start >= 0 && length > 0) setFormat(start, length, fmt);
    };

    static const QRegularExpression rxNumber(
        QStringLiteral("\\b(?:0x[0-9A-Fa-f]+|\\d+(?:\\.\\d+)?(?:[eE][+-]?\\d+)?)\\b"));
    static const QRegularExpression rxDoubleStr(QStringLiteral("\"(?:[^\"\\\\]|\\\\.)*\""));
    static const QRegularExpression rxSingleStr(QStringLiteral("'(?:[^'\\\\]|\\\\.)*'"));
    static const QRegularExpression rxBlockComment(QStringLiteral("/\\*.*?\\*/"));

    switch (lang_) {
    case SyntaxLang::Cpp: {
        static const QRegularExpression rxKw(QStringLiteral(
            "\\b(alignas|alignof|auto|bool|break|case|catch|char|class|const|constexpr|"
            "const_cast|continue|default|delete|do|double|dynamic_cast|else|enum|explicit|"
            "extern|false|final|float|for|friend|goto|if|inline|int|long|mutable|namespace|"
            "new|noexcept|nullptr|operator|override|private|protected|public|reinterpret_cast|"
            "return|short|signed|sizeof|static|static_assert|static_cast|struct|switch|"
            "template|this|throw|true|try|typedef|typename|union|unsigned|using|virtual|"
            "void|volatile|while|fn|let|mut|pub|impl|trait|match|func|package|defer|var)\\b"));
        static const QRegularExpression rxType(QStringLiteral(
            "\\b(Q[A-Z][A-Za-z0-9_]*|std|size_t|ptrdiff_t|int8_t|int16_t|int32_t|int64_t|"
            "uint8_t|uint16_t|uint32_t|uint64_t|qint64|quint64|quint32|qreal|string|vector|map)\\b"));
        static const QRegularExpression rxPreproc(QStringLiteral("^\\s*#\\s*[A-Za-z_]+"));
        applyRegex(rxKw, value, kwFmt, apply);
        applyRegex(rxType, value, typeFmt, apply);
        applyRegex(rxNumber, value, numFmt, apply);
        applyRegex(rxPreproc, value, accFmt, apply);
        applyRegex(rxDoubleStr, value, strFmt, apply);
        applyRegex(rxSingleStr, value, strFmt, apply);
        applyRegex(rxBlockComment, value, cmtFmt, apply);
        applySlashComment(value, cmtFmt, apply);
        break;
    }
    case SyntaxLang::Js: {
        static const QRegularExpression rxKw(QStringLiteral(
            "\\b(async|await|break|case|catch|class|const|continue|debugger|default|delete|"
            "do|else|enum|export|extends|false|finally|for|from|function|if|implements|import|"
            "in|instanceof|interface|let|new|null|of|package|private|property|protected|"
            "public|readonly|return|signal|static|super|switch|this|throw|true|try|type|"
            "typeof|undefined|var|void|while|with|yield)\\b"));
        static const QRegularExpression rxType(QStringLiteral(
            "\\b(Array|Boolean|Date|Map|Number|Object|Promise|RegExp|Set|String|Symbol|"
            "Item|Rectangle|Text|Column|Row|ColumnLayout|RowLayout|GridLayout|ListView|Repeater)\\b"));
        static const QRegularExpression rxTemplate(QStringLiteral("`(?:[^`\\\\]|\\\\.)*`"));
        applyRegex(rxKw, value, kwFmt, apply);
        applyRegex(rxType, value, typeFmt, apply);
        applyRegex(rxNumber, value, numFmt, apply);
        applyRegex(rxDoubleStr, value, strFmt, apply);
        applyRegex(rxSingleStr, value, strFmt, apply);
        applyRegex(rxTemplate, value, strFmt, apply);
        applyRegex(rxBlockComment, value, cmtFmt, apply);
        applySlashComment(value, cmtFmt, apply);
        break;
    }
    case SyntaxLang::Python: {
        static const QRegularExpression rxKw(QStringLiteral(
            "\\b(and|as|assert|async|await|break|class|continue|def|del|elif|else|except|"
            "False|finally|for|from|global|if|import|in|is|lambda|None|nonlocal|not|or|"
            "pass|raise|return|True|try|while|with|yield)\\b"));
        static const QRegularExpression rxBuiltin(QStringLiteral(
            "\\b(int|float|str|bool|list|dict|set|tuple|bytes|object|range|len|print|self|cls)\\b"));
        static const QRegularExpression rxDecor(QStringLiteral("^\\s*@[A-Za-z0-9_.]+"));
        applyRegex(rxKw, value, kwFmt, apply);
        applyRegex(rxBuiltin, value, typeFmt, apply);
        applyRegex(rxDecor, value, accFmt, apply);
        applyRegex(rxNumber, value, numFmt, apply);
        applyRegex(rxDoubleStr, value, strFmt, apply);
        applyRegex(rxSingleStr, value, strFmt, apply);
        applyHashComment(value, cmtFmt, apply);
        break;
    }
    case SyntaxLang::Json: {
        static const QRegularExpression rxKey(QStringLiteral("\"(?:[^\"\\\\]|\\\\.)*\"(?=\\s*:)"));
        static const QRegularExpression rxLit(QStringLiteral("\\b(true|false|null)\\b"));
        applyRegex(rxDoubleStr, value, strFmt, apply);
        applyRegex(rxKey, value, accFmt, apply);
        applyRegex(rxNumber, value, numFmt, apply);
        applyRegex(rxLit, value, kwFmt, apply);
        applySlashComment(value, cmtFmt, apply);
        break;
    }
    case SyntaxLang::Xml: {
        static const QRegularExpression rxTag(QStringLiteral("</?\\s*[A-Za-z_][A-Za-z0-9_.:-]*|/?>"));
        static const QRegularExpression rxAttr(QStringLiteral("\\b[A-Za-z_][A-Za-z0-9_.:-]*(?=\\s*=)"));
        static const QRegularExpression rxXmlCmt(QStringLiteral("<!--.*?-->"));
        applyRegex(rxTag, value, kwFmt, apply);
        applyRegex(rxAttr, value, typeFmt, apply);
        applyRegex(rxDoubleStr, value, strFmt, apply);
        applyRegex(rxSingleStr, value, strFmt, apply);
        applyRegex(rxXmlCmt, value, cmtFmt, apply);
        break;
    }
    case SyntaxLang::Markdown: {
        static const QRegularExpression rxHeading(QStringLiteral("^\\s*#{1,6}\\s+.*$"));
        static const QRegularExpression rxCode(QStringLiteral("`[^`]+`"));
        static const QRegularExpression rxBold(QStringLiteral("\\*\\*[^*]+\\*\\*"));
        static const QRegularExpression rxQuote(QStringLiteral("^\\s*>.*$"));
        applyRegex(rxCode, value, typeFmt, apply);
        applyRegex(rxBold, value, kwFmt, apply);
        applyRegex(rxHeading, value, accFmt, apply);
        applyRegex(rxQuote, value, cmtFmt, apply);
        break;
    }
    case SyntaxLang::Ini: {
        static const QRegularExpression rxSection(QStringLiteral("^\\s*\\[[^\\]]+\\]"));
        static const QRegularExpression rxKey(QStringLiteral("^\\s*[A-Za-z0-9_.-]+(?=\\s*[:=])"));
        static const QRegularExpression rxSemiCmt(QStringLiteral("^\\s*;.*$"));
        applyRegex(rxKey, value, typeFmt, apply);
        applyRegex(rxNumber, value, numFmt, apply);
        applyRegex(rxDoubleStr, value, strFmt, apply);
        applyRegex(rxSingleStr, value, strFmt, apply);
        applyRegex(rxSection, value, accFmt, apply);
        applyRegex(rxSemiCmt, value, cmtFmt, apply);
        applyHashComment(value, cmtFmt, apply);
        break;
    }
    case SyntaxLang::Sql: {
        static const QRegularExpression rxKw(
            QStringLiteral("\\b(SELECT|FROM|WHERE|INSERT|INTO|VALUES|UPDATE|SET|DELETE|"
                           "CREATE|ALTER|DROP|TABLE|INDEX|VIEW|JOIN|INNER|LEFT|RIGHT|OUTER|"
                           "ON|AS|AND|OR|NOT|NULL|IS|IN|LIKE|BETWEEN|ORDER|BY|GROUP|HAVING|"
                           "LIMIT|OFFSET|DISTINCT|UNION|ALL|CASE|WHEN|THEN|ELSE|END|PRIMARY|"
                           "KEY|FOREIGN|REFERENCES|DEFAULT|BEGIN|COMMIT|ROLLBACK)\\b"),
            QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression rxSqlCmt(QStringLiteral("--.*$"));
        applyRegex(rxKw, value, kwFmt, apply);
        applyRegex(rxNumber, value, numFmt, apply);
        applyRegex(rxSingleStr, value, strFmt, apply);
        applyRegex(rxDoubleStr, value, strFmt, apply);
        applyRegex(rxBlockComment, value, cmtFmt, apply);
        applyRegex(rxSqlCmt, value, cmtFmt, apply);
        break;
    }
    case SyntaxLang::Pascal:
    case SyntaxLang::Plain:
    default: {
        static const QRegularExpression rxPascalKw(
            QStringLiteral("\\b(begin|end|class|constructor|destructor|function|implementation|"
                           "interface|private|procedure|property|public|read|type|unit|"
                           "Boolean|Integer|Int64|string|Result)\\b"),
            QRegularExpression::CaseInsensitiveOption);
        applyRegex(rxPascalKw, value, kwFmt, apply);
        applyRegex(rxSingleStr, value, strFmt, apply);
        applySlashComment(value, cmtFmt, apply);
        int braceStart = value.indexOf(QLatin1Char('{'));
        while (braceStart >= 0) {
            const int braceEnd = value.indexOf(QLatin1Char('}'), braceStart + 1);
            const int length = braceEnd >= 0
                ? braceEnd - braceStart + 1 : value.size() - braceStart;
            apply(braceStart, length, cmtFmt);
            braceStart = braceEnd >= 0
                ? value.indexOf(QLatin1Char('{'), braceEnd + 1) : -1;
        }
        break;
    }
    }
}
