#ifndef TEXTCOMPAREDIALOG_INTERNAL_H
#define TEXTCOMPAREDIALOG_INTERNAL_H

#include "textcomparedialog.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"
#include "textfindbar.h"
#include "textsyntax.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "workflowux.h"
#include "texteditdialog.h"
#include "texteditfile.h"
#include "textreport.h"
#include "printbus.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QBrush>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFocusEvent>
#include <QFormLayout>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeySequence>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QShortcut>
#include <QUuid>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QShowEvent>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QTabBar>
#include <QStyle>
#include <QTableView>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFormat>
#include <QTextOption>
#include <QSyntaxHighlighter>
#include <QTimer>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

class TextPreviewEdit;

class TextTitle : public QWidget {
public:
    explicit TextTitle(QWidget* parent)
        : QWidget(parent),
          iconLabel_(new QLabel(this)),
          titleLabel_(new QLabel(this)),
          minimizeButton_(new QToolButton(this)),
          maximizeButton_(new QToolButton(this)),
          closeButton_(new QToolButton(this)),
          dragging_(false)
    {
        setObjectName(QStringLiteral("textCustomTitleBar"));
        setFixedHeight(30);
        setAutoFillBackground(true);
        iconLabel_->setObjectName(QStringLiteral("textCustomTitleIcon"));
        titleLabel_->setObjectName(QStringLiteral("textCustomTitle"));
        minimizeButton_->setObjectName(QStringLiteral("textTitleMinimize"));
        maximizeButton_->setObjectName(QStringLiteral("textTitleMaximize"));
        closeButton_->setObjectName(QStringLiteral("textTitleClose"));
        iconLabel_->setFixedSize(24, 24);
        iconLabel_->setAlignment(Qt::AlignCenter);
        titleLabel_->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
        titleLabel_->setTextInteractionFlags(Qt::NoTextInteraction);
        for (QToolButton* button : {minimizeButton_, maximizeButton_, closeButton_}) {
            button->setProperty("titleButton", true);
            button->setFixedSize(46, 30);
            button->setFocusPolicy(Qt::TabFocus);
        }
        minimizeButton_->setText(QString::fromUtf8("─"));
        maximizeButton_->setText(QString::fromUtf8("□"));
        closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close));
        closeButton_->setIconSize(QSize(12, 12));
        closeButton_->setAccessibleName(QString::fromUtf8("关闭"));
        minimizeButton_->setToolTip(QString::fromUtf8("最小化"));
        maximizeButton_->setToolTip(QString::fromUtf8("最大化/还原"));
        closeButton_->setToolTip(QString::fromUtf8("关闭"));
        QHBoxLayout* layout = new QHBoxLayout(this);
        layout->setContentsMargins(4, 0, 0, 0);
        layout->setSpacing(0);
        layout->addWidget(iconLabel_);
        layout->addWidget(titleLabel_, 1);
        layout->addWidget(minimizeButton_);
        layout->addWidget(maximizeButton_);
        layout->addWidget(closeButton_);
        connect(minimizeButton_, &QToolButton::clicked, this, [this]() {
            if (window()) window()->showMinimized();
        });
        connect(maximizeButton_, &QToolButton::clicked, this, [this]() {
            if (!window()) return;
            window()->isMaximized() ? window()->showNormal()
                                    : window()->showMaximized();
            updateMaximizeButton();
        });
        connect(closeButton_, &QToolButton::clicked, this, [this]() {
            if (window()) window()->close();
        });
    }

    void setTitle(const QString& title)
    {
        titleLabel_->setText(title);
        titleLabel_->setToolTip(title);
    }

    void setIcon(const QIcon& icon)
    {
        iconLabel_->setPixmap(icon.pixmap(16, 16));
    }

    void updateMaximizeButton()
    {
        maximizeButton_->setText(window() && window()->isMaximized()
                                     ? QString::fromUtf8("❐")
                                     : QString::fromUtf8("□"));
    }

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && window()) {
            window()->isMaximized() ? window()->showNormal()
                                    : window()->showMaximized();
            updateMaximizeButton();
            event->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && window()) {
            dragging_ = true;
            dragOffset_ = event->globalPosition().toPoint()
                - window()->frameGeometry().topLeft();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (dragging_ && window() && !window()->isMaximized()) {
            window()->move(event->globalPosition().toPoint() - dragOffset_);
            event->accept();
            return;
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && dragging_) {
            dragging_ = false;
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

private:
    QLabel* iconLabel_;
    QLabel* titleLabel_;
    QToolButton* minimizeButton_;
    QToolButton* maximizeButton_;
    QToolButton* closeButton_;
    QPoint dragOffset_;
    bool dragging_;
};

class LineArea : public QWidget {
public:
    LineArea(TextPreviewEdit* editor, const QString& objectName);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    TextPreviewEdit* editor_;
};

class TextPreviewEdit : public QPlainTextEdit {
public:
    struct CopyMarker {
        int blockNumber;
        int differenceRow;
        bool enabled;
        QString toolTip;
    };

    TextPreviewEdit(const QString& lineNumberObjectName,
                    const QString& copyButtonObjectName,
                    Qt::ArrowType copyArrow,
                    QWidget* parent)
        : QPlainTextEdit(parent), lineNumberArea_(new LineArea(this,
                                                                        lineNumberObjectName)),
          copyButton_(new QToolButton(lineNumberArea_)),
          copyName_(copyButtonObjectName)
    {
        copyButton_->setObjectName(copyButtonObjectName);
        copyIcon_ = apptheme::icon(
            copyArrow == Qt::RightArrow ? apptheme::IconId::CopyRight : apptheme::IconId::CopyLeft);
        copyButton_->setIcon(copyIcon_);
        copyButton_->setIconSize(QSize(14, 14));
        copyButton_->setAutoRaise(true);
        copyButton_->setFixedSize(18, 18);
        copyButton_->setFocusPolicy(Qt::StrongFocus);
        copyButton_->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; border: 1px solid transparent; "
            "border-radius: 5px; padding: 0; }"
            "QToolButton:hover { background: rgba(37, 99, 235, 34); "
            "border-color: rgba(37, 99, 235, 115); }"
            "QToolButton:focus { border: 1px solid #2563EB; }"));
        copyButton_->setProperty("textDifferenceRow", -1);
        copyButton_->hide();
        connect(copyButton_, &QToolButton::clicked, this, [this]() {
            if (copyActivated_) {
                copyActivated_(copyButton_->property("textDifferenceRow").toInt());
            }
        });
        connect(this, &QPlainTextEdit::blockCountChanged,
                this, [this]() { setLineWidth(); });
        connect(this, &QPlainTextEdit::updateRequest,
                this, [this](const QRect& rect, int dy) {
            if (dy != 0) {
                lineNumberArea_->scroll(0, dy);
            } else {
                lineNumberArea_->update(0, rect.y(), lineNumberArea_->width(), rect.height());
            }
            if (rect.contains(viewport()->rect())) {
                setLineWidth();
            }
            placeCopy();
        });
        setLineWidth();
    }

    void setEmptySide(bool empty)
    {
        if (emptySide_ == empty) return;
        emptySide_ = empty;
        setProperty("emptySide", empty);
        viewport()->update();
    }

    int lineWidth() const
    {
        if (!lineNumbersVisible_) {
            return copyButton_->width() + 24;
        }
        quint64 maximumLine = static_cast<quint64>((std::max)(1, blockCount()));
        for (quint64 line : sourceLines_) {
            maximumLine = (std::max)(maximumLine, line);
        }
        int digits = 1;
        while (maximumLine >= 10) {
            maximumLine /= 10;
            ++digits;
        }
        return 48 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    }

    void setLineNumbers(bool visible)
    {
        if (lineNumbersVisible_ == visible) return;
        lineNumbersVisible_ = visible;
        lineNumberArea_->setProperty("lineNumbersVisible", visible);
        setLineWidth();
        const QRect contents = contentsRect();
        lineNumberArea_->setGeometry(QRect(contents.left(), contents.top(),
                                           lineWidth(), contents.height()));
        lineNumberArea_->update();
        placeCopy();
    }

    void setSourceLines(const QVector<quint64>& sourceLines)
    {
        sourceLines_ = sourceLines;
        setLineWidth();
        lineNumberArea_->update();
    }

    quint64 sourceLineAt(int blockNumber) const
    {
        if (blockNumber >= 0 && blockNumber < sourceLines_.size()) {
            return sourceLines_.at(blockNumber);
        }
        return static_cast<quint64>(blockNumber + 1);
    }

    void setBookmarks(const QMap<int, quint64>& bookmarks)
    {
        bookmarks_ = bookmarks;
        lineNumberArea_->update();
    }

    void setAlignLines(const QSet<quint64>& lines)
    {
        manualAlignmentLines_ = lines;
        lineNumberArea_->update();
    }

    quint64 maximumSourceLine() const
    {
        quint64 maximum = 0;
        for (quint64 line : sourceLines_) {
            maximum = (std::max)(maximum, line);
        }
        return maximum;
    }

    void setAlignHandler(
        const std::function<bool(quint64)>& handler)
    {
        manualAlignmentTargetActivated_ = handler;
    }

    void setVisibleBlocks(const QVector<bool>& visibleBlocks)
    {
        const int blockCount = document()->blockCount();
        foldedRunLengths_.fill(0, blockCount);
        QVector<bool> effectiveVisibility(blockCount, true);
        int runIndex = 0;
        while (runIndex < blockCount) {
            if (runIndex >= visibleBlocks.size() || visibleBlocks.at(runIndex)) {
                ++runIndex;
                continue;
            }
            const int runStart = runIndex;
            while (runIndex < blockCount && runIndex < visibleBlocks.size()
                   && !visibleBlocks.at(runIndex)) {
                ++runIndex;
            }
            foldedRunLengths_[runStart] = runIndex - runStart;
            for (int hidden = runStart + 1; hidden < runIndex; ++hidden) {
                effectiveVisibility[hidden] = false;
            }
        }

        QTextBlock block = document()->firstBlock();
        int index = 0;
        while (block.isValid()) {
            const bool visible = effectiveVisibility.value(index, true);
            block.setVisible(visible);
            block.setLineCount(visible ? 1 : 0);
            block.setUserState(foldedRunLengths_.value(index, 0) > 0
                                   ? foldedRunLengths_.at(index) : -1);
            block = block.next();
            ++index;
        }
        document()->markContentsDirty(0, document()->characterCount());
        viewport()->update();
        lineNumberArea_->update();
        placeCopy();
    }

    void setFoldHandler(const std::function<void(int)>& handler)
    {
        foldActivated_ = handler;
    }

    int foldedCount(int blockNumber) const
    {
        return foldedRunLengths_.value(blockNumber, 0);
    }

    bool expandFoldAt(int blockNumber)
    {
        const int count = foldedCount(blockNumber);
        if (count <= 0) return false;
        QTextBlock block = document()->findBlockByNumber(blockNumber);
        for (int index = 0; index < count && block.isValid(); ++index) {
            block.setVisible(true);
            block.setLineCount(1);
            block.setUserState(-1);
            block = block.next();
        }
        foldedRunLengths_[blockNumber] = 0;
        document()->markContentsDirty(0, document()->characterCount());
        viewport()->update();
        lineNumberArea_->update();
        placeCopy();
        return true;
    }

    void setCopyHandler(const std::function<void(int)>& handler)
    {
        copyActivated_ = handler;
    }

    void setFocusHandler(const std::function<void()>& handler)
    {
        focusActivated_ = handler;
    }

    void setCopyAction(int blockNumber,
                       bool enabled,
                       const QString& toolTip)
    {
        QVector<CopyMarker> markers;
        if (blockNumber >= 0) {
            CopyMarker marker;
            marker.blockNumber = blockNumber;
            marker.differenceRow = 0;
            marker.enabled = enabled;
            marker.toolTip = toolTip;
            markers.append(marker);
        }
        setCopyActions(markers);
    }

    void setCopyActions(const QVector<CopyMarker>& markers)
    {
        copyMarkers_ = markers;
        while (extraCopyButtons_.size() + 1 < copyMarkers_.size()) {
            QToolButton* button = new QToolButton(lineNumberArea_);
            button->setObjectName(copyName_ + QStringLiteral("_section%1")
                                      .arg(extraCopyButtons_.size() + 2));
            button->setIcon(copyIcon_);
            button->setIconSize(QSize(16, 16));
            button->setAutoRaise(true);
            button->setFixedSize(18, 18);
            button->setFocusPolicy(Qt::StrongFocus);
            button->setStyleSheet(copyButton_->styleSheet());
            button->setAccessibleName(copyAccessibleName_);
            button->setProperty("textDifferenceRow", -1);
            button->hide();
            connect(button, &QToolButton::clicked, this, [this, button]() {
                if (copyActivated_) {
                    copyActivated_(button->property("textDifferenceRow").toInt());
                }
            });
            extraCopyButtons_.append(button);
        }

        QList<QToolButton*> buttons;
        buttons.append(copyButton_);
        for (QToolButton* button : extraCopyButtons_) {
            buttons.append(button);
        }
        for (int i = 0; i < buttons.size(); ++i) {
            QToolButton* button = buttons.at(i);
            if (i >= copyMarkers_.size()) {
                button->setProperty("textDifferenceRow", -1);
                button->hide();
                continue;
            }
            const CopyMarker& marker = copyMarkers_.at(i);
            button->setEnabled(marker.enabled);
            button->setToolTip(marker.toolTip);
            button->setAccessibleDescription(marker.toolTip);
            button->setAccessibleName(copyAccessibleName_);
            button->setProperty("textDifferenceRow", marker.differenceRow);
        }
        placeCopy();
    }

    void setCopyName(const QString& name)
    {
        copyAccessibleName_ = name;
        copyButton_->setAccessibleName(name);
        for (QToolButton* button : extraCopyButtons_) {
            button->setAccessibleName(name);
        }
    }

    QToolButton* copyButton() const
    {
        return copyButton_;
    }

    void placeCopy()
    {
        QList<QToolButton*> buttons;
        buttons.append(copyButton_);
        for (QToolButton* button : extraCopyButtons_) {
            buttons.append(button);
        }
        for (int i = 0; i < buttons.size(); ++i) {
            QToolButton* button = buttons.at(i);
            if (i >= copyMarkers_.size()) {
                button->hide();
                continue;
            }
            const int blockNumber = copyMarkers_.at(i).blockNumber;
            if (blockNumber < 0) {
                button->hide();
                continue;
            }
            const int centerY = blockCenterY(blockNumber);
            if (centerY < 0 || centerY >= lineNumberArea_->height()) {
                button->hide();
                continue;
            }
            button->move(lineNumberArea_->width() - button->width() - 1,
                         centerY - button->height() / 2);
            button->show();
            button->raise();
        }
    }

    int blockCenterY(int blockNumber) const
    {
        const QTextBlock block = document()->findBlockByNumber(blockNumber);
        if (!block.isValid() || !block.isVisible()) {
            return -1;
        }
        const QTextCursor cursor(block);
        const QRect rect = cursorRect(cursor);
        return rect.center().y();
    }

    int blockTopY(int blockNumber) const
    {
        const QTextBlock block = document()->findBlockByNumber(blockNumber);
        if (!block.isValid() || !block.isVisible()) {
            return -1;
        }
        return qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    }

    int blockBottomY(int blockNumber) const
    {
        const QTextBlock block = document()->findBlockByNumber(blockNumber);
        if (!block.isValid() || !block.isVisible()) {
            return -1;
        }
        const int top = blockTopY(blockNumber);
        return top + qRound(blockBoundingRect(block).height());
    }

    void paintLineArea(QPaintEvent* event)
    {
        QPainter painter(lineNumberArea_);
        painter.fillRect(event->rect(), palette().color(QPalette::AlternateBase));
        painter.setPen(palette().color(QPalette::Mid));
        painter.drawLine(lineNumberArea_->width() - 1, event->rect().top(),
                         lineNumberArea_->width() - 1, event->rect().bottom());

        QTextBlock block = firstVisibleBlock();
        int blockNumber = block.blockNumber();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + qRound(blockBoundingRect(block).height());
        while (block.isValid() && top <= event->rect().bottom()) {
            if (block.isVisible() && bottom >= event->rect().top()) {
                if (lineNumbersVisible_
                    && foldedCount(blockNumber) == 0) {
                    const quint64 sourceLine = sourceLineAt(blockNumber);
                    painter.setPen(palette().color(QPalette::Text));
                    painter.drawText(18, top, lineNumberArea_->width() - 43,
                                     fontMetrics().height(), Qt::AlignRight,
                                     sourceLine == 0 ? QString() : QString::number(sourceLine));
                }
                const quint64 comparisonLine = static_cast<quint64>(blockNumber) + 1;
                int bookmarkNumber = -1;
                for (auto bookmark = bookmarks_.cbegin();
                     bookmark != bookmarks_.cend(); ++bookmark) {
                    if (bookmark.value() == comparisonLine) {
                        bookmarkNumber = bookmark.key();
                        break;
                    }
                }
                if (bookmarkNumber >= 0) {
                    const QRect markerRect(2, top + 1, 14,
                                           (std::max)(12, fontMetrics().height() - 2));
                    painter.setPen(QColor(91, 61, 143));
                    painter.setBrush(QColor(125, 91, 182));
                    painter.drawRoundedRect(markerRect, 2, 2);
                    painter.setPen(Qt::white);
                    painter.drawText(markerRect, Qt::AlignCenter,
                                     QString::number(bookmarkNumber));
                }
                if (manualAlignmentLines_.contains(sourceLineAt(blockNumber))) {
                    painter.fillRect(QRect(17, top + 2, 3,
                                           (std::max)(8, fontMetrics().height() - 4)),
                                     QColor(0, 137, 123));
                }
            }
            block = block.next();
            ++blockNumber;
            top = bottom;
            if (block.isValid()) {
                bottom = top + qRound(blockBoundingRect(block).height());
            }
        }
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPlainTextEdit::paintEvent(event);
        QPainter painter(viewport());
        if (emptySide_) {
            const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
            painter.save();
            painter.setClipRect(event->rect());
            painter.setPen(QColor(100, 116, 139, dark ? 42 : 34));
            const QRect r = viewport()->rect();
            for (int x = r.left() - r.height(); x < r.right(); x += 10) {
                painter.drawLine(x, r.bottom(), x + r.height(), r.top());
            }
            painter.restore();
            return;
        }
        QTextBlock block = firstVisibleBlock();
        int blockNumber = block.blockNumber();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + qRound(blockBoundingRect(block).height());
        while (block.isValid() && top <= event->rect().bottom()) {
            const int foldedLines = foldedCount(blockNumber);
            if (block.isVisible() && foldedLines > 0 && bottom >= event->rect().top()) {
                const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
                const apptheme::Tokens tk = apptheme::tokens(dark);
                const QRect rowRect(0, top, viewport()->width(), bottom - top);
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.fillRect(rowRect, tk.sunken);
                QPen linePen(tk.border, 1.0, Qt::DashLine);
                painter.setPen(linePen);
                painter.drawLine(rowRect.left(), rowRect.top(), rowRect.right(), rowRect.top());
                painter.drawLine(rowRect.left(), rowRect.bottom(), rowRect.right(), rowRect.bottom());

                QFont foldFont = painter.font();
                foldFont.setPixelSize(11);
                painter.setFont(foldFont);
                const QString label = QString::fromUtf8("↕ 展开 %1 行相同代码").arg(foldedLines);
                const int textWidth = painter.fontMetrics().horizontalAdvance(label);
                const int pillW = (std::min)(rowRect.width() - 16, textWidth + 22);
                const int pillH = (std::max)(14, rowRect.height() - 2);
                const QRect pillRect(rowRect.center().x() - pillW / 2,
                                     rowRect.center().y() - pillH / 2,
                                     pillW, pillH);
                painter.setPen(QPen(tk.borderStrong, 1.0));
                painter.setBrush(tk.elevated);
                painter.drawRoundedRect(pillRect, pillH / 2.0, pillH / 2.0);
                painter.setPen(tk.textSecondary);
                painter.drawText(pillRect, Qt::AlignCenter, label);
                painter.restore();
            }
            block = block.next();
            ++blockNumber;
            top = bottom;
            if (block.isValid()) {
                bottom = top + qRound(blockBoundingRect(block).height());
            }
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        const int blockNumber = cursorForPosition(event->position().toPoint()).blockNumber();
        if (event->button() == Qt::LeftButton
            && foldedCount(blockNumber) > 0) {
            if (foldActivated_) {
                foldActivated_(blockNumber);
            } else {
                expandFoldAt(blockNumber);
            }
            event->accept();
            return;
        }
        QPlainTextEdit::mousePressEvent(event);
        if (focusActivated_) focusActivated_();
        if (event->button() == Qt::LeftButton && manualAlignmentTargetActivated_) {
            const int targetBlock = textCursor().blockNumber();
            if (manualAlignmentTargetActivated_(sourceLineAt(targetBlock))) {
                event->accept();
            }
        }
    }

    void focusInEvent(QFocusEvent* event) override
    {
        QPlainTextEdit::focusInEvent(event);
        if (focusActivated_) focusActivated_();
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QPlainTextEdit::resizeEvent(event);
        setLineWidth();
        placeCopy();
    }

    void changeEvent(QEvent* event) override
    {
        QPlainTextEdit::changeEvent(event);
        if (event && (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)) {
            setLineWidth();
            placeCopy();
        }
    }

private:
    void setLineWidth()
    {
        const int w = lineWidth();
        setViewportMargins(w, 0, 0, 0);
        const QRect contents = contentsRect();
        lineNumberArea_->setGeometry(QRect(contents.left(), contents.top(),
                                           w, contents.height()));
    }

    LineArea* lineNumberArea_;
    QToolButton* copyButton_;
    QString copyName_;
    QString copyAccessibleName_;
    QIcon copyIcon_;
    QVector<QToolButton*> extraCopyButtons_;
    QVector<CopyMarker> copyMarkers_;
    QVector<quint64> sourceLines_;
    QVector<int> foldedRunLengths_;
    QMap<int, quint64> bookmarks_;
    QSet<quint64> manualAlignmentLines_;
    std::function<void(int)> foldActivated_;
    std::function<void(int)> copyActivated_;
    std::function<bool(quint64)> manualAlignmentTargetActivated_;
    std::function<void()> focusActivated_;
    bool lineNumbersVisible_ = true;
    bool emptySide_ = false;
};

