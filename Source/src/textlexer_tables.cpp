#include "textlexer_internal.h"

#include <QFileInfo>

namespace textlexer {
namespace detail {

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

} // namespace detail

Language detectLanguage(const QString& path)
{
    if (path.trimmed().isEmpty()) return Language::Plain;
    const QFileInfo info(path);
    const QString fileNameLower = info.fileName().toLower();
    if (fileNameLower == QLatin1String("cmakelists.txt")) {
        return Language::CMake;
    }
    if (fileNameLower == QLatin1String("dockerfile")
        || fileNameLower.startsWith(QLatin1String("dockerfile."))) {
        return Language::Dockerfile;
    }
    if (fileNameLower == QLatin1String("makefile")) {
        return Language::Shell;
    }
    const QString ext = info.suffix().toLower();
    if (ext.isEmpty()) return Language::Plain;

    if (ext == QLatin1String("c") || ext == QLatin1String("cc")
        || ext == QLatin1String("cpp") || ext == QLatin1String("cxx")
        || ext == QLatin1String("h") || ext == QLatin1String("hh")
        || ext == QLatin1String("hpp") || ext == QLatin1String("hxx")
        || ext == QLatin1String("inl") || ext == QLatin1String("m")
        || ext == QLatin1String("mm")) {
        return Language::Cpp;
    }
    if (ext == QLatin1String("rs")) return Language::Rust;
    if (ext == QLatin1String("go")) return Language::Go;
    if (ext == QLatin1String("java")) return Language::Java;
    if (ext == QLatin1String("cs")) return Language::CSharp;
    if (ext == QLatin1String("kt") || ext == QLatin1String("kts")) return Language::Kotlin;
    if (ext == QLatin1String("swift")) return Language::Swift;
    if (ext == QLatin1String("toml")) return Language::Toml;
    if (ext == QLatin1String("lua")) return Language::Lua;
    if (ext == QLatin1String("rb") || ext == QLatin1String("rake")
        || ext == QLatin1String("gemspec")) {
        return Language::Ruby;
    }
    if (ext == QLatin1String("bat") || ext == QLatin1String("cmd")) return Language::Batch;
    if (ext == QLatin1String("css") || ext == QLatin1String("scss")
        || ext == QLatin1String("less") || ext == QLatin1String("qss")) {
        return Language::Css;
    }
    if (ext == QLatin1String("dockerfile")) return Language::Dockerfile;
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
        || ext == QLatin1String("conf") || ext == QLatin1String("properties")
        || ext == QLatin1String("reg") || ext == QLatin1String("iss")) {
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
    case Language::Rust: return QStringLiteral("rust");
    case Language::Go: return QStringLiteral("go");
    case Language::Java: return QStringLiteral("java");
    case Language::CSharp: return QStringLiteral("csharp");
    case Language::Kotlin: return QStringLiteral("kotlin");
    case Language::Swift: return QStringLiteral("swift");
    case Language::Toml: return QStringLiteral("toml");
    case Language::Lua: return QStringLiteral("lua");
    case Language::Ruby: return QStringLiteral("ruby");
    case Language::Batch: return QStringLiteral("batch");
    case Language::Css: return QStringLiteral("css");
    case Language::Dockerfile: return QStringLiteral("dockerfile");
    case Language::Plain:
    default: return QStringLiteral("plain");
    }
}

} // namespace textlexer
