#ifndef BFC_TEXTLEXER_INTERNAL_H
#define BFC_TEXTLEXER_INTERNAL_H

#include "textlexer.h"

#include <QSet>
#include <QString>
#include <QVector>

namespace textlexer {
namespace detail {

inline bool isIdentStart(QChar ch)
{
    return ch.isLetter() || ch == QLatin1Char('_');
}

inline bool isIdentPart(QChar ch)
{
    return ch.isLetterOrNumber() || ch == QLatin1Char('_');
}

inline bool isWordBoundaryBefore(const QString& s, int pos)
{
    return pos <= 0 || !isIdentPart(s.at(pos - 1));
}

inline void addTok(QVector<Token>* out, int start, int length, TokenKind kind)
{
    if (start >= 0 && length > 0) {
        out->append(Token{start, length, kind});
    }
}

int scanNumber(const QString& line, int i);
int scanQuoted(const QString& line, int i, QChar quote, bool allowEscape);

const QSet<QString>& cppKeywords();
const QSet<QString>& cppTypes();
const QSet<QString>& jsKeywords();
const QSet<QString>& jsTypes();
const QSet<QString>& pythonKeywords();
const QSet<QString>& pythonTypes();
const QSet<QString>& sqlKeywordsUpper();
const QSet<QString>& pascalKeywordsLower();
const QSet<QString>& pascalTypesLower();
const QSet<QString>& shellKeywords();
const QSet<QString>& powerShellKeywordsLower();
const QSet<QString>& cmakeCommandsLower();
const QSet<QString>& cmakeKeywordsUpper();

bool continueMultilineState(const QString& line,
                            int* pos,
                            LexState* state,
                            QVector<Token>* tokens,
                            bool emitTokens);

bool lexExtraLanguageLine(Language lang,
                          const QString& line,
                          int i,
                          int firstNonSpace,
                          LexState* state,
                          QVector<Token>* tokens);

} // namespace detail
} // namespace textlexer

#endif // BFC_TEXTLEXER_INTERNAL_H
