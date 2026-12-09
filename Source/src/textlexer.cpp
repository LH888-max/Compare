#include "textlexer.h"

#include <QFileInfo>
#include <QHash>
#include <QSet>

namespace textlexer {
namespace {

bool isIdentStart(QChar ch)
{
    return ch.isLetter() || ch == QLatin1Char('_');
}

bool isIdentPart(QChar ch)
{
    return ch.isLetterOrNumber() || ch == QLatin1Char('_');
}

bool isWordBoundaryBefore(const QString& s, int pos)
{
    return pos <= 0 || !isIdentPart(s.at(pos - 1));
}

void trimTrailingHorizontalWs(QString* out)
{
    while (!out->isEmpty()
           && (out->back() == QLatin1Char(' ') || out->back() == QLatin1Char('\t'))) {
        out->chop(1);
    }
}

bool isCPreprocessorHash(const QString& value, int hashPos)
{
    int p = hashPos + 1;
    while (p < value.size() && (value.at(p) == QLatin1Char(' ') || value.at(p) == QLatin1Char('\t'))) {
        ++p;
    }
    const int start = p;
    while (p < value.size() && value.at(p).isLetter()) ++p;
    if (p == start) return false;
    static const QSet<QString> directives = {
        QStringLiteral("include"), QStringLiteral("define"), QStringLiteral("undef"),
        QStringLiteral("ifdef"), QStringLiteral("ifndef"), QStringLiteral("if"),
        QStringLiteral("elif"), QStringLiteral("else"), QStringLiteral("endif"),
        QStringLiteral("pragma"), QStringLiteral("error"), QStringLiteral("line"),
        QStringLiteral("warning")
    };
    return directives.contains(value.mid(start, p - start));
}

int scanNumber(const QString& line, int i)
{
    const int n = line.size();
    int p = i;
    if (p + 1 < n && line.at(p) == QLatin1Char('0')
        && (line.at(p + 1) == QLatin1Char('x') || line.at(p + 1) == QLatin1Char('X'))) {
        p += 2;
        while (p < n && (line.at(p).isDigit()
                         || (line.at(p) >= QLatin1Char('a') && line.at(p) <= QLatin1Char('f'))
                         || (line.at(p) >= QLatin1Char('A') && line.at(p) <= QLatin1Char('F'))
                         || line.at(p) == QLatin1Char('_'))) {
            ++p;
        }
        return p - i;
    }
    while (p < n && (line.at(p).isDigit() || line.at(p) == QLatin1Char('_'))) ++p;
    if (p + 1 < n && line.at(p) == QLatin1Char('.') && line.at(p + 1).isDigit()) {
        ++p;
        while (p < n && (line.at(p).isDigit() || line.at(p) == QLatin1Char('_'))) ++p;
    }
    if (p < n && (line.at(p) == QLatin1Char('e') || line.at(p) == QLatin1Char('E'))) {
        int e = p + 1;
        if (e < n && (line.at(e) == QLatin1Char('+') || line.at(e) == QLatin1Char('-'))) ++e;
        if (e < n && line.at(e).isDigit()) {
            p = e;
            while (p < n && line.at(p).isDigit()) ++p;
        }
    }
    return p - i;
}

int scanQuoted(const QString& line, int i, QChar quote, bool allowEscape)
{
    const int n = line.size();
    int p = i + 1;
    while (p < n) {
        const QChar ch = line.at(p);
        if (allowEscape && ch == QLatin1Char('\\') && p + 1 < n) {
            p += 2;
            continue;
        }
        if (ch == quote) {
            if (!allowEscape && p + 1 < n && line.at(p + 1) == quote) {
                p += 2; // Pascal/SQL doubled quote escape
                continue;
            }
            return (p - i) + 1;
        }
        ++p;
    }
    return n - i;
}

const QSet<QString>& cppKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("alignas"), QStringLiteral("alignof"), QStringLiteral("auto"),
        QStringLiteral("bool"), QStringLiteral("break"), QStringLiteral("case"),
        QStringLiteral("catch"), QStringLiteral("char"), QStringLiteral("class"),
        QStringLiteral("const"), QStringLiteral("constexpr"), QStringLiteral("const_cast"),
        QStringLiteral("continue"), QStringLiteral("default"), QStringLiteral("delete"),
        QStringLiteral("do"), QStringLiteral("double"), QStringLiteral("dynamic_cast"),
        QStringLiteral("else"), QStringLiteral("enum"), QStringLiteral("explicit"),
        QStringLiteral("extern"), QStringLiteral("false"), QStringLiteral("final"),
        QStringLiteral("float"), QStringLiteral("for"), QStringLiteral("friend"),
        QStringLiteral("goto"), QStringLiteral("if"), QStringLiteral("inline"),
        QStringLiteral("int"), QStringLiteral("long"), QStringLiteral("mutable"),
        QStringLiteral("namespace"), QStringLiteral("new"), QStringLiteral("noexcept"),
        QStringLiteral("nullptr"), QStringLiteral("operator"), QStringLiteral("override"),
        QStringLiteral("private"), QStringLiteral("protected"), QStringLiteral("public"),
        QStringLiteral("reinterpret_cast"), QStringLiteral("return"), QStringLiteral("short"),
        QStringLiteral("signed"), QStringLiteral("sizeof"), QStringLiteral("static"),
        QStringLiteral("static_assert"), QStringLiteral("static_cast"), QStringLiteral("struct"),
        QStringLiteral("switch"), QStringLiteral("template"), QStringLiteral("this"),
        QStringLiteral("throw"), QStringLiteral("true"), QStringLiteral("try"),
        QStringLiteral("typedef"), QStringLiteral("typename"), QStringLiteral("union"),
        QStringLiteral("unsigned"), QStringLiteral("using"), QStringLiteral("virtual"),
        QStringLiteral("void"), QStringLiteral("volatile"), QStringLiteral("while"),
        QStringLiteral("fn"), QStringLiteral("let"), QStringLiteral("mut"),
        QStringLiteral("pub"), QStringLiteral("impl"), QStringLiteral("trait"),
        QStringLiteral("match"), QStringLiteral("func"), QStringLiteral("package"),
        QStringLiteral("defer"), QStringLiteral("var")
    };
    return k;
}

const QSet<QString>& cppTypes()
{
    static const QSet<QString> t = {
        QStringLiteral("std"), QStringLiteral("size_t"), QStringLiteral("ptrdiff_t"),
        QStringLiteral("int8_t"), QStringLiteral("int16_t"), QStringLiteral("int32_t"),
        QStringLiteral("int64_t"), QStringLiteral("uint8_t"), QStringLiteral("uint16_t"),
        QStringLiteral("uint32_t"), QStringLiteral("uint64_t"), QStringLiteral("qint64"),
        QStringLiteral("quint64"), QStringLiteral("quint32"), QStringLiteral("qreal"),
        QStringLiteral("string"), QStringLiteral("vector"), QStringLiteral("map")
    };
    return t;
}