inline LineArea::LineArea(TextPreviewEdit* editor,
                                       const QString& objectName)
    : QWidget(editor), editor_(editor)
{
    setObjectName(objectName);
    setAccessibleName(QString::fromUtf8("文本行号"));
    setProperty("lineNumbersVisible", true);
}

inline QSize LineArea::sizeHint() const
{
    return QSize(editor_->lineWidth(), 0);
}

inline void LineArea::paintEvent(QPaintEvent* event)
{
    editor_->paintLineArea(event);
}

class TextDiffGutter : public QWidget {
public:
    struct Section {
        int firstA;
        int lastA;
        int firstB;
        int lastB;
        int firstRow;
        int lastRow;
        bool minor;
    };

    TextDiffGutter(TextPreviewEdit* left, TextPreviewEdit* right, QWidget* parent)
        : QWidget(parent),
          left_(left),
          right_(right),
          copyRightBtn_(new QToolButton(this)),
          copyLeftBtn_(new QToolButton(this)),
          currentRow_(-1),
          hoveredSection_(-1),
          copyEnabled_(false)
    {
        setObjectName(QStringLiteral("textCenterGutter"));
        setAccessibleName(QString::fromUtf8("左右文本差异对应沟槽"));
        setFixedWidth(40);
        setMouseTracking(true);
        setProperty("hoveredSection", -1);

        const auto initCapsule = [this](QToolButton* btn, const QString& objName,
                                        apptheme::IconId iconId, const QString& tip,
                                        bool leftToRight) {
            btn->setObjectName(objName);
            btn->setIcon(apptheme::icon(iconId));
            btn->setIconSize(QSize(12, 12));
            btn->setFixedSize(17, 17);
            btn->setAutoRaise(true);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setToolTip(tip);
            btn->setAccessibleName(tip);
            btn->setStyleSheet(QStringLiteral(
                "QToolButton { background: rgba(148, 163, 184, 38); "
                "border: 1px solid rgba(148, 163, 184, 96); border-radius: 8px; padding: 0; }"
                "QToolButton:hover { background: rgba(37, 99, 235, 56); "
                "border-color: rgba(37, 99, 235, 160); }"));
            btn->hide();
            connect(btn, &QToolButton::clicked, this, [this, leftToRight]() {
                if (hoveredSection_ >= 0 && hoveredSection_ < sections_.size() && copyHandler_) {
                    copyHandler_(sections_.at(hoveredSection_).firstRow, leftToRight);
                }
            });
        };
        initCapsule(copyRightBtn_, QStringLiteral("textGutterCopyRight"),
                    apptheme::IconId::CopyRight,
                    QString::fromUtf8("将此差异段复制到右侧"), true);
        initCapsule(copyLeftBtn_, QStringLiteral("textGutterCopyLeft"),
                    apptheme::IconId::CopyLeft,
                    QString::fromUtf8("将此差异段复制到左侧"), false);
    }

