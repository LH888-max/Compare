#include "textlexer_internal.h"

namespace textlexer {
namespace detail {

namespace {

const QSet<QString>& rustKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("as"), QStringLiteral("async"), QStringLiteral("await"),
        QStringLiteral("break"), QStringLiteral("const"), QStringLiteral("continue"),
        QStringLiteral("crate"), QStringLiteral("dyn"), QStringLiteral("else"),
        QStringLiteral("enum"), QStringLiteral("extern"), QStringLiteral("false"),
        QStringLiteral("fn"), QStringLiteral("for"), QStringLiteral("if"),
        QStringLiteral("impl"), QStringLiteral("in"), QStringLiteral("let"),
        QStringLiteral("loop"), QStringLiteral("match"), QStringLiteral("mod"),
        QStringLiteral("move"), QStringLiteral("mut"), QStringLiteral("pub"),
        QStringLiteral("ref"), QStringLiteral("return"), QStringLiteral("self"),
        QStringLiteral("Self"), QStringLiteral("static"), QStringLiteral("struct"),
        QStringLiteral("super"), QStringLiteral("trait"), QStringLiteral("true"),
        QStringLiteral("type"), QStringLiteral("unsafe"), QStringLiteral("use"),
        QStringLiteral("where"), QStringLiteral("while")
    };
    return k;
}

const QSet<QString>& rustTypes()
{
    static const QSet<QString> t = {
        QStringLiteral("bool"), QStringLiteral("char"), QStringLiteral("str"),
        QStringLiteral("i8"), QStringLiteral("i16"), QStringLiteral("i32"),
        QStringLiteral("i64"), QStringLiteral("i128"), QStringLiteral("isize"),
        QStringLiteral("u8"), QStringLiteral("u16"), QStringLiteral("u32"),
        QStringLiteral("u64"), QStringLiteral("u128"), QStringLiteral("usize"),
        QStringLiteral("f32"), QStringLiteral("f64"), QStringLiteral("String"),
        QStringLiteral("Vec"), QStringLiteral("Option"), QStringLiteral("Result"),
        QStringLiteral("Box"), QStringLiteral("Arc"), QStringLiteral("Rc")
    };
    return t;
}

const QSet<QString>& goKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("break"), QStringLiteral("case"), QStringLiteral("chan"),
        QStringLiteral("const"), QStringLiteral("continue"), QStringLiteral("default"),
        QStringLiteral("defer"), QStringLiteral("else"), QStringLiteral("fallthrough"),
        QStringLiteral("for"), QStringLiteral("func"), QStringLiteral("go"),
        QStringLiteral("goto"), QStringLiteral("if"), QStringLiteral("import"),
        QStringLiteral("interface"), QStringLiteral("map"), QStringLiteral("package"),
        QStringLiteral("range"), QStringLiteral("return"), QStringLiteral("select"),
        QStringLiteral("struct"), QStringLiteral("switch"), QStringLiteral("type"),
        QStringLiteral("var"), QStringLiteral("true"), QStringLiteral("false"),
        QStringLiteral("nil"), QStringLiteral("iota")
    };
    return k;
}

const QSet<QString>& goTypes()
{
    static const QSet<QString> t = {
        QStringLiteral("bool"), QStringLiteral("byte"), QStringLiteral("complex64"),
        QStringLiteral("complex128"), QStringLiteral("error"), QStringLiteral("float32"),
        QStringLiteral("float64"), QStringLiteral("int"), QStringLiteral("int8"),
        QStringLiteral("int16"), QStringLiteral("int32"), QStringLiteral("int64"),
        QStringLiteral("rune"), QStringLiteral("string"), QStringLiteral("uint"),
        QStringLiteral("uint8"), QStringLiteral("uint16"), QStringLiteral("uint32"),
        QStringLiteral("uint64"), QStringLiteral("uintptr"), QStringLiteral("any")
    };
    return t;
}