const QSet<QString>& jsKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("async"), QStringLiteral("await"), QStringLiteral("break"),
        QStringLiteral("case"), QStringLiteral("catch"), QStringLiteral("class"),
        QStringLiteral("const"), QStringLiteral("continue"), QStringLiteral("debugger"),
        QStringLiteral("default"), QStringLiteral("delete"), QStringLiteral("do"),
        QStringLiteral("else"), QStringLiteral("enum"), QStringLiteral("export"),
        QStringLiteral("extends"), QStringLiteral("false"), QStringLiteral("finally"),
        QStringLiteral("for"), QStringLiteral("from"), QStringLiteral("function"),
        QStringLiteral("if"), QStringLiteral("implements"), QStringLiteral("import"),
        QStringLiteral("in"), QStringLiteral("instanceof"), QStringLiteral("interface"),
        QStringLiteral("let"), QStringLiteral("new"), QStringLiteral("null"),
        QStringLiteral("of"), QStringLiteral("package"), QStringLiteral("private"),
        QStringLiteral("property"), QStringLiteral("protected"), QStringLiteral("public"),
        QStringLiteral("readonly"), QStringLiteral("return"), QStringLiteral("signal"),
        QStringLiteral("static"), QStringLiteral("super"), QStringLiteral("switch"),
        QStringLiteral("this"), QStringLiteral("throw"), QStringLiteral("true"),
        QStringLiteral("try"), QStringLiteral("type"), QStringLiteral("typeof"),
        QStringLiteral("undefined"), QStringLiteral("var"), QStringLiteral("void"),
        QStringLiteral("while"), QStringLiteral("with"), QStringLiteral("yield")
    };
    return k;
}

const QSet<QString>& jsTypes()
{
    static const QSet<QString> t = {
        QStringLiteral("Array"), QStringLiteral("Boolean"), QStringLiteral("Date"),
        QStringLiteral("Map"), QStringLiteral("Number"), QStringLiteral("Object"),
        QStringLiteral("Promise"), QStringLiteral("RegExp"), QStringLiteral("Set"),
        QStringLiteral("String"), QStringLiteral("Symbol"), QStringLiteral("Item"),
        QStringLiteral("Rectangle"), QStringLiteral("Text"), QStringLiteral("Column"),
        QStringLiteral("Row"), QStringLiteral("ColumnLayout"), QStringLiteral("RowLayout"),
        QStringLiteral("GridLayout"), QStringLiteral("ListView"), QStringLiteral("Repeater")
    };
    return t;
}

const QSet<QString>& pythonKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("and"), QStringLiteral("as"), QStringLiteral("assert"),
        QStringLiteral("async"), QStringLiteral("await"), QStringLiteral("break"),
        QStringLiteral("class"), QStringLiteral("continue"), QStringLiteral("def"),
        QStringLiteral("del"), QStringLiteral("elif"), QStringLiteral("else"),
        QStringLiteral("except"), QStringLiteral("False"), QStringLiteral("finally"),
        QStringLiteral("for"), QStringLiteral("from"), QStringLiteral("global"),
        QStringLiteral("if"), QStringLiteral("import"), QStringLiteral("in"),
        QStringLiteral("is"), QStringLiteral("lambda"), QStringLiteral("None"),
        QStringLiteral("nonlocal"), QStringLiteral("not"), QStringLiteral("or"),
        QStringLiteral("pass"), QStringLiteral("raise"), QStringLiteral("return"),
        QStringLiteral("True"), QStringLiteral("try"), QStringLiteral("while"),
        QStringLiteral("with"), QStringLiteral("yield")
    };
    return k;
}

const QSet<QString>& pythonTypes()
{
    static const QSet<QString> t = {
        QStringLiteral("int"), QStringLiteral("float"), QStringLiteral("str"),
        QStringLiteral("bool"), QStringLiteral("list"), QStringLiteral("dict"),
        QStringLiteral("set"), QStringLiteral("tuple"), QStringLiteral("bytes"),
        QStringLiteral("object"), QStringLiteral("range"), QStringLiteral("len"),
        QStringLiteral("print"), QStringLiteral("self"), QStringLiteral("cls")
    };
    return t;
}

const QSet<QString>& sqlKeywordsUpper()
{
    static const QSet<QString> k = {
        QStringLiteral("SELECT"), QStringLiteral("FROM"), QStringLiteral("WHERE"),
        QStringLiteral("INSERT"), QStringLiteral("INTO"), QStringLiteral("VALUES"),
        QStringLiteral("UPDATE"), QStringLiteral("SET"), QStringLiteral("DELETE"),
        QStringLiteral("CREATE"), QStringLiteral("ALTER"), QStringLiteral("DROP"),
        QStringLiteral("TABLE"), QStringLiteral("INDEX"), QStringLiteral("VIEW"),
        QStringLiteral("JOIN"), QStringLiteral("INNER"), QStringLiteral("LEFT"),
        QStringLiteral("RIGHT"), QStringLiteral("OUTER"), QStringLiteral("ON"),
        QStringLiteral("AS"), QStringLiteral("AND"), QStringLiteral("OR"),
        QStringLiteral("NOT"), QStringLiteral("NULL"), QStringLiteral("IS"),
        QStringLiteral("IN"), QStringLiteral("LIKE"), QStringLiteral("BETWEEN"),
        QStringLiteral("ORDER"), QStringLiteral("BY"), QStringLiteral("GROUP"),
        QStringLiteral("HAVING"), QStringLiteral("LIMIT"), QStringLiteral("OFFSET"),
        QStringLiteral("DISTINCT"), QStringLiteral("UNION"), QStringLiteral("ALL"),
        QStringLiteral("CASE"), QStringLiteral("WHEN"), QStringLiteral("THEN"),
        QStringLiteral("ELSE"), QStringLiteral("END"), QStringLiteral("PRIMARY"),
        QStringLiteral("KEY"), QStringLiteral("FOREIGN"), QStringLiteral("REFERENCES"),
        QStringLiteral("DEFAULT"), QStringLiteral("BEGIN"), QStringLiteral("COMMIT"),
        QStringLiteral("ROLLBACK")
    };
    return k;
}

const QSet<QString>& pascalKeywordsLower()
{
    static const QSet<QString> k = {
        QStringLiteral("begin"), QStringLiteral("end"), QStringLiteral("class"),
        QStringLiteral("constructor"), QStringLiteral("destructor"), QStringLiteral("function"),
        QStringLiteral("implementation"), QStringLiteral("interface"), QStringLiteral("private"),
        QStringLiteral("procedure"), QStringLiteral("property"), QStringLiteral("public"),
        QStringLiteral("read"), QStringLiteral("type"), QStringLiteral("unit"),
        QStringLiteral("var"), QStringLiteral("const"), QStringLiteral("uses"),
        QStringLiteral("if"), QStringLiteral("then"), QStringLiteral("else"),
        QStringLiteral("for"), QStringLiteral("to"), QStringLiteral("do"),
        QStringLiteral("while"), QStringLiteral("repeat"), QStringLiteral("until"),
        QStringLiteral("result")
    };
    return k;
}

