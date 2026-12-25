#ifndef TEXTWRAPLAYOUT_H
#define TEXTWRAPLAYOUT_H

#include <QPlainTextDocumentLayout>
#include <QTextBlock>
#include <QVector>

class QPlainTextEdit;
class QTextDocument;

class SyncedWrapLayout : public QPlainTextDocumentLayout {
public:
    explicit SyncedWrapLayout(QTextDocument* document);

    void setWrapSyncEnabled(bool enabled);
    bool isWrapSyncEnabled() const { return wrapSyncEnabled_; }
    void setExtraLines(const QVector<int>& extraLines, const QVector<int>& prefixVisualLines);

    QSizeF documentSize() const override;
    int visualLineForBlock(int blockNumber) const;
    int blockForVisualLine(int visualLine, int* subLineOut = nullptr) const;
    int extraLinesForBlock(int blockNumber) const;
    QRectF blockBoundingRect(const QTextBlock& block) const override;

private:
    QVector<int> extraLines_;
    QVector<int> prefixVisualLines_;
    int totalVisualLines_ = 0;
    bool wrapSyncEnabled_ = false;
};

namespace textwrap {

int wrappedLineCountForBlock(QPlainTextEdit* editor,
                             const QTextBlock& block,
                             qreal availableWidth,
                             qreal avgCharWidth);

void synchronizeWrappedPair(QPlainTextEdit* left,
                            QPlainTextEdit* right,
                            bool wrapEnabled);

int scrollValueForBlock(const QPlainTextEdit* editor, int targetBlock);

} // namespace textwrap

#endif // TEXTWRAPLAYOUT_H