const QSet<QString>& javaKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("abstract"), QStringLiteral("assert"), QStringLiteral("boolean"),
        QStringLiteral("break"), QStringLiteral("byte"), QStringLiteral("case"),
        QStringLiteral("catch"), QStringLiteral("char"), QStringLiteral("class"),
        QStringLiteral("continue"), QStringLiteral("default"), QStringLiteral("do"),
        QStringLiteral("double"), QStringLiteral("else"), QStringLiteral("enum"),
        QStringLiteral("extends"), QStringLiteral("false"), QStringLiteral("final"),
        QStringLiteral("finally"), QStringLiteral("float"), QStringLiteral("for"),
        QStringLiteral("if"), QStringLiteral("implements"), QStringLiteral("import"),
        QStringLiteral("instanceof"), QStringLiteral("int"), QStringLiteral("interface"),
        QStringLiteral("long"), QStringLiteral("native"), QStringLiteral("new"),
        QStringLiteral("null"), QStringLiteral("package"), QStringLiteral("private"),
        QStringLiteral("protected"), QStringLiteral("public"), QStringLiteral("record"),
        QStringLiteral("return"), QStringLiteral("sealed"), QStringLiteral("short"),
        QStringLiteral("static"), QStringLiteral("super"), QStringLiteral("switch"),
        QStringLiteral("synchronized"), QStringLiteral("this"), QStringLiteral("throw"),
        QStringLiteral("throws"), QStringLiteral("transient"), QStringLiteral("true"),
        QStringLiteral("try"), QStringLiteral("var"), QStringLiteral("void"),
        QStringLiteral("volatile"), QStringLiteral("while"), QStringLiteral("yield")
    };
    return k;
}

const QSet<QString>& csharpKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("abstract"), QStringLiteral("as"), QStringLiteral("async"),
        QStringLiteral("await"), QStringLiteral("base"), QStringLiteral("bool"),
        QStringLiteral("break"), QStringLiteral("byte"), QStringLiteral("case"),
        QStringLiteral("catch"), QStringLiteral("char"), QStringLiteral("checked"),
        QStringLiteral("class"), QStringLiteral("const"), QStringLiteral("continue"),
        QStringLiteral("decimal"), QStringLiteral("default"), QStringLiteral("delegate"),
        QStringLiteral("do"), QStringLiteral("double"), QStringLiteral("else"),
        QStringLiteral("enum"), QStringLiteral("event"), QStringLiteral("explicit"),
        QStringLiteral("extern"), QStringLiteral("false"), QStringLiteral("finally"),
        QStringLiteral("fixed"), QStringLiteral("float"), QStringLiteral("for"),
        QStringLiteral("foreach"), QStringLiteral("goto"), QStringLiteral("if"),
        QStringLiteral("implicit"), QStringLiteral("in"), QStringLiteral("int"),
        QStringLiteral("interface"), QStringLiteral("internal"), QStringLiteral("is"),
        QStringLiteral("lock"), QStringLiteral("long"), QStringLiteral("namespace"),
        QStringLiteral("new"), QStringLiteral("null"), QStringLiteral("object"),
        QStringLiteral("operator"), QStringLiteral("out"), QStringLiteral("override"),
        QStringLiteral("params"), QStringLiteral("partial"), QStringLiteral("private"),
        QStringLiteral("protected"), QStringLiteral("public"), QStringLiteral("readonly"),
        QStringLiteral("record"), QStringLiteral("ref"), QStringLiteral("return"),
        QStringLiteral("sealed"), QStringLiteral("short"), QStringLiteral("sizeof"),
        QStringLiteral("static"), QStringLiteral("string"), QStringLiteral("struct"),
        QStringLiteral("switch"), QStringLiteral("this"), QStringLiteral("throw"),
        QStringLiteral("true"), QStringLiteral("try"), QStringLiteral("typeof"),
        QStringLiteral("uint"), QStringLiteral("ulong"), QStringLiteral("unchecked"),
        QStringLiteral("unsafe"), QStringLiteral("ushort"), QStringLiteral("using"),
        QStringLiteral("var"), QStringLiteral("virtual"), QStringLiteral("void"),
        QStringLiteral("volatile"), QStringLiteral("while"), QStringLiteral("yield")
    };
    return k;
}

const QSet<QString>& kotlinKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("as"), QStringLiteral("break"), QStringLiteral("class"),
        QStringLiteral("companion"), QStringLiteral("continue"), QStringLiteral("data"),
        QStringLiteral("do"), QStringLiteral("else"), QStringLiteral("enum"),
        QStringLiteral("false"), QStringLiteral("for"), QStringLiteral("fun"),
        QStringLiteral("if"), QStringLiteral("import"), QStringLiteral("in"),
        QStringLiteral("interface"), QStringLiteral("internal"), QStringLiteral("is"),
        QStringLiteral("lateinit"), QStringLiteral("null"), QStringLiteral("object"),
        QStringLiteral("open"), QStringLiteral("override"), QStringLiteral("package"),
        QStringLiteral("private"), QStringLiteral("protected"), QStringLiteral("public"),
        QStringLiteral("return"), QStringLiteral("sealed"), QStringLiteral("super"),
        QStringLiteral("suspend"), QStringLiteral("this"), QStringLiteral("throw"),
        QStringLiteral("true"), QStringLiteral("try"), QStringLiteral("typealias"),
        QStringLiteral("val"), QStringLiteral("var"), QStringLiteral("when"),
        QStringLiteral("while")
    };
    return k;
}

