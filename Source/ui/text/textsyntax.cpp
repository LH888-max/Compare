#include "textsyntax.h"

#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextBlockUserData>
#include <QTextCharFormat>

namespace {

constexpr int kMaxHighlightLine = 8192;

struct SyntaxBlockData : public QTextBlockUserData {
    textlexer::LexState outState = textlexer::LexState::Normal;
    explicit SyntaxBlockData(textlexer::LexState state) : outState(state) {}
};

textlexer::LexState blockOutState(const QTextBlock& block)
{
    if (!block.isValid()) return textlexer::LexState::Normal;
    if (const auto* data = dynamic_cast<const SyntaxBlockData*>(block.userData())) {
        return data->outState;
    }
    return textlexer::LexState::Normal;
}

QTextCharFormat makeFmt(const QColor& color, bool bold = false, bool italic = false)
{
    QTextCharFormat fmt;
    fmt.setForeground(color);
    if (bold) fmt.setFontWeight(QFont::Bold);
    if (italic) fmt.setFontItalic(true);
    return fmt;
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
    return textlexer::detectLanguage(path);
}

QString TextSyntaxHighlighter::langName(SyntaxLang lang)
{
    return textlexer::languageName(lang);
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
    const QTextBlock block = currentBlock();
    const textlexer::LexState inState = blockOutState(block.previous());
    const textlexer::LexState prevOutState = blockOutState(block);

    if (!enabled_ || lang_ == SyntaxLang::Plain) {
        if (prevOutState != textlexer::LexState::Normal) {
            setCurrentBlockUserData(new SyntaxBlockData(textlexer::LexState::Normal));
        }
        return;
    }
    if (value.isEmpty() || value.size() > kMaxHighlightLine) {
        if (prevOutState != inState) {
            setCurrentBlockUserData(new SyntaxBlockData(inState));
        }
        return;
    }

    textlexer::LexState outState = textlexer::LexState::Normal;
    const QVector<textlexer::Token> tokens = textlexer::lexLine(lang_, value, inState, &outState);
    const bool stateChanged = (outState != prevOutState);
    if (stateChanged || outState != textlexer::LexState::Normal) {
        setCurrentBlockUserData(new SyntaxBlockData(outState));
    }

    if (!tokens.isEmpty()) {
        const bool dark = preview_ && preview_->palette().color(QPalette::Base).lightnessF() < 0.5;
        const QTextCharFormat kwFmt = makeFmt(keywordColor(dark), true);
        const QTextCharFormat typeFmt = makeFmt(typeColor(dark));
        const QTextCharFormat strFmt = makeFmt(stringColor(dark));
        const QTextCharFormat numFmt = makeFmt(numberColor(dark));
        const QTextCharFormat cmtFmt = makeFmt(commentColor(dark), false, true);
        const QTextCharFormat accFmt = makeFmt(accentTokenColor(dark), true);

        for (const textlexer::Token& tok : tokens) {
            switch (tok.kind) {
            case textlexer::TokenKind::Keyword: setFormat(tok.start, tok.length, kwFmt); break;
            case textlexer::TokenKind::Type: setFormat(tok.start, tok.length, typeFmt); break;
            case textlexer::TokenKind::String: setFormat(tok.start, tok.length, strFmt); break;
            case textlexer::TokenKind::Number: setFormat(tok.start, tok.length, numFmt); break;
            case textlexer::TokenKind::Comment: setFormat(tok.start, tok.length, cmtFmt); break;
            case textlexer::TokenKind::Accent: setFormat(tok.start, tok.length, accFmt); break;
            }
        }
    }

    if (stateChanged && !propagating_) {
        propagating_ = true;
        QTextBlock next = block.next();
        while (next.isValid()) {
            const textlexer::LexState beforeNext = blockOutState(next);
            rehighlightBlock(next);
            if (blockOutState(next) == beforeNext) break;
            next = next.next();
        }
        propagating_ = false;
    }
}