const QSet<QString>& pascalTypesLower()
{
    static const QSet<QString> t = {
        QStringLiteral("boolean"), QStringLiteral("integer"), QStringLiteral("int64"),
        QStringLiteral("string"), QStringLiteral("double"), QStringLiteral("char"),
        QStringLiteral("byte"), QStringLiteral("cardinal")
    };
    return t;
}

const QSet<QString>& shellKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("if"), QStringLiteral("then"), QStringLiteral("elif"),
        QStringLiteral("else"), QStringLiteral("fi"), QStringLiteral("for"),
        QStringLiteral("in"), QStringLiteral("do"), QStringLiteral("done"),
        QStringLiteral("while"), QStringLiteral("until"), QStringLiteral("case"),
        QStringLiteral("esac"), QStringLiteral("function"), QStringLiteral("return"),
        QStringLiteral("export"), QStringLiteral("local"), QStringLiteral("readonly"),
        QStringLiteral("unset"), QStringLiteral("set"), QStringLiteral("shift"),
        QStringLiteral("exit"), QStringLiteral("break"), QStringLiteral("continue"),
        QStringLiteral("source"), QStringLiteral("echo"), QStringLiteral("true"),
        QStringLiteral("false")
    };
    return k;
}

const QSet<QString>& powerShellKeywordsLower()
{
    static const QSet<QString> k = {
        QStringLiteral("function"), QStringLiteral("param"), QStringLiteral("begin"),
        QStringLiteral("process"), QStringLiteral("end"), QStringLiteral("if"),
        QStringLiteral("elseif"), QStringLiteral("else"), QStringLiteral("switch"),
        QStringLiteral("foreach"), QStringLiteral("for"), QStringLiteral("while"),
        QStringLiteral("do"), QStringLiteral("until"), QStringLiteral("try"),
        QStringLiteral("catch"), QStringLiteral("finally"), QStringLiteral("throw"),
        QStringLiteral("return"), QStringLiteral("break"), QStringLiteral("continue"),
        QStringLiteral("class"), QStringLiteral("enum"), QStringLiteral("using"),
        QStringLiteral("filter"), QStringLiteral("in"), QStringLiteral("exit")
    };
    return k;
}

const QSet<QString>& cmakeCommandsLower()
{
    static const QSet<QString> k = {
        QStringLiteral("cmake_minimum_required"), QStringLiteral("project"),
        QStringLiteral("add_library"), QStringLiteral("add_executable"),
        QStringLiteral("add_subdirectory"), QStringLiteral("add_custom_target"),
        QStringLiteral("add_custom_command"), QStringLiteral("add_test"),
        QStringLiteral("target_link_libraries"), QStringLiteral("target_include_directories"),
        QStringLiteral("target_compile_options"), QStringLiteral("target_compile_definitions"),
        QStringLiteral("target_sources"), QStringLiteral("set"), QStringLiteral("unset"),
        QStringLiteral("list"), QStringLiteral("string"), QStringLiteral("file"),
        QStringLiteral("find_package"), QStringLiteral("find_program"),
        QStringLiteral("find_path"), QStringLiteral("find_library"),
        QStringLiteral("include"), QStringLiteral("option"), QStringLiteral("message"),
        QStringLiteral("install"), QStringLiteral("if"), QStringLiteral("elseif"),
        QStringLiteral("else"), QStringLiteral("endif"), QStringLiteral("foreach"),
        QStringLiteral("endforeach"), QStringLiteral("while"), QStringLiteral("endwhile"),
        QStringLiteral("function"), QStringLiteral("endfunction"), QStringLiteral("macro"),
        QStringLiteral("endmacro"), QStringLiteral("return"), QStringLiteral("enable_testing"),
        QStringLiteral("set_target_properties"), QStringLiteral("configure_file")
    };
    return k;
}

const QSet<QString>& cmakeKeywordsUpper()
{
    static const QSet<QString> t = {
        QStringLiteral("PUBLIC"), QStringLiteral("PRIVATE"), QStringLiteral("INTERFACE"),
        QStringLiteral("STATIC"), QStringLiteral("SHARED"), QStringLiteral("OBJECT"),
        QStringLiteral("REQUIRED"), QStringLiteral("COMPONENTS"), QStringLiteral("QUIET"),
        QStringLiteral("CONFIG"), QStringLiteral("TRUE"), QStringLiteral("FALSE"),
        QStringLiteral("ON"), QStringLiteral("OFF"), QStringLiteral("AND"),
        QStringLiteral("OR"), QStringLiteral("NOT"), QStringLiteral("STREQUAL"),
        QStringLiteral("MATCHES"), QStringLiteral("EXISTS"), QStringLiteral("DEFINED"),
        QStringLiteral("FATAL_ERROR"), QStringLiteral("STATUS"), QStringLiteral("WARNING"),
        QStringLiteral("CACHE"), QStringLiteral("FORCE"), QStringLiteral("PARENT_SCOPE")
    };
    return t;
}

void addTok(QVector<Token>* out, int start, int length, TokenKind kind)
{
    if (start >= 0 && length > 0) {
        out->append(Token{start, length, kind});
    }
}