const QSet<QString>& swiftKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("actor"), QStringLiteral("as"), QStringLiteral("async"),
        QStringLiteral("await"), QStringLiteral("break"), QStringLiteral("case"),
        QStringLiteral("catch"), QStringLiteral("class"), QStringLiteral("continue"),
        QStringLiteral("default"), QStringLiteral("defer"), QStringLiteral("do"),
        QStringLiteral("else"), QStringLiteral("enum"), QStringLiteral("extension"),
        QStringLiteral("fallthrough"), QStringLiteral("false"), QStringLiteral("fileprivate"),
        QStringLiteral("for"), QStringLiteral("func"), QStringLiteral("guard"),
        QStringLiteral("if"), QStringLiteral("import"), QStringLiteral("in"),
        QStringLiteral("init"), QStringLiteral("inout"), QStringLiteral("internal"),
        QStringLiteral("is"), QStringLiteral("let"), QStringLiteral("nil"),
        QStringLiteral("open"), QStringLiteral("private"), QStringLiteral("protocol"),
        QStringLiteral("public"), QStringLiteral("repeat"), QStringLiteral("return"),
        QStringLiteral("self"), QStringLiteral("Self"), QStringLiteral("static"),
        QStringLiteral("struct"), QStringLiteral("subscript"), QStringLiteral("super"),
        QStringLiteral("switch"), QStringLiteral("throw"), QStringLiteral("throws"),
        QStringLiteral("true"), QStringLiteral("try"), QStringLiteral("typealias"),
        QStringLiteral("var"), QStringLiteral("where"), QStringLiteral("while")
    };
    return k;
}

const QSet<QString>& luaKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("and"), QStringLiteral("break"), QStringLiteral("do"),
        QStringLiteral("else"), QStringLiteral("elseif"), QStringLiteral("end"),
        QStringLiteral("false"), QStringLiteral("for"), QStringLiteral("function"),
        QStringLiteral("goto"), QStringLiteral("if"), QStringLiteral("in"),
        QStringLiteral("local"), QStringLiteral("nil"), QStringLiteral("not"),
        QStringLiteral("or"), QStringLiteral("repeat"), QStringLiteral("return"),
        QStringLiteral("then"), QStringLiteral("true"), QStringLiteral("until"),
        QStringLiteral("while")
    };
    return k;
}

const QSet<QString>& rubyKeywords()
{
    static const QSet<QString> k = {
        QStringLiteral("BEGIN"), QStringLiteral("END"), QStringLiteral("alias"),
        QStringLiteral("and"), QStringLiteral("begin"), QStringLiteral("break"),
        QStringLiteral("case"), QStringLiteral("class"), QStringLiteral("def"),
        QStringLiteral("defined?"), QStringLiteral("do"), QStringLiteral("else"),
        QStringLiteral("elsif"), QStringLiteral("end"), QStringLiteral("ensure"),
        QStringLiteral("false"), QStringLiteral("for"), QStringLiteral("if"),
        QStringLiteral("in"), QStringLiteral("module"), QStringLiteral("next"),
        QStringLiteral("nil"), QStringLiteral("not"), QStringLiteral("or"),
        QStringLiteral("redo"), QStringLiteral("rescue"), QStringLiteral("retry"),
        QStringLiteral("return"), QStringLiteral("self"), QStringLiteral("super"),
        QStringLiteral("then"), QStringLiteral("true"), QStringLiteral("undef"),
        QStringLiteral("unless"), QStringLiteral("until"), QStringLiteral("when"),
        QStringLiteral("while"), QStringLiteral("yield"), QStringLiteral("require")
    };
    return k;
}