    void setCopyHandler(const std::function<void(int, bool)>& handler)
    {
        copyHandler_ = handler;
    }

    void setCopyEnabled(bool enabled)
    {
        copyEnabled_ = enabled;
        placeHoverButtons();
    }

    void setHoveredSection(int index)
    {
        const int normalized = (index >= 0 && index < sections_.size()) ? index : -1;
        if (hoveredSection_ == normalized) return;
        hoveredSection_ = normalized;
        setProperty("hoveredSection", hoveredSection_);
        placeHoverButtons();
        update();
    }

    void setRows(const QVector<textcompare::TextDifference>& differences,
                 const QVector<int>& blocksA,
                 const QVector<int>& blocksB)
    {
        blocksA_ = blocksA;
        blocksB_ = blocksB;
        sections_.clear();
        const int count = (std::min)(differences.size(),
                                     (std::min)(blocksA_.size(), blocksB_.size()));
        for (int row = 0; row < count; ++row) {
            if (sections_.isEmpty()
                || blocksA_.value(row, -1) != sections_.last().lastA + 1
                || blocksB_.value(row, -1) != sections_.last().lastB + 1) {
                Section section;
                section.firstA = blocksA_.value(row, -1);
                section.lastA = section.firstA;
                section.firstB = blocksB_.value(row, -1);
                section.lastB = section.firstB;
                section.firstRow = row;
                section.lastRow = row;
                section.minor = differences.at(row).minor;
                sections_.append(section);
            } else {
                sections_.last().lastA = blocksA_.value(row, -1);
                sections_.last().lastB = blocksB_.value(row, -1);
                sections_.last().lastRow = row;
                if (!differences.at(row).minor) {
                    sections_.last().minor = false;
                }
            }
        }
        hoveredSection_ = -1;
        setProperty("hoveredSection", -1);
        setProperty("textDifferenceRowCount", count);
        setProperty("textDifferenceSectionCount", sections_.size());
        placeHoverButtons();
        update();
    }