bool continueMultilineState(const QString& line,
                            int* pos,
                            LexState* state,
                            QVector<Token>* tokens,
                            bool emitTokens)
{
    const int n = line.size();
    int i = *pos;
    switch (*state) {
    case LexState::InCBlockComment: {
        const int end = line.indexOf(QLatin1String("*/"), i);
        if (end < 0) {
            if (emitTokens) addTok(tokens, i, n - i, TokenKind::Comment);
            *pos = n;
            return true;
        }
        if (emitTokens) addTok(tokens, i, (end + 2) - i, TokenKind::Comment);
        *pos = end + 2;
        *state = LexState::Normal;
        return false;
    }
    case LexState::InXmlComment: {
        const int end = line.indexOf(QLatin1String("-->"), i);
        if (end < 0) {
            if (emitTokens) addTok(tokens, i, n - i, TokenKind::Comment);
            *pos = n;
            return true;
        }
        if (emitTokens) addTok(tokens, i, (end + 3) - i, TokenKind::Comment);
        *pos = end + 3;
        *state = LexState::Normal;
        return false;
    }
    case LexState::InPascalBraceComment: {
        const int end = line.indexOf(QLatin1Char('}'), i);
        if (end < 0) {
            if (emitTokens) addTok(tokens, i, n - i, TokenKind::Comment);
            *pos = n;
            return true;
        }
        if (emitTokens) addTok(tokens, i, (end + 1) - i, TokenKind::Comment);
        *pos = end + 1;
        *state = LexState::Normal;
        return false;
    }
    case LexState::InPascalParenComment: {
        const int end = line.indexOf(QLatin1String("*)"), i);
        if (end < 0) {
            if (emitTokens) addTok(tokens, i, n - i, TokenKind::Comment);
            *pos = n;
            return true;
        }
        if (emitTokens) addTok(tokens, i, (end + 2) - i, TokenKind::Comment);
        *pos = end + 2;
        *state = LexState::Normal;
        return false;
    }
    case LexState::InPowerShellBlockComment: {
        const int end = line.indexOf(QLatin1String("#>"), i);
        if (end < 0) {
            if (emitTokens) addTok(tokens, i, n - i, TokenKind::Comment);
            *pos = n;
            return true;
        }
        if (emitTokens) addTok(tokens, i, (end + 2) - i, TokenKind::Comment);
        *pos = end + 2;
        *state = LexState::Normal;
        return false;
    }
    case LexState::InCMakeBracketComment: {
        const int end = line.indexOf(QLatin1String("]]"), i);
        if (end < 0) {
            if (emitTokens) addTok(tokens, i, n - i, TokenKind::Comment);
            *pos = n;
            return true;
        }
        if (emitTokens) addTok(tokens, i, (end + 2) - i, TokenKind::Comment);
        *pos = end + 2;
        *state = LexState::Normal;
        return false;
    }
    case LexState::InTripleDoubleString:
    case LexState::InTripleSingleString: {
        const QChar q = (*state == LexState::InTripleDoubleString)
            ? QLatin1Char('"') : QLatin1Char('\'');
        int p = i;
        while (p < n) {
            if (line.at(p) == QLatin1Char('\\') && p + 1 < n) {
                p += 2;
                continue;
            }
            if (p + 2 < n && line.at(p) == q && line.at(p + 1) == q && line.at(p + 2) == q) {
                if (emitTokens) addTok(tokens, i, (p + 3) - i, TokenKind::String);
                *pos = p + 3;
                *state = LexState::Normal;
                return false;
            }
            ++p;
        }
        if (emitTokens) addTok(tokens, i, n - i, TokenKind::String);
        *pos = n;
        return true;
    }
    case LexState::InBacktickString: {
        int p = i;
        while (p < n) {
            if (line.at(p) == QLatin1Char('\\') && p + 1 < n) {
                p += 2;
                continue;
            }
            if (line.at(p) == QLatin1Char('`')) {
                if (emitTokens) addTok(tokens, i, (p + 1) - i, TokenKind::String);
                *pos = p + 1;
                *state = LexState::Normal;
                return false;
            }
            ++p;
        }
        if (emitTokens) addTok(tokens, i, n - i, TokenKind::String);
        *pos = n;
        return true;
    }
    case LexState::Normal:
    default:
        return false;
    }
}

} // namespace

Language detectLanguage(const QString& path)
{
    if (path.trimmed().isEmpty()) return Language::Plain;
    const QFileInfo info(path);
    const QString fileNameLower = info.fileName().toLower();
    if (fileNameLower == QLatin1String("cmakelists.txt")) {
        return Language::CMake;
    }
    if (fileNameLower == QLatin1String("makefile")
        || fileNameLower == QLatin1String("dockerfile")) {
        return Language::Shell;
    }
    const QString ext = info.suffix().toLower();
    if (ext.isEmpty()) return Language::Plain;

    if (ext == QLatin1String("c") || ext == QLatin1String("cc")
        || ext == QLatin1String("cpp") || ext == QLatin1String("cxx")
        || ext == QLatin1String("h") || ext == QLatin1String("hh")
        || ext == QLatin1String("hpp") || ext == QLatin1String("hxx")
        || ext == QLatin1String("inl") || ext == QLatin1String("cs")
        || ext == QLatin1String("java") || ext == QLatin1String("go")
        || ext == QLatin1String("rs") || ext == QLatin1String("swift")
        || ext == QLatin1String("kt")) {
        return Language::Cpp;
    }
    if (ext == QLatin1String("js") || ext == QLatin1String("jsx")
        || ext == QLatin1String("mjs") || ext == QLatin1String("cjs")
        || ext == QLatin1String("ts") || ext == QLatin1String("tsx")
        || ext == QLatin1String("mts") || ext == QLatin1String("cts")
        || ext == QLatin1String("qml")) {
        return Language::Js;
    }
    if (ext == QLatin1String("py") || ext == QLatin1String("pyw")
        || ext == QLatin1String("pyi")) {
        return Language::Python;
    }
    if (ext == QLatin1String("json") || ext == QLatin1String("jsonc")
        || ext == QLatin1String("bfcworkspace") || ext == QLatin1String("bfcsession")) {
        return Language::Json;
    }
    if (ext == QLatin1String("xml") || ext == QLatin1String("html")
        || ext == QLatin1String("htm") || ext == QLatin1String("xhtml")
        || ext == QLatin1String("svg") || ext == QLatin1String("ui")
        || ext == QLatin1String("qrc") || ext == QLatin1String("csproj")
        || ext == QLatin1String("vcxproj") || ext == QLatin1String("props")
        || ext == QLatin1String("targets") || ext == QLatin1String("plist")) {
        return Language::Xml;
    }
    if (ext == QLatin1String("md") || ext == QLatin1String("markdown")
        || ext == QLatin1String("mdown")) {
        return Language::Markdown;
    }
    if (ext == QLatin1String("yaml") || ext == QLatin1String("yml")) {
        return Language::Yaml;
    }
    if (ext == QLatin1String("sh") || ext == QLatin1String("bash")
        || ext == QLatin1String("zsh")) {
        return Language::Shell;
    }
    if (ext == QLatin1String("ps1") || ext == QLatin1String("psm1")
        || ext == QLatin1String("psd1")) {
        return Language::PowerShell;
    }
    if (ext == QLatin1String("cmake")) {
        return Language::CMake;
    }
    if (ext == QLatin1String("ini") || ext == QLatin1String("cfg")
        || ext == QLatin1String("conf") || ext == QLatin1String("toml")
        || ext == QLatin1String("properties") || ext == QLatin1String("reg")
        || ext == QLatin1String("iss")) {
        return Language::Ini;
    }
    if (ext == QLatin1String("pas") || ext == QLatin1String("pp")
        || ext == QLatin1String("dpr") || ext == QLatin1String("dpk")
        || ext == QLatin1String("inc")) {
        return Language::Pascal;
    }
    if (ext == QLatin1String("sql")) {
        return Language::Sql;
    }
    return Language::Plain;
}

