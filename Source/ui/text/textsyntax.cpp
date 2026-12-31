#include "textsyntax.h"
#include "apptheme_tokens.h"

#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextBlockUserData>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTimer>

namespace {

constexpr int kMaxHighlightLine = 8192;
constexpr int kPropagationChunk = 400;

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
    pendingStartBlock_ = -1;
    pendingResumeBlock_ = -1;
    setProperty("syntaxHighlightingEnabled", enabled_);
    rehighlight();
}

void TextSyntaxHighlighter::setFilePath(const QString& path)
{
    lastPath_ = path;
    const SyntaxLang next = languageOverride_.has_value() ? *languageOverride_ : detectLang(path);
    if (lang_ == next) return;
    lang_ = next;
    pendingStartBlock_ = -1;
    pendingResumeBlock_ = -1;
    setProperty("syntaxLanguage", langName(lang_));
    if (enabled_) {
        rehighlight();
    }
}

void TextSyntaxHighlighter::setLanguageOverride(std::optional<SyntaxLang> lang)
{
    languageOverride_ = lang;
    const SyntaxLang next = languageOverride_.has_value() ? *languageOverride_ : detectLang(lastPath_);
    if (lang_ == next) return;
    lang_ = next;
    pendingStartBlock_ = -1;
    pendingResumeBlock_ = -1;
    setProperty("syntaxLanguage", langName(lang_));
    if (enabled_) {
        rehighlight();
    }
}

void TextSyntaxHighlighter::setContentHint(const QString& content)
{
    if (languageOverride_.has_value() || !lastPath_.trimmed().isEmpty()) return;
    const SyntaxLang next = sniffLangFromContent(content);
    if (lang_ == next) return;
    lang_ = next;
    pendingStartBlock_ = -1;
    pendingResumeBlock_ = -1;
    setProperty("syntaxLanguage", langName(lang_));
    if (enabled_) {
        rehighlight();
    }
}

SyntaxLang TextSyntaxHighlighter::detectLang(const QString& path)
{
    return textlexer::detectLanguage(path);
}

SyntaxLang TextSyntaxHighlighter::sniffLangFromContent(const QString& content)
{
    const QString head = content.left(2048).trimmed();
    if (head.isEmpty()) return SyntaxLang::Plain;
    if (head.startsWith(QLatin1String("<?xml"), Qt::CaseInsensitive)
        || head.startsWith(QLatin1String("<!DOCTYPE"), Qt::CaseInsensitive)
        || head.startsWith(QLatin1String("<html"), Qt::CaseInsensitive)
        || head.startsWith(QLatin1String("<svg"), Qt::CaseInsensitive)) {
        return SyntaxLang::Xml;
    }
    if ((head.startsWith(QLatin1Char('{')) || head.startsWith(QLatin1Char('[')))
        && head.contains(QLatin1String("\":"))) {
        return SyntaxLang::Json;
    }
    if (head.startsWith(QLatin1String("#!/"))) {
        const QString firstLine = head.section(QLatin1Char('\n'), 0, 0).toLower();
        if (firstLine.contains(QLatin1String("python"))) return SyntaxLang::Python;
        if (firstLine.contains(QLatin1String("bash")) || firstLine.contains(QLatin1String("/sh"))) return SyntaxLang::Shell;
    }
    if (head.contains(QLatin1String("#include ")) || head.contains(QLatin1String("std::"))
        || head.contains(QLatin1String("int main("))) {
        return SyntaxLang::Cpp;
    }
    if (head.contains(QLatin1String("def ")) && head.contains(QLatin1String(":\n"))) {
        return SyntaxLang::Python;
    }
    if (head.contains(QLatin1String("function ")) || head.contains(QLatin1String("export default"))
        || (head.contains(QLatin1String("const ")) && head.contains(QLatin1String("=>")))) {
        return SyntaxLang::Js;
    }
    const QString upper = head.toUpper();
    if ((upper.startsWith(QLatin1String("SELECT ")) || upper.startsWith(QLatin1String("CREATE TABLE"))
         || upper.startsWith(QLatin1String("INSERT INTO")))
        && (upper.contains(QLatin1String(" FROM ")) || upper.contains(QLatin1String(" VALUES")))) {
        return SyntaxLang::Sql;
    }
    int yamlPairs = 0;
    const QStringList lines = head.split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 12); ++i) {
        const QString ln = lines.at(i).trimmed();
        if (ln.isEmpty() || ln.startsWith(QLatin1Char('#'))) continue;
        const int colon = ln.indexOf(QLatin1String(": "));
        if (colon > 0 && !ln.contains(QLatin1Char('{')) && !ln.contains(QLatin1Char(';'))) {
            ++yamlPairs;
        }
    }
    if (yamlPairs >= 2) return SyntaxLang::Yaml;
    return SyntaxLang::Plain;
}