    void setCurrentRow(int row)
    {
        currentRow_ = row;
        update();
    }

    void refreshLayout()
    {
        placeHoverButtons();
        update();
    }

protected:
    void mouseMoveEvent(QMouseEvent* event) override
    {
        setHoveredSection(sectionAtY(qRound(event->position().y())));
        QWidget::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        setHoveredSection(-1);
        QWidget::leaveEvent(event);
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        placeHoverButtons();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
        const apptheme::Tokens tk = apptheme::tokens(dark);
        painter.fillRect(rect(), tk.sunken);
        painter.setPen(tk.border);
        painter.drawLine(0, 0, 0, height());
        painter.drawLine(width() - 1, 0, width() - 1, height());

        painter.setRenderHint(QPainter::Antialiasing, true);
        const qreal xLeft = 1.5;
        const qreal xRight = static_cast<qreal>(width()) - 1.5;
        const qreal span = xRight - xLeft;
        const qreal cx1 = xLeft + span * 0.48;
        const qreal cx2 = xRight - span * 0.48;

        for (int i = 0; i < sections_.size(); ++i) {
            const Section& section = sections_.at(i);
            const int topA = left_->blockTopY(section.firstA);
            const int bottomA = left_->blockBottomY(section.lastA);
            const int topB = right_->blockTopY(section.firstB);
            const int bottomB = right_->blockBottomY(section.lastB);
            if ((bottomA < 0 && bottomB < 0) || (topA > height() && topB > height())) continue;
            if (topA < 0 || bottomA < 0 || topB < 0 || bottomB < 0) continue;

            const bool current = currentRow_ >= section.firstRow && currentRow_ <= section.lastRow;
            const bool hovered = (i == hoveredSection_);
            const QColor accent = apptheme::accentColor(dark);
            const QColor accentSoft = apptheme::accentSoftColor(dark);
            QColor stroke = current ? accent
                : (section.minor
                    ? (dark ? QColor(96, 165, 250) : QColor(59, 130, 246))
                    : (dark ? QColor(248, 113, 113) : QColor(225, 75, 92)));
            QColor fill = current ? accentSoft
                : (section.minor
                    ? (dark ? QColor(30, 58, 138) : QColor(219, 234, 254))
                    : (dark ? QColor(127, 29, 29) : QColor(252, 230, 230)));
            fill.setAlpha(current ? 175 : (hovered ? 165 : (dark ? 120 : 115)));

            QPainterPath ribbon;
            ribbon.moveTo(xLeft, topA);
            ribbon.cubicTo(cx1, topA, cx2, topB, xRight, topB);
            ribbon.lineTo(xRight, bottomB);
            ribbon.cubicTo(cx2, bottomB, cx1, bottomA, xLeft, bottomA);
            ribbon.closeSubpath();

            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawPath(ribbon);

            QPainterPath topEdge;
            topEdge.moveTo(xLeft, topA);
            topEdge.cubicTo(cx1, topA, cx2, topB, xRight, topB);
            QPainterPath bottomEdge;
            bottomEdge.moveTo(xLeft, bottomA);
            bottomEdge.cubicTo(cx1, bottomA, cx2, bottomB, xRight, bottomB);

            painter.setBrush(Qt::NoBrush);
            QColor edgeColor = stroke;
            edgeColor.setAlpha(current || hovered ? 230 : 155);
            painter.setPen(QPen(edgeColor, current || hovered ? 1.5 : 1.0));
            painter.drawPath(topEdge);
            painter.drawPath(bottomEdge);

            painter.setPen(Qt::NoPen);
            painter.setBrush(stroke);
            painter.drawRoundedRect(QRectF(0.5, topA, 2.5, (std::max)(2, bottomA - topA)), 1.0, 1.0);
            painter.drawRoundedRect(QRectF(width() - 3.0, topB, 2.5, (std::max)(2, bottomB - topB)), 1.0, 1.0);
        }
    }

private:
    int sectionAtY(int y) const
    {
        for (int i = 0; i < sections_.size(); ++i) {
            const Section& section = sections_.at(i);
            const int topA = left_->blockTopY(section.firstA);
            const int bottomA = left_->blockBottomY(section.lastA);
            const int topB = right_->blockTopY(section.firstB);
            const int bottomB = right_->blockBottomY(section.lastB);
            if (topA < 0 || bottomA < 0 || topB < 0 || bottomB < 0) continue;
            const int minTop = (std::min)(topA, topB) - 3;
            const int maxBottom = (std::max)(bottomA, bottomB) + 3;
            if (y >= minTop && y <= maxBottom) return i;
        }
        return -1;
    }