QString languageName(Language lang)
{
    switch (lang) {
    case Language::Cpp: return QStringLiteral("cpp");
    case Language::Js: return QStringLiteral("js");
    case Language::Python: return QStringLiteral("python");
    case Language::Json: return QStringLiteral("json");
    case Language::Xml: return QStringLiteral("xml");
    case Language::Markdown: return QStringLiteral("markdown");
    case Language::Ini: return QStringLiteral("ini");
    case Language::Pascal: return QStringLiteral("pascal");
    case Language::Sql: return QStringLiteral("sql");
    case Language::Yaml: return QStringLiteral("yaml");
    case Language::Shell: return QStringLiteral("shell");
    case Language::PowerShell: return QStringLiteral("powershell");
    case Language::CMake: return QStringLiteral("cmake");
    case Language::Plain:
    default: return QStringLiteral("plain");
    }
}

QVector<Token> lexLine(Language lang,
                       const QString& line,
                       LexState inState,
                       LexState* outState)
{
    QVector<Token> tokens;
    LexState state = inState;
    const int n = line.size();
    if (lang == Language::Plain || n == 0) {
        if (outState) *outState = (lang == Language::Plain) ? LexState::Normal : state;
        return tokens;
    }

    int i = 0;
    if (state != LexState::Normal) {
        if (continueMultilineState(line, &i, &state, &tokens, true)) {
            if (outState) *outState = state;
            return tokens;
        }
    }

    int firstNonSpace = 0;
    while (firstNonSpace < n
           && (line.at(firstNonSpace) == QLatin1Char(' ')
               || line.at(firstNonSpace) == QLatin1Char('\t'))) {
        ++firstNonSpace;
    }

    switch (lang) {
    case Language::Markdown: {
        if (firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('#')) {
            int hashes = firstNonSpace;
            while (hashes < n && line.at(hashes) == QLatin1Char('#')) ++hashes;
            if (hashes - firstNonSpace <= 6 && hashes < n && line.at(hashes).isSpace()) {
                addTok(&tokens, firstNonSpace, n - firstNonSpace, TokenKind::Accent);
                break;
            }
        }
        if (firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('>')) {
            addTok(&tokens, firstNonSpace, n - firstNonSpace, TokenKind::Comment);
            break;
        }
        while (i < n) {
            if (line.at(i) == QLatin1Char('`')) {
                const int end = line.indexOf(QLatin1Char('`'), i + 1);
                if (end > i) {
                    addTok(&tokens, i, end - i + 1, TokenKind::Type);
                    i = end + 1;
                    continue;
                }
            } else if (i + 1 < n && line.at(i) == QLatin1Char('*') && line.at(i + 1) == QLatin1Char('*')) {
                const int end = line.indexOf(QLatin1String("**"), i + 2);
                if (end > i + 1) {
                    addTok(&tokens, i, end - i + 2, TokenKind::Keyword);
                    i = end + 2;
                    continue;
                }
            }
            ++i;
        }
        break;
    }
    case Language::Xml: {
        while (i < n) {
            if (i + 3 < n && line.mid(i, 4) == QLatin1String("<!--")) {
                const int end = line.indexOf(QLatin1String("-->"), i + 4);
                if (end < 0) {
                    addTok(&tokens, i, n - i, TokenKind::Comment);
                    state = LexState::InXmlComment;
                    break;
                }
                addTok(&tokens, i, end + 3 - i, TokenKind::Comment);
                i = end + 3;
                continue;
            }
            if (line.at(i) == QLatin1Char('<')) {
                int p = i + 1;
                if (p < n && (line.at(p) == QLatin1Char('/') || line.at(p) == QLatin1Char('?') || line.at(p) == QLatin1Char('!'))) {
                    ++p;
                }
                while (p < n && line.at(p).isSpace()) ++p;
                const int nameStart = p;
                while (p < n && (line.at(p).isLetterOrNumber() || line.at(p) == QLatin1Char('_')
                                 || line.at(p) == QLatin1Char('-') || line.at(p) == QLatin1Char(':')
                                 || line.at(p) == QLatin1Char('.'))) {
                    ++p;
                }
                addTok(&tokens, i, p - i, TokenKind::Keyword);
                i = p;
                // Scan inside tag until '>'
                while (i < n) {
                    if (line.at(i) == QLatin1Char('>')) {
                        addTok(&tokens, i, 1, TokenKind::Keyword);
                        ++i;
                        break;
                    }
                    if (i + 1 < n && (line.at(i) == QLatin1Char('/') || line.at(i) == QLatin1Char('?'))
                        && line.at(i + 1) == QLatin1Char('>')) {
                        addTok(&tokens, i, 2, TokenKind::Keyword);
                        i += 2;
                        break;
                    }
                    if (line.at(i) == QLatin1Char('"') || line.at(i) == QLatin1Char('\'')) {
                        const int len = scanQuoted(line, i, line.at(i), false);
                        addTok(&tokens, i, len, TokenKind::String);
                        i += len;
                        continue;
                    }
                    if (isIdentStart(line.at(i))) {
                        int a = i + 1;
                        while (a < n && (line.at(a).isLetterOrNumber() || line.at(a) == QLatin1Char('_')
                                         || line.at(a) == QLatin1Char('-') || line.at(a) == QLatin1Char(':')
                                         || line.at(a) == QLatin1Char('.'))) {
                            ++a;
                        }
                        int eq = a;
                        while (eq < n && line.at(eq).isSpace()) ++eq;
                        if (eq < n && line.at(eq) == QLatin1Char('=')) {
                            addTok(&tokens, i, a - i, TokenKind::Type);
                        }
                        i = a;
                        continue;
                    }
                    ++i;
                }
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Ini: {
        if (firstNonSpace < n && (line.at(firstNonSpace) == QLatin1Char(';') || line.at(firstNonSpace) == QLatin1Char('#'))) {
            addTok(&tokens, firstNonSpace, n - firstNonSpace, TokenKind::Comment);
            break;
        }
        if (firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('[')) {
            const int end = line.indexOf(QLatin1Char(']'), firstNonSpace + 1);
            if (end > firstNonSpace) {
                addTok(&tokens, firstNonSpace, end - firstNonSpace + 1, TokenKind::Accent);
                i = end + 1;
            }
        }
        if (i == 0 && firstNonSpace < n) {
            int sep = -1;
            for (int p = firstNonSpace; p < n; ++p) {
                if (line.at(p) == QLatin1Char('=') || line.at(p) == QLatin1Char(':')) {
                    sep = p;
                    break;
                }
            }
            if (sep > firstNonSpace) {
                int keyEnd = sep;
                while (keyEnd > firstNonSpace && line.at(keyEnd - 1).isSpace()) --keyEnd;
                addTok(&tokens, firstNonSpace, keyEnd - firstNonSpace, TokenKind::Type);
                i = sep + 1;
            }
        }
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('#') || ch == QLatin1Char(';')) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, true);
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Yaml: {
        if (firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('#')) {
            addTok(&tokens, firstNonSpace, n - firstNonSpace, TokenKind::Comment);
            break;
        }
        if (firstNonSpace == 0 && (line.startsWith(QLatin1String("---")) || line.startsWith(QLatin1String("...")))) {
            addTok(&tokens, 0, 3, TokenKind::Accent);
            i = 3;
        } else {
            int p = firstNonSpace;
            if (p + 1 < n && line.at(p) == QLatin1Char('-') && line.at(p + 1).isSpace()) {
                p += 2;
                while (p < n && line.at(p).isSpace()) ++p;
            }
            // Key before ':'
            int colon = -1;
            bool inQ = false;
            for (int k = p; k < n; ++k) {
                const QChar c = line.at(k);
                if (c == QLatin1Char('"') || c == QLatin1Char('\'')) inQ = !inQ;
                if (!inQ && c == QLatin1Char('#')) break;
                if (!inQ && c == QLatin1Char(':') && (k + 1 == n || line.at(k + 1).isSpace())) {
                    colon = k;
                    break;
                }
            }
            if (colon > p) {
                addTok(&tokens, p, colon - p, TokenKind::Type);
                i = colon + 1;
            } else {
                i = p;
            }
        }
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('#') && (i == 0 || line.at(i - 1).isSpace())) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, ch == QLatin1Char('"'));
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                const QString word = line.mid(i, p - i).toLower();
                if (word == QLatin1String("true") || word == QLatin1String("false")
                    || word == QLatin1String("null") || word == QLatin1String("yes")
                    || word == QLatin1String("no")) {
                    addTok(&tokens, i, p - i, TokenKind::Keyword);
                }
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Json: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('/') && i + 1 < n && line.at(i + 1) == QLatin1Char('/')) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('/') && i + 1 < n && line.at(i + 1) == QLatin1Char('*')) {
                const int end = line.indexOf(QLatin1String("*/"), i + 2);
                if (end < 0) {
                    addTok(&tokens, i, n - i, TokenKind::Comment);
                    state = LexState::InCBlockComment;
                    break;
                }
                addTok(&tokens, i, end + 2 - i, TokenKind::Comment);
                i = end + 2;
                continue;
            }
            if (ch == QLatin1Char('"')) {
                const int len = scanQuoted(line, i, QLatin1Char('"'), true);
                int next = i + len;
                while (next < n && line.at(next).isSpace()) ++next;
                const bool isKey = (next < n && line.at(next) == QLatin1Char(':'));
                addTok(&tokens, i, len, isKey ? TokenKind::Accent : TokenKind::String);
                i += len;
                continue;
            }
            if ((ch.isDigit() || (ch == QLatin1Char('-') && i + 1 < n && line.at(i + 1).isDigit()))
                && isWordBoundaryBefore(line, i)) {
                int start = i;
                if (ch == QLatin1Char('-')) ++i;
                const int len = scanNumber(line, i);
                addTok(&tokens, start, (i - start) + len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                const QString w = line.mid(i, p - i);
                if (w == QLatin1String("true") || w == QLatin1String("false") || w == QLatin1String("null")) {
                    addTok(&tokens, i, p - i, TokenKind::Keyword);
                }
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Cpp:
    case Language::Js: {
        const bool isCpp = (lang == Language::Cpp);
        if (isCpp && i == 0 && firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('#')) {
            int p = firstNonSpace + 1;
            while (p < n && line.at(p).isSpace()) ++p;
            while (p < n && isIdentPart(line.at(p))) ++p;
            addTok(&tokens, firstNonSpace, p - firstNonSpace, TokenKind::Accent);
            i = p;
        }
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('/') && i + 1 < n && line.at(i + 1) == QLatin1Char('/')) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('/') && i + 1 < n && line.at(i + 1) == QLatin1Char('*')) {
                const int end = line.indexOf(QLatin1String("*/"), i + 2);
                if (end < 0) {
                    addTok(&tokens, i, n - i, TokenKind::Comment);
                    state = LexState::InCBlockComment;
                    break;
                }
                addTok(&tokens, i, end + 2 - i, TokenKind::Comment);
                i = end + 2;
                continue;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, true);
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (!isCpp && ch == QLatin1Char('`')) {
                int p = i + 1;
                bool closed = false;
                while (p < n) {
                    if (line.at(p) == QLatin1Char('\\') && p + 1 < n) {
                        p += 2;
                        continue;
                    }
                    if (line.at(p) == QLatin1Char('`')) {
                        addTok(&tokens, i, p - i + 1, TokenKind::String);
                        i = p + 1;
                        closed = true;
                        break;
                    }
                    ++p;
                }
                if (!closed) {
                    addTok(&tokens, i, n - i, TokenKind::String);
                    state = LexState::InBacktickString;
                    break;
                }
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                const QString w = line.mid(i, p - i);
                if (isCpp) {
                    if (cppKeywords().contains(w)) {
                        addTok(&tokens, i, p - i, TokenKind::Keyword);
                    } else if (cppTypes().contains(w)
                               || (w.size() >= 2 && w.at(0) == QLatin1Char('Q') && w.at(1).isUpper())) {
                        addTok(&tokens, i, p - i, TokenKind::Type);
                    }
                } else {
                    if (jsKeywords().contains(w)) {
                        addTok(&tokens, i, p - i, TokenKind::Keyword);
                    } else if (jsTypes().contains(w)) {
                        addTok(&tokens, i, p - i, TokenKind::Type);
                    }
                }
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Python: {
        if (i == 0 && firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('@')) {
            int p = firstNonSpace + 1;
            while (p < n && (isIdentPart(line.at(p)) || line.at(p) == QLatin1Char('.'))) ++p;
            addTok(&tokens, firstNonSpace, p - firstNonSpace, TokenKind::Accent);
            i = p;
        }
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('#')) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if ((ch == QLatin1Char('"') || ch == QLatin1Char('\''))
                && i + 2 < n && line.at(i + 1) == ch && line.at(i + 2) == ch) {
                int p = i + 3;
                bool closed = false;
                while (p < n) {
                    if (line.at(p) == QLatin1Char('\\') && p + 1 < n) {
                        p += 2;
                        continue;
                    }
                    if (p + 2 < n && line.at(p) == ch && line.at(p + 1) == ch && line.at(p + 2) == ch) {
                        addTok(&tokens, i, p + 3 - i, TokenKind::String);
                        i = p + 3;
                        closed = true;
                        break;
                    }
                    ++p;
                }
                if (!closed) {
                    addTok(&tokens, i, n - i, TokenKind::String);
                    state = (ch == QLatin1Char('"'))
                        ? LexState::InTripleDoubleString : LexState::InTripleSingleString;
                    break;
                }
                continue;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, true);
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                const QString w = line.mid(i, p - i);
                if (pythonKeywords().contains(w)) addTok(&tokens, i, p - i, TokenKind::Keyword);
                else if (pythonTypes().contains(w)) addTok(&tokens, i, p - i, TokenKind::Type);
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Sql: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('-') && i + 1 < n && line.at(i + 1) == QLatin1Char('-')) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('/') && i + 1 < n && line.at(i + 1) == QLatin1Char('*')) {
                const int end = line.indexOf(QLatin1String("*/"), i + 2);
                if (end < 0) {
                    addTok(&tokens, i, n - i, TokenKind::Comment);
                    state = LexState::InCBlockComment;
                    break;
                }
                addTok(&tokens, i, end + 2 - i, TokenKind::Comment);
                i = end + 2;
                continue;
            }
            if (ch == QLatin1Char('\'') || ch == QLatin1Char('"')) {
                const int len = scanQuoted(line, i, ch, false);
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                if (sqlKeywordsUpper().contains(line.mid(i, p - i).toUpper())) {
                    addTok(&tokens, i, p - i, TokenKind::Keyword);
                }
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Pascal: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('/') && i + 1 < n && line.at(i + 1) == QLatin1Char('/')) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('{')) {
                const int end = line.indexOf(QLatin1Char('}'), i + 1);
                if (end < 0) {
                    addTok(&tokens, i, n - i, TokenKind::Comment);
                    state = LexState::InPascalBraceComment;
                    break;
                }
                addTok(&tokens, i, end + 1 - i, TokenKind::Comment);
                i = end + 1;
                continue;
            }
            if (ch == QLatin1Char('(') && i + 1 < n && line.at(i + 1) == QLatin1Char('*')) {
                const int end = line.indexOf(QLatin1String("*)"), i + 2);
                if (end < 0) {
                    addTok(&tokens, i, n - i, TokenKind::Comment);
                    state = LexState::InPascalParenComment;
                    break;
                }
                addTok(&tokens, i, end + 2 - i, TokenKind::Comment);
                i = end + 2;
                continue;
            }
            if (ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, QLatin1Char('\''), false);
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                const QString w = line.mid(i, p - i).toLower();
                if (pascalKeywordsLower().contains(w)) addTok(&tokens, i, p - i, TokenKind::Keyword);
                else if (pascalTypesLower().contains(w)) addTok(&tokens, i, p - i, TokenKind::Type);
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Shell: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('#') && (i == 0 || line.at(i - 1).isSpace() || line.at(i - 1) == QLatin1Char(';'))) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, ch == QLatin1Char('"'));
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch == QLatin1Char('$')) {
                int p = i + 1;
                if (p < n && line.at(p) == QLatin1Char('{')) {
                    const int end = line.indexOf(QLatin1Char('}'), p + 1);
                    p = end > p ? end + 1 : n;
                } else {
                    while (p < n && isIdentPart(line.at(p))) ++p;
                }
                if (p > i + 1) {
                    addTok(&tokens, i, p - i, TokenKind::Accent);
                    i = p;
                    continue;
                }
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                if (shellKeywords().contains(line.mid(i, p - i))) {
                    addTok(&tokens, i, p - i, TokenKind::Keyword);
                }
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::PowerShell: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('<') && i + 1 < n && line.at(i + 1) == QLatin1Char('#')) {
                const int end = line.indexOf(QLatin1String("#>"), i + 2);
                if (end < 0) {
                    addTok(&tokens, i, n - i, TokenKind::Comment);
                    state = LexState::InPowerShellBlockComment;
                    break;
                }
                addTok(&tokens, i, end + 2 - i, TokenKind::Comment);
                i = end + 2;
                continue;
            }
            if (ch == QLatin1Char('#')) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, false);
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch == QLatin1Char('$')) {
                int p = i + 1;
                while (p < n && (isIdentPart(line.at(p)) || line.at(p) == QLatin1Char(':'))) ++p;
                if (p > i + 1) {
                    addTok(&tokens, i, p - i, TokenKind::Accent);
                    i = p;
                    continue;
                }
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && (isIdentPart(line.at(p)) || line.at(p) == QLatin1Char('-'))) ++p;
                const QString w = line.mid(i, p - i);
                if (powerShellKeywordsLower().contains(w.toLower())) {
                    addTok(&tokens, i, p - i, TokenKind::Keyword);
                } else if (w.contains(QLatin1Char('-'))) {
                    addTok(&tokens, i, p - i, TokenKind::Type);
                }
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::CMake: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('#') && i + 2 < n
                && line.at(i + 1) == QLatin1Char('[') && line.at(i + 2) == QLatin1Char('[')) {
                const int end = line.indexOf(QLatin1String("]]"), i + 3);
                if (end < 0) {
                    addTok(&tokens, i, n - i, TokenKind::Comment);
                    state = LexState::InCMakeBracketComment;
                    break;
                }
                addTok(&tokens, i, end + 2 - i, TokenKind::Comment);
                i = end + 2;
                continue;
            }
            if (ch == QLatin1Char('#')) {
                addTok(&tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"')) {
                const int len = scanQuoted(line, i, QLatin1Char('"'), true);
                addTok(&tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch == QLatin1Char('$') && i + 1 < n && line.at(i + 1) == QLatin1Char('{')) {
                const int end = line.indexOf(QLatin1Char('}'), i + 2);
                const int p = end > i ? end + 1 : n;
                addTok(&tokens, i, p - i, TokenKind::Accent);
                i = p;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(&tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                const QString w = line.mid(i, p - i);
                if (cmakeCommandsLower().contains(w.toLower())) {
                    addTok(&tokens, i, p - i, TokenKind::Keyword);
                } else if (cmakeKeywordsUpper().contains(w)) {
                    addTok(&tokens, i, p - i, TokenKind::Type);
                }
                i = p;
                continue;
            }
            ++i;
        }
        break;
    }
    case Language::Plain:
    default:
        break;
    }

    if (outState) *outState = state;
    return tokens;
}

