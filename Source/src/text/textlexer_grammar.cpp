#include "textlexer.h"
#include "textlexer_internal.h"

#include <QSet>

namespace textlexer {

using detail::continueMultilineState;
using detail::isIdentPart;
using detail::isIdentStart;
using detail::isWordBoundaryBefore;
using detail::scanQuoted;

namespace {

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

} // namespace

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
            const bool stillIn = detail::continueMultilineState(line, &i, &curState, nullptr, false);
            out.append(line.mid(start, i - start));
            if (stillIn) {
                if (state) *state = curState;
                return out;
            }
        } else {
            if (detail::continueMultilineState(line, &i, &curState, nullptr, false)) {
                if (state) *state = curState;
                return out;
            }
        }
    }

    const bool allowSlash = (lang == Language::Cpp || lang == Language::Js
                             || lang == Language::Json || lang == Language::Pascal
                             || lang == Language::Rust || lang == Language::Go
                             || lang == Language::Java || lang == Language::CSharp
                             || lang == Language::Kotlin || lang == Language::Swift
                             || lang == Language::Css
                             || lang == Language::Plain || lang == Language::Markdown);
    const bool allowCBlock = (lang == Language::Cpp || lang == Language::Js
                              || lang == Language::Json || lang == Language::Sql
                              || lang == Language::Rust || lang == Language::Go
                              || lang == Language::Java || lang == Language::CSharp
                              || lang == Language::Kotlin || lang == Language::Swift
                              || lang == Language::Css
                              || lang == Language::Plain || lang == Language::Markdown);
    const bool allowHash = (lang == Language::Python || lang == Language::Yaml
                            || lang == Language::Shell || lang == Language::PowerShell
                            || lang == Language::CMake || lang == Language::Ini
                            || lang == Language::Toml || lang == Language::Ruby
                            || lang == Language::Dockerfile
                            || lang == Language::Plain || lang == Language::Markdown);
    const bool guardCPreproc = (lang == Language::Plain || lang == Language::Markdown);
    const bool allowSqlDash = (lang == Language::Sql || lang == Language::Lua
                               || lang == Language::Plain || lang == Language::Markdown);
    const bool strictSqlDash = (lang == Language::Sql || lang == Language::Lua);
    const bool allowXml = (lang == Language::Xml);
    const bool allowPascal = (lang == Language::Pascal);
    const bool allowPsBlock = (lang == Language::PowerShell);
    const bool allowCMakeBlock = (lang == Language::CMake || lang == Language::Lua);
    const bool allowIniSemi = (lang == Language::Ini);
    const bool allowTriplePy = (lang == Language::Python);
    const bool allowBacktick = (lang == Language::Js || lang == Language::Go);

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

        if (!allowXml) {
            if (allowTriplePy && (ch == QLatin1Char('"') || ch == QLatin1Char('\''))
                && i + 2 < n && line.at(i + 1) == ch && line.at(i + 2) == ch) {
                out.append(line.mid(i, 3));
                i += 3;
                curState = (ch == QLatin1Char('"'))
                    ? LexState::InTripleDoubleString : LexState::InTripleSingleString;
                const int start = i;
                const bool stillIn = detail::continueMultilineState(line, &i, &curState, nullptr, false);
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
                const bool stillIn = detail::continueMultilineState(line, &i, &curState, nullptr, false);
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

QVector<GrammarSpan> findIgnoredGrammarSpans(Language lang,
                                             const QString& line,
                                             unsigned int ignoreMask,
                                             LexState inState,
                                             LexState* outState)
{
    QVector<GrammarSpan> spans;
    const int n = line.size();
    if (ignoreMask == GrammarIgnoreNone || n == 0) {
        if (outState) *outState = inState;
        return spans;
    }

    const Language lexLang = (lang == Language::Plain) ? Language::Cpp : lang;
    LexState nextState = inState;
    const QVector<Token> tokens = lexLine(lexLang, line, inState, &nextState);
    if (outState) *outState = nextState;

    QVector<bool> covered(n, false);
    QVector<bool> ignored(n, false);

    if ((ignoreMask & GrammarIgnorePreprocessor) != 0u
        && (lang == Language::Cpp || lang == Language::Plain)) {
        int first = 0;
        while (first < n && (line.at(first) == QLatin1Char(' ') || line.at(first) == QLatin1Char('\t'))) {
            ++first;
        }
        if (first < n && line.at(first) == QLatin1Char('#') && isCPreprocessorHash(line, first)) {
            spans.append(GrammarSpan{ first, n - first });
            return spans;
        }
    }

    for (const Token& tok : tokens) {
        const int s = qMax(0, tok.start);
        const int e = qMin(n, tok.start + tok.length);
        for (int p = s; p < e; ++p) covered[p] = true;
        bool match = false;
        if (tok.kind == TokenKind::Comment && (ignoreMask & GrammarIgnoreComments)) match = true;
        else if (tok.kind == TokenKind::String && (ignoreMask & GrammarIgnoreStrings)) match = true;
        else if (tok.kind == TokenKind::Number && (ignoreMask & GrammarIgnoreNumbers)) match = true;
        else if (tok.kind == TokenKind::Accent && (ignoreMask & GrammarIgnorePreprocessor)) match = true;
        if (match) {
            for (int p = s; p < e; ++p) ignored[p] = true;
        }
    }

    if ((ignoreMask & GrammarIgnoreIdentifiers) != 0u) {
        int i = 0;
        while (i < n) {
            if (!covered[i] && isIdentStart(line.at(i)) && isWordBoundaryBefore(line, i)) {
                int p = i + 1;
                while (p < n && !covered[p] && isIdentPart(line.at(p))) ++p;
                for (int k = i; k < p; ++k) ignored[k] = true;
                i = p;
                continue;
            }
            ++i;
        }
    }

    int runStart = -1;
    for (int i = 0; i < n; ++i) {
        if (ignored[i]) {
            if (runStart < 0) runStart = i;
        } else if (runStart >= 0) {
            spans.append(GrammarSpan{ runStart, i - runStart });
            runStart = -1;
        }
    }
    if (runStart >= 0) {
        spans.append(GrammarSpan{ runStart, n - runStart });
    }
    return spans;
}

QString stripIgnoredGrammar(Language lang,
                            const QString& line,
                            unsigned int ignoreMask,
                            LexState* state)
{
    if (ignoreMask == GrammarIgnoreNone) return line;
    if (ignoreMask == GrammarIgnoreComments) {
        return stripComments(lang, line, state);
    }
    const LexState inState = state ? *state : LexState::Normal;
    LexState nextState = inState;
    QString work = line;
    if ((ignoreMask & GrammarIgnoreComments) != 0u) {
        work = stripComments(lang, work, &nextState);
        if (state) *state = nextState;
        const unsigned int restMask = ignoreMask & ~static_cast<unsigned int>(GrammarIgnoreComments);
        if (restMask == GrammarIgnoreNone || work.isEmpty()) return work;
        const QVector<GrammarSpan> spans = findIgnoredGrammarSpans(lang, work, restMask, LexState::Normal, nullptr);
        if (spans.isEmpty()) return work;
        QString out;
        out.reserve(work.size());
        int cursor = 0;
        for (const GrammarSpan& sp : spans) {
            if (sp.start > cursor) out.append(work.mid(cursor, sp.start - cursor));
            out.append(QChar(0x1F));
            cursor = sp.start + sp.length;
        }
        if (cursor < work.size()) out.append(work.mid(cursor));
        return out;
    }

    const QVector<GrammarSpan> spans = findIgnoredGrammarSpans(lang, work, ignoreMask, inState, &nextState);
    if (state) *state = nextState;
    if (spans.isEmpty()) return work;
    QString out;
    out.reserve(work.size());
    int cursor = 0;
    for (const GrammarSpan& sp : spans) {
        if (sp.start > cursor) out.append(work.mid(cursor, sp.start - cursor));
        out.append(QChar(0x1F));
        cursor = sp.start + sp.length;
    }
    if (cursor < work.size()) out.append(work.mid(cursor));
    return out;
}

} // namespace textlexer