QString TextSyntaxHighlighter::langName(SyntaxLang lang)
{
    return textlexer::languageName(lang);
}

QColor TextSyntaxHighlighter::keywordColor(bool dark)
{
    return apptheme::syntaxColors(dark).keyword;
}

QColor TextSyntaxHighlighter::typeColor(bool dark)
{
    return apptheme::syntaxColors(dark).type;
}

QColor TextSyntaxHighlighter::stringColor(bool dark)
{
    return apptheme::syntaxColors(dark).string;
}

QColor TextSyntaxHighlighter::numberColor(bool dark)
{
    return apptheme::syntaxColors(dark).number;
}

QColor TextSyntaxHighlighter::commentColor(bool dark)
{
    return apptheme::syntaxColors(dark).comment;
}

QColor TextSyntaxHighlighter::accentTokenColor(bool dark)
{
    return apptheme::syntaxColors(dark).accent;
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
    // Cap syntax highlighting on very large documents (> 4 MiB or > 60k lines) to keep scroll O(visible).
    if (const QTextDocument* doc = document()) {
        if (doc->characterCount() > 4 * 1024 * 1024 || doc->blockCount() > 60000) {
            return;
        }
    }
    if (value.isEmpty() || value.size() > kMaxHighlightLine) {
        textlexer::LexState outState = inState;
        if (value.size() > kMaxHighlightLine
            && inState == textlexer::LexState::InCBlockComment
            && value.contains(QLatin1String("*/"))) {
            outState = textlexer::LexState::Normal;
        }
        if (prevOutState != outState) {
            setCurrentBlockUserData(new SyntaxBlockData(outState));
            if (!propagating_) schedulePropagation(block.blockNumber() + 1);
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
        struct CachedSyntaxFormats {
            bool valid = false;
            QTextCharFormat kw, type, str, num, cmt, acc;
        };
        static CachedSyntaxFormats kFmts[2];
        const bool dark = apptheme::isDarkPalette(preview_);
        lastHighlightedDark_ = dark ? 1 : 0;
        CachedSyntaxFormats& cf = kFmts[dark ? 1 : 0];
        if (!cf.valid) {
            cf.kw = makeFmt(keywordColor(dark), true);
            cf.type = makeFmt(typeColor(dark));
            cf.str = makeFmt(stringColor(dark));
            cf.num = makeFmt(numberColor(dark));
            cf.cmt = makeFmt(commentColor(dark), false, true);
            cf.acc = makeFmt(accentTokenColor(dark), true);
            cf.valid = true;
        }
        const QTextCharFormat& kwFmt = cf.kw;
        const QTextCharFormat& typeFmt = cf.type;
        const QTextCharFormat& strFmt = cf.str;
        const QTextCharFormat& numFmt = cf.num;
        const QTextCharFormat& cmtFmt = cf.cmt;
        const QTextCharFormat& accFmt = cf.acc;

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
        schedulePropagation(block.blockNumber() + 1);
    }
}

void TextSyntaxHighlighter::schedulePropagation(int startBlock)
{
    if (startBlock < 0 || !document() || startBlock >= document()->blockCount()) return;
    if (pendingStartBlock_ < 0) {
        pendingStartBlock_ = startBlock;
    } else if (startBlock < pendingStartBlock_) {
        if (pendingResumeBlock_ < 0 || pendingStartBlock_ < pendingResumeBlock_) {
            pendingResumeBlock_ = pendingStartBlock_;
        }
        pendingStartBlock_ = startBlock;
    } else if (startBlock > pendingStartBlock_
               && (pendingResumeBlock_ < 0 || startBlock < pendingResumeBlock_)) {
        pendingResumeBlock_ = startBlock;
    }
    if (propagationScheduled_) return;
    propagationScheduled_ = true;
    QTimer::singleShot(0, this, [this]() { propagatePending(); });
}

void TextSyntaxHighlighter::propagatePending()
{
    propagationScheduled_ = false;
    if (!enabled_ || lang_ == SyntaxLang::Plain || !document() || pendingStartBlock_ < 0) {
        pendingStartBlock_ = -1;
        pendingResumeBlock_ = -1;
        return;
    }
    QTextBlock next = document()->findBlockByNumber(pendingStartBlock_);
    pendingStartBlock_ = -1;
    if (!next.isValid()) {
        if (pendingResumeBlock_ >= 0) {
            const int r = pendingResumeBlock_;
            pendingResumeBlock_ = -1;
            schedulePropagation(r);
        }
        return;
    }
    propagating_ = true;
    int processed = 0;
    while (next.isValid() && processed < kPropagationChunk) {
        if (next.blockNumber() == pendingResumeBlock_) pendingResumeBlock_ = -1;
        const textlexer::LexState beforeNext = blockOutState(next);
        rehighlightBlock(next);
        ++processed;
        if (blockOutState(next) == beforeNext) {
            propagating_ = false;
            if (pendingResumeBlock_ >= 0) {
                const int r = pendingResumeBlock_;
                pendingResumeBlock_ = -1;
                schedulePropagation(r);
            }
            return;
        }
        next = next.next();
    }
    propagating_ = false;
    if (next.isValid()) {
        schedulePropagation(next.blockNumber());
    } else if (pendingResumeBlock_ >= 0) {
        const int r = pendingResumeBlock_;
        pendingResumeBlock_ = -1;
        schedulePropagation(r);
    }
}

void TextSyntaxHighlighter::scheduleThemeRehighlight()
{
    if (!enabled_ || lang_ == SyntaxLang::Plain || !document() || document()->isEmpty()) {
        return;
    }
    const int wantDark = apptheme::isDarkPalette(preview_) ? 1 : 0;
    if (lastHighlightedDark_ == wantDark && themeChunkCursor_ < 0) {
        return;
    }
    if (themeRehighlightPending_) {
        return;
    }
    themeRehighlightPending_ = true;
    QTimer::singleShot(0, this, [this]() { runThemeRehighlight(); });
}

void TextSyntaxHighlighter::runThemeRehighlight()
{
    themeRehighlightPending_ = false;
    if (!enabled_ || lang_ == SyntaxLang::Plain || !document() || document()->isEmpty()) {
        return;
    }
    const int wantDark = apptheme::isDarkPalette(preview_) ? 1 : 0;
    if (lastHighlightedDark_ == wantDark && themeChunkCursor_ < 0) {
        return;
    }
    const int totalBlocks = document()->blockCount();
    constexpr int kSyncFullThreshold = 1200;
    if (totalBlocks <= kSyncFullThreshold) {
        themeChunkCursor_ = -1;
        themeVisibleStart_ = -1;
        themeVisibleEnd_ = -1;
        rehighlight();
        lastHighlightedDark_ = wantDark;
        return;
    }
    int visStart = 0;
    int visEnd = qMin(totalBlocks - 1, 160);
    if (preview_ && preview_->viewport()) {
        const QTextBlock topBlk = preview_->cursorForPosition(QPoint(0, 0)).block();
        const QTextBlock botBlk = preview_->cursorForPosition(
            QPoint(0, qMax(1, preview_->viewport()->height() - 1))).block();
        if (topBlk.isValid()) {
            visStart = qMax(0, topBlk.blockNumber() - 40);
        }
        if (botBlk.isValid()) {
            visEnd = qMin(totalBlocks - 1, qMax(visStart + 80, botBlk.blockNumber() + 60));
        }
    }
    propagating_ = true;
    QTextBlock blk = document()->findBlockByNumber(visStart);
    while (blk.isValid() && blk.blockNumber() <= visEnd) {
        rehighlightBlock(blk);
        blk = blk.next();
    }
    propagating_ = false;
    lastHighlightedDark_ = wantDark;
    themeVisibleStart_ = visStart;
    themeVisibleEnd_ = visEnd;
    themeChunkCursor_ = 0;
    if (!themeChunkScheduled_) {
        themeChunkScheduled_ = true;
        QTimer::singleShot(0, this, [this]() { processThemeChunk(); });
    }
}

void TextSyntaxHighlighter::processThemeChunk()
{
    themeChunkScheduled_ = false;
    if (!enabled_ || lang_ == SyntaxLang::Plain || !document() || themeChunkCursor_ < 0) {
        themeChunkCursor_ = -1;
        return;
    }
    const int totalBlocks = document()->blockCount();
    if (themeChunkCursor_ >= totalBlocks) {
        themeChunkCursor_ = -1;
        return;
    }
    if (themeChunkCursor_ >= themeVisibleStart_ && themeChunkCursor_ <= themeVisibleEnd_) {
        themeChunkCursor_ = themeVisibleEnd_ + 1;
        if (themeChunkCursor_ >= totalBlocks) {
            themeChunkCursor_ = -1;
            return;
        }
    }
    propagating_ = true;
    int processed = 0;
    QTextBlock blk = document()->findBlockByNumber(themeChunkCursor_);
    while (blk.isValid() && processed < kPropagationChunk) {
        const int num = blk.blockNumber();
        if (num >= themeVisibleStart_ && num <= themeVisibleEnd_) {
            blk = document()->findBlockByNumber(themeVisibleEnd_ + 1);
            continue;
        }
        rehighlightBlock(blk);
        ++processed;
        blk = blk.next();
    }
    propagating_ = false;
    if (blk.isValid()) {
        themeChunkCursor_ = blk.blockNumber();
        themeChunkScheduled_ = true;
        QTimer::singleShot(0, this, [this]() { processThemeChunk(); });
    } else {
        themeChunkCursor_ = -1;
    }
}