QString stripComments(Language lang, const QString& line, LexState* state)
{
    LexState curState = state ? *state : LexState::Normal;
    const int n = line.size();
    QString out;
    out.reserve(n);

    int i = 0;
    if (curState != LexState::Normal) {
        if (curState == LexState::InTripleDoubleString
            || curState == LexState::InTripleSingleString
            || curState == LexState::InBacktickString) {
            const int start = i;
            const bool stillIn = continueMultilineState(line, &i, &curState, nullptr, false);
            out.append(line.mid(start, i - start));
            if (stillIn) {
                if (state) *state = curState;
                return out;
            }
        } else {
            if (continueMultilineState(line, &i, &curState, nullptr, false)) {
                if (state) *state = curState;
                return out;
            }
        }
    }

    const bool allowSlash = (lang == Language::Cpp || lang == Language::Js
                             || lang == Language::Json || lang == Language::Pascal
                             || lang == Language::Plain || lang == Language::Markdown);
    const bool allowCBlock = (lang == Language::Cpp || lang == Language::Js
                              || lang == Language::Json || lang == Language::Sql
                              || lang == Language::Plain || lang == Language::Markdown);
    const bool allowHash = (lang == Language::Python || lang == Language::Yaml
                            || lang == Language::Shell || lang == Language::PowerShell
                            || lang == Language::CMake || lang == Language::Ini
                            || lang == Language::Plain || lang == Language::Markdown);
    const bool guardCPreproc = (lang == Language::Plain || lang == Language::Markdown);
    const bool allowSqlDash = (lang == Language::Sql || lang == Language::Plain || lang == Language::Markdown);
    const bool strictSqlDash = (lang == Language::Sql);
    const bool allowXml = (lang == Language::Xml);
    const bool allowPascal = (lang == Language::Pascal);
    const bool allowPsBlock = (lang == Language::PowerShell);
    const bool allowCMakeBlock = (lang == Language::CMake);
    const bool allowIniSemi = (lang == Language::Ini);
    const bool allowTriplePy = (lang == Language::Python);
    const bool allowBacktick = (lang == Language::Js);

    bool inSingle = false;
    bool inDouble = false;
    const bool escapeBackslash = (lang != Language::Sql && lang != Language::Pascal
                                  && lang != Language::PowerShell);

    while (i < n) {
        const QChar ch = line.at(i);
        const QChar next = (i + 1 < n) ? line.at(i + 1) : QChar();

        if (inSingle) {
            out.append(ch);
            if (escapeBackslash && ch == QLatin1Char('\\') && i + 1 < n) {
                out.append(next);
                i += 2;
                continue;
            }
            if (ch == QLatin1Char('\'')) {
                if (!escapeBackslash && next == QLatin1Char('\'')) {
                    out.append(next);
                    i += 2;
                    continue;
                }
                inSingle = false;
            }
            ++i;
            continue;
        }
        if (inDouble) {
            out.append(ch);
            if (escapeBackslash && ch == QLatin1Char('\\') && i + 1 < n) {
                out.append(next);
                i += 2;
                continue;
            }
            if (ch == QLatin1Char('"')) inDouble = false;
            ++i;
            continue;
        }

        // Quotes (skip string tracking in XML text nodes)
        if (!allowXml) {
            if (allowTriplePy && (ch == QLatin1Char('"') || ch == QLatin1Char('\''))
                && i + 2 < n && line.at(i + 1) == ch && line.at(i + 2) == ch) {
                out.append(line.mid(i, 3));
                i += 3;
                curState = (ch == QLatin1Char('"'))
                    ? LexState::InTripleDoubleString : LexState::InTripleSingleString;
                const int start = i;
                const bool stillIn = continueMultilineState(line, &i, &curState, nullptr, false);
                out.append(line.mid(start, i - start));
                if (stillIn) {
                    if (state) *state = curState;
                    return out;
                }
                continue;
            }
            if (allowBacktick && ch == QLatin1Char('`')) {
                out.append(ch);
                ++i;
                curState = LexState::InBacktickString;
                const int start = i;
                const bool stillIn = continueMultilineState(line, &i, &curState, nullptr, false);
                out.append(line.mid(start, i - start));
                if (stillIn) {
                    if (state) *state = curState;
                    return out;
                }
                continue;
            }
            if (ch == QLatin1Char('\'')) {
                inSingle = true;
                out.append(ch);
                ++i;
                continue;
            }
            if (ch == QLatin1Char('"')) {
                inDouble = true;
                out.append(ch);
                ++i;
                continue;
            }
        }

        if (allowXml && i + 3 < n && line.mid(i, 4) == QLatin1String("<!--")) {
            const int end = line.indexOf(QLatin1String("-->"), i + 4);
            if (end < 0) {
                curState = LexState::InXmlComment;
                trimTrailingHorizontalWs(&out);
                break;
            }
            i = end + 3;
            continue;
        }
        if (allowPsBlock && ch == QLatin1Char('<') && next == QLatin1Char('#')) {
            const int end = line.indexOf(QLatin1String("#>"), i + 2);
            if (end < 0) {
                curState = LexState::InPowerShellBlockComment;
                trimTrailingHorizontalWs(&out);
                break;
            }
            i = end + 2;
            continue;
        }
        if (allowCMakeBlock && ch == QLatin1Char('#') && i + 2 < n
            && line.at(i + 1) == QLatin1Char('[') && line.at(i + 2) == QLatin1Char('[')) {
            const int end = line.indexOf(QLatin1String("]]"), i + 3);
            if (end < 0) {
                curState = LexState::InCMakeBracketComment;
                trimTrailingHorizontalWs(&out);
                break;
            }
            i = end + 2;
            continue;
        }
        if (allowCBlock && ch == QLatin1Char('/') && next == QLatin1Char('*')) {
            const int end = line.indexOf(QLatin1String("*/"), i + 2);
            if (end < 0) {
                curState = LexState::InCBlockComment;
                trimTrailingHorizontalWs(&out);
                break;
            }
            i = end + 2;
            continue;
        }
        if (allowPascal && ch == QLatin1Char('{')) {
            const int end = line.indexOf(QLatin1Char('}'), i + 1);
            if (end < 0) {
                curState = LexState::InPascalBraceComment;
                trimTrailingHorizontalWs(&out);
                break;
            }
            i = end + 1;
            continue;
        }
        if (allowPascal && ch == QLatin1Char('(') && next == QLatin1Char('*')) {
            const int end = line.indexOf(QLatin1String("*)"), i + 2);
            if (end < 0) {
                curState = LexState::InPascalParenComment;
                trimTrailingHorizontalWs(&out);
                break;
            }
            i = end + 2;
            continue;
        }
        if (allowSlash && ch == QLatin1Char('/') && next == QLatin1Char('/')) {
            trimTrailingHorizontalWs(&out);
            break;
        }
        if (allowSqlDash && ch == QLatin1Char('-') && next == QLatin1Char('-')) {
            const bool isComment = strictSqlDash
                || ((i == 0 || line.at(i - 1).isSpace() || line.at(i - 1) == QLatin1Char(';') || line.at(i - 1) == QLatin1Char(','))
                    && (i + 2 == n || line.at(i + 2).isSpace()));
            if (isComment) {
                trimTrailingHorizontalWs(&out);
                break;
            }
        }
        if (allowIniSemi && ch == QLatin1Char(';')) {
            trimTrailingHorizontalWs(&out);
            break;
        }
        if (allowHash && ch == QLatin1Char('#')) {
            const bool allowed = !guardCPreproc || !isCPreprocessorHash(line, i);
            const bool yamlOrShellOk = (lang != Language::Yaml && lang != Language::Shell)
                || (i == 0 || line.at(i - 1).isSpace() || line.at(i - 1) == QLatin1Char(';'));
            if (allowed && yamlOrShellOk) {
                trimTrailingHorizontalWs(&out);
                break;
            }
        }

        out.append(ch);
        ++i;
    }

    if (state) *state = curState;
    return out;
}

} // namespace textlexer
