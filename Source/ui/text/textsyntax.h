#ifndef TEXTSYNTAX_H
#define TEXTSYNTAX_H

#include "textlexer.h"

#include <QColor>
#include <QString>
#include <QSyntaxHighlighter>
#include <optional>

class QPlainTextEdit;

using SyntaxLang = textlexer::Language;

class TextSyntaxHighlighter : public QSyntaxHighlighter {
public:
    explicit TextSyntaxHighlighter(QPlainTextEdit* preview);

    void setHighlightingEnabled(bool enabled);
    bool isHighlightingEnabled() const { return enabled_; }
    void scheduleThemeRehighlight();

    void setFilePath(const QString& path);
    void setContentHint(const QString& content);
    void setLanguageOverride(std::optional<SyntaxLang> lang);
    std::optional<SyntaxLang> languageOverride() const { return languageOverride_; }
    SyntaxLang language() const { return lang_; }

    static SyntaxLang detectLang(const QString& path);
    static SyntaxLang sniffLangFromContent(const QString& content);
    static QString langName(SyntaxLang lang);
    static QColor keywordColor(bool dark);
    static QColor typeColor(bool dark);
    static QColor stringColor(bool dark);
    static QColor numberColor(bool dark);
    static QColor commentColor(bool dark);
    static QColor accentTokenColor(bool dark);

protected:
    void highlightBlock(const QString& value) override;

private:
    void schedulePropagation(int startBlock);
    void propagatePending();
    void runThemeRehighlight();
    void processThemeChunk();

    QPlainTextEdit* preview_;
    bool enabled_;
    SyntaxLang lang_;
    std::optional<SyntaxLang> languageOverride_;
    QString lastPath_;
    bool propagating_ = false;
    bool propagationScheduled_ = false;
    int pendingStartBlock_ = -1;
    int pendingResumeBlock_ = -1;
    int lastHighlightedDark_ = -1;
    bool themeRehighlightPending_ = false;
    bool themeChunkScheduled_ = false;
    int themeChunkCursor_ = -1;
    int themeVisibleStart_ = -1;
    int themeVisibleEnd_ = -1;
};

#endif // TEXTSYNTAX_H
