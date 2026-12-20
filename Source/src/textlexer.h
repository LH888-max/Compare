#ifndef TEXTLEXER_H
#define TEXTLEXER_H

#include <QString>
#include <QVector>

namespace textlexer {

enum class Language {
    Plain = 0,
    Cpp,
    Js,
    Python,
    Json,
    Xml,
    Markdown,
    Ini,
    Pascal,
    Sql,
    Yaml,
    Shell,
    PowerShell,
    CMake,
    Rust,
    Go,
    Java,
    CSharp,
    Kotlin,
    Swift,
    Toml,
    Lua,
    Ruby,
    Batch,
    Css,
    Dockerfile
};

enum class LexState : int {
    Normal = 0,
    InCBlockComment = 1,
    InXmlComment = 2,
    InPascalBraceComment = 3,
    InPascalParenComment = 4,
    InPowerShellBlockComment = 5,
    InTripleDoubleString = 6,
    InTripleSingleString = 7,
    InBacktickString = 8,
    InCMakeBracketComment = 9
};

enum class TokenKind {
    Keyword,
    Type,
    String,
    Number,
    Comment,
    Accent
};

struct Token {
    int start = 0;
    int length = 0;
    TokenKind kind = TokenKind::Keyword;
};

Language detectLanguage(const QString& path);
QString languageName(Language lang);

QVector<Token> lexLine(Language lang,
                       const QString& line,
                       LexState inState = LexState::Normal,
                       LexState* outState = nullptr);

enum GrammarIgnoreFlags : unsigned int {
    GrammarIgnoreNone = 0u,
    GrammarIgnoreComments = 1u << 0,
    GrammarIgnoreStrings = 1u << 1,
    GrammarIgnoreNumbers = 1u << 2,
    GrammarIgnoreIdentifiers = 1u << 3,
    GrammarIgnorePreprocessor = 1u << 4
};

struct GrammarSpan {
    int start = 0;
    int length = 0;
};

QString stripComments(Language lang,
                      const QString& line,
                      LexState* state);

QString stripIgnoredGrammar(Language lang,
                            const QString& line,
                            unsigned int ignoreMask,
                            LexState* state);

QVector<GrammarSpan> findIgnoredGrammarSpans(Language lang,
                                             const QString& line,
                                             unsigned int ignoreMask,
                                             LexState inState = LexState::Normal,
                                             LexState* outState = nullptr);

} // namespace textlexer

#endif // TEXTLEXER_H