    void placeHoverButtons()
    {
        if (!copyEnabled_ || hoveredSection_ < 0 || hoveredSection_ >= sections_.size()) {
            copyRightBtn_->hide();
            copyLeftBtn_->hide();
            return;
        }
        const Section& section = sections_.at(hoveredSection_);
        const int topA = left_->blockTopY(section.firstA);
        const int bottomA = left_->blockBottomY(section.lastA);
        const int topB = right_->blockTopY(section.firstB);
        const int bottomB = right_->blockBottomY(section.lastB);
        if (topA < 0 || bottomA < 0 || topB < 0 || bottomB < 0) {
            copyRightBtn_->hide();
            copyLeftBtn_->hide();
            return;
        }
        const int midY = ((topA + bottomA) / 2 + (topB + bottomB) / 2) / 2;
        const int btnY = qBound(2, midY - copyRightBtn_->height() / 2,
                                (std::max)(2, height() - copyRightBtn_->height() - 2));
        copyRightBtn_->move(2, btnY);
        copyLeftBtn_->move(width() - copyLeftBtn_->width() - 2, btnY);
        copyRightBtn_->show();
        copyLeftBtn_->show();
        copyRightBtn_->raise();
        copyLeftBtn_->raise();
    }

    TextPreviewEdit* left_;
    TextPreviewEdit* right_;
    QToolButton* copyRightBtn_;
    QToolButton* copyLeftBtn_;
    QVector<int> blocksA_;
    QVector<int> blocksB_;
    QVector<Section> sections_;
    std::function<void(int, bool)> copyHandler_;
    int currentRow_;
    int hoveredSection_;
    bool copyEnabled_;
};