const QSet<QString>& dockerDirectivesUpper()
{
    static const QSet<QString> k = {
        QStringLiteral("FROM"), QStringLiteral("RUN"), QStringLiteral("CMD"),
        QStringLiteral("LABEL"), QStringLiteral("EXPOSE"), QStringLiteral("ENV"),
        QStringLiteral("ADD"), QStringLiteral("COPY"), QStringLiteral("ENTRYPOINT"),
        QStringLiteral("VOLUME"), QStringLiteral("USER"), QStringLiteral("WORKDIR"),
        QStringLiteral("ARG"), QStringLiteral("ONBUILD"), QStringLiteral("STOPSIGNAL"),
        QStringLiteral("HEALTHCHECK"), QStringLiteral("SHELL"), QStringLiteral("AS")
    };
    return k;
}

const QSet<QString>& batchKeywordsLower()
{
    static const QSet<QString> k = {
        QStringLiteral("echo"), QStringLiteral("set"), QStringLiteral("setlocal"),
        QStringLiteral("endlocal"), QStringLiteral("if"), QStringLiteral("else"),
        QStringLiteral("for"), QStringLiteral("in"), QStringLiteral("do"),
        QStringLiteral("goto"), QStringLiteral("call"), QStringLiteral("exit"),
        QStringLiteral("pause"), QStringLiteral("not"), QStringLiteral("exist"),
        QStringLiteral("defined"), QStringLiteral("errorlevel"), QStringLiteral("shift")
    };
    return k;
}

void lexCStyleExtra(const QString& line,
                    int i,
                    int firstNonSpace,
                    const QSet<QString>& keywords,
                    const QSet<QString>* types,
                    bool allowBacktick,
                    bool allowAtAnnotation,
                    bool allowPreproc,
                    LexState* state,
                    QVector<Token>* tokens)
{
    const int n = line.size();
    if (allowPreproc && i == 0 && firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('#')) {
        addTok(tokens, firstNonSpace, n - firstNonSpace, TokenKind::Accent);
        return;
    }
    while (i < n) {
        const QChar ch = line.at(i);
        if (i + 1 < n && ch == QLatin1Char('/') && line.at(i + 1) == QLatin1Char('/')) {
            addTok(tokens, i, n - i, TokenKind::Comment);
            break;
        }
        if (i + 1 < n && ch == QLatin1Char('/') && line.at(i + 1) == QLatin1Char('*')) {
            const int end = line.indexOf(QLatin1String("*/"), i + 2);
            if (end < 0) {
                addTok(tokens, i, n - i, TokenKind::Comment);
                *state = LexState::InCBlockComment;
                break;
            }
            addTok(tokens, i, (end + 2) - i, TokenKind::Comment);
            i = end + 2;
            continue;
        }
        if (allowBacktick && ch == QLatin1Char('`')) {
            const int end = line.indexOf(QLatin1Char('`'), i + 1);
            if (end < 0) {
                addTok(tokens, i, n - i, TokenKind::String);
                *state = LexState::InBacktickString;
                break;
            }
            addTok(tokens, i, (end + 1) - i, TokenKind::String);
            i = end + 1;
            continue;
        }
        if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
            const int len = scanQuoted(line, i, ch, true);
            addTok(tokens, i, len, TokenKind::String);
            i += len;
            continue;
        }
        if (allowAtAnnotation && ch == QLatin1Char('@') && i + 1 < n && isIdentStart(line.at(i + 1))) {
            int p = i + 2;
            while (p < n && isIdentPart(line.at(p))) ++p;
            addTok(tokens, i, p - i, TokenKind::Accent);
            i = p;
            continue;
        }
        if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
            const int len = scanNumber(line, i);
            addTok(tokens, i, len, TokenKind::Number);
            i += len;
            continue;
        }
        if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
            int p = i + 1;
            while (p < n && isIdentPart(line.at(p))) ++p;
            const QString w = line.mid(i, p - i);
            if (keywords.contains(w)) {
                addTok(tokens, i, p - i, TokenKind::Keyword);
            } else if ((types && types->contains(w))
                       || (w.size() > 1 && w.at(0).isUpper())) {
                addTok(tokens, i, p - i, TokenKind::Type);
            }
            i = p;
            continue;
        }
        ++i;
    }
}

} // namespace

