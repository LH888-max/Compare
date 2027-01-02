#ifndef BFC_TEXTDETAILBAR_H
#define BFC_TEXTDETAILBAR_H

#include "textcomparer.h"

#include <QString>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QScrollBar;
class QToolButton;

class TextDetailBar : public QWidget {
    Q_OBJECT

public:
    enum class Mode {
        CharAligned = 0,
        Utf8Hex = 1
    };

    explicit TextDetailBar(QWidget* parent = nullptr);

    void setMode(Mode mode);
    Mode mode() const;

    void clearDetails();
    void setLinePair(quint64 lineA,
                     quint64 lineB,
                     const QString& textA,
                     const QString& textB,
                     const textcompare::TextCompareOptions& options,
                     bool minorDiff,
                     int activeInlineIndex,
                     const QString& movedTag = QString());

    void refreshTheme();

    QPlainTextEdit* leftEditor() const;
    QPlainTextEdit* rightEditor() const;
    QScrollBar* horizontalScrollBar() const;
    QToolButton* alignModeButton() const;
    QToolButton* hexModeButton() const;
    QLabel* movedBadge() const;

signals:
    void modeChanged(TextDetailBar::Mode mode);

protected:
    void changeEvent(QEvent* event) override;

private:
    class RowEdit;

    void syncScrollRange();
    void syncHorizontalValue(int value);
    void scrollToColumn(int charCol);
    void updateRowMetrics();
    void applyHighlights(const QVector<bool>& diffA,
                         const QVector<bool>& gapA,
                         const QVector<bool>& diffB,
                         const QVector<bool>& gapB,
                         bool missingA,
                         bool missingB,
                         int activeSegmentStart,
                         int activeSegmentEnd);

    QWidget* rowA_ = nullptr;
    QWidget* rowB_ = nullptr;
    QLabel* movedBadge_ = nullptr;
    QLabel* leftBadge_ = nullptr;
    QLabel* rightBadge_ = nullptr;
    RowEdit* leftEdit_ = nullptr;
    RowEdit* rightEdit_ = nullptr;
    QScrollBar* hScroll_ = nullptr;
    QToolButton* alignBtn_ = nullptr;
    QToolButton* hexBtn_ = nullptr;

    Mode mode_ = Mode::CharAligned;
    bool syncingScroll_ = false;
    bool hasData_ = false;
    quint64 lastLineA_ = 0;
    quint64 lastLineB_ = 0;
    QString lastTextA_;
    QString lastTextB_;
    textcompare::TextCompareOptions lastOptions_;
    bool lastMinor_ = false;
    int lastActiveInlineIndex_ = -1;
    QString lastMovedTag_;
};

#endif // BFC_TEXTDETAILBAR_H