namespace textcomparedialog_detail {

inline int differenceSectionCount(const QVector<textcompare::TextDifference>& differences,
                           const QVector<int>& blocksA,
                           const QVector<int>& blocksB)
{
    if (differences.isEmpty()) return 0;
    int sections = 1;
    for (int index = 1; index < differences.size(); ++index) {
        if (blocksA.value(index, -1) != blocksA.value(index - 1, -1) + 1
            || blocksB.value(index, -1) != blocksB.value(index - 1, -1) + 1) {
            ++sections;
        }
    }
    return sections;
}

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

#ifdef Q_OS_WIN
inline void setDwmColor(QWidget* widget, DWORD attribute, COLORREF color)
{
    if (!widget) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFunction)(
        HWND, DWORD, LPCVOID, DWORD);
    HMODULE library = LoadLibraryW(L"dwmapi.dll");
    if (!library) return;
    DwmSetWindowAttributeFunction function =
        reinterpret_cast<DwmSetWindowAttributeFunction>(
            GetProcAddress(library, "DwmSetWindowAttribute"));
    if (function) {
        function(reinterpret_cast<HWND>(widget->winId()), attribute,
                 &color, sizeof(color));
    }
    FreeLibrary(library);
}

inline void applyCaption(QWidget* widget)
{
    setDwmColor(widget, 35, RGB(240, 240, 240));
    setDwmColor(widget, 36, RGB(0, 0, 0));
    setDwmColor(widget, 34, RGB(192, 192, 192));
}
#endif

inline QString lineText(quint64 line)
{
    return line == 0 ? text("-") : QString::number(line);
}

inline QString offsetText(quint64 line, quint64 offset)
{
    return line == 0
        ? text("-")
        : text("0x") + QString::number(offset, 16).toUpper();
}

inline QString textFileKind(const QFileInfo& info)
{
    const QString suffix = info.suffix().toLower();
    if (suffix == QStringLiteral("pas")
        || suffix == QStringLiteral("dpr")
        || suffix == QStringLiteral("dpk")) {
        return QStringLiteral("Pascal Source");
    }
    if (suffix == QStringLiteral("cpp")
        || suffix == QStringLiteral("cxx")
        || suffix == QStringLiteral("cc")
        || suffix == QStringLiteral("c")
        || suffix == QStringLiteral("h")
        || suffix == QStringLiteral("hpp")
        || suffix == QStringLiteral("hxx")) {
        return QStringLiteral("C++ Source");
    }
    if (suffix == QStringLiteral("json")) {
        return QStringLiteral("JSON");
    }
    if (suffix == QStringLiteral("xml")) {
        return QStringLiteral("XML");
    }
    if (suffix == QStringLiteral("csv")
        || suffix == QStringLiteral("tsv")) {
        return QStringLiteral("Delimited Text");
    }
    return QStringLiteral("Text");
}

inline QByteArray metadataSample(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return file.read(64 * 1024);
}

inline QString encodingText(const QByteArray& sample)
{
    textcodec::Encoding enc = textcodec::Encoding::Utf8;
    if (textcodec::detectEncoding(sample, &enc, nullptr, true)) {
        return textcodec::encodingName(enc);
    }
    return QStringLiteral("UTF-8");
}

inline QString lineEndingText(const QByteArray& sample)
{
    const QString decoded = textcodec::decodePreview(sample, true);
    bool hasCrLf = false;
    bool hasLf = false;
    bool hasCr = false;
    for (int i = 0; i < decoded.size(); ++i) {
        const QChar ch = decoded.at(i);
        if (ch == QLatin1Char('\r')) {
            if (i + 1 < decoded.size() && decoded.at(i + 1) == QLatin1Char('\n')) {
                hasCrLf = true;
                ++i;
            } else {
                hasCr = true;
            }
        } else if (ch == QLatin1Char('\n')) {
            hasLf = true;
        }
    }
    const int kinds = (hasCrLf ? 1 : 0) + (hasLf ? 1 : 0) + (hasCr ? 1 : 0);
    if (kinds > 1) return QStringLiteral("Mixed");
    if (hasCrLf) return QStringLiteral("PC");
    if (hasLf) return QStringLiteral("Unix");
    if (hasCr) return QStringLiteral("Mac");
    return QStringLiteral("No EOL");
}