bool lexExtraLanguageLine(Language lang,
                          const QString& line,
                          int i,
                          int firstNonSpace,
                          LexState* state,
                          QVector<Token>* tokens)
{
    const int n = line.size();
    switch (lang) {
    case Language::Rust:
        lexCStyleExtra(line, i, firstNonSpace, rustKeywords(), &rustTypes(), false, false, true, state, tokens);
        return true;
    case Language::Go:
        lexCStyleExtra(line, i, firstNonSpace, goKeywords(), &goTypes(), true, false, false, state, tokens);
        return true;
    case Language::Java:
        lexCStyleExtra(line, i, firstNonSpace, javaKeywords(), nullptr, false, true, false, state, tokens);
        return true;
    case Language::CSharp:
        lexCStyleExtra(line, i, firstNonSpace, csharpKeywords(), nullptr, false, false, true, state, tokens);
        return true;
    case Language::Kotlin:
        lexCStyleExtra(line, i, firstNonSpace, kotlinKeywords(), nullptr, false, true, false, state, tokens);
        return true;
    case Language::Swift:
        lexCStyleExtra(line, i, firstNonSpace, swiftKeywords(), nullptr, false, true, true, state, tokens);
        return true;
    case Language::Lua: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (i + 1 < n && ch == QLatin1Char('-') && line.at(i + 1) == QLatin1Char('-')) {
                if (i + 3 < n && line.at(i + 2) == QLatin1Char('[') && line.at(i + 3) == QLatin1Char('[')) {
                    const int end = line.indexOf(QLatin1String("]]"), i + 4);
                    if (end < 0) {
                        addTok(tokens, i, n - i, TokenKind::Comment);
                        *state = LexState::InCMakeBracketComment;
                        break;
                    }
                    addTok(tokens, i, (end + 2) - i, TokenKind::Comment);
                    i = end + 2;
                    continue;
                }
                addTok(tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, true);
                addTok(tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                if (luaKeywords().contains(line.mid(i, p - i))) {
                    addTok(tokens, i, p - i, TokenKind::Keyword);
                }
                i = p;
                continue;
            }
            ++i;
        }
        return true;
    }
    case Language::Ruby: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('#')) {
                addTok(tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, ch == QLatin1Char('"'));
                addTok(tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch == QLatin1Char(':') && i + 1 < n && isIdentStart(line.at(i + 1))) {
                int p = i + 2;
                while (p < n && isIdentPart(line.at(p))) ++p;
                addTok(tokens, i, p - i, TokenKind::Accent);
                i = p;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                const QString w = line.mid(i, p - i);
                if (rubyKeywords().contains(w)) addTok(tokens, i, p - i, TokenKind::Keyword);
                else if (w.size() > 1 && w.at(0).isUpper()) addTok(tokens, i, p - i, TokenKind::Type);
                i = p;
                continue;
            }
            ++i;
        }
        return true;
    }
    case Language::Toml: {
        if (firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('#')) {
            addTok(tokens, firstNonSpace, n - firstNonSpace, TokenKind::Comment);
            return true;
        }
        if (firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('[')) {
            const int end = line.lastIndexOf(QLatin1Char(']'));
            if (end > firstNonSpace) {
                addTok(tokens, firstNonSpace, end - firstNonSpace + 1, TokenKind::Accent);
                i = end + 1;
            }
        }
        const int eq = (i == 0) ? line.indexOf(QLatin1Char('='), firstNonSpace) : -1;
        if (eq > firstNonSpace) {
            int keyEnd = eq;
            while (keyEnd > firstNonSpace && line.at(keyEnd - 1).isSpace()) --keyEnd;
            addTok(tokens, firstNonSpace, keyEnd - firstNonSpace, TokenKind::Type);
            i = eq + 1;
        }
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('#')) {
                addTok(tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, ch == QLatin1Char('"'));
                addTok(tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                const QString w = line.mid(i, p - i);
                if (w == QLatin1String("true") || w == QLatin1String("false")) {
                    addTok(tokens, i, p - i, TokenKind::Keyword);
                }
                i = p;
                continue;
            }
            ++i;
        }
        return true;
    }
    case Language::Batch: {
        const QString trimmed = line.mid(firstNonSpace);
        if (trimmed.startsWith(QStringLiteral("::"))
            || trimmed.startsWith(QStringLiteral("rem "), Qt::CaseInsensitive)
            || trimmed.compare(QStringLiteral("rem"), Qt::CaseInsensitive) == 0) {
            addTok(tokens, firstNonSpace, n - firstNonSpace, TokenKind::Comment);
            return true;
        }
        if (trimmed.startsWith(QLatin1Char(':'))) {
            addTok(tokens, firstNonSpace, n - firstNonSpace, TokenKind::Accent);
            return true;
        }
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('"')) {
                const int len = scanQuoted(line, i, QLatin1Char('"'), false);
                addTok(tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch == QLatin1Char('%') && i + 1 < n) {
                const int end = line.indexOf(QLatin1Char('%'), i + 1);
                if (end > i + 1) {
                    addTok(tokens, i, end - i + 1, TokenKind::Accent);
                    i = end + 1;
                    continue;
                }
            }
            if (isIdentStart(ch) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && isIdentPart(line.at(p))) ++p;
                if (batchKeywordsLower().contains(line.mid(i, p - i).toLower())) {
                    addTok(tokens, i, p - i, TokenKind::Keyword);
                }
                i = p;
                continue;
            }
            ++i;
        }
        return true;
    }
    case Language::Css: {
        while (i < n) {
            const QChar ch = line.at(i);
            if (i + 1 < n && ch == QLatin1Char('/') && line.at(i + 1) == QLatin1Char('*')) {
                const int end = line.indexOf(QLatin1String("*/"), i + 2);
                if (end < 0) {
                    addTok(tokens, i, n - i, TokenKind::Comment);
                    *state = LexState::InCBlockComment;
                    break;
                }
                addTok(tokens, i, (end + 2) - i, TokenKind::Comment);
                i = end + 2;
                continue;
            }
            if (i + 1 < n && ch == QLatin1Char('/') && line.at(i + 1) == QLatin1Char('/')) {
                addTok(tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, true);
                addTok(tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch == QLatin1Char('@') && i + 1 < n && isIdentStart(line.at(i + 1))) {
                int p = i + 2;
                while (p < n && (isIdentPart(line.at(p)) || line.at(p) == QLatin1Char('-'))) ++p;
                addTok(tokens, i, p - i, TokenKind::Keyword);
                i = p;
                continue;
            }
            if (ch == QLatin1Char('#') && i + 1 < n && line.at(i + 1).isLetterOrNumber()) {
                int p = i + 2;
                while (p < n && (line.at(p).isLetterOrNumber() || line.at(p) == QLatin1Char('-')
                                 || line.at(p) == QLatin1Char('_'))) ++p;
                addTok(tokens, i, p - i, TokenKind::Accent);
                i = p;
                continue;
            }
            if (ch.isDigit() && isWordBoundaryBefore(line, i)) {
                const int len = scanNumber(line, i);
                addTok(tokens, i, len, TokenKind::Number);
                i += len;
                continue;
            }
            if ((isIdentStart(ch) || ch == QLatin1Char('-')) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && (isIdentPart(line.at(p)) || line.at(p) == QLatin1Char('-'))) ++p;
                int colon = p;
                while (colon < n && line.at(colon).isSpace()) ++colon;
                if (colon < n && line.at(colon) == QLatin1Char(':')) {
                    addTok(tokens, i, p - i, TokenKind::Type);
                }
                i = p;
                continue;
            }
            ++i;
        }
        return true;
    }
    case Language::Dockerfile: {
        if (firstNonSpace < n && line.at(firstNonSpace) == QLatin1Char('#')) {
            addTok(tokens, firstNonSpace, n - firstNonSpace, TokenKind::Comment);
            return true;
        }
        if (i == 0 && firstNonSpace < n && isIdentStart(line.at(firstNonSpace))) {
            int p = firstNonSpace + 1;
            while (p < n && isIdentPart(line.at(p))) ++p;
            if (dockerDirectivesUpper().contains(line.mid(firstNonSpace, p - firstNonSpace).toUpper())) {
                addTok(tokens, firstNonSpace, p - firstNonSpace, TokenKind::Keyword);
                i = p;
            }
        }
        while (i < n) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('#') && (i == 0 || line.at(i - 1).isSpace())) {
                addTok(tokens, i, n - i, TokenKind::Comment);
                break;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                const int len = scanQuoted(line, i, ch, ch == QLatin1Char('"'));
                addTok(tokens, i, len, TokenKind::String);
                i += len;
                continue;
            }
            if (ch == QLatin1Char('$') && i + 1 < n) {
                int p = i + 1;
                if (line.at(p) == QLatin1Char('{')) {
                    const int end = line.indexOf(QLatin1Char('}'), p + 1);
                    p = end > p ? end + 1 : n;
                } else {
                    while (p < n && isIdentPart(line.at(p))) ++p;
                }
                addTok(tokens, i, p - i, TokenKind::Accent);
                i = p;
                continue;
            }
            ++i;
        }
        return true;
    }
    default:
        return false;
    }
}

} // namespace detail
} // namespace textlexer
