#include "textlexer.h"
#include "textlexer_internal.h"

namespace textlexer {

using detail::addTok;
using detail::cmakeCommandsLower;
using detail::cmakeKeywordsUpper;
using detail::continueMultilineState;
using detail::cppKeywords;
using detail::cppTypes;
using detail::isIdentPart;
using detail::isIdentStart;
using detail::isWordBoundaryBefore;
using detail::jsKeywords;
using detail::jsTypes;
using detail::pascalKeywordsLower;
using detail::pascalTypesLower;
using detail::powerShellKeywordsLower;
using detail::pythonKeywords;
using detail::pythonTypes;
using detail::scanNumber;
using detail::scanQuoted;
using detail::shellKeywords;
using detail::sqlKeywordsUpper;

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
        break;
    default:
        detail::lexExtraLanguageLine(lang, line, i, firstNonSpace, &state, &tokens);
        break;
    }

    if (outState) *outState = state;
    return tokens;
}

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