inline QString bufferMetaText(const QString& content, bool fromClipboard)
{
    const int lines = content.isEmpty() ? 0 : content.count(QLatin1Char('\n')) + 1;
    const QString label = fromClipboard ? text("剪贴板") : text("内存文本");
    return text("%1 · %2 行 · %3 字符").arg(label).arg(lines).arg(content.size());
}

inline QString fileMetadataText(const QString& path)
{
    const QFileInfo info(path);
    if (path.trimmed().isEmpty()) {
        return text("未选择文件");
    }
    if (!info.exists()) {
        return text("文件不存在");
    }
    const QByteArray sample = metadataSample(path);
    return text("%1 · %2 字节 · %3 · %4 · %5")
        .arg(info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")))
        .arg(QLocale().toString(info.size()))
        .arg(textFileKind(info))
        .arg(encodingText(sample))
        .arg(lineEndingText(sample));
}

inline QString encodingCapsuleText(const QString& leftPath, const QString& rightPath)
{
    const QString leftEnc = (!leftPath.trimmed().isEmpty() && QFileInfo::exists(leftPath))
        ? encodingText(metadataSample(leftPath)) : QString();
    const QString rightEnc = (!rightPath.trimmed().isEmpty() && QFileInfo::exists(rightPath))
        ? encodingText(metadataSample(rightPath)) : QString();
    if (!leftEnc.isEmpty() && !rightEnc.isEmpty()) {
        return leftEnc == rightEnc ? leftEnc : (leftEnc + QStringLiteral(" / ") + rightEnc);
    }
    if (!leftEnc.isEmpty()) return leftEnc;
    if (!rightEnc.isEmpty()) return rightEnc;
    return QStringLiteral("UTF-8");
}

inline QStringList normalizedLines(const QString& value)
{
    QString normalized = value;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return normalized.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
}

inline QString boundedLineDetail(const QString& value)
{
    QString singleLine = value;
    singleLine.replace(QLatin1Char('\t'), QStringLiteral("    "));
    singleLine.replace(QLatin1Char('\r'), QLatin1Char(' '));
    singleLine.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return singleLine.size() <= 240
        ? singleLine
        : singleLine.left(239) + QChar(0x2026);
}

inline QString hexDetail(const QString& value)
{
    const QByteArray bytes = value.toUtf8();
    const int visibleBytes = (std::min)(static_cast<int>(bytes.size()), 48);
    QStringList hexBytes;
    hexBytes.reserve(visibleBytes);
    for (int i = 0; i < visibleBytes; ++i) {
        hexBytes.append(QStringLiteral("%1").arg(
            static_cast<unsigned char>(bytes.at(i)), 2, 16, QLatin1Char('0')).toUpper());
    }
    QString result = hexBytes.join(QLatin1Char(' '));
    if (bytes.size() > visibleBytes) {
        result += text(" …（另有 %1 字节）").arg(bytes.size() - visibleBytes);
    }
    return result;
}

struct AlignedTextPreview {
    QStringList displayA;
    QStringList displayB;
    QString textA;
    QString textB;
    QVector<quint64> linesA;
    QVector<quint64> linesB;
    QVector<int> differenceBlocksA;
    QVector<int> differenceBlocksB;
    bool valid = false;
};

inline AlignedTextPreview alignTextPreview(
    const QString& textA,
    const QString& textB,
    const QVector<textcompare::TextDifference>& differences)
{
    const QStringList sourceA = normalizedLines(textA);
    const QStringList sourceB = normalizedLines(textB);
    QStringList displayA;
    QStringList displayB;
    AlignedTextPreview result;
    int indexA = 0;
    int indexB = 0;

    const auto appendPair = [&](const QString& lineA,
                                quint64 sourceLineA,
                                const QString& lineB,
                                quint64 sourceLineB) {
        displayA.append(lineA);
        displayB.append(lineB);
        result.linesA.append(sourceLineA);
        result.linesB.append(sourceLineB);
    };

    for (const textcompare::TextDifference& difference : differences) {
        const quint64 lineA = difference.lineA != 0
            ? difference.lineA : difference.insertionLineA;
        const quint64 lineB = difference.lineB != 0
            ? difference.lineB : difference.insertionLineB;
        const int targetA = static_cast<int>(lineA == 0 ? indexA : lineA - 1);
        const int targetB = static_cast<int>(lineB == 0 ? indexB : lineB - 1);
        if (targetA < indexA || targetB < indexB
            || targetA > sourceA.size() || targetB > sourceB.size()) {
            return result;
        }
        while (indexA < targetA && indexB < targetB) {
            appendPair(sourceA.at(indexA), static_cast<quint64>(indexA + 1),
                       sourceB.at(indexB), static_cast<quint64>(indexB + 1));
            ++indexA;
            ++indexB;
        }
        while (indexA < targetA) {
            appendPair(sourceA.at(indexA), static_cast<quint64>(indexA + 1),
                       QString(), 0);
            ++indexA;
        }
        while (indexB < targetB) {
            appendPair(QString(), 0,
                       sourceB.at(indexB), static_cast<quint64>(indexB + 1));
            ++indexB;
        }

        const int displayBlock = displayA.size();
        if (difference.kind == textcompare::Modified) {
            if (indexA >= sourceA.size() || indexB >= sourceB.size()) return result;
            appendPair(sourceA.at(indexA), static_cast<quint64>(indexA + 1),
                       sourceB.at(indexB), static_cast<quint64>(indexB + 1));
            ++indexA;
            ++indexB;
        } else if (difference.kind == textcompare::LeftOnly) {
            if (indexA >= sourceA.size()) return result;
            appendPair(sourceA.at(indexA), static_cast<quint64>(indexA + 1), QString(), 0);
            ++indexA;
        } else {
            if (indexB >= sourceB.size()) return result;
            appendPair(QString(), 0, sourceB.at(indexB), static_cast<quint64>(indexB + 1));
            ++indexB;
        }
        result.differenceBlocksA.append(displayBlock);
        result.differenceBlocksB.append(displayBlock);
    }

    while (indexA < sourceA.size() || indexB < sourceB.size()) {
        const bool hasA = indexA < sourceA.size();
        const bool hasB = indexB < sourceB.size();
        appendPair(hasA ? sourceA.at(indexA) : QString(),
                   hasA ? static_cast<quint64>(indexA + 1) : 0,
                   hasB ? sourceB.at(indexB) : QString(),
                   hasB ? static_cast<quint64>(indexB + 1) : 0);
        if (hasA) ++indexA;
        if (hasB) ++indexB;
    }

    result.displayA = displayA;
    result.displayB = displayB;
    result.textA = result.displayA.join(QLatin1Char('\n'));
    result.textB = result.displayB.join(QLatin1Char('\n'));
    result.valid = result.linesA.size() == result.linesB.size()
        && result.differenceBlocksA.size() == differences.size();
    return result;
}

inline int sourceLineIndex(const QVector<quint64>& lines, quint64 sourceLine)
{
    return sourceLine == 0 ? -1 : lines.indexOf(sourceLine);
}

inline void addAlignGaps(AlignedTextPreview* preview,
                               bool leftSide,
                               int index,
                               int count)
{
    if (!preview || count <= 0 || index < 0) return;
    QStringList& display = leftSide ? preview->displayA : preview->displayB;
    QVector<quint64>& lines = leftSide ? preview->linesA : preview->linesB;
    QVector<int>& blocks = leftSide
        ? preview->differenceBlocksA : preview->differenceBlocksB;
    index = (std::min)(index, static_cast<int>(display.size()));
    for (int gap = 0; gap < count; ++gap) {
        display.insert(index, QString());
        lines.insert(index, 0);
    }
    for (int& block : blocks) {
        if (block >= index) block += count;
    }
}

inline bool applyManualAlignments(
    AlignedTextPreview* preview,
    const QVector<TextManualAlignment>& alignments)
{
    if (!preview || !preview->valid) return false;
    for (const TextManualAlignment& alignment : alignments) {
        if (alignment.kind == TextManualAlignment::AlignLines) {
            int startA = sourceLineIndex(preview->linesA, alignment.firstLineA);
            int startB = sourceLineIndex(preview->linesB, alignment.firstLineB);
            if (startA < 0 || startB < 0) return false;
            if (startA < startB) {
                addAlignGaps(preview, true, startA, startB - startA);
            } else if (startB < startA) {
                addAlignGaps(preview, false, startB, startA - startB);
            }

            const int endA = sourceLineIndex(preview->linesA, alignment.lastLineA);
            const int endB = sourceLineIndex(preview->linesB, alignment.lastLineB);
            if (endA < 0 || endB < 0) return false;
            const int resumeA = endA + 1;
            const int resumeB = endB + 1;
            if (resumeA < resumeB) {
                addAlignGaps(preview, true, resumeA, resumeB - resumeA);
            } else if (resumeB < resumeA) {
                addAlignGaps(preview, false, resumeB, resumeA - resumeB);
            }
            continue;
        }

        const bool isolateLeft = alignment.kind == TextManualAlignment::IsolateLeftLines;
        const QVector<quint64>& selectedLines = isolateLeft
            ? preview->linesA : preview->linesB;
        const quint64 firstLine = isolateLeft
            ? alignment.firstLineA : alignment.firstLineB;
        const quint64 lastLine = isolateLeft
            ? alignment.lastLineA : alignment.lastLineB;
        const int first = sourceLineIndex(selectedLines, firstLine);
        const int last = sourceLineIndex(selectedLines, lastLine);
        if (first < 0 || last < first) return false;
        const int span = last - first + 1;
        addAlignGaps(preview, !isolateLeft, first, span);
        addAlignGaps(preview, isolateLeft, last + 1, span);
    }

    while (preview->displayA.size() < preview->displayB.size()) {
        addAlignGaps(preview, true, preview->displayA.size(), 1);
    }
    while (preview->displayB.size() < preview->displayA.size()) {
        addAlignGaps(preview, false, preview->displayB.size(), 1);
    }
    preview->textA = preview->displayA.join(QLatin1Char('\n'));
    preview->textB = preview->displayB.join(QLatin1Char('\n'));
    return preview->linesA.size() == preview->linesB.size();
}

const quint64 kMaximumPreviewBytes = 64ull * 1024ull * 1024ull;
const int kAutoRecompareMax = 4 * 1024 * 1024;


} // namespace textcomparedialog_detail

class TextResultModel : public QAbstractTableModel {
public:
    TextResultModel(QVector<textcompare::TextDifference>* differences,
                    QObject* parent)
        : QAbstractTableModel(parent), differences_(differences)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : differences_->size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 7;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= differences_->size()
            || index.column() < 0 || index.column() >= 7) {
            return QVariant();
        }
        const textcompare::TextDifference& difference = differences_->at(index.row());
        if (role == Qt::UserRole) {
            return QVariant::fromValue<qulonglong>(difference.offsetA);
        }
        if (role == Qt::UserRole + 1) {
            return QVariant::fromValue<qulonglong>(difference.offsetB);
        }
        if (role == Qt::UserRole + 2) {
            return difference.lineA != 0;
        }
        if (role == Qt::UserRole + 3) {
            return difference.lineB != 0;
        }
        if (role != Qt::DisplayRole) {
            return QVariant();
        }
        switch (index.column()) {
        case 0:
            return difference.minor
                ? textcompare::differenceKindName(difference.kind) + textcomparedialog_detail::text("（次要）")
                : textcompare::differenceKindName(difference.kind);
        case 1:
            return textcomparedialog_detail::lineText(difference.lineA);
        case 2:
            return textcomparedialog_detail::lineText(difference.lineB);
        case 3:
            return textcomparedialog_detail::offsetText(difference.lineA, difference.offsetA);
        case 4:
            return textcomparedialog_detail::offsetText(difference.lineB, difference.offsetB);
        case 5:
            return difference.textA;
        case 6:
            return difference.textB;
        default:
            return QVariant();
        }
    }

    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant();
        }
        static const char* headers[] = {
            "类型", "A 行", "B 行", "A 偏移", "B 偏移", "左侧预览", "右侧预览"
        };
        return section >= 0 && section < 7 ? textcomparedialog_detail::text(headers[section]) : QVariant();
    }

    void setRows(const QVector<textcompare::TextDifference>& rows)
    {
        beginResetModel();
        *differences_ = rows;
        endResetModel();
    }

private:
    QVector<textcompare::TextDifference>* differences_;
};


#endif // TEXTCOMPAREDIALOG_INTERNAL_H
