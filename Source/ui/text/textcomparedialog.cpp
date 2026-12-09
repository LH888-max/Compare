#include "textcomparedialog.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"
#include "textfindbar.h"
#include "textsyntax.h"

#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "textcomparethread.h"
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

LineArea::LineArea(TextPreviewEdit* editor,
                                       const QString& objectName)
    : QWidget(editor), editor_(editor)
{
    setObjectName(objectName);
    setAccessibleName(QString::fromUtf8("文本行号"));
    setProperty("lineNumbersVisible", true);
}

QSize LineArea::sizeHint() const
{
    return QSize(editor_->lineWidth(), 0);
}

void LineArea::paintEvent(QPaintEvent* event)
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

namespace {

int differenceSectionCount(const QVector<textcompare::TextDifference>& differences,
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

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

#ifdef Q_OS_WIN
void setDwmColor(QWidget* widget, DWORD attribute, COLORREF color)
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

void applyCaption(QWidget* widget)
{
    setDwmColor(widget, 35, RGB(240, 240, 240));
    setDwmColor(widget, 36, RGB(0, 0, 0));
    setDwmColor(widget, 34, RGB(192, 192, 192));
}
#endif

QString lineText(quint64 line)
{
    return line == 0 ? text("-") : QString::number(line);
}

QString offsetText(quint64 line, quint64 offset)
{
    return line == 0
        ? text("-")
        : text("0x") + QString::number(offset, 16).toUpper();
}

QString textFileKind(const QFileInfo& info)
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

QByteArray metadataSample(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return file.read(64 * 1024);
}

QString encodingText(const QByteArray& sample)
{
    textcodec::Encoding enc = textcodec::Encoding::Utf8;
    if (textcodec::detectEncoding(sample, &enc, nullptr, true)) {
        return textcodec::encodingName(enc);
    }
    return QStringLiteral("UTF-8");
}

QString lineEndingText(const QByteArray& sample)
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

QString bufferMetaText(const QString& content, bool fromClipboard)
{
    const int lines = content.isEmpty() ? 0 : content.count(QLatin1Char('\n')) + 1;
    const QString label = fromClipboard ? text("剪贴板") : text("内存文本");
    return text("%1 · %2 行 · %3 字符").arg(label).arg(lines).arg(content.size());
}

QString fileMetadataText(const QString& path)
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

QString encodingCapsuleText(const QString& leftPath, const QString& rightPath)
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

QStringList normalizedLines(const QString& value)
{
    QString normalized = value;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return normalized.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
}

QString boundedLineDetail(const QString& value)
{
    QString singleLine = value;
    singleLine.replace(QLatin1Char('\t'), QStringLiteral("    "));
    singleLine.replace(QLatin1Char('\r'), QLatin1Char(' '));
    singleLine.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return singleLine.size() <= 240
        ? singleLine
        : singleLine.left(239) + QChar(0x2026);
}

QString hexDetail(const QString& value)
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

AlignedTextPreview alignTextPreview(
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

int sourceLineIndex(const QVector<quint64>& lines, quint64 sourceLine)
{
    return sourceLine == 0 ? -1 : lines.indexOf(sourceLine);
}

void addAlignGaps(AlignedTextPreview* preview,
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

bool applyManualAlignments(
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

} // namespace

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
                ? textcompare::differenceKindName(difference.kind) + text("（次要）")
                : textcompare::differenceKindName(difference.kind);
        case 1:
            return lineText(difference.lineA);
        case 2:
            return lineText(difference.lineB);
        case 3:
            return offsetText(difference.lineA, difference.offsetA);
        case 4:
            return offsetText(difference.lineB, difference.offsetB);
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
        return section >= 0 && section < 7 ? text(headers[section]) : QVariant();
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

bool TextCompareDialog::canRecompare() const
{
    return recompareAction_ && recompareAction_->isEnabled();
}

bool TextCompareDialog::isComparisonRunning() const
{
    return thread_ != 0;
}

comparetask::TaskState TextCompareDialog::taskState() const
{
    return taskState_;
}

void TextCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
    statusLabel_->setToolTip(message);
    statusLabel_->setAccessibleDescription(message);
}

void TextCompareDialog::dropFiles(const QStringList& paths, QWidget* target, const QPointF& position)
{
    if (paths.isEmpty() || paths.size() > 2) return;
    const bool pair = paths.size() == 2;
    if (QFileInfo(paths.first()).isDir() || QFileInfo(paths.last()).isDir()) {
        setDropStatus(pair && QFileInfo(paths.first()).isDir() != QFileInfo(paths.last()).isDir()
            ? text("拖放的两个项目必须同为文件或同为文件夹。")
            : text("文本比较只接收文件，不能用文件夹替换文本输入。"));
        return;
    }
    if (inlineEditing_) {
        setDropStatus(text("当前处于文本编辑模式，不能替换输入。请保存或放弃编辑，或在新会话中打开文件。"));
        return;
    }
    bool right = !inputPath(false).isEmpty() && inputPath(true).isEmpty();
    if (!pair && target) {
        bool resolvedByProperty = false;
        QWidget* hit = target->childAt(position.toPoint());
        if (!hit) hit = target;
        if (isAncestorOf(hit)) {
            for (; hit && hit != this; hit = hit->parentWidget()) {
                const QVariant side = hit->property("textDropRight");
                if (side.isValid()) {
                    right = side.toBool();
                    resolvedByProperty = true;
                    break;
                }
            }
        }
        if (!resolvedByProperty && position.x() >= 0 && position.y() >= 0) {
            const QPoint globalPos = target->mapToGlobal(position.toPoint());
            if (const auto resolved = workflowux::resolveDropSide(
                    this, globalPos,
                    {leftEdit_, leftButton_, leftPreview_},
                    {rightEdit_, rightButton_, rightPreview_})) {
                right = *resolved;
            }
        }
    }
    for (qsizetype index = 0; index < paths.size(); ++index) {
        const bool side = pair ? index == 1 : right;
        setInputPath(side, paths.at(index));
        setInputOrigin(side, texttask::TextInputOrigin::FileDrop);
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

QString TextCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->currentText().trimmed();
}

void TextCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    (rightSide ? rightEdit_ : leftEdit_)->setCurrentText(path);
}

void TextCompareDialog::setInputOrigin(bool rightSide,
                                        texttask::TextInputOrigin origin)
{
    if (rightSide) {
        rightInputOrigin_ = origin;
    } else {
        leftInputOrigin_ = origin;
    }
    emit sessionStateChanged();
}

void TextCompareDialog::setSessionOrigin(texttask::TextSessionOrigin origin)
{
    sessionOrigin_ = origin;
    emit sessionStateChanged();
}

void TextCompareDialog::setSession(const QString& sessionId)
{
    taskSessionId_ = sessionId;
}

textcompare::TextCompareOptions TextCompareDialog::currentOptions() const
{
    textcompare::TextCompareOptions options;
    options.ignoreWhitespace = ignoreWhitespaceCheck_->isChecked();
    options.ignoreLeadWs = ignoreLeadWsCheck_->isChecked();
    options.ignoreInnerWs = ignoreInnerWsCheck_->isChecked();
    options.ignoreTrailWs = ignoreTrailWsCheck_->isChecked();
    options.ignoreCase = ignoreCaseCheck_->isChecked();
    options.compareEol = compareEolCheck_->isChecked();
    options.ignoreComments = ignoreCommentsCheck_->isChecked();
    options.orphansImportant = orphansImportantCheck_->isChecked();
    options.hideMinor = minorDifferencesButton_->isChecked();
    const QString rawRegex = ignoreRegexEdit_->text().trimmed();
    if (!rawRegex.isEmpty()) {
        for (const QString& part : rawRegex.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty()) options.ignorePatterns.append(trimmed);
        }
    }
    const QString rawRep = replacementRulesEdit_->text().trimmed();
    if (!rawRep.isEmpty()) {
        for (const QString& part : rawRep.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty()) options.replacementRules.append(trimmed);
        }
    }
    options.detectMovedBlocks = detectMovedCheck_->isChecked();
    options.structuredFormat = static_cast<textcompare::StructuredFormat>(
        structuredFormatCombo_->currentData().toInt());
    options.alignMode = static_cast<textcompare::AlignMode>(
        alignModeCombo_->currentData().toInt());
    options.skewTolerance = skewSpin_->value();
    options.useCloseness = closenessCheck_->isChecked();
    options.neverAlignDiffs = neverAlignCheck_->isChecked();
    options.maxDifferences = static_cast<quint64>(maxDifferencesSpin_->value());
    options.stopAfterMaxDifferences = stopAtMaxCheck_->isChecked();
    options.lookaheadLines = comparedOptions_.lookaheadLines;
    options.maxSegmentBytes = comparedOptions_.maxSegmentBytes;
    return options;
}

texttask::TextSessionState TextCompareDialog::sessionState() const
{
    texttask::TextSessionState state;
    state.leftPath = inputPath(false);
    state.rightPath = inputPath(true);
    state.options = currentOptions();
    state.bookmarks = textBookmarks();
    state.dirty = hasUnsavedChanges();
    state.generation = taskGeneration_;
    state.leftInputOrigin = leftInputOrigin_;
    state.rightInputOrigin = rightInputOrigin_;
    state.sessionOrigin = sessionOrigin_;
    return state;
}

QJsonObject TextCompareDialog::workflowSessionState() const
{
    const auto originName = [](texttask::TextInputOrigin origin) {
        switch (origin) {
        case texttask::TextInputOrigin::DirectPage:
            return QStringLiteral("direct-page");
        case texttask::TextInputOrigin::FileDrop:
            return QStringLiteral("file-drop");
        case texttask::TextInputOrigin::Unknown:
            break;
        }
        return QStringLiteral("unknown");
    };
    const texttask::TextSessionState s = sessionState();
    QJsonObject state;
    state.insert(QStringLiteral("textLeftPath"), s.leftPath);
    state.insert(QStringLiteral("textRightPath"), s.rightPath);
    state.insert(QStringLiteral("textIgnoreWhitespace"), s.options.ignoreWhitespace);
    state.insert(QStringLiteral("textIgnoreLeadWs"), s.options.ignoreLeadWs);
    state.insert(QStringLiteral("textIgnoreInnerWs"), s.options.ignoreInnerWs);
    state.insert(QStringLiteral("textIgnoreTrailWs"), s.options.ignoreTrailWs);
    state.insert(QStringLiteral("textIgnoreCase"), s.options.ignoreCase);
    state.insert(QStringLiteral("textCompareEol"), s.options.compareEol);
    state.insert(QStringLiteral("textIgnoreComments"), s.options.ignoreComments);
    state.insert(QStringLiteral("textOrphansImportant"), s.options.orphansImportant);
    state.insert(QStringLiteral("textHideMinor"), s.options.hideMinor);
    state.insert(QStringLiteral("textIgnoreRegex"), s.options.ignorePatterns.join(QStringLiteral("; ")));
    state.insert(QStringLiteral("textReplacementRules"), s.options.replacementRules.join(QStringLiteral("; ")));
    state.insert(QStringLiteral("textDetectMovedBlocks"), s.options.detectMovedBlocks);
    state.insert(QStringLiteral("textAlignMode"), textcompare::alignModeKey(s.options.alignMode));
    state.insert(QStringLiteral("textStructuredFormat"),
                 textcompare::structuredFormatKey(s.options.structuredFormat));
    state.insert(QStringLiteral("textSkewTolerance"), s.options.skewTolerance);
    state.insert(QStringLiteral("textUseCloseness"), s.options.useCloseness);
    state.insert(QStringLiteral("textNeverAlignDiffs"), s.options.neverAlignDiffs);
    state.insert(QStringLiteral("textMaxDifferences"), static_cast<int>(s.options.maxDifferences));
    state.insert(QStringLiteral("textStopAtMaxDifferences"), s.options.stopAfterMaxDifferences);
    QJsonArray bookmarks;
    for (const QPair<int, quint64>& bm : s.bookmarks) {
        QJsonObject obj;
        obj.insert(QStringLiteral("number"), bm.first);
        obj.insert(QStringLiteral("line"), QString::number(bm.second));
        bookmarks.append(obj);
    }
    state.insert(QStringLiteral("textBookmarks"), bookmarks);
    state.insert(QStringLiteral("textLeftInputOrigin"), originName(s.leftInputOrigin));
    state.insert(QStringLiteral("textRightInputOrigin"), originName(s.rightInputOrigin));
    return state;
}

bool TextCompareDialog::restoreWorkflowSessionState(const QJsonObject& state, QString* error)
{
    const auto parseOrigin = [](const QJsonValue& value, texttask::TextInputOrigin* out) {
        if (!out || !value.isString()) return false;
        const QString raw = value.toString();
        if (raw == QLatin1String("unknown")) { *out = texttask::TextInputOrigin::Unknown; return true; }
        if (raw == QLatin1String("direct-page")) { *out = texttask::TextInputOrigin::DirectPage; return true; }
        if (raw == QLatin1String("file-drop")) { *out = texttask::TextInputOrigin::FileDrop; return true; }
        return false;
    };
    texttask::TextSessionState s;
    s.leftPath = state.value(QStringLiteral("textLeftPath")).toString();
    s.rightPath = state.value(QStringLiteral("textRightPath")).toString();
    s.options.ignoreWhitespace = state.value(QStringLiteral("textIgnoreWhitespace")).toBool();
    s.options.ignoreLeadWs = state.value(QStringLiteral("textIgnoreLeadWs")).toBool(false);
    s.options.ignoreInnerWs = state.value(QStringLiteral("textIgnoreInnerWs")).toBool(false);
    s.options.ignoreTrailWs = state.value(QStringLiteral("textIgnoreTrailWs")).toBool(false);
    s.options.ignoreCase = state.value(QStringLiteral("textIgnoreCase")).toBool();
    s.options.compareEol = state.value(QStringLiteral("textCompareEol")).toBool(false);
    s.options.ignoreComments = state.value(QStringLiteral("textIgnoreComments")).toBool(false);
    s.options.orphansImportant = state.value(QStringLiteral("textOrphansImportant")).toBool(true);
    s.options.hideMinor = state.value(QStringLiteral("textHideMinor")).toBool(true);
    const QString rawRegex = state.value(QStringLiteral("textIgnoreRegex")).toString();
    for (const QString& part : rawRegex.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) s.options.ignorePatterns.append(trimmed);
    }
    const QString rawRepl = state.value(QStringLiteral("textReplacementRules")).toString();
    for (const QString& part : rawRepl.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) s.options.replacementRules.append(trimmed);
    }
    s.options.detectMovedBlocks = state.value(QStringLiteral("textDetectMovedBlocks")).toBool(false);
    if (state.value(QStringLiteral("textAlignMode")).isString()) {
        s.options.alignMode = textcompare::parseAlignMode(state.value(QStringLiteral("textAlignMode")).toString());
    }
    if (state.value(QStringLiteral("textStructuredFormat")).isString()) {
        s.options.structuredFormat = textcompare::parseStructuredFormat(
            state.value(QStringLiteral("textStructuredFormat")).toString());
    }
    if (!state.value(QStringLiteral("textSkewTolerance")).isUndefined()) {
        s.options.skewTolerance = qBound(1, state.value(QStringLiteral("textSkewTolerance")).toInt(2000), 100000);
    }
    if (!state.value(QStringLiteral("textUseCloseness")).isUndefined()) {
        s.options.useCloseness = state.value(QStringLiteral("textUseCloseness")).toBool(true);
    }
    if (!state.value(QStringLiteral("textNeverAlignDiffs")).isUndefined()) {
        s.options.neverAlignDiffs = state.value(QStringLiteral("textNeverAlignDiffs")).toBool(false);
    }
    if (!state.value(QStringLiteral("textMaxDifferences")).isUndefined()) {
        s.options.maxDifferences = static_cast<quint64>(state.value(QStringLiteral("textMaxDifferences")).toInt(10000));
    }
    s.options.stopAfterMaxDifferences = state.value(QStringLiteral("textStopAtMaxDifferences")).toBool();
    const QJsonValue leftInputOrigin = state.value(QStringLiteral("textLeftInputOrigin"));
    if (!leftInputOrigin.isUndefined() && !parseOrigin(leftInputOrigin, &s.leftInputOrigin)) {
        if (error) *error = text("工作区文本左侧输入来源无效。");
        return false;
    }
    const QJsonValue rightInputOrigin = state.value(QStringLiteral("textRightInputOrigin"));
    if (!rightInputOrigin.isUndefined() && !parseOrigin(rightInputOrigin, &s.rightInputOrigin)) {
        if (error) *error = text("工作区文本右侧输入来源无效。");
        return false;
    }
    const QJsonArray bookmarks = state.value(QStringLiteral("textBookmarks")).toArray();
    for (const QJsonValue& item : bookmarks) {
        const QJsonObject obj = item.toObject();
        bool ok = false;
        const quint64 line = obj.value(QStringLiteral("line")).toString().toULongLong(&ok);
        const int number = obj.value(QStringLiteral("number")).toInt(-1);
        if (ok && number >= 0 && number <= 9 && line > 0) {
            s.bookmarks.append(qMakePair(number, line));
        }
    }
    return restoreSessionState(s, error);
}

bool TextCompareDialog::rejectBusyDrop()
{
    if (!isComparisonRunning()) {
        return false;
    }
    setDropStatus(text("文本比较正在运行，暂不能替换输入；请等待当前比较结束。"));
    return true;
}

bool TextCompareDialog::handleDropPaths(const QStringList& paths,
                                        QWidget* target,
                                        const QPointF& position,
                                        std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) {
        return true;
    }
    if (forcedSide.has_value()) {
        const QFileInfo info(paths.constFirst());
        if (info.isDir()) {
            return false;
        }
        setInputPath(*forcedSide, paths.constFirst());
        if (!inputPath(false).trimmed().isEmpty() && !inputPath(true).trimmed().isEmpty()) {
            recompare();
        }
        return true;
    }
    dropFiles(paths, target, position);
    return true;
}

void TextCompareDialog::bindHostSignals(QObject* receiver,
                                        const std::function<void()>& onInputsChanged,
                                        const std::function<void()>& onBusyChanged,
                                        const std::function<void()>& onDirtyChanged)
{
    if (!receiver) return;
    if (onDirtyChanged) {
        connect(this, &TextCompareDialog::inlineDirtyChanged, receiver, [onDirtyChanged](bool) {
            onDirtyChanged();
        });
    }
    if (onInputsChanged) {
        connect(this, &TextCompareDialog::sessionStateChanged, receiver, [onInputsChanged]() {
            onInputsChanged();
        });
    }
    if (onBusyChanged) {
        connect(this, &TextCompareDialog::taskStateChanged, receiver,
                [onBusyChanged](const QString& taskId, const QString& sessionId,
                                quint64 generation, comparetask::TaskState) {
                    if (taskId.isEmpty() || sessionId.isEmpty() || generation == 0) return;
                    onBusyChanged();
                });
        connect(this, &TextCompareDialog::recompareAvailabilityChanged, receiver, [onBusyChanged]() {
            onBusyChanged();
        });
    }
}

void TextCompareDialog::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
    if (previewDocumentsLoaded_) {
        applyDifferenceHighlights(currentDifference_);
    }
}

bool TextCompareDialog::restoreSessionState(const texttask::TextSessionState& state,
                                            QString* error)
{
    if (state.options.maxDifferences == 0
        || state.options.maxDifferences > 1000000) {
        if (error) *error = QStringLiteral("文本会话的最大差异数超出有效范围。");
        return false;
    }
    if (state.bookmarks.size() > 10) {
        if (error) *error = QStringLiteral("文本会话书签数量超出上限。");
        return false;
    }
    setInputPath(false, state.leftPath);
    setInputPath(true, state.rightPath);
    ignoreWhitespaceCheck_->setChecked(state.options.ignoreWhitespace);
    ignoreLeadWsCheck_->setChecked(state.options.ignoreLeadWs);
    ignoreInnerWsCheck_->setChecked(state.options.ignoreInnerWs);
    ignoreTrailWsCheck_->setChecked(state.options.ignoreTrailWs);
    ignoreCaseCheck_->setChecked(state.options.ignoreCase);
    compareEolCheck_->setChecked(state.options.compareEol);
    ignoreCommentsCheck_->setChecked(state.options.ignoreComments);
    orphansImportantCheck_->setChecked(state.options.orphansImportant);
    minorDifferencesButton_->setChecked(state.options.hideMinor);
    ignoreRegexEdit_->setText(state.options.ignorePatterns.join(QStringLiteral("; ")));
    replacementRulesEdit_->setText(state.options.replacementRules.join(QStringLiteral("; ")));
    detectMovedCheck_->setChecked(state.options.detectMovedBlocks);
    const int structuredIndex = structuredFormatCombo_->findData(
        static_cast<int>(state.options.structuredFormat));
    if (structuredIndex >= 0) structuredFormatCombo_->setCurrentIndex(structuredIndex);
    const int alignIndex = alignModeCombo_->findData(static_cast<int>(state.options.alignMode));
    if (alignIndex >= 0) alignModeCombo_->setCurrentIndex(alignIndex);
    skewSpin_->setValue(qBound(1, state.options.skewTolerance, 100000));
    closenessCheck_->setChecked(state.options.useCloseness);
    neverAlignCheck_->setChecked(state.options.neverAlignDiffs);
    maxDifferencesSpin_->setValue(static_cast<int>(state.options.maxDifferences));
    stopAtMaxCheck_->setChecked(state.options.stopAfterMaxDifferences);
    comparedOptions_ = state.options;
    setTextBookmarks(state.bookmarks);
    leftInputOrigin_ = state.leftInputOrigin;
    rightInputOrigin_ = state.rightInputOrigin;
    sessionOrigin_ = state.sessionOrigin;
    return true;
}

void TextCompareDialog::recompare()
{
    if (canRecompare()) recompareAction_->trigger();
}

TextCompareDialog::TextCompareDialog(const QString& leftPath,
                                     const QString& rightPath,
                                     QWidget* parent,
                                     const workflowux::AppMenus& appMenus)
    : QDialog(parent),
      leftEdit_(new QComboBox(this)),
      rightEdit_(new QComboBox(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      ignoreWhitespaceCheck_(new QCheckBox(text("忽略空白差异"), this)),
      ignoreLeadWsCheck_(new QCheckBox(text("行首空白"), this)),
      ignoreInnerWsCheck_(new QCheckBox(text("行中空白"), this)),
      ignoreTrailWsCheck_(new QCheckBox(text("行尾空白"), this)),
      ignoreCaseCheck_(new QCheckBox(text("忽略大小写"), this)),
      compareEolCheck_(new QCheckBox(text("比较换行"), this)),
      ignoreCommentsCheck_(new QCheckBox(text("忽略注释"), this)),
      orphansImportantCheck_(new QCheckBox(text("孤立行重要"), this)),
      ignoreRegexEdit_(new QLineEdit(this)),
      replacementRulesEdit_(new QLineEdit(this)),
      detectMovedCheck_(new QCheckBox(text("检测移动块"), this)),
      structuredFormatCombo_(new QComboBox(this)),
      alignModeCombo_(new QComboBox(this)),
      skewSpin_(new QSpinBox(this)),
      closenessCheck_(new QCheckBox(text("接近匹配"), this)),
      neverAlignCheck_(new QCheckBox(text("绝不对齐差异行"), this)),
      maxDifferencesSpin_(new QSpinBox(this)),
      stopAtMaxCheck_(new QCheckBox(text("达到保留上限后提前停止"), this)),
      titleBar_(new TextTitle(this)),
      advancedButton_(new QToolButton(this)),
      advancedWidget_(new QWidget(this)),
      homeButton_(new QToolButton(this)),
      sessionsButton_(new QToolButton(this)),
      startButton_(new QToolButton(this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出报告"), this)),
      editButton_(new QPushButton(text("主窗格编辑"), this)),
      leftSaveButton_(new QToolButton(this)),
      rightSaveButton_(new QToolButton(this)),
      previousDifferenceButton_(new QToolButton(this)),
      nextDifferenceButton_(new QToolButton(this)),
      differenceListButton_(new QPushButton(text("显示差异列表"), this)),
      progressBar_(nullptr),
      statusIconLabel_(new QLabel(this)),
      statusLabel_(nullptr),
      comparisonStateLabel_(new QLabel(text("未比较"), this)),
      editModeLabel_(new QLabel(text("只读"), this)),
      encodingLabel_(new QLabel(QStringLiteral("UTF-8"), this)),
      loadTimeLabel_(new QLabel(text("用时 -"), this)),
      differencePositionLabel_(new QLabel(text("尚未比较"), this)),
      differenceDetailLabel_(new QLabel(this)),
      leftMetadataLabel_(new QLabel(this)),
      rightMetadataLabel_(new QLabel(this)),
      leftLineDetailLabel_(new QLabel(this)),
      rightLineDetailLabel_(new QLabel(this)),
      leftRulerWidget_(new QWidget(this)),
      rightRulerWidget_(new QWidget(this)),
      leftRulerLabel_(new QLabel(text("-:-"), leftRulerWidget_)),
      rightRulerLabel_(new QLabel(text("-:-"), rightRulerWidget_)),
      leftRulerFormatLabel_(new QLabel(text("默认文本"), leftRulerWidget_)),
      rightRulerFormatLabel_(new QLabel(text("默认文本"), rightRulerWidget_)),
      allFilterButton_(new QToolButton(this)),
      differencesFilterButton_(new QToolButton(this)),
      sameFilterButton_(new QToolButton(this)),
      contextFilterButton_(new QToolButton(this)),
      minorDifferencesButton_(new QToolButton(this)),
      copyButton_(new QToolButton(this)),
      copyToRightAction_(new QAction(this)),
      copyToLeftAction_(new QAction(this)),
      previousDifferenceAction_(new QAction(this)),
      nextDifferenceAction_(new QAction(this)),
      hexDetailsAction_(new QAction(this)),
      alignmentDetailsAction_(new QAction(this)),
      clearBookmarksAction_(new QAction(text("清空全部文本书签"), this)),
      alignWithAction_(new QAction(text("与另一侧对齐..."), this)),
      isolateLinesAction_(new QAction(text("隔离选中行"), this)),
      undoManualAlignmentAction_(new QAction(text("撤销手工对齐"), this)),
      redoManualAlignmentAction_(new QAction(text("重做手工对齐"), this)),
      clearManualAlignmentsAction_(new QAction(text("清空全部手工对齐"), this)),
      swapButton_(new QToolButton(this)),
      leftPreview_(new TextPreviewEdit(QStringLiteral("textLeftLineNumbers"),
                                       QStringLiteral("textCopySectionLeftToRight"),
                                       Qt::RightArrow, this)),
      rightPreview_(new TextPreviewEdit(QStringLiteral("textRightLineNumbers"),
                                        QStringLiteral("textCopySectionRightToLeft"),
                                        Qt::LeftArrow, this)),
      leftSyntaxHighlighter_(0),
      rightSyntaxHighlighter_(0),
      overview_(new DiffOverviewWidget(this)),
      gutter_(new TextDiffGutter(leftPreview_, rightPreview_, this)),
      table_(new QTableView(this)),
      model_(0),
      thread_(0),
      inlineRecompareTimer_(new QTimer(this)),
      differencesFound_(0),
      maxDifferencesReached_(false),
      pendingAlignLeft_(true),
      manualAlignmentPending_(false),
      comparisonAvailable_(false),
      previewDocumentsLoaded_(false),
      overviewUsesPreviewLines_(false),
      synchronizingPreviewScroll_(false),
      inlineEditing_(false),
      applyingInlineDocument_(false),
      currentDifference_(-1),
      previewFilter_(1)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个文本文件。"), this);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    qRegisterMetaType<QVector<textcompare::TextDifference> >(
        "QVector<textcompare::TextDifference>");
    qRegisterMetaType<textcompare::TextProgress>("textcompare::TextProgress");
    qRegisterMetaType<comparetask::TaskState>("comparetask::TaskState");
    qRegisterMetaType<comparetask::TaskSummary>("comparetask::TaskSummary");
    qRegisterMetaType<texttask::TextTaskResult>("texttask::TextTaskResult");

    if (appMenus.session.isEmpty()) {
        QPalette textPalette = palette();
        textPalette.setColor(QPalette::Window, QColor(240, 240, 240));
        textPalette.setColor(QPalette::Button, QColor(240, 240, 240));
        textPalette.setColor(QPalette::Base, Qt::white);
        textPalette.setColor(QPalette::AlternateBase, QColor(252, 252, 252));
        textPalette.setColor(QPalette::Highlight, QColor(204, 232, 255));
        textPalette.setColor(QPalette::HighlightedText, Qt::black);
        setPalette(textPalette);
    }

    setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));
    setWindowTitle(text("文本比较 - Compare"));
    if (appMenus.session.isEmpty()) {
        setWindowFlag(Qt::FramelessWindowHint, true);
#ifdef Q_OS_WIN
        applyCaption(this);
        QTimer::singleShot(0, this, [this]() {
            if (isWindow()) {
                applyCaption(this);
            }
        });
#endif
    }
    resize(1180, 720);
    setMinimumSize(760, 480);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("textLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("textRightPath"));
    leftButton_->setObjectName(QStringLiteral("textLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("textRightBrowse"));
    for (QComboBox* combo : {leftEdit_, rightEdit_}) {
        combo->setEditable(true);
        combo->setInsertPolicy(QComboBox::NoInsert);
        combo->setMaxCount(12);
        combo->setMaxVisibleItems(12);
        combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    leftEdit_->lineEdit()->setObjectName(QStringLiteral("textLeftPathEdit"));
    rightEdit_->lineEdit()->setObjectName(QStringLiteral("textRightPathEdit"));
    setPathText(leftEdit_, leftPath);
    setPathText(rightEdit_, rightPath);
    leftInputOrigin_ = leftPath.trimmed().isEmpty()
        ? texttask::TextInputOrigin::Unknown
        : texttask::TextInputOrigin::DirectPage;
    rightInputOrigin_ = rightPath.trimmed().isEmpty()
        ? texttask::TextInputOrigin::Unknown
        : texttask::TextInputOrigin::DirectPage;
    rememberCurrentPaths();
    for (QPushButton* button : {leftButton_, rightButton_}) {
        button->setText(QString());
        button->setIcon(apptheme::icon(apptheme::IconId::Open));
        button->setFlat(true);
        button->setFixedSize(24, 22);
    }
    leftButton_->setToolTip(text("选择左侧文件"));
    rightButton_->setToolTip(text("选择右侧文件"));
    ignoreWhitespaceCheck_->setObjectName(QStringLiteral("textIgnoreWhitespace"));
    ignoreLeadWsCheck_->setObjectName(QStringLiteral("textIgnoreLeadWs"));
    ignoreLeadWsCheck_->setToolTip(text("忽略每行开头的缩进与前导空白"));
    ignoreInnerWsCheck_->setObjectName(QStringLiteral("textIgnoreInnerWs"));
    ignoreInnerWsCheck_->setToolTip(text("将行内连续空白（空格/制表符）归一为单个空格"));
    ignoreTrailWsCheck_->setObjectName(QStringLiteral("textIgnoreTrailWs"));
    ignoreTrailWsCheck_->setToolTip(text("忽略每行末尾的尾随空白"));
    ignoreCaseCheck_->setObjectName(QStringLiteral("textIgnoreCase"));
    compareEolCheck_->setObjectName(QStringLiteral("textCompareEol"));
    compareEolCheck_->setToolTip(text("将 CRLF / LF / CR 换行符差异计入比较结果"));
    ignoreCommentsCheck_->setObjectName(QStringLiteral("textIgnoreComments"));
    ignoreCommentsCheck_->setToolTip(text("忽略常见语言注释（//、/* */、#、--），自动跳过字符串字面量内符号"));
    orphansImportantCheck_->setObjectName(QStringLiteral("textOrphansImportant"));
    orphansImportantCheck_->setChecked(true);
    orphansImportantCheck_->setToolTip(text("取消勾选后，仅含空白/注释/被正则忽略内容的单侧行将归类为不重要差异"));
    ignoreRegexEdit_->setObjectName(QStringLiteral("textIgnoreRegex"));
    ignoreRegexEdit_->setPlaceholderText(text("不重要文本正则（多条用 ; 分隔，如 \\d{4}-\\d{2}-\\d{2}）"));
    ignoreRegexEdit_->setToolTip(text("匹配的文本在比较时视为不重要内容；多条正则使用英文分号 ; 分隔"));
    ignoreRegexEdit_->setMinimumWidth(200);
    replacementRulesEdit_->setObjectName(QStringLiteral("textReplacementRules"));
    replacementRulesEdit_->setPlaceholderText(text("等价替换规则（如 foo=>bar; ^v1_=>v2_）"));
    replacementRulesEdit_->setToolTip(text("比对前按规则做等价替换（多条用 ; 分隔，支持正则表达式）"));
    replacementRulesEdit_->setMinimumWidth(180);
    detectMovedCheck_->setObjectName(QStringLiteral("textDetectMovedBlocks"));
    detectMovedCheck_->setChecked(true);
    detectMovedCheck_->setToolTip(text("自动识别左右两侧位置移动的相同代码块并在详情栏标注"));
    structuredFormatCombo_->setObjectName(QStringLiteral("textStructuredFormatCombo"));
    for (const auto fmt : {textcompare::StructuredFormat::None,
                           textcompare::StructuredFormat::Auto,
                           textcompare::StructuredFormat::Json,
                           textcompare::StructuredFormat::Xml,
                           textcompare::StructuredFormat::Ini}) {
        structuredFormatCombo_->addItem(textcompare::structuredFormatLabel(fmt),
                                        static_cast<int>(fmt));
    }
    structuredFormatCombo_->setToolTip(
        text("比较前自动规范化 JSON / XML / INI（键排序与统一缩进），消除纯格式噪音差异"));
    alignModeCombo_->setObjectName(QStringLiteral("textAlignMode"));
    alignModeCombo_->addItem(textcompare::alignModeLabel(textcompare::AlignMode::Standard),
                             static_cast<int>(textcompare::AlignMode::Standard));
    alignModeCombo_->addItem(textcompare::alignModeLabel(textcompare::AlignMode::Myers),
                             static_cast<int>(textcompare::AlignMode::Myers));
    alignModeCombo_->addItem(textcompare::alignModeLabel(textcompare::AlignMode::Patience),
                             static_cast<int>(textcompare::AlignMode::Patience));
    alignModeCombo_->addItem(textcompare::alignModeLabel(textcompare::AlignMode::Unaligned),
                             static_cast<int>(textcompare::AlignMode::Unaligned));
    alignModeCombo_->setToolTip(text("选择行对齐算法：标准对齐、Myers O(ND)、Patience Diff 或不对齐"));
    skewSpin_->setObjectName(QStringLiteral("textSkewTolerance"));
    skewSpin_->setRange(1, 100000);
    skewSpin_->setValue(2000);
    skewSpin_->setSuffix(text(" 行"));
    skewSpin_->setToolTip(text("歪斜容差：允许搜索匹配的最大行偏移范围（默认 2000 行）"));
    closenessCheck_->setObjectName(QStringLiteral("textUseCloseness"));
    closenessCheck_->setChecked(true);
    closenessCheck_->setToolTip(text("标准对齐时在差异块内优先对齐相似度更高的修改行"));
    neverAlignCheck_->setObjectName(QStringLiteral("textNeverAlignDiffs"));
    neverAlignCheck_->setChecked(false);
    neverAlignCheck_->setToolTip(text("将未完全匹配的行拆分为仅左侧/仅右侧，不对齐为修改行"));
    maxDifferencesSpin_->setObjectName(QStringLiteral("textMaxDifferences"));
    stopAtMaxCheck_->setObjectName(QStringLiteral("textStopAtMaxDifferences"));
    advancedButton_->setObjectName(QStringLiteral("textAdvancedToggle"));
    advancedWidget_->setObjectName(QStringLiteral("textAdvancedOptions"));
    homeButton_->setObjectName(QStringLiteral("textToolbarHome"));
    sessionsButton_->setObjectName(QStringLiteral("textToolbarSessions"));
    startButton_->setObjectName(QStringLiteral("textStartButton"));
    cancelButton_->setObjectName(QStringLiteral("textCancelButton"));
    exportButton_->setObjectName(QStringLiteral("textExportButton"));
    editButton_->setObjectName(QStringLiteral("textEditButton"));
    leftSaveButton_->setObjectName(QStringLiteral("textLeftPathSavePlaceholder"));
    rightSaveButton_->setObjectName(QStringLiteral("textRightPathSavePlaceholder"));
    inlineRecompareTimer_->setObjectName(QStringLiteral("textInlineRecompareTimer"));
    inlineRecompareTimer_->setSingleShot(true);
    inlineRecompareTimer_->setInterval(350);
    previousDifferenceButton_->setObjectName(QStringLiteral("textPreviousDifference"));
    nextDifferenceButton_->setObjectName(QStringLiteral("textNextDifference"));
    differenceListButton_->setObjectName(QStringLiteral("textDifferenceListToggle"));
    differenceListButton_->setCheckable(true);
    previousDifferenceButton_->setProperty("compactAction", true);
    nextDifferenceButton_->setProperty("compactAction", true);
    differenceListButton_->setProperty("compactAction", true);
    progressBar_->setObjectName(QStringLiteral("textProgress"));
    statusIconLabel_->setObjectName(QStringLiteral("textStatusIcon"));
    statusLabel_->setObjectName(QStringLiteral("textStatus"));
    comparisonStateLabel_->setObjectName(QStringLiteral("textComparisonState"));
    editModeLabel_->setObjectName(QStringLiteral("textEditMode"));
    loadTimeLabel_->setObjectName(QStringLiteral("textLoadTime"));
    differencePositionLabel_->setObjectName(QStringLiteral("textDifferencePosition"));
    differenceDetailLabel_->setObjectName(QStringLiteral("textDifferenceDetail"));
    leftMetadataLabel_->setObjectName(QStringLiteral("textLeftMetadata"));
    rightMetadataLabel_->setObjectName(QStringLiteral("textRightMetadata"));
    leftLineDetailLabel_->setObjectName(QStringLiteral("textLeftLineDetail"));
    rightLineDetailLabel_->setObjectName(QStringLiteral("textRightLineDetail"));
    leftRulerWidget_->setObjectName(QStringLiteral("textLeftRuler"));
    rightRulerWidget_->setObjectName(QStringLiteral("textRightRuler"));
    leftRulerLabel_->setObjectName(QStringLiteral("textLeftRulerPosition"));
    rightRulerLabel_->setObjectName(QStringLiteral("textRightRulerPosition"));
    leftRulerFormatLabel_->setObjectName(QStringLiteral("textLeftRulerFormat"));
    rightRulerFormatLabel_->setObjectName(QStringLiteral("textRightRulerFormat"));
    allFilterButton_->setObjectName(QStringLiteral("textFilterAll"));
    differencesFilterButton_->setObjectName(QStringLiteral("textFilterDifferences"));
    sameFilterButton_->setObjectName(QStringLiteral("textFilterSame"));
    contextFilterButton_->setObjectName(QStringLiteral("textFilterContext"));
    minorDifferencesButton_->setObjectName(QStringLiteral("textFilterMinor"));
    encodingLabel_->setObjectName(QStringLiteral("textEncodingCapsule"));
    encodingLabel_->setToolTip(text("自动探测文本编码；当前支持 UTF-8 / UTF-16 / GB18030 无损回写"));
    encodingLabel_->setAccessibleName(text("文本编码格式"));
    encodingLabel_->setAccessibleDescription(encodingLabel_->toolTip());
    encodingLabel_->setProperty("textStatusSegment", true);
    encodingLabel_->setText(encodingCapsuleText(leftPath, rightPath));
    for (QToolButton* pill : {allFilterButton_, differencesFilterButton_, sameFilterButton_,
                              contextFilterButton_, minorDifferencesButton_}) {
        pill->setProperty("filterPill", true);
    }
    copyButton_->setObjectName(QStringLiteral("textToolbarCopy"));
    copyToRightAction_->setObjectName(QStringLiteral("textCopySectionToRightAction"));
    copyToLeftAction_->setObjectName(QStringLiteral("textCopySectionToLeftAction"));
    previousDifferenceAction_->setObjectName(
        QStringLiteral("textPreviousDifferenceAction"));
    nextDifferenceAction_->setObjectName(QStringLiteral("textNextDifferenceAction"));
    hexDetailsAction_->setObjectName(QStringLiteral("textHexDetailsAction"));
    alignmentDetailsAction_->setObjectName(QStringLiteral("textAlignmentDetailsAction"));
    clearBookmarksAction_->setObjectName(QStringLiteral("textClearBookmarksAction"));
    alignWithAction_->setObjectName(QStringLiteral("textAlignWithAction"));
    isolateLinesAction_->setObjectName(QStringLiteral("textIsolateLinesAction"));
    undoManualAlignmentAction_->setObjectName(
        QStringLiteral("textUndoManualAlignmentAction"));
    redoManualAlignmentAction_->setObjectName(
        QStringLiteral("textRedoManualAlignmentAction"));
    clearManualAlignmentsAction_->setObjectName(
        QStringLiteral("textClearManualAlignmentsAction"));
    swapButton_->setObjectName(QStringLiteral("textToolbarSwap"));
    leftPreview_->setObjectName(QStringLiteral("textLeftPreview"));
    rightPreview_->setObjectName(QStringLiteral("textRightPreview"));
    overview_->setObjectName(QStringLiteral("textDifferenceOverview"));
    overview_->setAccessibleName(text("文本差异概览"));
    overview_->setToolTip(text("差异概览：点击差异跳转；白色视口框表示当前可见范围，蓝色小三角表示当前行"));
    overview_->setFixedWidth(40);
    QPalette overviewPalette = overview_->palette();
    const bool darkOverview = !appMenus.session.isEmpty() && apptheme::isDark();
    if (darkOverview) {
        const apptheme::Tokens tk = apptheme::tokens(true);
        overviewPalette.setColor(QPalette::Base, tk.surface);
        overviewPalette.setColor(QPalette::AlternateBase, tk.elevated);
        overviewPalette.setColor(QPalette::Mid, tk.border);
        overviewPalette.setColor(QPalette::Highlight, tk.accent);
    } else {
        overviewPalette.setColor(QPalette::Base, QColor(240, 240, 240));
        overviewPalette.setColor(QPalette::AlternateBase, QColor(252, 252, 252));
        overviewPalette.setColor(QPalette::Mid, QColor(158, 158, 158));
        overviewPalette.setColor(QPalette::Highlight, Qt::white);
    }
    overview_->setPalette(overviewPalette);
    overview_->setDifferenceColors(
        darkOverview ? QColor(248, 113, 113) : QColor(239, 68, 68),
        apptheme::accentColor(darkOverview));
    overview_->showMarker(true);
    table_->setObjectName(QStringLiteral("textResults"));
    titleBar_->setIcon(windowIcon());
    titleBar_->setTitle(windowTitle());
    titleBar_->setAccessibleName(text("文本比较窗口标题栏"));
    titleBar_->setToolTip(text("拖动移动窗口，双击最大化或还原"));
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    for (QLabel* label : {comparisonStateLabel_, editModeLabel_, loadTimeLabel_}) {
        label->setProperty("textStatusSegment", true);
    }
    statusIconLabel_->setFixedSize(14, 18);
    statusIconLabel_->setAlignment(Qt::AlignCenter);
    statusIconLabel_->setAccessibleName(text("文本差异状态图标"));
    statusIconLabel_->setStyleSheet(QStringLiteral(
        "QLabel#textStatusIcon { color: #d00000; font-size: 12px; "
        "font-weight: 700; background: transparent; }"));
    statusIconLabel_->hide();
    comparisonStateLabel_->setAccessibleName(text("文本比较结果状态"));
    editModeLabel_->setAccessibleName(text("文本主窗格编辑模式"));
    loadTimeLabel_->setAccessibleName(text("文本比较用时"));
    model_ = new TextResultModel(&differences_, this);
    model_->setObjectName(QStringLiteral("textResultsModel"));
    table_->setModel(model_);

    maxDifferencesSpin_->setRange(1, 1000000);
    maxDifferencesSpin_->setValue(10000);
    stopAtMaxCheck_->setChecked(false);
    homeButton_->setText(text("主页"));
    sessionsButton_->setText(text("会话"));
    allFilterButton_->setText(text("全部"));
    differencesFilterButton_->setText(text("差异"));
    sameFilterButton_->setText(text("相同"));
    contextFilterButton_->setText(text("上下文"));
    minorDifferencesButton_->setText(text("次要"));
    advancedButton_->setText(text("规则"));
    copyButton_->setText(text("复制"));
    copyToRightAction_->setText(text("复制当前段到右侧"));
    copyToLeftAction_->setText(text("复制当前段到左侧"));
    previousDifferenceAction_->setText(text("上一处差异"));
    nextDifferenceAction_->setText(text("下一处差异"));
    previousDifferenceAction_->setToolTip(text("定位到上一条已保留差异"));
    nextDifferenceAction_->setToolTip(text("定位到下一条已保留差异"));
    previousDifferenceAction_->setEnabled(false);
    nextDifferenceAction_->setEnabled(false);
    hexDetailsAction_->setText(text("十六进制详情"));
    hexDetailsAction_->setCheckable(true);
    hexDetailsAction_->setToolTip(text("以有界只读 UTF-8 字节显示左右当前行"));
    alignmentDetailsAction_->setText(text("字符对齐详情"));
    alignmentDetailsAction_->setCheckable(true);
    alignmentDetailsAction_->setToolTip(
        text("有界显示当前行字符对齐；· 表示该侧缺少字符；编辑请使用编辑菜单"));
    clearBookmarksAction_->setToolTip(text("清空当前文本比较的全部编号书签"));
    clearBookmarksAction_->setEnabled(false);
    alignWithAction_->setToolTip(
        text("选择当前侧连续源行，再单击另一侧目标行；重新比较会清空手工对齐"));
    isolateLinesAction_->setToolTip(
        text("让当前侧选中的连续源行独立显示；不会修改文件内容"));
    undoManualAlignmentAction_->setToolTip(text("撤销上一次手工对齐显示调整"));
    redoManualAlignmentAction_->setToolTip(text("重做上一次手工对齐显示调整"));
    clearManualAlignmentsAction_->setToolTip(text("清空当前比较结果的全部手工对齐"));
    for (QAction* action : {alignWithAction_, isolateLinesAction_,
                            undoManualAlignmentAction_, redoManualAlignmentAction_,
                            clearManualAlignmentsAction_}) {
        action->setEnabled(false);
    }
    QActionGroup* detailModeGroup = new QActionGroup(this);
    detailModeGroup->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    detailModeGroup->addAction(hexDetailsAction_);
    detailModeGroup->addAction(alignmentDetailsAction_);
    nextDifferenceButton_->setText(text("下一段"));
    previousDifferenceButton_->setText(text("上一段"));
    swapButton_->setText(text("交换"));
    startButton_->setText(text("重新比较"));
    homeButton_->setIcon(apptheme::icon(apptheme::IconId::Home));
    sessionsButton_->setIcon(apptheme::icon(apptheme::IconId::Sessions));
    allFilterButton_->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    differencesFilterButton_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    sameFilterButton_->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    contextFilterButton_->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
    minorDifferencesButton_->setIcon(apptheme::icon(apptheme::IconId::FilterMinor));
    advancedButton_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    copyButton_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    nextDifferenceButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    previousDifferenceButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    const bool embeddedMode = !appMenus.session.isEmpty();
    const QList<QToolButton*> toolbarButtons = {
        homeButton_, sessionsButton_, allFilterButton_, differencesFilterButton_,
        sameFilterButton_, contextFilterButton_, minorDifferencesButton_, advancedButton_,
        copyButton_, nextDifferenceButton_, previousDifferenceButton_,
        swapButton_, startButton_
    };
    for (QToolButton* button : toolbarButtons) {
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setIconSize(QSize(16, 16));
        button->setFixedHeight(embeddedMode ? 28 : 44);
        button->setMinimumWidth(48);
        button->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    }
    homeButton_->setToolTip(text("返回 Compare 主页"));
    sessionsButton_->setToolTip(text("当前文本比较会话命令"));
    allFilterButton_->setToolTip(text("显示全部行"));
    differencesFilterButton_->setToolTip(text("只显示差异行"));
    sameFilterButton_->setToolTip(text("只显示相同行"));
    contextFilterButton_->setToolTip(text("显示差异及前后各三行上下文"));
    minorDifferencesButton_->setToolTip(
        text("忽略不重要差异：开启后隐藏空白/大小写/注释/正则等次要差异；关闭后以蓝色高亮展示次要差异"));
    minorDifferencesButton_->setCheckable(true);
    minorDifferencesButton_->setChecked(true);
    advancedButton_->setToolTip(text("打开文本比较规则"));
    copyButton_->setToolTip(text("选择当前差异段的复制方向"));
    nextDifferenceButton_->setToolTip(text("下一差异区段 (F8)"));
    previousDifferenceButton_->setToolTip(text("上一差异区段 (F7)"));
    swapButton_->setToolTip(text("交换左右文本并重新比较"));
    startButton_->setToolTip(text("重新比较左右文本 (F5)"));
    editButton_->setToolTip(text("在当前左右主窗格中直接编辑，并动态重新比较未保存内容。"));
    minorDifferencesButton_->setEnabled(true);
    QMenu* copyMenu = new QMenu(copyButton_);
    copyMenu->addAction(copyToRightAction_);
    copyMenu->addAction(copyToLeftAction_);
    copyButton_->setMenu(copyMenu);
    copyButton_->setPopupMode(QToolButton::InstantPopup);
    copyButton_->setAccessibleName(text("复制当前差异段"));
    leftPreview_->setCopyName(text("将当前差异段复制到右侧"));
    rightPreview_->setCopyName(text("将当前差异段复制到左侧"));
    if (appMenus.session.isEmpty()) {
        const QString selectedToolButtonStyle = QStringLiteral(
            "QToolButton { background: #f7f9fb; color: #1f2933; "
            "border: 1px solid #c7d3df; border-radius: 3px; padding: 2px 7px; }"
            "QToolButton:hover:enabled { background: #eef6fc; "
            "border-color: #7cb7e3; color: #075985; }"
            "QToolButton:pressed:enabled { background: #dcecf8; }"
            "QToolButton:checked { background-color: #cce8ff; "
            "border-color: #99d1ff; color: #000000; }"
            "QToolButton:checked:hover { background-color: #b8dcf8; "
            "border-color: #66bfff; }"
            "QToolButton:disabled { background: #f1f4f7; color: #8794a1; "
            "border-color: #d7dee6; }");
        for (QToolButton* button : toolbarButtons) {
            button->setStyleSheet(selectedToolButtonStyle);
        }
    }
    advancedButton_->setProperty("sectionToggle", true);
    advancedButton_->setCheckable(true);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    progressBar_->hide();
    leftPreview_->setReadOnly(true);
    rightPreview_->setReadOnly(true);
    leftPreview_->setLineWrapMode(QPlainTextEdit::NoWrap);
    rightPreview_->setLineWrapMode(QPlainTextEdit::NoWrap);
    leftPreview_->setPlaceholderText(text("选择一处差异后显示左侧内容"));
    rightPreview_->setPlaceholderText(text("选择一处差异后显示右侧内容"));
    leftPreview_->setToolTip(text("已过滤行以带加号的摘要条显示；单击摘要条可在左右两侧同步展开"));
    rightPreview_->setToolTip(text("已过滤行以带加号的摘要条显示；单击摘要条可在左右两侧同步展开"));
    leftPreview_->setAccessibleDescription(leftPreview_->toolTip());
    rightPreview_->setAccessibleDescription(rightPreview_->toolTip());
    const QFont fixedFont = apptheme::monoFont();
    leftPreview_->setFont(fixedFont);
    rightPreview_->setFont(fixedFont);
    leftSyntaxHighlighter_ = new TextSyntaxHighlighter(leftPreview_);
    leftSyntaxHighlighter_->setObjectName(QStringLiteral("textLeftSyntaxHighlighter"));
    rightSyntaxHighlighter_ = new TextSyntaxHighlighter(rightPreview_);
    rightSyntaxHighlighter_->setObjectName(QStringLiteral("textRightSyntaxHighlighter"));
    leftLineDetailLabel_->setFont(fixedFont);
    rightLineDetailLabel_->setFont(fixedFont);
    leftRulerLabel_->setFont(fixedFont);
    rightRulerLabel_->setFont(fixedFont);
    leftRulerFormatLabel_->setFont(fixedFont);
    rightRulerFormatLabel_->setFont(fixedFont);
    for (QWidget* widget : {leftRulerWidget_, rightRulerWidget_}) {
        widget->setFixedHeight(18);
        widget->setAccessibleName(text("文本行详情标尺"));
        widget->setToolTip(text("显示当前光标行:列；默认文本表示当前使用默认文本规则"));
    }
    for (QLabel* label : {leftRulerLabel_, rightRulerLabel_}) {
        label->setMinimumWidth(64);
        label->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    }
    for (QLabel* label : {leftRulerFormatLabel_, rightRulerFormatLabel_}) {
        label->setAlignment(Qt::AlignCenter);
    }
    leftLineDetailLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rightLineDetailLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    leftLineDetailLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    rightLineDetailLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    for (QLabel* label : {leftLineDetailLabel_, rightLineDetailLabel_}) {
        label->setFixedHeight(22);
        label->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
        label->setProperty("textLineDetail", true);
    }
    differenceDetailLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    differencePositionLabel_->hide();
    differenceDetailLabel_->hide();

    QButtonGroup* filterGroup = new QButtonGroup(this);
    filterGroup->setExclusive(true);
    const QList<QToolButton*> filterButtons = {
        allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_
    };
    for (QToolButton* button : filterButtons) {
        button->setCheckable(true);
        button->setAutoRaise(true);
        filterGroup->addButton(button);
    }
    differencesFilterButton_->setChecked(true);

    QGridLayout* paths = new QGridLayout;
    QLabel* leftPathLabel = new QLabel(this);
    QLabel* rightPathLabel = new QLabel(this);
    leftPathLabel->setText(text("A"));
    rightPathLabel->setText(text("B"));
    leftPathLabel->setObjectName(QStringLiteral("textLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("textRightPathSideBadge"));
    for (QLabel* label : {leftPathLabel, rightPathLabel}) {
        label->setAlignment(Qt::AlignCenter);
        label->setFixedWidth(24);
        label->setToolTip(text("路径侧标识"));
        label->setAccessibleName(text("文本路径侧标识"));
    }
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧文本路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧文本路径"));
    leftEdit_->setFixedHeight(22);
    rightEdit_->setFixedHeight(22);
    if (appMenus.session.isEmpty()) {
        const QString pathEditStyle = QStringLiteral(
            "QComboBox {"
            " background: #ffffff;"
            " border: 1px solid #b6c7d8;"
            " min-height: 20px; max-height: 20px; padding-top: 0px; padding-bottom: 0px;"
            " padding-left: 2px;"
            " padding-right: 16px;"
            " selection-background-color: #cce8ff;"
            " selection-color: #000000;"
            "}"
            "QComboBox:focus {"
            " border: 1px solid #7aaad6;"
            "}"
            "QComboBox::drop-down {"
            " width: 14px;"
            " border-left: 0px;"
            "}"
            "QComboBox QLineEdit {"
            " border: 0px;"
            " min-height: 0px; padding-top: 0px; padding-bottom: 0px;"
            " padding-left: 0px;"
            " padding-right: 0px;"
            " selection-background-color: #cce8ff;"
            " selection-color: #000000;"
            "}"
            "QComboBox QAbstractItemView {"
            " background: #ffffff;"
            " border: 1px solid #b6c7d8;"
            " selection-background-color: #cce8ff;"
            " selection-color: #000000;"
            "}");
        leftEdit_->setStyleSheet(pathEditStyle);
        rightEdit_->setStyleSheet(pathEditStyle);
    } else {
        const QString compactPathEditStyle = QStringLiteral(
            "QComboBox { min-height: 20px; max-height: 20px; padding-top: 0px; padding-bottom: 0px; padding-left: 4px; padding-right: 16px; }"
            "QComboBox::drop-down { width: 14px; border-left: 0px; }"
            "QComboBox QLineEdit { border: 0px; min-height: 0px; padding: 0px; }");
        leftEdit_->setStyleSheet(compactPathEditStyle);
        rightEdit_->setStyleSheet(compactPathEditStyle);
    }
    for (QToolButton* button : {leftSaveButton_, rightSaveButton_}) {
        button->setFixedSize(20, 22);
        button->setAutoRaise(true);
        button->setEnabled(false);
        button->setIcon(apptheme::icon(apptheme::IconId::Save));
        button->setToolTip(text("进入主窗格编辑后，可保存这一侧的未保存内容。"));
        button->setAccessibleDescription(button->toolTip());
    }
    leftSaveButton_->setAccessibleName(text("保存左侧文本"));
    rightSaveButton_->setAccessibleName(text("保存右侧文本"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(leftSaveButton_, 0, 3);
    paths->addWidget(rightPathLabel, 0, 4);
    paths->addWidget(rightEdit_, 0, 5);
    paths->addWidget(rightButton_, 0, 6);
    paths->addWidget(rightSaveButton_, 0, 7);
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(4);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(5, 1);
    QWidget* pathContent = new QWidget(this);
    // Keep the 24x22 browse and 20x22 save buttons even inside a styled main window.
    pathContent->setStyleSheet(QStringLiteral(
        "QPushButton, QToolButton { padding: 0px; min-height: 20px; max-height: 20px; border-width: 1px; }"
        "QPushButton { min-width: 22px; max-width: 22px; }"
        "QToolButton { min-width: 18px; max-width: 18px; }"));
    pathContent->setLayout(paths);

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("textCommandBar"), this);
    controls->setProperty("sessionSection", QStringLiteral("commandBar"));
    controls->setProperty("responsiveWideWidth", 900);
    controls->setProperty("responsiveCompactWidth", 800);
    const auto addSeparator = [controls](ResponsiveCommandBar::Priority priority) {
        QFrame* separator = new QFrame(controls);
        separator->setFrameShape(QFrame::VLine);
        separator->setFrameShadow(QFrame::Sunken);
        separator->setFixedWidth(2);
        controls->addAuxiliaryWidget(separator, priority);
    };
    if (!embeddedMode) {
        controls->addButton(homeButton_, ResponsiveCommandBar::Secondary);
        controls->addButton(sessionsButton_, ResponsiveCommandBar::Secondary);
        addSeparator(ResponsiveCommandBar::Secondary);
    } else {
        homeButton_->hide();
        sessionsButton_->hide();
    }
    controls->addButton(allFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(differencesFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(sameFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(contextFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(minorDifferencesButton_, ResponsiveCommandBar::Secondary);
    addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary);
    addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(copyButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(nextDifferenceButton_, ResponsiveCommandBar::Essential);
    controls->addButton(previousDifferenceButton_, ResponsiveCommandBar::Essential);
    addSeparator(ResponsiveCommandBar::Essential);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(startButton_, ResponsiveCommandBar::Essential);
    controls->addStretch(1);
    for (QPushButton* button : {cancelButton_, exportButton_, editButton_,
                                differenceListButton_}) {
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        button->hide();
    }

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    QVBoxLayout* advancedRoot = new QVBoxLayout(advancedWidget_);
    advancedRoot->setContentsMargins(0, 2, 0, 2);
    advancedRoot->setSpacing(4);
    QHBoxLayout* advancedRow1 = new QHBoxLayout;
    advancedRow1->setContentsMargins(0, 0, 0, 0);
    advancedRow1->setSpacing(8);
    advancedRow1->addWidget(ignoreWhitespaceCheck_);
    advancedRow1->addWidget(ignoreCaseCheck_);
    advancedRow1->addWidget(new QLabel(text("最多保留差异"), this));
    advancedRow1->addWidget(maxDifferencesSpin_);
    advancedRow1->addWidget(stopAtMaxCheck_);
    advancedRow1->addStretch(1);
    QHBoxLayout* advancedRow2 = new QHBoxLayout;
    advancedRow2->setContentsMargins(0, 0, 0, 0);
    advancedRow2->setSpacing(8);
    advancedRow2->addWidget(new QLabel(text("对齐算法"), this));
    advancedRow2->addWidget(alignModeCombo_);
    advancedRow2->addWidget(new QLabel(text("结构化预处理"), this));
    advancedRow2->addWidget(structuredFormatCombo_);
    exportNormalizedButton_ = new QPushButton(text("导出规范化文件"), this);
    exportNormalizedButton_->setObjectName(QStringLiteral("textExportNormalizedButton"));
    exportNormalizedButton_->setProperty("compactAction", true);
    exportNormalizedButton_->setToolTip(
        text("将当前 JSON / XML / INI 规范化结果一键导出为独立文件"));
    exportNormalizedButton_->setEnabled(false);
    connect(exportNormalizedButton_, &QPushButton::clicked,
            this, &TextCompareDialog::promptExportNormalized);
    advancedRow2->addWidget(exportNormalizedButton_);
    advancedRow2->addWidget(new QLabel(text("歪斜容差"), this));
    advancedRow2->addWidget(skewSpin_);
    advancedRow2->addWidget(closenessCheck_);
    advancedRow2->addWidget(neverAlignCheck_);
    advancedRow2->addStretch(1);
    QHBoxLayout* advancedRow3 = new QHBoxLayout;
    advancedRow3->setContentsMargins(0, 0, 0, 0);
    advancedRow3->setSpacing(6);
    advancedRow3->addWidget(ignoreLeadWsCheck_);
    advancedRow3->addWidget(ignoreInnerWsCheck_);
    advancedRow3->addWidget(ignoreTrailWsCheck_);
    advancedRow3->addWidget(compareEolCheck_);
    advancedRow3->addWidget(ignoreCommentsCheck_);
    advancedRow3->addWidget(orphansImportantCheck_);
    advancedRow3->addWidget(ignoreRegexEdit_, 1);
    advancedRow3->addWidget(replacementRulesEdit_, 1);
    advancedRow3->addWidget(detectMovedCheck_);
    advancedRoot->addLayout(advancedRow1);
    advancedRoot->addLayout(advancedRow2);
    advancedRoot->addLayout(advancedRow3);
    sessionAdvancedLayout->addWidget(advancedWidget_);
    advancedWidget_->hide();
    sessionAdvancedRow->hide();

    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setAlternatingRowColors(true);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    const int colWidths[5] = {76, 84, 84, 84, 84};
    for (int column = 0; column < 5; ++column) {
        table_->horizontalHeader()->setSectionResizeMode(column, QHeaderView::Interactive);
        table_->setColumnWidth(column, colWidths[column]);
    }
    table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);

    QLabel* leftPaneTitle = new QLabel(text("左侧内容 A"), this);
    leftPaneTitle->setObjectName(QStringLiteral("textLeftPaneTitle"));
    QLabel* rightPaneTitle = new QLabel(text("右侧内容 B"), this);
    rightPaneTitle->setObjectName(QStringLiteral("textRightPaneTitle"));
    leftPaneTitle->hide();
    rightPaneTitle->hide();
    QFrame* leftPreviewGroup = new QFrame(this);
    leftPreviewGroup->setObjectName(QStringLiteral("textLeftPane"));
    leftPreviewGroup->setFrameShape(QFrame::StyledPanel);
    QVBoxLayout* leftPreviewLayout = new QVBoxLayout(leftPreviewGroup);
    leftPreviewLayout->setContentsMargins(0, 0, 0, 0);
    leftPreviewLayout->setSpacing(0);
    leftPreviewLayout->addWidget(leftPaneTitle);
    leftPreviewLayout->addWidget(leftPreview_);
    QHBoxLayout* leftRulerLayout = new QHBoxLayout(leftRulerWidget_);
    leftRulerLayout->setContentsMargins(4, 0, 4, 0);
    leftRulerLayout->setSpacing(0);
    leftRulerLayout->addWidget(leftRulerLabel_);
    leftRulerLayout->addWidget(leftRulerFormatLabel_, 1);
    leftRulerLayout->addSpacing(64);
    leftPreviewLayout->addWidget(leftRulerWidget_);
    QFrame* rightPreviewGroup = new QFrame(this);
    rightPreviewGroup->setObjectName(QStringLiteral("textRightPane"));
    for (auto* widget : QList<QWidget*>{leftEdit_, leftButton_, leftSaveButton_, leftPathLabel,
                                        leftPreviewGroup, leftMetadataLabel_, leftLineDetailLabel_}) {
        widget->setProperty("textDropRight", false);
    }
    for (auto* widget : QList<QWidget*>{rightEdit_, rightButton_, rightSaveButton_, rightPathLabel,
                                        rightPreviewGroup, rightMetadataLabel_, rightLineDetailLabel_}) {
        widget->setProperty("textDropRight", true);
    }
    rightPreviewGroup->setFrameShape(QFrame::StyledPanel);
    QVBoxLayout* rightPreviewLayout = new QVBoxLayout(rightPreviewGroup);
    rightPreviewLayout->setContentsMargins(0, 0, 0, 0);
    rightPreviewLayout->setSpacing(0);
    rightPreviewLayout->addWidget(rightPaneTitle);
    rightPreviewLayout->addWidget(rightPreview_);
    QHBoxLayout* rightRulerLayout = new QHBoxLayout(rightRulerWidget_);
    rightRulerLayout->setContentsMargins(4, 0, 4, 0);
    rightRulerLayout->setSpacing(0);
    rightRulerLayout->addWidget(rightRulerLabel_);
    rightRulerLayout->addWidget(rightRulerFormatLabel_, 1);
    rightRulerLayout->addSpacing(64);
    rightPreviewLayout->addWidget(rightRulerWidget_);

    QFrame* mainContent = new QFrame(this);
    mainContent->setObjectName(QStringLiteral("textMainContent"));
    mainContent->setProperty("sessionSection", QStringLiteral("content"));
    QSplitter* paneSplitter = new QSplitter(Qt::Horizontal, mainContent);
    paneSplitter->setObjectName(QStringLiteral("textPaneSplitter"));
    paneSplitter->setChildrenCollapsible(false);
    paneSplitter->setHandleWidth(4);
    paneSplitter->setOpaqueResize(true);
    paneSplitter->addWidget(leftPreviewGroup);
    paneSplitter->addWidget(gutter_);
    paneSplitter->addWidget(rightPreviewGroup);
    paneSplitter->setStretchFactor(0, 1);
    paneSplitter->setStretchFactor(1, 0);
    paneSplitter->setStretchFactor(2, 1);

    QHBoxLayout* mainContentLayout = new QHBoxLayout(mainContent);
    mainContentLayout->setContentsMargins(0, 0, 0, 0);
    mainContentLayout->setSpacing(0);
    mainContentLayout->addWidget(overview_);
    mainContentLayout->addSpacing(1);
    mainContentLayout->addWidget(paneSplitter, 1);

    QSplitter* contentSplitter = new QSplitter(Qt::Vertical, this);
    contentSplitter->setObjectName(QStringLiteral("textContentSplitter"));
    contentSplitter->addWidget(mainContent);
    contentSplitter->addWidget(table_);
    contentSplitter->setStretchFactor(0, 3);
    contentSplitter->setStretchFactor(1, 1);
    table_->hide();
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(contentSplitter, 1);

    findBar_ = new TextFindBar(sessionContent);
    sessionContentLayout->addWidget(findBar_);

    leftPreview_->setFocusHandler([this]() { lastFocusedRight_ = false; });
    rightPreview_->setFocusHandler([this]() { lastFocusedRight_ = true; });

    connect(findBar_, &TextFindBar::findRequested, this, &TextCompareDialog::runFind);
    connect(findBar_, &TextFindBar::replaceRequested, this, &TextCompareDialog::runReplace);
    connect(findBar_, &TextFindBar::criteriaChanged, this, &TextCompareDialog::updateFindMatchSummary);
    connect(findBar_, &TextFindBar::closed, this, [this]() {
        if (TextPreviewEdit* ed = focusedPreview()) ed->setFocus();
        else leftPreview_->setFocus();
    });
    QShortcut* findSc = new QShortcut(QKeySequence::Find, this);
    workflowux::bindCustomShortcut(findSc, QStringLiteral("find"), QKeySequence::Find);
    findSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findSc, &QShortcut::activated, this, [this]() { showFindBar(false); });
    QShortcut* replaceSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+H")), this);
    workflowux::bindCustomShortcut(replaceSc, QStringLiteral("replace"), QKeySequence(QStringLiteral("Ctrl+H")));
    replaceSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(replaceSc, &QShortcut::activated, this, [this]() { showFindBar(true); });
    QShortcut* findNextSc = new QShortcut(QKeySequence(Qt::Key_F3), this);
    findNextSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findNextSc, &QShortcut::activated, this, [this]() {
        if (findBar_->isVisible() && !findBar_->needle().isEmpty()) runFind(false);
        else showFindBar();
    });
    QShortcut* findPrevSc = new QShortcut(QKeySequence(QStringLiteral("Shift+F3")), this);
    findPrevSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findPrevSc, &QShortcut::activated, this, [this]() {
        if (findBar_->isVisible() && !findBar_->needle().isEmpty()) runFind(true);
        else showFindBar();
    });
    QShortcut* gotoSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+G")), this);
    workflowux::bindCustomShortcut(gotoSc, QStringLiteral("goToLine"), QKeySequence(QStringLiteral("Ctrl+G")));
    gotoSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(gotoSc, &QShortcut::activated, this, &TextCompareDialog::goToLinePrompt);

    auto* topArea = new workflowux::CompareShellHeader(controls, pathContent, this);
    topArea->setProperty("sessionSection", QStringLiteral("header"));
    topArea->setFixedHeight(128);
    leftMetadataLabel_->setText(fileMetadataText(leftPath));
    rightMetadataLabel_->setText(fileMetadataText(rightPath));
    QWidget* metadataPanel = new QWidget(topArea);
    metadataPanel->setObjectName(QStringLiteral("textFileInfoPanel"));
    QHBoxLayout* metadataLayout = new QHBoxLayout(metadataPanel);
    metadataLayout->setContentsMargins(0, 0, 0, 0);
    metadataLayout->addWidget(leftMetadataLabel_, 1);
    metadataLayout->addWidget(rightMetadataLabel_, 1);
    auto* topLayout = static_cast<QVBoxLayout*>(topArea->layout());
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(2);
    QMenuBar* menuBar = new QMenuBar(this);
    menuBar->setObjectName(QStringLiteral("sessionMenuBar"));
    if (appMenus.session.isEmpty()) {
        menuBar->setStyleSheet(QStringLiteral(
            "QMenuBar { background-color: #ffffff; }"
            "QMenuBar::item:selected { background-color: #cce8ff; }"));
    }
    const auto addButtonAction = [menuBar](QMenu* menu,
                                           const QString& title,
                                           QAbstractButton* button) {
        QAction* action = menu->addAction(title);
        action->setCheckable(button->isCheckable());
        QObject::connect(action, &QAction::triggered, button, [button]() { button->click(); });
        QObject::connect(menu, &QMenu::aboutToShow, action, [action, button]() {
            action->setEnabled(button->isEnabled());
            if (button->isCheckable()) action->setChecked(button->isChecked());
        });
        return action;
    };
    QMenu* sessionMenu = menuBar->addMenu(text("会话(S)"));
    if (!appMenus.session.isEmpty()) {
        sessionMenu->addActions(appMenus.session);
        sessionMenu->addSeparator();
    }
    recompareAction_ = new QAction(text("重新比较"), this);
    cancelAction_ = new QAction(text("取消"), this);
    recompareAction_->setObjectName(QStringLiteral("textStartButtonMenuAction"));
    cancelAction_->setObjectName(QStringLiteral("textCancelButtonMenuAction"));
    sessionMenu->addAction(recompareAction_);
    sessionMenu->addAction(cancelAction_);
    swapAction_ = new QAction(text("交换"), this);
    swapAction_->setObjectName(QStringLiteral("textSwapAction"));
    swapAction_->setToolTip(text("交换左右文本并重新比较"));
    sessionMenu->addAction(swapAction_);
    connect(swapAction_, &QAction::changed, swapButton_, [this]() {
        swapButton_->setEnabled(swapAction_->isEnabled());
    });
    connect(swapButton_, &QToolButton::clicked, swapAction_, &QAction::trigger);
    connect(recompareAction_, &QAction::triggered, this, &TextCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &TextCompareDialog::cancelCompare);
    connect(recompareAction_, &QAction::changed, startButton_, [this]() {
        startButton_->setEnabled(recompareAction_->isEnabled());
    });
    connect(cancelAction_, &QAction::changed, cancelButton_, [this]() {
        cancelButton_->setEnabled(cancelAction_->isEnabled());
    });
    sessionsButton_->setMenu(sessionMenu);
    sessionsButton_->setPopupMode(QToolButton::InstantPopup);
    QMenu* fileMenu = menuBar->addMenu(text("文件(F)"));
    addButtonAction(fileMenu, text("选择左侧文件..."), leftButton_);
    addButtonAction(fileMenu, text("选择右侧文件..."), rightButton_);
    addButtonAction(fileMenu, text("保存左侧文本"), leftSaveButton_);
    addButtonAction(fileMenu, text("保存右侧文本"), rightSaveButton_);
    QAction* saveLeftFormatAct = fileMenu->addAction(text("另存左侧（转换编码/换行）..."));
    saveLeftFormatAct->setObjectName(QStringLiteral("textSaveLeftFormatAction"));
    connect(saveLeftFormatAct, &QAction::triggered, this, [this]() { saveInlineWithFormat(false); });
    QAction* saveRightFormatAct = fileMenu->addAction(text("另存右侧（转换编码/换行）..."));
    saveRightFormatAct->setObjectName(QStringLiteral("textSaveRightFormatAction"));
    connect(saveRightFormatAct, &QAction::triggered, this, [this]() { saveInlineWithFormat(true); });
    addButtonAction(fileMenu, text("导出报告..."), exportButton_);
    exportNormalizedAction_ = fileMenu->addAction(text("导出规范化文件..."));
    exportNormalizedAction_->setObjectName(QStringLiteral("textExportNormalizedAction"));
    exportNormalizedAction_->setEnabled(false);
    connect(exportNormalizedAction_, &QAction::triggered,
            this, &TextCompareDialog::promptExportNormalized);
    QAction* mergeOutputAct = fileMenu->addAction(text("两方合并输出到新文件..."));
    mergeOutputAct->setObjectName(QStringLiteral("textMergeOutputAction"));
    connect(mergeOutputAct, &QAction::triggered, this, [this]() {
        const QString left = inputPath(false);
        const QString right = inputPath(true);
        if (left.isEmpty() || right.isEmpty()) {
            QMessageBox::information(this, text("两方合并输出"), text("请先选择左侧和右侧文本文件。"));
            return;
        }
        emit openTextMergeRequested(left, right);
    });
    fileMenu->addSeparator();
    printPreviewAction_ = fileMenu->addAction(text("打印预览..."));
    printPreviewAction_->setObjectName(QStringLiteral("textPrintPreviewAction"));
    printPreviewAction_->setEnabled(false);
    connect(printPreviewAction_, &QAction::triggered, this, &TextCompareDialog::printPreview);
    exportPdfAction_ = fileMenu->addAction(text("导出 PDF..."));
    exportPdfAction_->setObjectName(QStringLiteral("textExportPdfAction"));
    exportPdfAction_->setEnabled(false);
    connect(exportPdfAction_, &QAction::triggered, this, &TextCompareDialog::promptExportPdf);
    QMenu* editMenu = menuBar->addMenu(text("编辑(E)"));
    addButtonAction(editMenu, text("主窗格编辑"), editButton_);
    undoEditAction_ = editMenu->addAction(text("撤销编辑 (Ctrl+Z)"));
    undoEditAction_->setObjectName(QStringLiteral("textUndoEditAction"));
    connect(undoEditAction_, &QAction::triggered, this, [this]() {
        if (!inlineEditing_) return;
        TextPreviewEdit* ed = focusedPreview();
        if (!ed) ed = leftPreview_;
        if (ed && ed->document()->isUndoAvailable()) {
            ed->undo();
            setInlineDirty();
            scheduleInlineRecompare();
        }
    });
    redoEditAction_ = editMenu->addAction(text("重做编辑 (Ctrl+Y)"));
    redoEditAction_->setObjectName(QStringLiteral("textRedoEditAction"));
    connect(redoEditAction_, &QAction::triggered, this, [this]() {
        if (!inlineEditing_) return;
        TextPreviewEdit* ed = focusedPreview();
        if (!ed) ed = leftPreview_;
        if (ed && ed->document()->isRedoAvailable()) {
            ed->redo();
            setInlineDirty();
            scheduleInlineRecompare();
        }
    });
    connect(editMenu, &QMenu::aboutToShow, this, [this]() {
        TextPreviewEdit* ed = focusedPreview();
        if (!ed) ed = leftPreview_;
        undoEditAction_->setEnabled(inlineEditing_ && ed && ed->document()->isUndoAvailable());
        redoEditAction_->setEnabled(inlineEditing_ && ed && ed->document()->isRedoAvailable());
        const bool canCopySel = !thread_ && previewDocumentsLoaded_;
        if (copySelectionToRightAction_) copySelectionToRightAction_->setEnabled(canCopySel);
        if (copySelectionToLeftAction_) copySelectionToLeftAction_->setEnabled(canCopySel);
    });
    editMenu->addSeparator();
    editMenu->addAction(copyToRightAction_);
    editMenu->addAction(copyToLeftAction_);
    copySelectionToRightAction_ = editMenu->addAction(text("复制当前行/选区到右侧"));
    copySelectionToRightAction_->setObjectName(QStringLiteral("textCopySelectionToRightAction"));
    connect(copySelectionToRightAction_, &QAction::triggered, this,
            [this]() { copySelectedLinesInline(true); });
    copySelectionToLeftAction_ = editMenu->addAction(text("复制当前行/选区到左侧"));
    copySelectionToLeftAction_->setObjectName(QStringLiteral("textCopySelectionToLeftAction"));
    connect(copySelectionToLeftAction_, &QAction::triggered, this,
            [this]() { copySelectedLinesInline(false); });
    QAction* replaceMenuAct = editMenu->addAction(text("查找与替换 (Ctrl+H)..."));
    replaceMenuAct->setObjectName(QStringLiteral("textFindReplaceAction"));
    connect(replaceMenuAct, &QAction::triggered, this, [this]() { showFindBar(true); });
    editMenu->addSeparator();
    pasteLeftAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                           text("粘贴剪贴板到左侧"));
    pasteLeftAction_->setObjectName(QStringLiteral("textPasteLeftAction"));
    pasteLeftAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    pasteLeftAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pasteLeftAction_->setToolTip(text("将系统剪贴板文本载入左侧窗格并即时比较"));
    pasteRightAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                            text("粘贴剪贴板到右侧"));
    pasteRightAction_->setObjectName(QStringLiteral("textPasteRightAction"));
    pasteRightAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    pasteRightAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pasteRightAction_->setToolTip(text("将系统剪贴板文本载入右侧窗格并即时比较"));
    compareClipAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                             text("与剪贴板比较"));
    compareClipAction_->setObjectName(QStringLiteral("textCompareClipboardAction"));
    compareClipAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+V")));
    compareClipAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    compareClipAction_->setToolTip(text("将剪贴板内容载入空白侧或当前焦点侧并立即比较"));
    connect(pasteLeftAction_, &QAction::triggered, this, [this]() { pasteClipboard(false); });
    connect(pasteRightAction_, &QAction::triggered, this, [this]() { pasteClipboard(true); });
    connect(compareClipAction_, &QAction::triggered, this, &TextCompareDialog::compareClipboard);
    editMenu->addSeparator();
    editMenu->addAction(alignWithAction_);
    editMenu->addAction(isolateLinesAction_);
    editMenu->addSeparator();
    editMenu->addAction(undoManualAlignmentAction_);
    editMenu->addAction(redoManualAlignmentAction_);
    editMenu->addAction(clearManualAlignmentsAction_);
    QMenu* searchMenu = menuBar->addMenu(text("搜索(R)"));
    searchMenu->addAction(nextDifferenceAction_);
    searchMenu->addAction(previousDifferenceAction_);
    prevInlineDiffAction_ = searchMenu->addAction(text("上一行内字符差异"));
    prevInlineDiffAction_->setObjectName(QStringLiteral("textPrevInlineDiffAction"));
    prevInlineDiffAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Left")));
    prevInlineDiffAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    prevInlineDiffAction_->setEnabled(false);
    connect(prevInlineDiffAction_, &QAction::triggered, this, [this]() { stepInlineDifference(-1); });
    nextInlineDiffAction_ = searchMenu->addAction(text("下一行内字符差异"));
    nextInlineDiffAction_->setObjectName(QStringLiteral("textNextInlineDiffAction"));
    nextInlineDiffAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Right")));
    nextInlineDiffAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    nextInlineDiffAction_->setEnabled(false);
    connect(nextInlineDiffAction_, &QAction::triggered, this, [this]() { stepInlineDifference(1); });
    searchMenu->addSeparator();
    previousSectionAction_ = searchMenu->addAction(text("上一差异区段"));
    nextSectionAction_ = searchMenu->addAction(text("下一差异区段"));
    previousSectionAction_->setObjectName(previousDifferenceButton_->objectName() + QStringLiteral("MenuAction"));
    nextSectionAction_->setObjectName(nextDifferenceButton_->objectName() + QStringLiteral("MenuAction"));
    connect(previousSectionAction_, &QAction::changed, previousDifferenceButton_, [this]() {
        previousDifferenceButton_->setEnabled(previousSectionAction_->isEnabled());
    });
    connect(nextSectionAction_, &QAction::changed, nextDifferenceButton_, [this]() {
        nextDifferenceButton_->setEnabled(nextSectionAction_->isEnabled());
    });
    connect(previousDifferenceButton_, &QToolButton::clicked, previousSectionAction_, &QAction::trigger);
    connect(nextDifferenceButton_, &QToolButton::clicked, nextSectionAction_, &QAction::trigger);
    searchMenu->addSeparator();
    QMenu* toggleBookmarkMenu = searchMenu->addMenu(text("切换编号书签"));
    QMenu* goToBookmarkMenu = searchMenu->addMenu(text("转到编号书签"));
    for (int number = 0; number <= 9; ++number) {
        QAction* toggleAction = toggleBookmarkMenu->addAction(
            text("书签 %1").arg(number));
        toggleAction->setObjectName(
            QStringLiteral("textToggleBookmark%1Action").arg(number));
        toggleAction->setShortcut(QKeySequence(
            QStringLiteral("Ctrl+Shift+%1").arg(number)));
        toggleAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        toggleAction->setToolTip(
            text("在当前比较行切换编号书签 %1").arg(number));
        connect(toggleAction, &QAction::triggered, this,
                [this, number]() { toggleTextBookmark(number); });
        toggleBookmarkActions_.append(toggleAction);

        QAction* goToAction = goToBookmarkMenu->addAction(
            text("书签 %1").arg(number));
        goToAction->setObjectName(
            QStringLiteral("textGoToBookmark%1Action").arg(number));
        goToAction->setShortcut(QKeySequence(
            QStringLiteral("Ctrl+%1").arg(number)));
        goToAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        goToAction->setToolTip(
            text("转到编号书签 %1").arg(number));
        connect(goToAction, &QAction::triggered, this,
                [this, number]() { goToBookmark(number); });
        goToBookmarkActions_.append(goToAction);
    }
    searchMenu->addAction(clearBookmarksAction_);
    connect(clearBookmarksAction_, &QAction::triggered, this,
            [this]() { clearTextBookmarks(true); });
    QMenu* viewMenu = menuBar->addMenu(text("视图(V)"));
    const QList<QToolButton*> shellFilterButtons = {
        allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_};
    for (int i = 0; i < shellFilterButtons.size(); ++i) {
        auto* button = shellFilterButtons.at(i);
        auto* action = viewMenu->addAction(button->text());
        filterActions_[i] = action;
        action->setObjectName(button->objectName() + QStringLiteral("MenuAction"));
        action->setCheckable(true);
        action->setChecked(i == previewFilter_);
        action->setToolTip(button->toolTip());
        connect(action, &QAction::changed, button, [action, button]() {
            button->setEnabled(action->isEnabled());
            button->setChecked(action->isChecked());
        });
        connect(button, &QToolButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::triggered, this, [this, i]() { applyPreviewFilter(i); });
    }
    addButtonAction(viewMenu, text("差异列表"), differenceListButton_);
    viewMenu->addSeparator();
    QAction* visibleWhitespaceAction = viewMenu->addAction(text("可见空白字符"));
    visibleWhitespaceAction->setObjectName(
        QStringLiteral("textVisibleWhitespaceAction"));
    visibleWhitespaceAction->setCheckable(true);
    visibleWhitespaceAction->setChecked(false);
    visibleWhitespaceAction->setToolTip(text("显示或隐藏左右编辑窗中的空格和制表符"));
    connect(visibleWhitespaceAction, &QAction::toggled, this,
            [this](bool visible) {
        for (QPlainTextEdit* preview : {leftPreview_, rightPreview_}) {
            QTextOption option = preview->document()->defaultTextOption();
            QTextOption::Flags flags = option.flags();
            flags.setFlag(QTextOption::ShowTabsAndSpaces, visible);
            option.setFlags(flags);
            preview->document()->setDefaultTextOption(option);
        }
    });
    QAction* lineNumbersAction = viewMenu->addAction(text("行号"));
    lineNumbersAction->setObjectName(QStringLiteral("textLineNumbersAction"));
    lineNumbersAction->setCheckable(true);
    lineNumbersAction->setChecked(true);
    lineNumbersAction->setToolTip(text("显示或隐藏左右编辑窗的行号"));
    connect(lineNumbersAction, &QAction::toggled, this,
            [this](bool visible) {
        leftPreview_->setLineNumbers(visible);
        rightPreview_->setLineNumbers(visible);
    });
    QAction* syntaxHighlightingAction = viewMenu->addAction(text("语法高亮"));
    syntaxHighlightingAction->setObjectName(
        QStringLiteral("textSyntaxHighlightingAction"));
    syntaxHighlightingAction->setCheckable(true);
    syntaxHighlightingAction->setChecked(true);
    syntaxHighlightingAction->setToolTip(
        text("显示或隐藏轻量源码语法着色；当前不提供完整文件格式规则"));
    connect(syntaxHighlightingAction, &QAction::toggled, this,
            [this](bool enabled) {
        leftSyntaxHighlighter_->setHighlightingEnabled(enabled);
        rightSyntaxHighlighter_->setHighlightingEnabled(enabled);
    });
    QAction* wordWrapAction = viewMenu->addAction(text("自动换行"));
    wordWrapAction->setObjectName(QStringLiteral("textWordWrapAction"));
    wordWrapAction->setCheckable(true);
    wordWrapAction->setChecked(false);
    wordWrapAction->setToolTip(text("启用或禁用左右编辑窗中的长行换行"));
    connect(wordWrapAction, &QAction::toggled, this,
            [this](bool enabled) {
        const QPlainTextEdit::LineWrapMode mode = enabled
            ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap;
        leftPreview_->setLineWrapMode(mode);
        rightPreview_->setLineWrapMode(mode);
    });
    QAction* rulerAction = viewMenu->addAction(text("标尺"));
    rulerAction->setObjectName(QStringLiteral("textRulerAction"));
    rulerAction->setCheckable(true);
    rulerAction->setChecked(true);
    rulerAction->setToolTip(text("显示或隐藏左右编辑窗底部的行详情标尺"));
    connect(rulerAction, &QAction::toggled, this,
            [this](bool visible) {
        leftRulerWidget_->setVisible(visible);
        rightRulerWidget_->setVisible(visible);
    });
    QAction* thumbnailAction = viewMenu->addAction(text("缩略图"));
    thumbnailAction->setObjectName(QStringLiteral("textThumbnailAction"));
    thumbnailAction->setCheckable(true);
    thumbnailAction->setChecked(true);
    thumbnailAction->setToolTip(text("显示或隐藏编辑窗左侧的差异缩略图"));
    connect(thumbnailAction, &QAction::toggled,
            overview_, &QWidget::setVisible);
    QAction* textDetailsAction = viewMenu->addAction(text("文本详情"));
    textDetailsAction->setObjectName(QStringLiteral("textDetailsAction"));
    textDetailsAction->setCheckable(true);
    textDetailsAction->setChecked(false);
    textDetailsAction->setToolTip(text("显示或隐藏编辑窗底部的文本详情面板"));
    viewMenu->addAction(hexDetailsAction_);
    viewMenu->addAction(alignmentDetailsAction_);
    QAction* fileInfoAction = viewMenu->addAction(text("文件信息"));
    fileInfoAction->setObjectName(QStringLiteral("textFileInfoAction"));
    fileInfoAction->setCheckable(true);
    fileInfoAction->setChecked(true);
    fileInfoAction->setToolTip(text("显示或隐藏左右编辑窗顶部的文件信息"));
    QAction* toolbarAction = viewMenu->addAction(text("工具栏"));
    toolbarAction->setObjectName(QStringLiteral("textToolbarAction"));
    toolbarAction->setCheckable(true);
    toolbarAction->setChecked(true);
    toolbarAction->setToolTip(text("显示或隐藏文本比较工具栏"));
    const int menuBarHeight = embeddedMode ? 0 : menuBar->sizeHint().height();
    const int menuBarSpacing = topLayout->spacing();
    if (!embeddedMode) {
        menuBar->setFixedHeight(menuBarHeight);
        topArea->setFixedHeight(128 - menuBarHeight - menuBarSpacing);
    } else {
        menuBar->hide();
        titleBar_->hide();
        topArea->setMinimumHeight(0);
        topArea->setMaximumHeight(QWIDGETSIZE_MAX);
        topArea->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    }
    const int toolbarHeight = controls->sizeHint().height();
    const auto setTopHeight = [topArea, metadataPanel, controls,
                                      menuBarHeight, menuBarSpacing,
                                      toolbarHeight, embeddedMode, this]() {
        if (embeddedMode) {
            return;
        }
        const bool showMeta = !metadataPanel->isHidden();
        const bool showAdv = !advancedWidget_->isHidden();
        int baseHeight = showMeta ? 128 : 110;
        if (showAdv) {
            const int advH = qMax(54, advancedWidget_->sizeHint().height());
            baseHeight = (showMeta ? 128 : 110) + advH + 4;
        }
        topArea->setFixedHeight(baseHeight
                                - menuBarHeight - menuBarSpacing
                                - (controls->isHidden() ? toolbarHeight : 0));
    };
    connect(fileInfoAction, &QAction::toggled, this,
            [metadataPanel, setTopHeight](bool visible) {
        metadataPanel->setVisible(visible);
        setTopHeight();
    });
    connect(toolbarAction, &QAction::toggled, this,
            [controls, setTopHeight](bool visible) {
        controls->setVisible(visible);
        setTopHeight();
    });
    metadataPanel->setVisible(fileInfoAction->isChecked());
    setTopHeight();
    QMenu* toolsMenu = menuBar->addMenu(text("工具(T)"));
    addButtonAction(toolsMenu, text("高级规则"), advancedButton_);
    if (appMenus.settings) toolsMenu->addAction(appMenus.settings);
    QMenu* helpMenu = menuBar->addMenu(text("帮助(H)"));
    QAction* helpAction = helpMenu->addAction(text("文本比较说明"));
    helpMenu->addActions(appMenus.help);
    connect(helpAction, &QAction::triggered, this, [this]() {
        QMessageBox::information(
            this, text("文本比较说明"),
            text("左右正文同步滚动；差异概览可点击跳转；F7/F8 定位上一差异区段或下一差异区段。"));
    });
    connect(hexDetailsAction_, &QAction::toggled, this, [this]() {
        setLineDetails(currentDifference_);
    });
    connect(alignmentDetailsAction_, &QAction::toggled, this, [this]() {
        setLineDetails(currentDifference_);
    });
    topArea->addExtension(metadataPanel);
    topArea->addExtension(sessionAdvancedRow);

    QFrame* detailArea = new QFrame(this);
    detailArea_ = detailArea;
    detailArea->setObjectName(QStringLiteral("textDetailArea"));
    detailArea->setFrameShape(QFrame::StyledPanel);
    detailArea->setFixedHeight(104);
    connect(textDetailsAction, &QAction::toggled,
            detailArea, &QWidget::setVisible);
    detailArea->setVisible(textDetailsAction->isChecked());
    QVBoxLayout* detailLayout = new QVBoxLayout(detailArea);
    detailLayout->setContentsMargins(0, 2, 0, 2);
    detailLayout->setSpacing(1);
    QHBoxLayout* detailHeaderLayout = new QHBoxLayout;
    detailHeaderLayout->setContentsMargins(0, 0, 0, 0);
    detailHeaderLayout->setSpacing(8);
    detailHeaderLayout->addWidget(differencePositionLabel_);
    detailHeaderLayout->addWidget(differenceDetailLabel_, 1);
    prevInlineDiffButton_ = new QToolButton(detailArea);
    prevInlineDiffButton_->setObjectName(QStringLiteral("textPrevInlineDiffButton"));
    prevInlineDiffButton_->setText(text("◀ 行内"));
    prevInlineDiffButton_->setAutoRaise(true);
    prevInlineDiffButton_->setToolTip(text("跳转到当前行的上一处字符差异 (Alt+Shift+Left)"));
    prevInlineDiffButton_->setEnabled(false);
    prevInlineDiffButton_->hide();
    inlineDiffPosLabel_ = new QLabel(text("行内 0 / 0"), detailArea);
    inlineDiffPosLabel_->setObjectName(QStringLiteral("textInlineDiffPosLabel"));
    inlineDiffPosLabel_->hide();
    nextInlineDiffButton_ = new QToolButton(detailArea);
    nextInlineDiffButton_->setObjectName(QStringLiteral("textNextInlineDiffButton"));
    nextInlineDiffButton_->setText(text("行内 ▶"));
    nextInlineDiffButton_->setAutoRaise(true);
    nextInlineDiffButton_->setToolTip(text("跳转到当前行的下一处字符差异 (Alt+Shift+Right)"));
    nextInlineDiffButton_->setEnabled(false);
    nextInlineDiffButton_->hide();
    connect(prevInlineDiffButton_, &QToolButton::clicked, this, [this]() { stepInlineDifference(-1); });
    connect(nextInlineDiffButton_, &QToolButton::clicked, this, [this]() { stepInlineDifference(1); });
    detailHeaderLayout->addWidget(prevInlineDiffButton_);
    detailHeaderLayout->addWidget(inlineDiffPosLabel_);
    detailHeaderLayout->addWidget(nextInlineDiffButton_);
    detailLayout->addLayout(detailHeaderLayout);
    QVBoxLayout* lineDetailLayout = new QVBoxLayout;
    lineDetailLayout->setContentsMargins(0, 0, 0, 0);
    lineDetailLayout->setSpacing(0);
    lineDetailLayout->addWidget(leftLineDetailLabel_);
    lineDetailLayout->addWidget(rightLineDetailLabel_);
    detailLayout->addLayout(lineDetailLayout);
    detailAlignView_ = new QPlainTextEdit(detailArea);
    detailAlignView_->setObjectName(QStringLiteral("textDetailAlignView"));
    detailAlignView_->setReadOnly(true);
    detailAlignView_->setLineWrapMode(QPlainTextEdit::NoWrap);
    detailAlignView_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detailAlignView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    detailAlignView_->setFont(apptheme::monoFont(9));
    detailAlignView_->setFixedHeight(48);
    detailAlignView_->setFrameShape(QFrame::NoFrame);
    detailLayout->addWidget(detailAlignView_);

    structuredBadgeLabel_ = new QLabel(this);
    structuredBadgeLabel_->setObjectName(QStringLiteral("textStructuredBadge"));
    structuredBadgeLabel_->setProperty("statusPill", true);
    structuredBadgeLabel_->hide();
    sessionStatusBar->addIndicator(statusIconLabel_, true);
    sessionStatusBar->addIndicator(comparisonStateLabel_);
    sessionStatusBar->addIndicator(structuredBadgeLabel_);
    sessionStatusBar->addIndicator(editModeLabel_);
    sessionStatusBar->addIndicator(encodingLabel_);
    sessionStatusBar->addIndicator(loadTimeLabel_);
    progressBar_->setMaximumWidth(180);

    QTabBar* sessionTabs = workflowux::createTitle(
        this, text("文本比较"));

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (!embeddedMode) {
        layout->addWidget(titleBar_);
    }
    auto* shell = new workflowux::CompareShell(
        topArea, sessionContent, sessionStatusBar, this, detailArea);
    auto* shellLayout = static_cast<QVBoxLayout*>(shell->layout());
    shellLayout->insertWidget(0, sessionTabs);
    if (!embeddedMode) {
        shellLayout->insertSpacing(0, menuBarSpacing);
    } else {
        sessionTabs->hide();
    }
    shellLayout->insertWidget(0, menuBar);
    recompareAction_->setParent(shell);
    cancelAction_->setParent(shell);
    swapAction_->setParent(shell);
    for (QAction* action : filterActions_) action->setParent(shell);
    previousSectionAction_->setParent(shell);
    nextSectionAction_->setParent(shell);
    previousDifferenceAction_->setParent(shell);
    nextDifferenceAction_->setParent(shell);
    layout->addWidget(shell, 1);
    statusLabel_->setWordWrap(true);

    connect(leftButton_, &QPushButton::clicked, this, &TextCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &TextCompareDialog::browseRight);
    if (QLineEdit* le = leftEdit_->lineEdit()) {
        connect(le, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    if (QLineEdit* re = rightEdit_->lineEdit()) {
        connect(re, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(homeButton_, &QToolButton::clicked, this, &TextCompareDialog::close);
    connect(startButton_, &QToolButton::clicked, recompareAction_, &QAction::trigger);
    connect(cancelButton_, &QPushButton::clicked, cancelAction_, &QAction::trigger);
    connect(exportButton_, &QPushButton::clicked, this, &TextCompareDialog::exportReport);
    connect(editButton_, &QPushButton::clicked, this, &TextCompareDialog::openEditor);
    connect(leftSaveButton_, &QToolButton::clicked,
            this, &TextCompareDialog::saveInlineLeft);
    connect(rightSaveButton_, &QToolButton::clicked,
            this, &TextCompareDialog::saveInlineRight);
    connect(inlineRecompareTimer_, &QTimer::timeout,
            this, &TextCompareDialog::recompareInlineText);
    connect(leftPreview_, &QPlainTextEdit::textChanged,
            this, &TextCompareDialog::scheduleInlineRecompare);
    connect(rightPreview_, &QPlainTextEdit::textChanged,
            this, &TextCompareDialog::scheduleInlineRecompare);
    connect(leftPreview_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { setInlineDirty(); });
    connect(rightPreview_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { setInlineDirty(); });
    connect(copyToRightAction_, &QAction::triggered,
            this, [this]() { openSectionEditor(true); });
    connect(copyToLeftAction_, &QAction::triggered,
            this, [this]() { openSectionEditor(false); });
    connect(alignWithAction_, &QAction::triggered,
            this, &TextCompareDialog::beginManualAlignment);
    connect(isolateLinesAction_, &QAction::triggered,
            this, &TextCompareDialog::isolateSelectedLines);
    connect(undoManualAlignmentAction_, &QAction::triggered,
            this, &TextCompareDialog::undoManualAlignment);
    connect(redoManualAlignmentAction_, &QAction::triggered,
            this, &TextCompareDialog::redoManualAlignment);
    connect(clearManualAlignmentsAction_, &QAction::triggered,
            this, &TextCompareDialog::clearAlignAll);
    leftPreview_->setAlignHandler(
        [this](quint64 line) { return completeManualAlignment(true, line); });
    rightPreview_->setAlignHandler(
        [this](quint64 line) { return completeManualAlignment(false, line); });
    connect(previousDifferenceAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        int row = currentDifference_ > 0 ? currentDifference_ - 1 : differences_.size() - 1;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(nextDifferenceAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        int row = currentDifference_ >= 0 ? currentDifference_ + 1 : 0;
        if (row >= differences_.size()) row = 0;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    leftPreview_->setCopyHandler([this](int row) {
        if (row >= 0 && row < differences_.size()) {
            showDifferencePreview(row);
        }
        openSectionEditor(true);
    });
    rightPreview_->setCopyHandler([this](int row) {
        if (row >= 0 && row < differences_.size()) {
            showDifferencePreview(row);
        }
        openSectionEditor(false);
    });
    connect(swapAction_, &QAction::triggered, this, [this]() {
        if (inlineEditing_) {
            if (thread_) return;
            applyingInlineDocument_ = true;
            const QString leftText = leftPreview_->toPlainText();
            const QString rightText = rightPreview_->toPlainText();
            const bool leftMod = leftPreview_->document()->isModified();
            const bool rightMod = rightPreview_->document()->isModified();
            std::swap(inlineLeftSnapshot_, inlineRightSnapshot_);
            std::swap(comparedLeftPath_, comparedRightPath_);
            const QString leftPath = pathText(leftEdit_);
            setPathText(leftEdit_, pathText(rightEdit_));
            setPathText(rightEdit_, leftPath);
            leftPreview_->setPlainText(rightText);
            rightPreview_->setPlainText(leftText);
            leftPreview_->document()->setModified(rightMod);
            rightPreview_->document()->setModified(leftMod);
            applyingInlineDocument_ = false;
            const QString leftMeta = leftMetadataLabel_->text();
            leftMetadataLabel_->setText(rightMetadataLabel_->text());
            rightMetadataLabel_->setText(leftMeta);
            encodingLabel_->setText(encodingCapsuleText(pathText(leftEdit_), pathText(rightEdit_)));
            recompareInlineText();
            return;
        }
        const QString leftPath = pathText(leftEdit_);
        setPathText(leftEdit_, pathText(rightEdit_));
        setPathText(rightEdit_, leftPath);
        rememberCurrentPaths();
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
        encodingLabel_->setText(encodingCapsuleText(pathText(leftEdit_), pathText(rightEdit_)));
        if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    const auto sectionStartForRow = [this](int row) {
        row = qBound(0, row, differences_.size() - 1);
        while (row > 0
               && differenceBlockA_.value(row, -1)
                   == differenceBlockA_.value(row - 1, -1) + 1
               && differenceBlockB_.value(row, -1)
                   == differenceBlockB_.value(row - 1, -1) + 1) {
            --row;
        }
        return row;
    };
    connect(previousSectionAction_, &QAction::triggered, this, [this, sectionStartForRow]() {
        if (differences_.isEmpty()) return;
        const QPair<int, int> section = currentDifferenceSection();
        int row = section.first > 0 ? section.first - 1 : differences_.size() - 1;
        row = sectionStartForRow(row);
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(nextSectionAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        const QPair<int, int> section = currentDifferenceSection();
        int row = section.first < 0 ? 0 : section.first + section.second;
        if (row >= differences_.size()) row = 0;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(differenceListButton_, &QPushButton::toggled, this, [this](bool visible) {
        table_->setVisible(visible);
        differenceListButton_->setText(visible ? text("隐藏差异列表") : text("显示差异列表"));
    });
    connect(advancedButton_, &QToolButton::toggled, this,
            [this, setTopHeight](bool visible) {
        advancedWidget_->setVisible(visible);
        if (QWidget* advancedRow = advancedWidget_->parentWidget()) {
            advancedRow->setVisible(visible);
        }
        setTopHeight();
    });
    connect(leftEdit_->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        rememberPath(leftEdit_, pathText(leftEdit_));
        leftEdit_->lineEdit()->setCursorPosition(0);
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
    });
    connect(rightEdit_->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        rememberPath(rightEdit_, pathText(rightEdit_));
        rightEdit_->lineEdit()->setCursorPosition(0);
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
    });
    connect(leftEdit_, &QComboBox::activated, this, [this](int) {
        rememberPath(leftEdit_, pathText(leftEdit_));
        leftEdit_->lineEdit()->setCursorPosition(0);
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
    });
    connect(rightEdit_, &QComboBox::activated, this, [this](int) {
        rememberPath(rightEdit_, pathText(rightEdit_));
        rightEdit_->lineEdit()->setCursorPosition(0);
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
    });
    connect(leftEdit_, &QComboBox::currentTextChanged, this,
            [this](const QString&) {
        clearTextBookmarks(false);
        clearAlign();
        emit sessionStateChanged();
    });
    connect(rightEdit_, &QComboBox::currentTextChanged, this,
            [this](const QString&) {
        clearTextBookmarks(false);
        clearAlign();
        emit sessionStateChanged();
    });
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(structuredFormatCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
        emit sessionStateChanged();
        if (thread_) return;
        if (inlineEditing_ && !applyingInlineDocument_) {
            recompareInlineText();
        } else if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(alignModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
        const auto mode = static_cast<textcompare::AlignMode>(
            alignModeCombo_->currentData().toInt());
        closenessCheck_->setEnabled(!thread_ && mode == textcompare::AlignMode::Standard);
        skewSpin_->setEnabled(!thread_ && mode != textcompare::AlignMode::Unaligned);
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(skewSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(closenessCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(neverAlignCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    for (QCheckBox* ruleCheck : {ignoreLeadWsCheck_, ignoreInnerWsCheck_, ignoreTrailWsCheck_,
                                 compareEolCheck_, ignoreCommentsCheck_, orphansImportantCheck_}) {
        connect(ruleCheck, &QCheckBox::toggled, this, [this](bool) {
            emit sessionStateChanged();
            if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
        });
    }
    connect(ignoreRegexEdit_, &QLineEdit::editingFinished, this, [this]() {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(replacementRulesEdit_, &QLineEdit::editingFinished, this, [this]() {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(detectMovedCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(minorDifferencesButton_, &QToolButton::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (thread_) return;
        if (inlineEditing_ && !applyingInlineDocument_) {
            recompareInlineText();
        } else if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(maxDifferencesSpin_, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int) { emit sessionStateChanged(); });
    connect(stopAtMaxCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(leftPreview_, &QPlainTextEdit::cursorPositionChanged,
            this, [this]() {
        syncBookmarks();
        syncAlign();
    });
    connect(rightPreview_, &QPlainTextEdit::cursorPositionChanged,
            this, [this]() {
        syncBookmarks();
        syncAlign();
    });
    const std::function<void(int)> expandFilteredLines = [this](int blockNumber) {
        const bool leftExpanded = leftPreview_->expandFoldAt(blockNumber);
        const bool rightExpanded = rightPreview_->expandFoldAt(blockNumber);
        if (leftExpanded || rightExpanded) {
            gutter_->update();
            updateOverviewViewport();
        }
    };
    leftPreview_->setFoldHandler(expandFilteredLines);
    rightPreview_->setFoldHandler(expandFilteredLines);
    gutter_->setCopyHandler([this](int row, bool leftToRight) {
        if (row >= 0 && row < differences_.size()) {
            table_->selectRow(row);
            showDifferencePreview(row);
        }
        applyHunkInline(row, leftToRight);
    });
    connect(overview_, &DiffOverviewWidget::differenceActivated, this, [this](int row) {
        if (row < 0 || row >= differences_.size()) return;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(overview_, &DiffOverviewWidget::logicalOffsetActivated,
            this, [this](quint64 logicalOffset) {
        if (overviewUsesPreviewLines_ && previewDocumentsLoaded_) {
            const quint64 totalLines = static_cast<quint64>((std::max)(
                leftPreview_->document()->blockCount(),
                rightPreview_->document()->blockCount()));
            if (totalLines == 0) return;
            const int maximum = leftPreview_->verticalScrollBar()->maximum();
            leftPreview_->verticalScrollBar()->setValue(static_cast<int>(
                logicalOffset * static_cast<quint64>(maximum) / totalLines));
            return;
        }
        const qint64 leftSize = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size());
        const qint64 rightSize = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
        const quint64 totalBytes = static_cast<quint64>((std::max)(leftSize, rightSize));
        if (totalBytes == 0) return;
        const int maximum = leftPreview_->verticalScrollBar()->maximum();
        leftPreview_->verticalScrollBar()->setValue(static_cast<int>(
            logicalOffset * static_cast<quint64>(maximum) / totalBytes));
    });
    connect(table_, &QTableView::doubleClicked, this, [this](const QModelIndex& index) {
        openSelectedOffset(index.row(), index.column());
    });
    connect(table_, &QTableView::clicked, this, [this](const QModelIndex& index) {
        showDifferencePreview(index.row());
    });
    connect(leftPreview_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = leftPreview_->verticalScrollBar()->maximum();
        const int targetMaximum = rightPreview_->verticalScrollBar()->maximum();
        rightPreview_->verticalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
        gutter_->refreshLayout();
        updateOverviewViewport();
        leftPreview_->placeCopy();
        rightPreview_->placeCopy();
    });
    connect(rightPreview_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = rightPreview_->verticalScrollBar()->maximum();
        const int targetMaximum = leftPreview_->verticalScrollBar()->maximum();
        leftPreview_->verticalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
        gutter_->refreshLayout();
        updateOverviewViewport();
        leftPreview_->placeCopy();
        rightPreview_->placeCopy();
    });
    connect(leftPreview_->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = leftPreview_->horizontalScrollBar()->maximum();
        const int targetMaximum = rightPreview_->horizontalScrollBar()->maximum();
        rightPreview_->horizontalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
    });
    connect(rightPreview_->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = rightPreview_->horizontalScrollBar()->maximum();
        const int targetMaximum = leftPreview_->horizontalScrollBar()->maximum();
        leftPreview_->horizontalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
    });
    workflowux::configureExport(exportButton_, text("当前文本差异及完整比较结果"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_,
                                         previousDifferenceButton_, nextDifferenceButton_);
    workflowux::installLinkedFontZoom(this, {leftPreview_, rightPreview_, detailAlignView_});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                startButton_, cancelButton_, previousDifferenceButton_,
                                nextDifferenceButton_, advancedButton_, exportButton_,
                                leftPreview_, leftPreview_->copyButton(), rightPreview_,
                                rightPreview_->copyButton()});
    workflowux::setShellAction(homeButton_, workflowux::ShellHome);
    workflowux::setShellAction(sessionsButton_, workflowux::ShellSessions);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    workflowux::setShellAction(allFilterButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesFilterButton_,
                                            workflowux::ShellDifferences);
    workflowux::setShellAction(sameFilterButton_, workflowux::ShellSame);
    workflowux::setShellAction(previousDifferenceButton_,
                                            workflowux::ShellPreviousDifference);
    workflowux::setShellAction(nextDifferenceButton_,
                                            workflowux::ShellNextDifference);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(recompareAction_, workflowux::ShellReload);
    workflowux::setShellAction(swapAction_, workflowux::ShellSwap);
    workflowux::setShellAction(previousDifferenceAction_,
                                            workflowux::ShellPreviousDifference);
    workflowux::setShellAction(nextDifferenceAction_,
                                            workflowux::ShellNextDifference);
    const workflowux::ShellActionId filterActionIds[] = {
        workflowux::ShellAll,
        workflowux::ShellDifferences,
        workflowux::ShellSame
    };
    for (int index = 0; index < 3; ++index) {
        workflowux::setShellAction(filterActions_[index],
                                                filterActionIds[index]);
    }
    leftLineDetailLabel_->setText(text("» -"));
    rightLineDetailLabel_->setText(text("» -"));
    setRunning(false);
    workflowux::embedShell(this);
}

TextCompareDialog::~TextCompareDialog()
{
    if (thread_) {
        requestCancel();
        thread_->wait();
    }
}

bool TextCompareDialog::hasUnsavedChanges() const
{
    return hasInlineChanges();
}

QVector<QPair<int, quint64> > TextCompareDialog::textBookmarks() const
{
    QVector<QPair<int, quint64> > result;
    for (auto bookmark = textBookmarks_.cbegin();
         bookmark != textBookmarks_.cend(); ++bookmark) {
        result.append(qMakePair(bookmark.key(), bookmark.value()));
    }
    return result;
}

void TextCompareDialog::setTextBookmarks(
    const QVector<QPair<int, quint64> >& bookmarks)
{
    QMap<int, quint64> validated;
    for (const QPair<int, quint64>& bookmark : bookmarks) {
        if (bookmark.first < 0 || bookmark.first > 9 || bookmark.second == 0
            || validated.contains(bookmark.first)
            || validated.values().contains(bookmark.second)) {
            continue;
        }
        validated.insert(bookmark.first, bookmark.second);
    }
    if (textBookmarks_ == validated) {
        return;
    }
    textBookmarks_ = validated;
    markBookmarks();
    syncBookmarks();
    emit textBookmarksChanged();
    emit sessionStateChanged();
}

quint64 TextCompareDialog::currentBookmarkLine() const
{
    if (!previewDocumentsLoaded_) {
        return 0;
    }
    QWidget* focus = QApplication::focusWidget();
    TextPreviewEdit* preview = focus
        && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))
        ? rightPreview_ : leftPreview_;
    const int blockNumber = preview->textCursor().blockNumber();
    return blockNumber >= 0 ? static_cast<quint64>(blockNumber) + 1 : 0;
}

void TextCompareDialog::toggleTextBookmark(int number)
{
    if (number < 0 || number > 9) {
        statusLabel_->setText(text("文本书签编号必须在 0 到 9 之间。"));
        return;
    }
    const quint64 line = currentBookmarkLine();
    if (line == 0) {
        statusLabel_->setText(text("当前没有可添加文本书签的比较行。"));
        return;
    }

    if (textBookmarks_.value(number, 0) == line) {
        textBookmarks_.remove(number);
        statusLabel_->setText(text("已删除文本书签 %1（第 %2 行）。")
                                  .arg(number).arg(line));
    } else {
        int existingNumber = -1;
        for (auto bookmark = textBookmarks_.cbegin();
             bookmark != textBookmarks_.cend(); ++bookmark) {
            if (bookmark.value() == line) {
                existingNumber = bookmark.key();
                break;
            }
        }
        if (existingNumber >= 0) {
            textBookmarks_.remove(existingNumber);
        }
        textBookmarks_.insert(number, line);
        statusLabel_->setText(text("已添加文本书签 %1：第 %2 行。")
                                  .arg(number).arg(line));
    }
    markBookmarks();
    syncBookmarks();
    emit textBookmarksChanged();
    emit sessionStateChanged();
}

void TextCompareDialog::goToBookmark(int number)
{
    if (!textBookmarks_.contains(number)) {
        statusLabel_->setText(text("文本书签 %1 不存在。").arg(number));
        return;
    }
    if (previewFilter_ != 0) {
        applyPreviewFilter(0);
    }

    const quint64 line = textBookmarks_.value(number);
    bool positioned = false;
    for (TextPreviewEdit* preview : {leftPreview_, rightPreview_}) {
        if (line > static_cast<quint64>(preview->document()->blockCount())) {
            continue;
        }
        const int blockNumber = static_cast<int>(line - 1);
        const QTextBlock block = preview->document()->findBlockByNumber(blockNumber);
        if (!block.isValid()) {
            continue;
        }
        preview->setTextCursor(QTextCursor(block));
        preview->centerCursor();
        positioned = true;
    }
    if (!positioned) {
        statusLabel_->setText(text("文本书签 %1 的第 %2 行已超出当前文本范围。")
                                  .arg(number).arg(line));
        return;
    }
    statusLabel_->setText(text("文本书签 %1：第 %2 行。")
                              .arg(number).arg(line));
    syncBookmarks();
}

void TextCompareDialog::clearTextBookmarks(bool showStatus)
{
    if (textBookmarks_.isEmpty()) {
        return;
    }
    textBookmarks_.clear();
    markBookmarks();
    syncBookmarks();
    if (showStatus) {
        statusLabel_->setText(text("已清空全部文本书签。"));
    }
    emit textBookmarksChanged();
    emit sessionStateChanged();
}

void TextCompareDialog::syncBookmarks()
{
    const bool idle = thread_ == 0;
    const bool canToggle = idle && currentBookmarkLine() != 0;
    for (int number = 0; number < toggleBookmarkActions_.size(); ++number) {
        toggleBookmarkActions_.at(number)->setEnabled(canToggle);
    }
    for (int number = 0; number < goToBookmarkActions_.size(); ++number) {
        goToBookmarkActions_.at(number)->setEnabled(
            idle && textBookmarks_.contains(number));
    }
    clearBookmarksAction_->setEnabled(idle && !textBookmarks_.isEmpty());
}

void TextCompareDialog::markBookmarks()
{
    leftPreview_->setBookmarks(textBookmarks_);
    rightPreview_->setBookmarks(textBookmarks_);
}

int TextCompareDialog::manualAlignmentCount() const
{
    return manualAlignments_.size();
}

TextPreviewEdit* TextCompareDialog::focusedPreview() const
{
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))) {
        return rightPreview_;
    }
    if (focus && (focus == leftPreview_ || leftPreview_->isAncestorOf(focus))) {
        return leftPreview_;
    }
    const bool leftSelected = leftPreview_->textCursor().hasSelection();
    const bool rightSelected = rightPreview_->textCursor().hasSelection();
    if (leftSelected != rightSelected) {
        return leftSelected ? leftPreview_ : rightPreview_;
    }
    return lastFocusedRight_ ? rightPreview_ : leftPreview_;
}

QPair<quint64, quint64> TextCompareDialog::selectedRange(
    TextPreviewEdit* preview) const
{
    if (!preview || !previewDocumentsLoaded_) return qMakePair(quint64(0), quint64(0));
    const QTextCursor cursor = preview->textCursor();
    const int firstPosition = cursor.selectionStart();
    const int lastPosition = cursor.selectionEnd() > firstPosition
        ? cursor.selectionEnd() - 1 : firstPosition;
    QTextBlock block = preview->document()->findBlock(firstPosition);
    const QTextBlock lastBlock = preview->document()->findBlock(lastPosition);
    if (!block.isValid() || !lastBlock.isValid()) {
        return qMakePair(quint64(0), quint64(0));
    }

    quint64 firstLine = 0;
    quint64 previousLine = 0;
    while (block.isValid()) {
        const quint64 sourceLine = preview->sourceLineAt(block.blockNumber());
        if (sourceLine == 0 || (previousLine != 0 && sourceLine != previousLine + 1)) {
            return qMakePair(quint64(0), quint64(0));
        }
        if (firstLine == 0) firstLine = sourceLine;
        previousLine = sourceLine;
        if (block == lastBlock) break;
        block = block.next();
    }
    return qMakePair(firstLine, previousLine);
}

void TextCompareDialog::beginManualAlignment()
{
    if (!comparisonAvailable_ || !previewDocumentsLoaded_ || inlineEditing_ || thread_) {
        statusLabel_->setText(text("当前没有可进行手工对齐的只读文本结果。"));
        return;
    }
    if (previewFilter_ != 0) applyPreviewFilter(0);
    TextPreviewEdit* source = focusedPreview();
    const QPair<quint64, quint64> range = selectedRange(source);
    if (range.first == 0) {
        statusLabel_->setText(text("请选择当前侧连续的实际源文件行，不能包含对齐占位行。"));
        return;
    }
    pendingManualAlignmentRange_ = range;
    pendingAlignLeft_ = source == leftPreview_;
    manualAlignmentPending_ = true;
    setProperty("textManualAlignmentPending", true);
    statusLabel_->setText(text("已选择%1第 %2–%3 行；请单击%4目标行完成手工对齐。")
                              .arg(pendingAlignLeft_ ? text("左侧") : text("右侧"))
                              .arg(range.first).arg(range.second)
                              .arg(pendingAlignLeft_ ? text("右侧") : text("左侧")));
    syncAlign();
}

bool TextCompareDialog::completeManualAlignment(bool targetIsLeft, quint64 targetLine)
{
    if (!manualAlignmentPending_) return false;
    if (targetIsLeft == pendingAlignLeft_) {
        statusLabel_->setText(text("手工对齐目标必须位于另一侧；请单击另一侧实际源文件行。"));
        return true;
    }
    if (targetLine == 0) {
        statusLabel_->setText(text("对齐占位行不能作为手工对齐目标，请选择实际源文件行。"));
        return true;
    }

    const quint64 selectedCount = pendingManualAlignmentRange_.second
        - pendingManualAlignmentRange_.first + 1;
    TextPreviewEdit* target = targetIsLeft ? leftPreview_ : rightPreview_;
    const quint64 targetMaximum = target->maximumSourceLine();
    if (targetLine > targetMaximum) {
        statusLabel_->setText(text("手工对齐目标行已超出当前文本范围。"));
        return true;
    }

    TextManualAlignment alignment;
    alignment.kind = TextManualAlignment::AlignLines;
    if (pendingAlignLeft_) {
        alignment.firstLineA = pendingManualAlignmentRange_.first;
        alignment.lastLineA = pendingManualAlignmentRange_.second;
        alignment.firstLineB = targetLine;
        alignment.lastLineB = (std::min)(targetMaximum,
            targetLine + selectedCount - 1);
    } else {
        alignment.firstLineB = pendingManualAlignmentRange_.first;
        alignment.lastLineB = pendingManualAlignmentRange_.second;
        alignment.firstLineA = targetLine;
        alignment.lastLineA = (std::min)(targetMaximum,
            targetLine + selectedCount - 1);
    }
    if (manualAlignmentConflicts(alignment)) {
        statusLabel_->setText(text("新的手工对齐与现有规则交叉或重叠；请先撤销或清除冲突规则。"));
        return true;
    }

    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.append(alignment);
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已手工对齐：左侧第 %1–%2 行 ↔ 右侧第 %3–%4 行；文件内容未修改。")
                              .arg(alignment.firstLineA).arg(alignment.lastLineA)
                              .arg(alignment.firstLineB).arg(alignment.lastLineB));
    return true;
}

void TextCompareDialog::isolateSelectedLines()
{
    if (!comparisonAvailable_ || !previewDocumentsLoaded_ || inlineEditing_ || thread_) {
        statusLabel_->setText(text("当前没有可隔离的只读文本结果。"));
        return;
    }
    if (previewFilter_ != 0) applyPreviewFilter(0);
    TextPreviewEdit* preview = focusedPreview();
    const QPair<quint64, quint64> range = selectedRange(preview);
    if (range.first == 0) {
        statusLabel_->setText(text("请选择当前侧连续的实际源文件行，不能包含对齐占位行。"));
        return;
    }

    TextManualAlignment alignment;
    if (preview == leftPreview_) {
        alignment.kind = TextManualAlignment::IsolateLeftLines;
        alignment.firstLineA = range.first;
        alignment.lastLineA = range.second;
    } else {
        alignment.kind = TextManualAlignment::IsolateRightLines;
        alignment.firstLineB = range.first;
        alignment.lastLineB = range.second;
    }
    if (manualAlignmentConflicts(alignment)) {
        statusLabel_->setText(text("选中行与现有手工对齐规则重叠；请先撤销或清除冲突规则。"));
        return;
    }

    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.append(alignment);
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已隔离%1第 %2–%3 行；文件内容未修改。")
                              .arg(preview == leftPreview_ ? text("左侧") : text("右侧"))
                              .arg(range.first).arg(range.second));
}

void TextCompareDialog::undoManualAlignment()
{
    if (manualAlignmentUndo_.isEmpty()) return;
    manualAlignmentRedo_.append(manualAlignments_);
    manualAlignments_ = manualAlignmentUndo_.takeLast();
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已撤销上一次手工对齐显示调整。"));
}

void TextCompareDialog::redoManualAlignment()
{
    if (manualAlignmentRedo_.isEmpty()) return;
    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignments_ = manualAlignmentRedo_.takeLast();
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已重做手工对齐显示调整。"));
}

void TextCompareDialog::clearAlignAll()
{
    if (manualAlignments_.isEmpty()) {
        manualAlignmentPending_ = false;
        setProperty("textManualAlignmentPending", false);
        syncAlign();
        return;
    }
    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.clear();
    manualAlignmentPending_ = false;
    setProperty("textManualAlignmentPending", false);
    buildAlignPreview();
    statusLabel_->setText(text("已清空全部手工对齐；文件内容未修改。"));
}

void TextCompareDialog::clearAlign()
{
    manualAlignments_.clear();
    manualAlignmentUndo_.clear();
    manualAlignmentRedo_.clear();
    manualAlignmentPending_ = false;
    pendingManualAlignmentRange_ = qMakePair(quint64(0), quint64(0));
    setProperty("textManualAlignmentCount", 0);
    setProperty("textManualAlignmentPending", false);
    markAlign();
    syncAlign();
}

bool TextCompareDialog::manualAlignmentConflicts(
    const TextManualAlignment& alignment) const
{
    const auto overlaps = [](quint64 firstA, quint64 lastA,
                             quint64 firstB, quint64 lastB) {
        return firstA != 0 && firstB != 0
            && firstA <= lastB && firstB <= lastA;
    };
    for (const TextManualAlignment& existing : manualAlignments_) {
        if (overlaps(alignment.firstLineA, alignment.lastLineA,
                     existing.firstLineA, existing.lastLineA)
            || overlaps(alignment.firstLineB, alignment.lastLineB,
                        existing.firstLineB, existing.lastLineB)) {
            return true;
        }
        if (alignment.kind == TextManualAlignment::AlignLines
            && existing.kind == TextManualAlignment::AlignLines) {
            const bool beforeA = alignment.lastLineA < existing.firstLineA;
            const bool beforeB = alignment.lastLineB < existing.firstLineB;
            const bool afterA = alignment.firstLineA > existing.lastLineA;
            const bool afterB = alignment.firstLineB > existing.lastLineB;
            if ((beforeA && !beforeB) || (afterA && !afterB)) return true;
        }
    }
    return false;
}

void TextCompareDialog::buildAlignPreview()
{
    const int selectedDifference = currentDifference_;
    previewDocumentsLoaded_ = loadPreviewDocuments();
    if (previewDocumentsLoaded_) {
        updateInlineOverview();
    }
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    applyPreviewFilter(0);
    showDifferencePreview(selectedDifference >= 0 ? selectedDifference
                                                   : (differences_.isEmpty() ? -1 : 0));
    markAlign();
    syncAlign();
}

void TextCompareDialog::syncAlign()
{
    const bool available = !thread_ && comparisonAvailable_
        && previewDocumentsLoaded_ && !inlineEditing_;
    alignWithAction_->setEnabled(available);
    isolateLinesAction_->setEnabled(available);
    undoManualAlignmentAction_->setEnabled(available && !manualAlignmentUndo_.isEmpty());
    redoManualAlignmentAction_->setEnabled(available && !manualAlignmentRedo_.isEmpty());
    clearManualAlignmentsAction_->setEnabled(available && !manualAlignments_.isEmpty());
    setProperty("textManualAlignmentCount", manualAlignments_.size());
    setProperty("textManualAlignmentPending", manualAlignmentPending_);
}

void TextCompareDialog::markAlign()
{
    QSet<quint64> leftLines;
    QSet<quint64> rightLines;
    for (const TextManualAlignment& alignment : manualAlignments_) {
        for (quint64 line = alignment.firstLineA;
             line != 0 && line <= alignment.lastLineA; ++line) {
            leftLines.insert(line);
        }
        for (quint64 line = alignment.firstLineB;
             line != 0 && line <= alignment.lastLineB; ++line) {
            rightLines.insert(line);
        }
    }
    leftPreview_->setAlignLines(leftLines);
    rightPreview_->setAlignLines(rightLines);
}

void TextCompareDialog::closeEvent(QCloseEvent* event)
{
    if (!hasInlineChanges()) {
        requestCancel();
        QDialog::closeEvent(event);
        return;
    }
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this,
        text("放弃未保存修改"),
        text("文本主窗格仍有未保存修改，确定关闭吗？"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        requestCancel();
        event->accept();
    } else {
        event->ignore();
    }
}

void TextCompareDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    if (isWindow()) {
        titleBar_->updateMaximizeButton();
#ifdef Q_OS_WIN
        applyCaption(this);
#endif
    }
}

QString TextCompareDialog::pathText(const QComboBox* combo) const
{
    return combo ? combo->currentText() : QString();
}

void TextCompareDialog::setPathText(QComboBox* combo, const QString& path)
{
    if (!combo) {
        return;
    }
    combo->setEditText(path);
    if (combo->lineEdit()) {
        combo->lineEdit()->setCursorPosition(0);
    }
    if (combo == leftEdit_) {
        updateWindowTitle();
    }
}

void TextCompareDialog::updateWindowTitle()
{
    QString fileName = QFileInfo(pathText(leftEdit_).trimmed()).fileName();
    if (fileName.isEmpty()) {
        fileName = text("未命名");
    }
    setWindowTitle(fileName + text(" - 文本比较 - Compare"));
    titleBar_->setTitle(windowTitle());
}

void TextCompareDialog::rememberPath(QComboBox* combo, const QString& path)
{
    if (!combo) {
        return;
    }
    const QString normalized = path.trimmed();
    if (normalized.isEmpty()) {
        setPathText(combo, normalized);
        return;
    }
    const int existing = combo->findText(normalized, Qt::MatchFixedString);
    if (existing >= 0) {
        combo->removeItem(existing);
    }
    combo->insertItem(0, normalized);
    while (combo->count() > 12) {
        combo->removeItem(combo->count() - 1);
    }
    setPathText(combo, normalized);
}

void TextCompareDialog::rememberCurrentPaths()
{
    rememberPath(leftEdit_, pathText(leftEdit_));
    rememberPath(rightEdit_, pathText(rightEdit_));
}

void TextCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文本文件"));
    if (!path.isEmpty()) {
        setPathText(leftEdit_, path);
        setInputOrigin(false, texttask::TextInputOrigin::DirectPage);
        rememberPath(leftEdit_, path);
        leftMetadataLabel_->setText(fileMetadataText(path));
        if (!pathText(rightEdit_).trimmed().isEmpty()) startCompare();
    }
}

void TextCompareDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文本文件"));
    if (!path.isEmpty()) {
        setPathText(rightEdit_, path);
        setInputOrigin(true, texttask::TextInputOrigin::DirectPage);
        rememberPath(rightEdit_, path);
        rightMetadataLabel_->setText(fileMetadataText(path));
        if (!pathText(leftEdit_).trimmed().isEmpty()) startCompare();
    }
}

void TextCompareDialog::openEditor()
{
    if (inlineEditing_) {
        statusLabel_->setText(text("主窗格已处于编辑模式；F5 重新比较当前未保存内容。"));
        leftPreview_->setFocus();
        return;
    }
    const QString leftPath = pathText(leftEdit_).trimmed();
    const QString rightPath = pathText(rightEdit_).trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"), text("请选择左右两个文本文件。"));
        return;
    }
    if (thread_) {
        QMessageBox::warning(this, text("正在比较"),
                             text("请等待当前文本比较结束后再进入主窗格编辑。"));
        return;
    }
    comparedLeftPath_ = leftPath;
    comparedRightPath_ = rightPath;
    comparedOptions_ = currentOptions();
    if (loadInlineDocuments()) {
        leftPreview_->setFocus();
    }
}

bool TextCompareDialog::loadInlineDocuments()
{
    const QFileInfo leftInfo(comparedLeftPath_);
    const QFileInfo rightInfo(comparedRightPath_);
    if (!leftInfo.exists() || !rightInfo.exists() || leftInfo.size() < 0 || rightInfo.size() < 0
        || static_cast<quint64>(leftInfo.size()) + static_cast<quint64>(rightInfo.size())
            > kMaximumPreviewBytes) {
        const QString error = text("主窗格编辑要求两个文本文件存在且总计不超过 64 MiB。");
        statusLabel_->setText(error);
        QMessageBox::warning(this, text("无法进入主窗格编辑"), error);
        return false;
    }

    textedit::TextDocumentSnapshot left;
    textedit::TextDocumentSnapshot right;
    QString error;
    if (!textedit::loadTextDocument(comparedLeftPath_, kMaximumPreviewBytes, &left, &error)
        || !textedit::loadTextDocument(comparedRightPath_, kMaximumPreviewBytes, &right, &error)) {
        statusLabel_->setText(error);
        QMessageBox::critical(this, text("无法进入主窗格编辑"), error);
        return false;
    }

    clearAlign();
    inlineRecompareTimer_->stop();
    applyingInlineDocument_ = true;
    inlineLeftSnapshot_ = left;
    inlineRightSnapshot_ = right;
    leftPreview_->setPlainText(left.text);
    rightPreview_->setPlainText(right.text);
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    enterInlineBuffers();
    applyingInlineDocument_ = false;
    applyPreviewFilter(0);
    setInlineDirty();
    setRunning(false);
    recompareInlineText();
    return true;
}

void TextCompareDialog::enterInlineBuffers()
{
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    leftPreview_->setReadOnly(false);
    rightPreview_->setReadOnly(false);
    inlineEditing_ = true;
    setProperty("textInlineEditing", true);
    leftPreview_->setProperty("textInlineEditing", true);
    rightPreview_->setProperty("textInlineEditing", true);
    editButton_->setText(text("主窗格编辑中"));
    editButton_->setToolTip(text("主窗格正在直接编辑；F5 重新比较当前未保存内容。"));
    startButton_->setToolTip(text("重新比较当前未保存内容 (F5)"));
}

void TextCompareDialog::leaveInline()
{
    inlineRecompareTimer_->stop();
    if (!inlineEditing_) {
        return;
    }
    inlineEditing_ = false;
    applyingInlineDocument_ = true;
    leftPreview_->setReadOnly(true);
    rightPreview_->setReadOnly(true);
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    applyingInlineDocument_ = false;
    setProperty("textInlineEditing", false);
    leftPreview_->setProperty("textInlineEditing", false);
    rightPreview_->setProperty("textInlineEditing", false);
    editButton_->setText(text("编辑"));
    editButton_->setToolTip(text("在主窗格中直接编辑文本"));
    startButton_->setToolTip(text("重新比较 (F5)"));
    setInlineDirty();
    setRunning(false);
}

void TextCompareDialog::openPair(const QString& leftPath, const QString& rightPath)
{
    if (thread_) {
        return;
    }
    leaveInline();
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    leftPreview_->setPlaceholderText(text("选择一处差异后显示左侧内容"));
    rightPreview_->setPlaceholderText(text("选择一处差异后显示右侧内容"));
    setInputPath(false, leftPath);
    setInputPath(true, rightPath);
    startCompare();
}

void TextCompareDialog::enterClipboardMode()
{
    if (thread_) {
        statusLabel_->setText(text("请等待当前文本比较结束后再切换到剪贴板比较。"));
        return;
    }
    const QClipboard* clipboard = QApplication::clipboard();
    const QString clipText = clipboard ? clipboard->text() : QString();
    if (!clipText.isEmpty()) {
        if (setBufferText(false, clipText, true)) {
            rightPreview_->setFocus();
            statusLabel_->setText(
                text("已将剪贴板内容载入左侧，请在右侧粘贴（Ctrl+V / Ctrl+Alt+R）或输入对比文本。"));
        }
        return;
    }
    if (!inlineEditing_) {
        clearAlign();
        inlineRecompareTimer_->stop();
        applyingInlineDocument_ = true;
        inlineLeftSnapshot_ = textedit::TextDocumentSnapshot();
        inlineRightSnapshot_ = textedit::TextDocumentSnapshot();
        inlineLeftSnapshot_.lineEnding = QByteArray("\n");
        inlineRightSnapshot_.lineEnding = QByteArray("\n");
        comparedLeftPath_.clear();
        comparedRightPath_.clear();
        setPathText(leftEdit_, QString());
        setPathText(rightEdit_, QString());
        leftEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
        rightEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
        leftPreview_->clear();
        rightPreview_->clear();
        leftPreview_->document()->setModified(false);
        rightPreview_->document()->setModified(false);
        enterInlineBuffers();
        applyingInlineDocument_ = false;
    }
    setProperty("textClipboardMode", true);
    leftMetadataLabel_->setText(bufferMetaText(leftPreview_->toPlainText(), true));
    rightMetadataLabel_->setText(bufferMetaText(rightPreview_->toPlainText(), true));
    applyPreviewFilter(0);
    setInlineDirty();
    setRunning(false);
    leftPreview_->setFocus();
    statusLabel_->setText(text("剪贴板当前为空；请直接粘贴或输入左右两段文本即可实时比较。"));
}

bool TextCompareDialog::pasteClipboard(bool rightSide)
{
    const QClipboard* clipboard = QApplication::clipboard();
    const QString clipText = clipboard ? clipboard->text() : QString();
    if (clipText.isEmpty()) {
        statusLabel_->setText(text("剪贴板中没有可比较的文本内容。"));
        return false;
    }
    return setBufferText(rightSide, clipText, true);
}

void TextCompareDialog::compareClipboard()
{
    if (thread_) {
        statusLabel_->setText(text("请等待当前文本比较结束后再载入剪贴板文本。"));
        return;
    }
    const bool leftEmpty = pathText(leftEdit_).trimmed().isEmpty()
        && leftPreview_->toPlainText().isEmpty();
    const bool rightEmpty = pathText(rightEdit_).trimmed().isEmpty()
        && rightPreview_->toPlainText().isEmpty();
    bool targetRight = true;
    if (leftEmpty) {
        targetRight = false;
    } else if (rightEmpty) {
        targetRight = true;
    } else if (focusedPreview() == leftPreview_) {
        targetRight = false;
    }
    pasteClipboard(targetRight);
}

bool TextCompareDialog::setBufferText(bool rightSide,
                                      const QString& content,
                                      bool fromClipboard)
{
    if (thread_) {
        statusLabel_->setText(text("请等待当前文本比较结束后再载入剪贴板文本。"));
        return false;
    }
    const quint64 newBytes = static_cast<quint64>(content.toUtf8().size());
    const QString otherPath = rightSide ? pathText(leftEdit_).trimmed()
                                        : pathText(rightEdit_).trimmed();
    quint64 otherBytes = 0;
    textedit::TextDocumentSnapshot otherLoaded;
    bool loadOtherFromDisk = false;
    if (!inlineEditing_ && !otherPath.isEmpty()) {
        const QFileInfo otherInfo(otherPath);
        if (!otherInfo.exists() || !otherInfo.isFile() || otherInfo.size() < 0) {
            statusLabel_->setText(text("另一侧文件路径无效，无法与剪贴板联合比较。"));
            return false;
        }
        otherBytes = static_cast<quint64>(otherInfo.size());
        loadOtherFromDisk = true;
    } else if (inlineEditing_) {
        TextPreviewEdit* otherPreview = rightSide ? leftPreview_ : rightPreview_;
        otherBytes = static_cast<quint64>(otherPreview->toPlainText().toUtf8().size());
    }
    if (newBytes + otherBytes > kMaximumPreviewBytes) {
        statusLabel_->setText(
            text("剪贴板文本与另一侧内容合计超过 64 MiB 内存上限，请改用文件流式比较。"));
        return false;
    }
    if (loadOtherFromDisk) {
        QString error;
        if (!textedit::loadTextDocument(otherPath, kMaximumPreviewBytes, &otherLoaded, &error)) {
            statusLabel_->setText(error);
            return false;
        }
    }

    clearAlign();
    inlineRecompareTimer_->stop();
    applyingInlineDocument_ = true;
    if (!inlineEditing_) {
        if (loadOtherFromDisk) {
            if (rightSide) {
                inlineLeftSnapshot_ = otherLoaded;
                comparedLeftPath_ = otherPath;
                leftPreview_->setPlainText(otherLoaded.text);
                leftPreview_->document()->setModified(false);
                leftMetadataLabel_->setText(fileMetadataText(otherPath));
            } else {
                inlineRightSnapshot_ = otherLoaded;
                comparedRightPath_ = otherPath;
                rightPreview_->setPlainText(otherLoaded.text);
                rightPreview_->document()->setModified(false);
                rightMetadataLabel_->setText(fileMetadataText(otherPath));
            }
        } else {
            if (rightSide) {
                inlineLeftSnapshot_ = textedit::TextDocumentSnapshot();
                inlineLeftSnapshot_.lineEnding = QByteArray("\n");
                comparedLeftPath_.clear();
                leftPreview_->clear();
                leftPreview_->document()->setModified(false);
                leftEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
                leftMetadataLabel_->setText(bufferMetaText(QString(), fromClipboard));
            } else {
                inlineRightSnapshot_ = textedit::TextDocumentSnapshot();
                inlineRightSnapshot_.lineEnding = QByteArray("\n");
                comparedRightPath_.clear();
                rightPreview_->clear();
                rightPreview_->document()->setModified(false);
                rightEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
                rightMetadataLabel_->setText(bufferMetaText(QString(), fromClipboard));
            }
        }
        enterInlineBuffers();
    }

    textedit::TextDocumentSnapshot targetSnapshot;
    targetSnapshot.text = content;
    targetSnapshot.lineEnding = QByteArray("\n");
    targetSnapshot.size = static_cast<qint64>(newBytes);
    targetSnapshot.encoding = textcodec::Encoding::Utf8;
    targetSnapshot.hasBom = false;
    targetSnapshot.utf8Bom = false;
    if (rightSide) {
        inlineRightSnapshot_ = targetSnapshot;
        comparedRightPath_.clear();
        setPathText(rightEdit_, QString());
        rightEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
        rightPreview_->setPlainText(content);
        rightPreview_->document()->setModified(false);
        rightMetadataLabel_->setText(bufferMetaText(content, fromClipboard));
    } else {
        inlineLeftSnapshot_ = targetSnapshot;
        comparedLeftPath_.clear();
        setPathText(leftEdit_, QString());
        leftEdit_->lineEdit()->setPlaceholderText(text("[剪贴板 / 内存文本]"));
        leftPreview_->setPlainText(content);
        leftPreview_->document()->setModified(false);
        leftMetadataLabel_->setText(bufferMetaText(content, fromClipboard));
    }
    applyingInlineDocument_ = false;
    setProperty("textClipboardMode", true);
    applyPreviewFilter(0);
    setInlineDirty();
    setRunning(false);
    recompareInlineText();
    if (!rightSide && rightPreview_->toPlainText().isEmpty()) {
        rightPreview_->setFocus();
    } else if (rightSide && leftPreview_->toPlainText().isEmpty()) {
        leftPreview_->setFocus();
    }
    return true;
}

bool TextCompareDialog::saveInlineTo(bool rightSide, const QString& path)
{
    if (!inlineEditing_ || path.trimmed().isEmpty()) return false;
    textedit::TextDocumentSnapshot* snapshot = rightSide
        ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_;
    const QString sideName = rightSide ? text("右侧") : text("左侧");
    QString error;
    if (!textedit::saveTextDocumentAs(path, snapshot, editor->toPlainText(), &error)) {
        statusLabel_->setText(sideName + text("保存失败：") + error);
        return false;
    }
    editor->document()->setModified(false);
    if (rightSide) {
        comparedRightPath_ = path;
        setPathText(rightEdit_, path);
        rememberPath(rightEdit_, path);
        rightMetadataLabel_->setText(fileMetadataText(path));
    } else {
        comparedLeftPath_ = path;
        setPathText(leftEdit_, path);
        rememberPath(leftEdit_, path);
        leftMetadataLabel_->setText(fileMetadataText(path));
    }
    encodingLabel_->setText(encodingCapsuleText(pathText(leftEdit_), pathText(rightEdit_)));
    setInlineDirty();
    statusLabel_->setText(sideName + text("文本已保存：") + path);
    return true;
}

void TextCompareDialog::saveInlineLeft()
{
    saveInlineSide(&inlineLeftSnapshot_, leftPreview_, text("左侧"));
}

void TextCompareDialog::saveInlineRight()
{
    saveInlineSide(&inlineRightSnapshot_, rightPreview_, text("右侧"));
}

bool TextCompareDialog::saveDirty()
{
    if (!hasInlineChanges()) {
        return true;
    }
    bool ok = true;
    if (leftPreview_->document()->isModified()) {
        ok = saveInlineSide(&inlineLeftSnapshot_, leftPreview_, text("左侧")) && ok;
    }
    if (rightPreview_->document()->isModified()) {
        ok = saveInlineSide(&inlineRightSnapshot_, rightPreview_, text("右侧")) && ok;
    }
    return ok && !hasInlineChanges();
}

bool TextCompareDialog::saveInlineSide(textedit::TextDocumentSnapshot* snapshot,
                                       TextPreviewEdit* editor,
                                       const QString& sideName)
{
    if (!inlineEditing_ || !snapshot || !editor) return false;
    if (snapshot->path.isEmpty()) {
        const QString targetPath = QFileDialog::getSaveFileName(
            this,
            text("另存") + sideName + text("文本"),
            QString(),
            text("文本文件 (*.txt *.md *.cpp *.h *.py *.json *.xml *.log);;所有文件 (*.*)"));
        if (targetPath.isEmpty()) return false;
        if (!saveInlineTo(editor == rightPreview_, targetPath)) {
            QMessageBox::critical(this, text("保存失败"), statusLabel_->text());
            return false;
        }
        return true;
    }
    if (!editor->document()->isModified()) {
        statusLabel_->setText(sideName + text("没有未保存修改。"));
        return true;
    }
    QString error;
    if (!textedit::saveTextDocument(snapshot, editor->toPlainText(), &error)) {
        statusLabel_->setText(sideName + text("保存失败：") + error);
        QMessageBox::critical(this, text("保存失败"), error);
        return false;
    }
    editor->document()->setModified(false);
    if (editor == leftPreview_) {
        leftMetadataLabel_->setText(fileMetadataText(comparedLeftPath_));
    } else {
        rightMetadataLabel_->setText(fileMetadataText(comparedRightPath_));
    }
    setInlineDirty();
    statusLabel_->setText(sideName + text("文本已保存。"));
    return true;
}

bool TextCompareDialog::hasInlineChanges() const
{
    return inlineEditing_
        && (leftPreview_->document()->isModified()
            || rightPreview_->document()->isModified());
}

void TextCompareDialog::setInlineDirty()
{
    if (!inlineEditing_) {
        leftSaveButton_->setEnabled(false);
        rightSaveButton_->setEnabled(false);
        return;
    }
    const bool leftModified = leftPreview_->document()->isModified();
    const bool rightModified = rightPreview_->document()->isModified();
    const bool leftCanSaveAs = inlineLeftSnapshot_.path.isEmpty()
        && !leftPreview_->toPlainText().isEmpty();
    const bool rightCanSaveAs = inlineRightSnapshot_.path.isEmpty()
        && !rightPreview_->toPlainText().isEmpty();
    const bool wasDirty = property("textInlineUnsaved").toBool();
    const bool dirty = leftModified || rightModified;
    leftSaveButton_->setEnabled(!thread_ && (leftModified || leftCanSaveAs));
    rightSaveButton_->setEnabled(!thread_ && (rightModified || rightCanSaveAs));
    setProperty("textInlineUnsaved", dirty);
    if (wasDirty != dirty) {
        emit inlineDirtyChanged(dirty);
    }
    if (leftModified && rightModified) {
        editModeLabel_->setText(text("编辑 · 左右未保存"));
    } else if (leftModified) {
        editModeLabel_->setText(text("编辑 · 左未保存"));
    } else if (rightModified) {
        editModeLabel_->setText(text("编辑 · 右未保存"));
    } else if (inlineLeftSnapshot_.path.isEmpty() || inlineRightSnapshot_.path.isEmpty()) {
        editModeLabel_->setText(text("编辑 · 剪贴板"));
    } else {
        editModeLabel_->setText(text("编辑 · 已保存"));
    }
}

void TextCompareDialog::invalidateInlineDifferences()
{
    model_->setRows({});
    differenceBlockA_.clear();
    differenceBlockB_.clear();
    differencesFound_ = 0;
    maxDifferencesReached_ = false;
    comparisonAvailable_ = false;
    currentDifference_ = -1;
    overview_->clearDifferences();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    showDifferencePreview(-1);
    comparisonStateLabel_->setText(text("待重比"));
    updateCopyActions();
    setRunning(false);
}

void TextCompareDialog::scheduleInlineRecompare()
{
    if (!inlineEditing_ || applyingInlineDocument_) return;
    inlineRecompareTimer_->stop();
    invalidateInlineDifferences();
    setInlineDirty();
    const int characterCount = leftPreview_->document()->characterCount()
        + rightPreview_->document()->characterCount();
    if (characterCount > kAutoRecompareMax) {
        statusLabel_->setText(text("当前编辑内容较大，为避免界面停顿已暂停自动重比较；按 F5 可手动重比较。"));
        return;
    }
    statusLabel_->setText(text("文本已修改，旧差异导航已失效；正在动态重新比较…"));
    inlineRecompareTimer_->start();
}

void TextCompareDialog::mapDiff()
{
    differenceBlockA_.fill(-1, differences_.size());
    differenceBlockB_.fill(-1, differences_.size());
    QVector<quint64> linesA;
    QVector<quint64> linesB;
    linesA.reserve(leftPreview_->document()->blockCount());
    linesB.reserve(rightPreview_->document()->blockCount());
    for (int line = 1; line <= leftPreview_->document()->blockCount(); ++line) {
        linesA.append(static_cast<quint64>(line));
    }
    for (int line = 1; line <= rightPreview_->document()->blockCount(); ++line) {
        linesB.append(static_cast<quint64>(line));
    }
    leftPreview_->setSourceLines(linesA);
    rightPreview_->setSourceLines(linesB);
    for (int i = 0; i < differences_.size(); ++i) {
        const textcompare::TextDifference& difference = differences_.at(i);
        const quint64 lineA = difference.lineA != 0
            ? difference.lineA : difference.insertionLineA;
        const quint64 lineB = difference.lineB != 0
            ? difference.lineB : difference.insertionLineB;
        differenceBlockA_[i] = lineA == 0 ? -1 : static_cast<int>(lineA - 1);
        differenceBlockB_[i] = lineB == 0 ? -1 : static_cast<int>(lineB - 1);
    }
}

void TextCompareDialog::updateInlineOverview()
{
    QVector<bincompare::DifferenceRange> ranges;
    ranges.reserve(differences_.size());
    for (int i = 0; i < differences_.size(); ++i) {
        const int block = differenceBlockA_.value(i, -1) >= 0
            ? differenceBlockA_.at(i) : differenceBlockB_.value(i, -1);
        bincompare::DifferenceRange range;
        range.offsetA = block >= 0 ? static_cast<quint64>(block) : 0;
        range.offsetB = range.offsetA;
        range.lengthA = 1;
        range.lengthB = 1;
        range.length = 1;
        ranges.append(range);
    }
    const quint64 totalLines = static_cast<quint64>((std::max)(
        leftPreview_->document()->blockCount(), rightPreview_->document()->blockCount()));
    overviewUsesPreviewLines_ = true;
    overview_->setProperty("textOverviewLineBased", true);
    overview_->setProperty("textOverviewUnitCount", QVariant::fromValue(totalLines));
    overview_->setDifferences(ranges, bincompare::CompareOptions(), totalLines);
}

void TextCompareDialog::recompareInlineText()
{
    if (!inlineEditing_) return;
    inlineRecompareTimer_->stop();
    comparedOptions_ = currentOptions();
    if (inlineLeftSnapshot_.path.isEmpty()) {
        leftMetadataLabel_->setText(bufferMetaText(leftPreview_->toPlainText(), true));
    }
    if (inlineRightSnapshot_.path.isEmpty()) {
        rightMetadataLabel_->setText(bufferMetaText(rightPreview_->toPlainText(), true));
    }
    statusLabel_->setText(text("正在重新比较当前未保存内容…"));
    const textcompare::TextCompareResult result = textcompare::compareTextContents(
        leftPreview_->toPlainText(), rightPreview_->toPlainText(), comparedOptions_);
    if (!result.ok) {
        invalidateInlineDifferences();
        statusLabel_->setText(text("动态重比较失败：") + result.error);
        return;
    }

    differencesFound_ = result.progress.differencesFound;
    maxDifferencesReached_ = result.maxDifferencesReached;
    comparisonAvailable_ = true;
    previewDocumentsLoaded_ = true;
    currentDifference_ = -1;
    model_->setRows(result.differences);
    mapDiff();
    updateInlineOverview();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    applyPreviewFilter(0);
    showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    progressBar_->setValue(1000);
    loadTimeLabel_->setText(text("动态"));
    if (result.equal) {
        statusIconLabel_->hide();
        statusIconLabel_->clear();
        statusLabel_->setText(text("动态重比较完成：两侧当前编辑内容相同。"));
        comparisonStateLabel_->setText(text("相同"));
    } else if (result.maxDifferencesReached) {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        statusLabel_->setText(text("动态重比较完成：至少发现 %1 处差异，当前保留前 %2 处。")
                                  .arg(result.progress.differencesFound)
                                  .arg(result.differences.size()));
        comparisonStateLabel_->setText(text("差异 · 有界"));
    } else {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        const quint64 minorCount = result.progress.minorFound;
        const quint64 importantCount = result.progress.differencesFound >= minorCount
            ? result.progress.differencesFound - minorCount : 0;
        if (minorCount > 0) {
            statusLabel_->setText(
                text("动态重比较完成：重要差异 %1 处，不重要差异 %2 处。")
                    .arg(importantCount).arg(minorCount));
            comparisonStateLabel_->setText(
                importantCount == 0 ? text("仅次要差异") : text("差异"));
        } else {
            statusLabel_->setText(text("动态重比较完成：当前编辑内容有 %1 处差异。")
                                      .arg(result.progress.differencesFound));
            comparisonStateLabel_->setText(text("差异"));
        }
    }
    statusLabel_->setToolTip(statusLabel_->text());
    statusLabel_->setAccessibleDescription(statusLabel_->text());
    statusIconLabel_->setToolTip(statusLabel_->text());
    statusIconLabel_->setAccessibleDescription(statusLabel_->text());
    setInlineDirty();
    setRunning(false);
}

TextEditDialog* TextCompareDialog::createEditor()
{
    TextEditDialog* editor = new TextEditDialog(pathText(leftEdit_).trimmed(),
                                                pathText(rightEdit_).trimmed(),
                                                differences_, this);
    editor->setCompareOptions(comparedOptions_);
    connect(editor, &TextEditDialog::filesSaved, this, [this]() {
        comparisonAvailable_ = false;
        previewDocumentsLoaded_ = false;
        model_->setRows({});
        differenceBlockA_.clear();
        differenceBlockB_.clear();
        overview_->clearDifferences();
        gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
        showDifferencePreview(-1);
        statusLabel_->setText(text("文本已保存，旧比较结果已失效；请重新开始文本比较。"));
        setRunning(false);
    });
    return editor;
}

QPair<int, int> TextCompareDialog::currentDifferenceSection() const
{
    if (currentDifference_ < 0 || currentDifference_ >= differences_.size()) {
        return qMakePair(-1, 0);
    }
    int first = currentDifference_;
    while (first > 0
           && differenceBlockA_.value(first, -1)
               == differenceBlockA_.value(first - 1, -1) + 1
           && differenceBlockB_.value(first, -1)
               == differenceBlockB_.value(first - 1, -1) + 1) {
        --first;
    }
    int last = currentDifference_;
    while (last + 1 < differences_.size()
           && differenceBlockA_.value(last + 1, -1)
               == differenceBlockA_.value(last, -1) + 1
           && differenceBlockB_.value(last + 1, -1)
               == differenceBlockB_.value(last, -1) + 1) {
        ++last;
    }
    return qMakePair(first, last - first + 1);
}

void TextCompareDialog::openSectionEditor(bool leftToRight)
{
    if (inlineEditing_) {
        statusLabel_->setText(text("主窗格编辑期间差异复制已停用，请直接修改目标侧文本。"));
        updateCopyActions();
        return;
    }
    const QPair<int, int> section = currentDifferenceSection();
    const bool canCopy = section.first >= 0 && section.second > 0
        && comparisonAvailable_ && previewDocumentsLoaded_
        && !maxDifferencesReached_ && !thread_;
    if (!canCopy) {
        updateCopyActions();
        return;
    }
    TextEditDialog* editor = createEditor();
    if (!editor->copyDifferenceSection(section.first, section.second, leftToRight)) {
        statusLabel_->setText(text("当前差异段无法完整复制；源文件未修改。"));
    }
    editor->show();
    apptheme::applyWindowFrame(editor, apptheme::isDark());
    editor->raise();
    editor->activateWindow();
}

void TextCompareDialog::previewSingleSide(bool rightSide, const QString& path)
{
    if (thread_ || path.trimmed().isEmpty()) return;
    leaveInline();
    setInputPath(rightSide, path);
    setInputPath(!rightSide, QString());
    textedit::TextDocumentSnapshot loaded;
    QString error;
    if (!textedit::loadTextDocument(path, kMaximumPreviewBytes, &loaded, &error)) {
        statusLabel_->setText(text("无法加载单侧文本预览：") + error);
        return;
    }
    clearAlign();
    inlineRecompareTimer_->stop();
    applyingInlineDocument_ = true;
    if (rightSide) {
        comparedLeftPath_.clear();
        comparedRightPath_ = path;
        inlineLeftSnapshot_ = textedit::TextDocumentSnapshot();
        inlineRightSnapshot_ = loaded;
        leftPreview_->clear();
        rightPreview_->setPlainText(loaded.text);
        leftPreview_->setEmptySide(true);
        rightPreview_->setEmptySide(false);
        leftPreview_->setPlaceholderText(
            text("左侧不存在此文件（按 Alt+Shift+L 可将右侧文件复制到左侧）"));
        rightPreview_->setPlaceholderText(text("选择一处差异后显示右侧内容"));
        leftMetadataLabel_->setText(text("左侧：空"));
        rightMetadataLabel_->setText(fileMetadataText(path));
    } else {
        comparedLeftPath_ = path;
        comparedRightPath_.clear();
        inlineLeftSnapshot_ = loaded;
        inlineRightSnapshot_ = textedit::TextDocumentSnapshot();
        leftPreview_->setPlainText(loaded.text);
        rightPreview_->clear();
        leftPreview_->setEmptySide(false);
        rightPreview_->setEmptySide(true);
        leftPreview_->setPlaceholderText(text("选择一处差异后显示左侧内容"));
        rightPreview_->setPlaceholderText(
            text("右侧不存在此文件（按 Alt+Shift+R 可将左侧文件复制到右侧）"));
        leftMetadataLabel_->setText(fileMetadataText(path));
        rightMetadataLabel_->setText(text("右侧：空"));
    }
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    applyingInlineDocument_ = false;
    differences_.clear();
    differenceBlockA_.clear();
    differenceBlockB_.clear();
    model_->setRows({});
    overview_->clearDifferences();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    if (leftSyntaxHighlighter_) leftSyntaxHighlighter_->setFilePath(comparedLeftPath_);
    if (rightSyntaxHighlighter_) rightSyntaxHighlighter_->setFilePath(comparedRightPath_);
    encodingLabel_->setText(encodingCapsuleText(comparedLeftPath_, comparedRightPath_));
    comparisonAvailable_ = false;
    previewDocumentsLoaded_ = true;
    statusLabel_->setText(text("单侧内容预览：%1（另一侧为空）").arg(QFileInfo(path).fileName()));
    setRunning(false);
}

void TextCompareDialog::applyHunkInline(int row, bool leftToRight)
{
    if (thread_ || maxDifferencesReached_ || !previewDocumentsLoaded_) {
        return;
    }
    if (row < 0 || row >= differences_.size()) {
        return;
    }
    currentDifference_ = row;
    const QPair<int, int> section = currentDifferenceSection();
    if (section.first < 0 || section.second <= 0) {
        return;
    }
    const int first = section.first;
    const int last = first + section.second - 1;

    QVector<quint64> srcLineNums;
    QStringList fallbackSrcLines;
    quint64 tgtStart = 0;
    quint64 tgtEnd = 0;
    quint64 srcStart = 0;
    quint64 explicitInsertAt = 0;
    for (int i = first; i <= last; ++i) {
        const textcompare::TextDifference& d = differences_.at(i);
        const quint64 sLine = leftToRight ? d.lineA : d.lineB;
        const quint64 tLine = leftToRight ? d.lineB : d.lineA;
        const quint64 insLine = leftToRight ? d.insertionLineB : d.insertionLineA;
        if (sLine > 0) {
            if (srcStart == 0) srcStart = sLine;
            srcLineNums.append(sLine);
            fallbackSrcLines.append(leftToRight ? d.textA : d.textB);
        }
        if (tLine > 0) {
            if (tgtStart == 0) tgtStart = tLine;
            tgtEnd = tLine;
        }
        if (explicitInsertAt == 0 && insLine > 0) {
            explicitInsertAt = insLine;
        }
    }
    quint64 insertAt = tgtStart;
    if (insertAt == 0) {
        if (explicitInsertAt > 0) {
            insertAt = explicitInsertAt;
        } else {
            for (int i = first - 1; i >= 0; --i) {
                const quint64 prevT = leftToRight ? differences_.at(i).lineB : differences_.at(i).lineA;
                if (prevT > 0) { insertAt = prevT + 1; break; }
            }
            if (insertAt == 0) insertAt = (std::max)(quint64(1), srcStart);
        }
    }

    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) {
            return;
        }
    }
    TextPreviewEdit* source = leftToRight ? leftPreview_ : rightPreview_;
    TextPreviewEdit* target = leftToRight ? rightPreview_ : leftPreview_;
    QStringList srcLines;
    srcLines.reserve(srcLineNums.size());
    QTextDocument* srcDoc = source->document();
    const int srcBlockCount = srcDoc->blockCount();
    for (int i = 0; i < srcLineNums.size(); ++i) {
        const quint64 ln = srcLineNums.at(i);
        if (ln >= 1 && ln <= static_cast<quint64>(srcBlockCount)) {
            srcLines.append(srcDoc->findBlockByNumber(static_cast<int>(ln - 1)).text());
        } else {
            srcLines.append(fallbackSrcLines.at(i));
        }
    }
    QTextDocument* doc = target->document();
    const int totalBlocks = doc->blockCount();
    QTextCursor cur(doc);
    cur.beginEditBlock();
    if (tgtStart > 0 && tgtEnd >= tgtStart) {
        const int startIdx = qBound(0, static_cast<int>(tgtStart - 1), totalBlocks - 1);
        const int endIdx = qBound(startIdx, static_cast<int>(tgtEnd - 1), totalBlocks - 1);
        const QTextBlock startBlock = doc->findBlockByNumber(startIdx);
        const QTextBlock endBlock = doc->findBlockByNumber(endIdx);
        cur.setPosition(startBlock.position());
        if (srcLines.isEmpty()) {
            if (endIdx + 1 < totalBlocks) {
                cur.setPosition(doc->findBlockByNumber(endIdx + 1).position(), QTextCursor::KeepAnchor);
            } else if (startIdx > 0) {
                cur.setPosition(doc->findBlockByNumber(startIdx - 1).position()
                                + doc->findBlockByNumber(startIdx - 1).length() - 1);
                cur.setPosition(endBlock.position() + endBlock.length() - 1, QTextCursor::KeepAnchor);
            } else {
                cur.setPosition(endBlock.position() + endBlock.length() - 1, QTextCursor::KeepAnchor);
            }
            cur.removeSelectedText();
        } else {
            cur.setPosition(endBlock.position() + endBlock.length() - 1, QTextCursor::KeepAnchor);
            cur.insertText(srcLines.join(QLatin1Char('\n')));
        }
    } else if (!srcLines.isEmpty()) {
        const int insIdx = qBound(0, static_cast<int>(insertAt - 1), totalBlocks);
        if (insIdx < totalBlocks) {
            const QTextBlock blk = doc->findBlockByNumber(insIdx);
            cur.setPosition(blk.position());
            cur.insertText(srcLines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        } else {
            cur.movePosition(QTextCursor::End);
            if (!doc->isEmpty() && !doc->toPlainText().endsWith(QLatin1Char('\n'))) {
                cur.insertText(QStringLiteral("\n"));
            }
            cur.insertText(srcLines.join(QLatin1Char('\n')));
        }
    }
    cur.endEditBlock();
    target->setTextCursor(cur);
    setInlineDirty();
    recompareInlineText();
    statusLabel_->setText(leftToRight
        ? text("已就地采纳差异段到右侧（Ctrl+Z 撤销，Ctrl+S 保存）。")
        : text("已就地采纳差异段到左侧（Ctrl+Z 撤销，Ctrl+S 保存）。"));
}

void TextCompareDialog::copySelectedLinesInline(bool leftToRight)
{
    if (thread_ || !previewDocumentsLoaded_) return;
    TextPreviewEdit* source = leftToRight ? leftPreview_ : rightPreview_;
    TextPreviewEdit* target = leftToRight ? rightPreview_ : leftPreview_;
    if (!source || !target) return;

    QTextCursor srcCur = source->textCursor();
    const int selStart = srcCur.selectionStart();
    const int selEnd = srcCur.selectionEnd();
    const int startBlock = source->document()->findBlock(selStart).blockNumber();
    int endBlock = source->document()->findBlock(selEnd).blockNumber();
    if (selEnd > selStart && endBlock > startBlock
        && source->document()->findBlockByNumber(endBlock).position() == selEnd) {
        --endBlock;
    }
    if (startBlock < 0 || endBlock < startBlock) return;

    QStringList chosenLines;
    quint64 tgtStart = 0;
    quint64 tgtEnd = 0;
    for (int b = startBlock; b <= endBlock; ++b) {
        const quint64 sLine = source->sourceLineAt(b);
        if (sLine > 0) {
            chosenLines.append(source->document()->findBlockByNumber(b).text());
        }
        const quint64 tLine = target->sourceLineAt(b);
        if (tLine > 0) {
            if (tgtStart == 0) tgtStart = tLine;
            tgtEnd = tLine;
        }
    }
    if (chosenLines.isEmpty() && tgtStart == 0) return;

    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) return;
    }

    QTextDocument* doc = target->document();
    const int totalBlocks = doc->blockCount();
    QTextCursor cur(doc);
    cur.beginEditBlock();
    if (tgtStart > 0 && tgtEnd >= tgtStart) {
        const int sIdx = qBound(0, static_cast<int>(tgtStart - 1), totalBlocks - 1);
        const int eIdx = qBound(sIdx, static_cast<int>(tgtEnd - 1), totalBlocks - 1);
        const QTextBlock sb = doc->findBlockByNumber(sIdx);
        const QTextBlock eb = doc->findBlockByNumber(eIdx);
        cur.setPosition(sb.position());
        if (chosenLines.isEmpty()) {
            if (eIdx + 1 < totalBlocks) {
                cur.setPosition(doc->findBlockByNumber(eIdx + 1).position(), QTextCursor::KeepAnchor);
            } else if (sIdx > 0) {
                cur.setPosition(doc->findBlockByNumber(sIdx - 1).position()
                                + doc->findBlockByNumber(sIdx - 1).length() - 1);
                cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
            } else {
                cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
            }
            cur.removeSelectedText();
        } else {
            cur.setPosition(eb.position() + eb.length() - 1, QTextCursor::KeepAnchor);
            cur.insertText(chosenLines.join(QLatin1Char('\n')));
        }
    } else if (!chosenLines.isEmpty()) {
        const int insIdx = qBound(0, startBlock, totalBlocks);
        if (insIdx < totalBlocks) {
            cur.setPosition(doc->findBlockByNumber(insIdx).position());
            cur.insertText(chosenLines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        } else {
            cur.movePosition(QTextCursor::End);
            if (!doc->isEmpty() && !doc->toPlainText().endsWith(QLatin1Char('\n'))) {
                cur.insertText(QStringLiteral("\n"));
            }
            cur.insertText(chosenLines.join(QLatin1Char('\n')));
        }
    }
    cur.endEditBlock();
    target->setTextCursor(cur);
    setInlineDirty();
    recompareInlineText();
    statusLabel_->setText(leftToRight
        ? text("已复制所选 %1 行到右侧（Ctrl+Z 撤销，Ctrl+S 保存）。").arg(chosenLines.size())
        : text("已复制所选 %1 行到左侧（Ctrl+Z 撤销，Ctrl+S 保存）。").arg(chosenLines.size()));
}

void TextCompareDialog::showFindBar(bool withReplace)
{
    if (!findBar_) return;
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))) {
        lastFocusedRight_ = true;
    } else if (focus && (focus == leftPreview_ || leftPreview_->isAncestorOf(focus))) {
        lastFocusedRight_ = false;
    }
    findBar_->open(withReplace);
    updateFindMatchSummary();
}

namespace {

bool buildFindMatcher(const QString& needle,
                      bool caseSensitive,
                      bool wholeWord,
                      bool useRegex,
                      QRegularExpression* regexOut,
                      QString* errorOut)
{
    QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
    if (!caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
    if (useRegex) {
        const QString pattern = wholeWord
            ? QStringLiteral("\\b(?:%1)\\b").arg(needle)
            : needle;
        QRegularExpression re(pattern, opts);
        if (!re.isValid()) {
            if (errorOut) *errorOut = re.errorString();
            return false;
        }
        *regexOut = re;
        return true;
    }
    const QString escaped = QRegularExpression::escape(needle);
    const QString pattern = wholeWord
        ? QStringLiteral("\\b%1\\b").arg(escaped)
        : escaped;
    *regexOut = QRegularExpression(pattern, opts);
    return true;
}

struct FindMatchHit {
    bool isRight = false;
    int start = 0;
    int end = 0;
};

QVector<FindMatchHit> collectPaneMatches(QPlainTextEdit* editor,
                                         bool isRight,
                                         const QRegularExpression& re,
                                         int maxCount = 50000)
{
    QVector<FindMatchHit> hits;
    if (!editor || !editor->document()) return hits;
    const QString content = editor->toPlainText();
    if (content.isEmpty()) return hits;
    QRegularExpressionMatchIterator it = re.globalMatch(content);
    while (it.hasNext() && hits.size() < maxCount) {
        const QRegularExpressionMatch m = it.next();
        if (m.capturedLength() <= 0) continue;
        hits.append(FindMatchHit{isRight,
                                 static_cast<int>(m.capturedStart()),
                                 static_cast<int>(m.capturedEnd())});
    }
    return hits;
}

} // namespace

void TextCompareDialog::updateFindMatchSummary()
{
    if (!findBar_ || !findBar_->isVisible()) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        findBar_->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                          findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }
    int total = 0;
    const TextFindBar::Scope scope = findBar_->scope();
    if (scope == TextFindBar::Scope::BothPanes) {
        total = collectPaneMatches(leftPreview_, false, re).size()
              + collectPaneMatches(rightPreview_, true, re).size();
    } else if (scope == TextFindBar::Scope::LeftOnly) {
        total = collectPaneMatches(leftPreview_, false, re).size();
    } else if (scope == TextFindBar::Scope::RightOnly) {
        total = collectPaneMatches(rightPreview_, true, re).size();
    } else {
        TextPreviewEdit* active = lastFocusedRight_ ? rightPreview_ : leftPreview_;
        total = collectPaneMatches(active, active == rightPreview_, re).size();
    }
    findBar_->setStatusText(total > 0 ? text("共 %1 处匹配").arg(total) : text("未找到匹配项"));
}

void TextCompareDialog::runFind(bool backwards)
{
    if (!findBar_) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        findBar_->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                          findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }

    const TextFindBar::Scope scope = findBar_->scope();
    QVector<FindMatchHit> hits;
    if (scope == TextFindBar::Scope::BothPanes) {
        hits = collectPaneMatches(leftPreview_, false, re);
        hits += collectPaneMatches(rightPreview_, true, re);
    } else if (scope == TextFindBar::Scope::LeftOnly) {
        hits = collectPaneMatches(leftPreview_, false, re);
    } else if (scope == TextFindBar::Scope::RightOnly) {
        hits = collectPaneMatches(rightPreview_, true, re);
    } else {
        TextPreviewEdit* active = lastFocusedRight_ ? rightPreview_ : leftPreview_;
        hits = collectPaneMatches(active, active == rightPreview_, re);
    }

    if (hits.isEmpty()) {
        findBar_->setStatusText(text("未找到匹配项"));
        return;
    }

    const bool curIsRight = (scope == TextFindBar::Scope::RightOnly)
        ? true
        : ((scope == TextFindBar::Scope::LeftOnly) ? false : lastFocusedRight_);
    TextPreviewEdit* anchorPane = curIsRight ? rightPreview_ : leftPreview_;
    const QTextCursor cur = anchorPane->textCursor();
    const int curStart = cur.selectionStart();
    const int curEnd = cur.selectionEnd();

    int chosen = -1;
    if (!backwards) {
        for (int i = 0; i < hits.size(); ++i) {
            const FindMatchHit& h = hits.at(i);
            if (scope == TextFindBar::Scope::BothPanes) {
                if ((h.isRight && !curIsRight)
                    || (h.isRight == curIsRight && h.start >= curEnd)) {
                    chosen = i;
                    break;
                }
            } else if (h.start >= curEnd) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = 0;
    } else {
        for (int i = hits.size() - 1; i >= 0; --i) {
            const FindMatchHit& h = hits.at(i);
            if (scope == TextFindBar::Scope::BothPanes) {
                if ((!h.isRight && curIsRight)
                    || (h.isRight == curIsRight && h.end <= curStart)) {
                    chosen = i;
                    break;
                }
            } else if (h.end <= curStart) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = hits.size() - 1;
    }

    const FindMatchHit& hit = hits.at(chosen);
    TextPreviewEdit* target = hit.isRight ? rightPreview_ : leftPreview_;
    lastFocusedRight_ = hit.isRight;
    QTextCursor sel(target->document());
    sel.setPosition(hit.start);
    sel.setPosition(hit.end, QTextCursor::KeepAnchor);
    target->setTextCursor(sel);
    target->centerCursor();
    const int blockNum = target->document()->findBlock(hit.start).blockNumber();
    const quint64 fileLine = target->sourceLineAt(blockNum);
    const quint64 displayLine = fileLine > 0 ? fileLine : static_cast<quint64>(blockNum + 1);
    const QString sideTag = hit.isRight ? text("右 ") : text("左 ");
    findBar_->setStatusText(text("%1 / %2 · %3第 %4 行")
                                .arg(chosen + 1)
                                .arg(hits.size())
                                .arg(sideTag)
                                .arg(displayLine));
}

void TextCompareDialog::runReplace(bool replaceAll)
{
    if (!findBar_) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        findBar_->setStatusText(text("请输入查找内容"));
        return;
    }
    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) return;
    }
    const QString replacement = findBar_->replacement();
    const bool caseSensitive = findBar_->caseSensitive();
    const bool wholeWord = findBar_->wholeWord();
    const bool useRegex = findBar_->useRegex();

    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, caseSensitive, wholeWord, useRegex, &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }

    const TextFindBar::Scope scope = findBar_->scope();
    QVector<TextPreviewEdit*> targets;
    if (scope == TextFindBar::Scope::LeftOnly) {
        targets.append(leftPreview_);
    } else if (scope == TextFindBar::Scope::RightOnly) {
        targets.append(rightPreview_);
    } else if (scope == TextFindBar::Scope::BothPanes && replaceAll) {
        targets.append(leftPreview_);
        targets.append(rightPreview_);
    } else {
        targets.append(lastFocusedRight_ ? rightPreview_ : leftPreview_);
    }

    int replaced = 0;
    if (!replaceAll) {
        TextPreviewEdit* target = targets.first();
        QTextCursor cur = target->textCursor();
        bool matchesSelection = false;
        if (cur.hasSelection()) {
            const QString sel = cur.selectedText();
            const QRegularExpressionMatch m = re.match(sel);
            matchesSelection = m.hasMatch() && m.capturedLength() == sel.size();
        }
        if (matchesSelection) {
            cur.beginEditBlock();
            if (useRegex) {
                QString out = cur.selectedText();
                out.replace(re, replacement);
                cur.insertText(out);
            } else {
                cur.insertText(replacement);
            }
            cur.endEditBlock();
            target->setTextCursor(cur);
            replaced = 1;
        }
        runFind(false);
    } else {
        for (TextPreviewEdit* target : targets) {
            const QVector<FindMatchHit> hits = collectPaneMatches(target, target == rightPreview_, re);
            if (hits.isEmpty()) continue;
            QTextCursor editCur(target->document());
            editCur.beginEditBlock();
            for (int i = hits.size() - 1; i >= 0; --i) {
                const FindMatchHit& h = hits.at(i);
                editCur.setPosition(h.start);
                editCur.setPosition(h.end, QTextCursor::KeepAnchor);
                if (useRegex) {
                    QString out = editCur.selectedText();
                    out.replace(re, replacement);
                    editCur.insertText(out);
                } else {
                    editCur.insertText(replacement);
                }
                ++replaced;
            }
            editCur.endEditBlock();
        }
    }

    if (replaced > 0) {
        setInlineDirty();
        scheduleInlineRecompare();
        findBar_->setStatusText(text("已替换 %1 处").arg(replaced));
    } else if (replaceAll) {
        findBar_->setStatusText(text("未找到匹配项"));
    }
}

void TextCompareDialog::saveInlineWithFormat(bool rightSide)
{
    if (!inlineEditing_) {
        openEditor();
        if (!inlineEditing_) return;
    }
    textedit::TextDocumentSnapshot* snapshot = rightSide ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_;
    const QString sideName = rightSide ? text("右侧") : text("左侧");

    QDialog dlg(this);
    dlg.setWindowTitle(text("保存%1文本（编码与换行格式）").arg(sideName));
    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout;
    auto* pathEdit = new QLineEdit(snapshot->path, &dlg);
    auto* browseBtn = new QPushButton(text("浏览..."), &dlg);
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(pathEdit, 1);
    pathRow->addWidget(browseBtn);
    connect(browseBtn, &QPushButton::clicked, &dlg, [&dlg, pathEdit, sideName]() {
        const QString p = QFileDialog::getSaveFileName(
            &dlg, text("选择%1保存路径").arg(sideName), pathEdit->text());
        if (!p.isEmpty()) pathEdit->setText(p);
    });

    auto* encCombo = new QComboBox(&dlg);
    encCombo->addItem(text("UTF-8（无 BOM）"), static_cast<int>(textcodec::Encoding::Utf8));
    encCombo->addItem(text("UTF-8（带 BOM）"), static_cast<int>(textcodec::Encoding::Utf8Bom));
    encCombo->addItem(text("UTF-16 LE"), static_cast<int>(textcodec::Encoding::Utf16Le));
    encCombo->addItem(text("UTF-16 BE"), static_cast<int>(textcodec::Encoding::Utf16Be));
    encCombo->addItem(text("GB18030"), static_cast<int>(textcodec::Encoding::Gb18030));
    const int curEncIdx = encCombo->findData(static_cast<int>(snapshot->encoding));
    if (curEncIdx >= 0) encCombo->setCurrentIndex(curEncIdx);

    auto* eolCombo = new QComboBox(&dlg);
    eolCombo->addItem(text("CRLF (Windows \\r\\n)"), QByteArray("\r\n"));
    eolCombo->addItem(text("LF (Unix \\n)"), QByteArray("\n"));
    eolCombo->setCurrentIndex(snapshot->lineEnding == "\n" ? 1 : 0);

    form->addRow(text("目标文件"), pathRow);
    form->addRow(text("字符编码"), encCombo);
    form->addRow(text("换行格式"), eolCombo);
    lay->addLayout(form);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* okBtn = new QPushButton(text("保存"), &dlg);
    auto* cancelBtn = new QPushButton(text("取消"), &dlg);
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    btnRow->addWidget(okBtn);
    btnRow->addWidget(cancelBtn);
    lay->addLayout(btnRow);

    if (dlg.exec() != QDialog::Accepted) return;
    const QString targetPath = pathEdit->text().trimmed();
    if (targetPath.isEmpty()) return;

    const auto chosenEnc = static_cast<textcodec::Encoding>(encCombo->currentData().toInt());
    snapshot->encoding = chosenEnc;
    snapshot->hasBom = (chosenEnc == textcodec::Encoding::Utf8Bom
                        || chosenEnc == textcodec::Encoding::Utf16Le
                        || chosenEnc == textcodec::Encoding::Utf16Be);
    snapshot->utf8Bom = (chosenEnc == textcodec::Encoding::Utf8Bom);
    snapshot->lineEnding = eolCombo->currentData().toByteArray();

    if (!saveInlineTo(rightSide, targetPath)) {
        QMessageBox::critical(this, text("保存失败"), statusLabel_->text());
    }
}

void TextCompareDialog::goToLinePrompt()
{
    TextPreviewEdit* target = focusedPreview();
    if (!target) target = leftPreview_;
    const int maxLines = qMax(1, target->document()->blockCount());
    const int curLine = qBound(1, target->textCursor().blockNumber() + 1, maxLines);
    bool ok = false;
    const int chosen = QInputDialog::getInt(
        this, text("跳转到行"),
        text("请输入目标行号（1 – %1）：").arg(maxLines),
        curLine, 1, maxLines, 1, &ok);
    if (!ok) return;
    const QTextBlock block = target->document()->findBlockByNumber(chosen - 1);
    if (block.isValid()) {
        QTextCursor c(block);
        target->setTextCursor(c);
        target->centerCursor();
        TextPreviewEdit* peer = (target == leftPreview_) ? rightPreview_ : leftPreview_;
        const QTextBlock peerBlock = peer->document()->findBlockByNumber(
            qBound(0, chosen - 1, qMax(0, peer->document()->blockCount() - 1)));
        if (peerBlock.isValid()) {
            peer->setTextCursor(QTextCursor(peerBlock));
            peer->centerCursor();
        }
    }
}

void TextCompareDialog::updateCopyActions()
{
    const QPair<int, int> section = currentDifferenceSection();
    const bool hasSection = section.first >= 0 && section.second > 0;
    const bool enabled = hasSection && comparisonAvailable_ && previewDocumentsLoaded_
        && !maxDifferencesReached_ && !thread_ && !inlineEditing_;
    QString reason;
    if (inlineEditing_) {
        reason = text("主窗格编辑期间请直接修改目标侧文本，避免旧磁盘内容覆盖未保存内容");
    } else if (!hasSection) {
        reason = text("选择一处差异后复制当前连续差异段");
    } else if (maxDifferencesReached_) {
        reason = text("当前结果只保留了部分差异，不能安全复制差异段");
    } else if (!previewDocumentsLoaded_) {
        reason = text("未建立完整的 64 MiB 有界预览，不能安全复制差异段");
    } else {
        reason = text("当前连续差异段包含 %1 行；在有界编辑器中检查并保存")
                     .arg(section.second);
    }
    copyButton_->setEnabled(enabled);
    copyButton_->setToolTip(reason);
    copyButton_->setAccessibleDescription(reason);
    copyToRightAction_->setEnabled(enabled);
    copyToRightAction_->setToolTip(reason);
    copyToLeftAction_->setEnabled(enabled);
    copyToLeftAction_->setToolTip(reason);

    QVector<TextPreviewEdit::CopyMarker> leftMarkers;
    QVector<TextPreviewEdit::CopyMarker> rightMarkers;
    if (comparisonAvailable_ && previewDocumentsLoaded_ && !inlineEditing_) {
        int row = 0;
        while (row < differences_.size()) {
            int last = row;
            while (last + 1 < differences_.size()
                   && differenceBlockA_.value(last + 1, -1)
                       == differenceBlockA_.value(last, -1) + 1
                   && differenceBlockB_.value(last + 1, -1)
                       == differenceBlockB_.value(last, -1) + 1) {
                ++last;
            }
            const int sectionLength = last - row + 1;
            QString markerReason;
            if (maxDifferencesReached_) {
                markerReason = text("当前结果只保留了部分差异，不能安全复制差异段");
            } else if (!previewDocumentsLoaded_) {
                markerReason = text("未建立完整的 64 MiB 有界预览，不能安全复制差异段");
            } else {
                markerReason = text("此连续差异段包含 %1 行；在有界编辑器中检查并保存")
                                   .arg(sectionLength);
            }
            const bool markerEnabled = comparisonAvailable_ && previewDocumentsLoaded_
                && !maxDifferencesReached_ && !thread_;
            TextPreviewEdit::CopyMarker leftMarker;
            leftMarker.blockNumber = differenceBlockA_.value(row, -1);
            leftMarker.differenceRow = row;
            leftMarker.enabled = markerEnabled;
            leftMarker.toolTip = text("将此差异段复制到右侧。") + markerReason;
            leftMarkers.append(leftMarker);

            TextPreviewEdit::CopyMarker rightMarker;
            rightMarker.blockNumber = differenceBlockB_.value(row, -1);
            rightMarker.differenceRow = row;
            rightMarker.enabled = markerEnabled;
            rightMarker.toolTip = text("将此差异段复制到左侧。") + markerReason;
            rightMarkers.append(rightMarker);
            row = last + 1;
        }
    }
    leftPreview_->setCopyActions(leftMarkers);
    rightPreview_->setCopyActions(rightMarkers);
    gutter_->setCopyEnabled(comparisonAvailable_ && previewDocumentsLoaded_
                            && !maxDifferencesReached_ && !thread_);
}

void TextCompareDialog::startCompare()
{
    if (thread_) {
        return;
    }
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    if (inlineEditing_) {
        recompareInlineText();
        return;
    }
    const QString leftPath = pathText(leftEdit_).trimmed();
    const QString rightPath = pathText(rightEdit_).trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"), text("请选择左右两个文本文件。"));
        return;
    }

    clearAlign();
    rememberCurrentPaths();

    const textcompare::TextCompareOptions options = currentOptions();
    advancedButton_->setChecked(false);
    advancedWidget_->hide();
    comparedLeftPath_ = leftPath;
    comparedRightPath_ = rightPath;
    leftMetadataLabel_->setText(fileMetadataText(leftPath));
    rightMetadataLabel_->setText(fileMetadataText(rightPath));
    encodingLabel_->setText(encodingCapsuleText(leftPath, rightPath));
    comparedOptions_ = options;
    differencesFound_ = 0;
    maxDifferencesReached_ = false;
    model_->setRows({});
    differenceBlockA_.clear();
    differenceBlockB_.clear();
    overviewUsesPreviewLines_ = false;
    overview_->clearDifferences();
    overview_->setProperty("textOverviewLineBased", false);
    overview_->setProperty("textOverviewUnitCount", QVariant::fromValue(quint64(0)));
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    comparisonAvailable_ = false;
    previewDocumentsLoaded_ = false;
    currentDifference_ = -1;
    differenceListButton_->setChecked(false);
    showDifferencePreview(-1);
    progressBar_->setValue(0);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusIconLabel_->setToolTip(QString());
    statusIconLabel_->setAccessibleDescription(QString());
    statusLabel_->setText(text("正在流式比较文本..."));
    differencePositionLabel_->setText(text("正在比较"));
    comparisonStateLabel_->setText(text("扫描中"));
    editModeLabel_->setText(text("只读"));
    loadTimeLabel_->setText(text("用时 0.0 秒"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    setRunning(true);

    compareTimer_.start();
    texttask::TextTaskRequest request;
    request.taskId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    request.sessionId = taskSessionId_.isEmpty()
        ? QStringLiteral("standalone-text-session") : taskSessionId_;
    request.generation = ++taskGeneration_;
    request.leftPath = leftPath;
    request.rightPath = rightPath;
    request.options = options;
    currentTaskSessionId_ = request.sessionId;
    currentTaskId_ = request.taskId;
    taskResultHandled_ = false;
    updateTaskState(comparetask::TaskState::Created);
    thread_ = new TextCompareThread(request, this);
    connect(thread_, &TextCompareThread::taskStateChanged,
            this, [this](const QString& taskId,
                         const QString& sessionId,
                         quint64 generation,
                         comparetask::TaskState state) {
        if (taskResultHandled_ || taskId != currentTaskId_
            || sessionId != currentTaskSessionId_
            || generation != taskGeneration_) {
            return;
        }
        if (taskState_ == comparetask::TaskState::CancelRequested
            && (state == comparetask::TaskState::Queued || state == comparetask::TaskState::Running)) {
            return;
        }
        updateTaskState(state);
    });
    connect(thread_, &TextCompareThread::progressUpdated,
            this, [this](const QString& taskId,
                         const QString& sessionId,
                         quint64 generation,
                         const textcompare::TextProgress& progress) {
        if (taskResultHandled_ || taskState_ == comparetask::TaskState::CancelRequested
            || taskId != currentTaskId_
            || sessionId != currentTaskSessionId_
            || generation != taskGeneration_) {
            return;
        }
        updateProgress(progress);
    });
    connect(thread_, &TextCompareThread::resultReady,
            this, &TextCompareDialog::handleTaskResult);
    TextCompareThread* runningThread = thread_;
    connect(runningThread, &QThread::finished, this, [this, runningThread]() {
        runningThread->deleteLater();
        if (thread_ == runningThread) {
            thread_ = 0;
        }
        if (!taskResultHandled_ && taskState_ == comparetask::TaskState::CancelRequested) {
            taskResultHandled_ = true;
            updateTaskState(comparetask::TaskState::Canceled);
            comparisonCanceled();
        }
        setRunning(false);
    });
    thread_->start();
}

void TextCompareDialog::cancelCompare()
{
    requestCancel();
}

void TextCompareDialog::requestCancel()
{
    if (!thread_) {
        return;
    }
    if (taskState_ == comparetask::TaskState::Completed
        || taskState_ == comparetask::TaskState::Failed
        || taskState_ == comparetask::TaskState::Canceled) {
        return;
    }
    thread_->requestCancel();
    updateTaskState(comparetask::TaskState::CancelRequested);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消文本比较..."));
}

void TextCompareDialog::updateTaskState(comparetask::TaskState state)
{
    if (taskState_ == state && state != comparetask::TaskState::Created) {
        return;
    }
    taskState_ = state;
    emit taskStateChanged(currentTaskId_,
                          currentTaskSessionId_,
                          taskGeneration_,
                          state);
}

void TextCompareDialog::updateProgress(const textcompare::TextProgress& progress)
{
    const quint64 total = progress.sizeA + progress.sizeB;
    const quint64 completed = progress.bytesReadA + progress.bytesReadB;
    progressBar_->setValue(total == 0
                               ? 1000
                               : static_cast<int>((completed * 1000ull) / total));
    statusLabel_->setText(text("已读取 %1 / %2 字节，发现 %3 处差异")
                              .arg(completed)
                              .arg(total)
                              .arg(progress.differencesFound));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
}

void TextCompareDialog::handleTaskResult(const texttask::TextTaskResult& taskResult)
{
    if (taskResultHandled_) {
        return;
    }
    if (currentTaskId_.isEmpty() || taskResult.taskId != currentTaskId_) {
        return;
    }
    if (taskResult.sessionId != currentTaskSessionId_) {
        return;
    }
    if (taskResult.generation != taskGeneration_) {
        return;
    }
    taskResultHandled_ = true;
    if (taskState_ == comparetask::TaskState::CancelRequested
        && taskResult.taskSummary.state != comparetask::TaskState::Canceled) {
        updateTaskState(comparetask::TaskState::Canceled);
        comparisonCanceled();
        return;
    }
    updateTaskState(taskResult.taskSummary.state);
    const textcompare::TextCompareResult& result = taskResult.comparison;
    if (result.canceled) {
        comparisonCanceled();
    } else if (!result.ok) {
        const QString error = result.error.isEmpty()
            ? taskResult.taskSummary.error : result.error;
        comparisonFailed(error.isEmpty() ? QStringLiteral("任务失败") : error);
    } else {
        comparisonCompleted(result.equal,
                            result.maxDifferencesReached,
                            result.progress.differencesFound,
                            result.differences);
        if (!result.notice.isEmpty()) {
            const QString tip = statusLabel_->toolTip().isEmpty()
                ? result.notice
                : (statusLabel_->toolTip() + QLatin1String("\n") + result.notice);
            statusLabel_->setToolTip(tip);
            comparisonStateLabel_->setText(comparisonStateLabel_->text() + text(" · ") + result.notice);
            comparisonStateLabel_->setToolTip(tip);
        }
    }
}

void TextCompareDialog::comparisonCompleted(
    bool equal,
    bool maxDifferencesReached,
    quint64 differencesFound,
    const QVector<textcompare::TextDifference>& differences)
{
    updateTaskState(comparetask::TaskState::Completed);
    differencesFound_ = differencesFound;
    maxDifferencesReached_ = maxDifferencesReached;
    comparisonAvailable_ = true;
    model_->setRows(differences);
    previewDocumentsLoaded_ = loadPreviewDocuments();
    QVector<bincompare::DifferenceRange> overviewRanges;
    overviewRanges.reserve(differences_.size());
    const qint64 leftSize = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size());
    const qint64 rightSize = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
    overviewUsesPreviewLines_ = previewDocumentsLoaded_;
    quint64 overviewUnits = static_cast<quint64>((std::max)(leftSize, rightSize));
    if (overviewUsesPreviewLines_) {
        overviewUnits = static_cast<quint64>((std::max)(
            leftPreview_->document()->blockCount(),
            rightPreview_->document()->blockCount()));
    }
    for (int i = 0; i < differences_.size(); ++i) {
        const textcompare::TextDifference& difference = differences_.at(i);
        bincompare::DifferenceRange range;
        if (overviewUsesPreviewLines_) {
            const int block = differenceBlockA_.value(i, -1) >= 0
                ? differenceBlockA_.at(i)
                : differenceBlockB_.value(i, -1);
            const quint64 logicalLine = block >= 0 ? static_cast<quint64>(block) : 0;
            range.offsetA = logicalLine;
            range.offsetB = logicalLine;
            range.lengthA = 1;
            range.lengthB = 1;
            range.length = 1;
        } else {
            range.offsetA = difference.lineA != 0 ? difference.offsetA : difference.offsetB;
            range.offsetB = difference.lineB != 0 ? difference.offsetB : difference.offsetA;
            range.lengthA = static_cast<quint64>(difference.textA.toUtf8().size());
            range.lengthB = static_cast<quint64>(difference.textB.toUtf8().size());
            range.length = (std::max)(quint64(1), (std::max)(range.lengthA, range.lengthB));
        }
        overviewRanges.append(range);
    }
    overview_->setProperty("textOverviewLineBased", overviewUsesPreviewLines_);
    overview_->setProperty("textOverviewUnitCount", QVariant::fromValue(overviewUnits));
    overview_->setDifferences(overviewRanges, bincompare::CompareOptions(), overviewUnits);
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    applyPreviewFilter(previewFilter_);
    progressBar_->setValue(maxDifferencesReached && comparedOptions_.stopAfterMaxDifferences
                               ? progressBar_->value()
                               : 1000);
    const int sectionCount = differenceSectionCount(
        differences_, differenceBlockA_, differenceBlockB_);
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
    editModeLabel_->setText(text("只读"));
    if (equal) {
        statusIconLabel_->hide();
        statusIconLabel_->clear();
        statusLabel_->setText(text("0 个差异段"));
        comparisonStateLabel_->setText(text("相同"));
        statusLabel_->setToolTip(text("比较结论：左右文本内容相同。"));
    } else if (maxDifferencesReached && comparedOptions_.stopAfterMaxDifferences) {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        statusLabel_->setText(text("%1+ 个差异段").arg(sectionCount));
        comparisonStateLabel_->setText(text("扫描提前停止"));
        statusLabel_->setToolTip(text("比较结论：左右文本存在差异。扫描提前停止，至少发现并保留前 %1 处；后续内容尚未扫描。")
                                     .arg(differences.size()));
    } else if (maxDifferencesReached) {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        statusLabel_->setText(text("%1+ 个差异段").arg(sectionCount));
        comparisonStateLabel_->setText(text("差异 · 显示前 %1").arg(differences.size()));
        statusLabel_->setToolTip(text("比较结论：左右文本存在差异。已完整扫描，共发现 %1 处；当前保留前 %2 处，可在高级规则中调整上限或导出当前结果。")
                                     .arg(differencesFound)
                                     .arg(differences.size()));
    } else {
        statusIconLabel_->setText(QString::fromUtf8("≠"));
        statusIconLabel_->show();
        int minorCount = 0;
        for (const textcompare::TextDifference& d : differences) {
            if (d.minor) ++minorCount;
        }
        const int importantCount = differences.size() - minorCount;
        statusLabel_->setText(text("%1 个差异段").arg(sectionCount));
        if (minorCount > 0) {
            comparisonStateLabel_->setText(
                importantCount == 0 ? text("仅次要差异") : text("差异"));
            statusLabel_->setToolTip(
                text("比较结论：共发现 %1 处差异（重要 %2 处，不重要 %3 处）；点击工具栏“次要”可一键忽略或显示不重要差异。")
                    .arg(differencesFound).arg(importantCount).arg(minorCount));
        } else {
            comparisonStateLabel_->setText(text("差异"));
            statusLabel_->setToolTip(text("比较结论：左右文本存在差异，共发现 %1 处；F7/F8 可定位上一差异区段或下一差异区段。")
                                         .arg(differencesFound));
        }
    }
    statusIconLabel_->setToolTip(statusLabel_->toolTip());
    statusIconLabel_->setAccessibleDescription(statusLabel_->toolTip());
    statusLabel_->setAccessibleDescription(statusLabel_->toolTip());
    for (QLabel* label : {comparisonStateLabel_, editModeLabel_, loadTimeLabel_}) {
        label->setToolTip(statusLabel_->toolTip());
        label->setAccessibleDescription(statusLabel_->toolTip());
    }
}

void TextCompareDialog::comparisonCanceled()
{
    updateTaskState(comparetask::TaskState::Canceled);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusLabel_->setText(text("文本比较已取消。"));
    comparisonStateLabel_->setText(text("已取消"));
    differencePositionLabel_->setText(text("已取消"));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
}

void TextCompareDialog::comparisonFailed(const QString& error)
{
    updateTaskState(comparetask::TaskState::Failed);
    statusIconLabel_->hide();
    statusIconLabel_->clear();
    statusLabel_->setText(text("文本比较失败：") + error);
    comparisonStateLabel_->setText(text("失败"));
    differencePositionLabel_->setText(text("比较失败"));
    loadTimeLabel_->setText(text("用时 %1 秒").arg(
        compareTimer_.isValid() ? compareTimer_.elapsed() / 1000.0 : 0.0,
        0, 'f', 1));
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void TextCompareDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (!event) return;
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange) {
        if (leftSyntaxHighlighter_) leftSyntaxHighlighter_->rehighlight();
        if (rightSyntaxHighlighter_) rightSyntaxHighlighter_->rehighlight();
    }
}

void TextCompareDialog::exportReport()
{
    if (!comparisonAvailable_) {
        return;
    }
    QString selectedFilter;
    const QString path = QFileDialog::getSaveFileName(this,
                                                      text("导出文本比较报告"),
                                                      text("text-comparison.html"),
                                                      text("HTML 差异报告 (*.html *.htm);;CSV 文件 (*.csv)"),
                                                      &selectedFilter);
    if (path.isEmpty()) {
        return;
    }
    const bool isCsv = path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive);
    const bool isHtml = !isCsv && (path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive)
        || selectedFilter.contains(QStringLiteral("HTML")));
    QString error;
    const bool saved = isHtml
        ? textcompare::saveTextReportHtml(path,
                                          comparedLeftPath_,
                                          comparedRightPath_,
                                          comparedOptions_,
                                          differencesFound_,
                                          maxDifferencesReached_,
                                          differences_,
                                          &error)
        : textcompare::saveTextReportCsv(path,
                                         comparedLeftPath_,
                                         comparedRightPath_,
                                         comparedOptions_,
                                         differencesFound_,
                                         maxDifferencesReached_,
                                         differences_,
                                         &error);
    if (!saved) {
        QMessageBox::critical(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("文本比较报告已导出：") + path);
}

bool TextCompareDialog::canPrint() const
{
    return !isComparisonRunning() && comparisonAvailable_;
}

bool TextCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文本比较结果。");
        return false;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void TextCompareDialog::printPreview()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文本比较再进行打印预览。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    printbus::preview(this, job);
}

void TextCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文本比较再导出 PDF。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        comparedLeftPath_, comparedRightPath_, comparedOptions_,
        differencesFound_, maxDifferencesReached_, differences_);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        statusLabel_->setText(text("文本比较 PDF 已保存：") + savedPath);
    }
}

void TextCompareDialog::openSelectedOffset(int row, int column)
{
    Q_UNUSED(column);
    if (row < 0 || row >= differences_.size()) {
        return;
    }
    const textcompare::TextDifference& difference = differences_.at(row);
    quint64 offsetA = difference.offsetA;
    quint64 offsetB = difference.offsetB;
    const bool hasA = difference.lineA != 0;
    const bool hasB = difference.lineB != 0;
    if (!hasA) {
        offsetA = offsetB;
    }
    if (!hasB) {
        offsetB = offsetA;
    }
    emit openOffsetsRequested(comparedLeftPath_, comparedRightPath_, offsetA, offsetB);
}

void TextCompareDialog::setRunning(bool running)
{
    const bool wasRecompareEnabled = recompareAction_ && recompareAction_->isEnabled();
    const bool configurationEnabled = !running && !inlineEditing_;
    leftEdit_->setEnabled(configurationEnabled);
    rightEdit_->setEnabled(configurationEnabled);
    leftButton_->setEnabled(configurationEnabled);
    rightButton_->setEnabled(configurationEnabled);
    ignoreWhitespaceCheck_->setEnabled(!running);
    ignoreLeadWsCheck_->setEnabled(!running);
    ignoreInnerWsCheck_->setEnabled(!running);
    ignoreTrailWsCheck_->setEnabled(!running);
    ignoreCaseCheck_->setEnabled(!running);
    compareEolCheck_->setEnabled(!running);
    ignoreCommentsCheck_->setEnabled(!running);
    orphansImportantCheck_->setEnabled(!running);
    ignoreRegexEdit_->setEnabled(!running);
    replacementRulesEdit_->setEnabled(!running);
    detectMovedCheck_->setEnabled(!running);
    structuredFormatCombo_->setEnabled(!running);
    const bool canExportNorm = !running && activeStructuredFormat_ != textcompare::StructuredFormat::None
        && (!normalizedLeftText_.isEmpty() || !normalizedRightText_.isEmpty());
    if (exportNormalizedButton_) exportNormalizedButton_->setEnabled(canExportNorm);
    if (exportNormalizedAction_) exportNormalizedAction_->setEnabled(canExportNorm);
    minorDifferencesButton_->setEnabled(!running);
    const auto alignMode = static_cast<textcompare::AlignMode>(
        alignModeCombo_->currentData().toInt());
    alignModeCombo_->setEnabled(!running);
    skewSpin_->setEnabled(!running && alignMode != textcompare::AlignMode::Unaligned);
    closenessCheck_->setEnabled(!running && alignMode == textcompare::AlignMode::Standard);
    neverAlignCheck_->setEnabled(!running);
    maxDifferencesSpin_->setEnabled(!running);
    stopAtMaxCheck_->setEnabled(!running);
    advancedButton_->setEnabled(!running);
    swapAction_->setEnabled(!running);
    if (pasteLeftAction_) pasteLeftAction_->setEnabled(!running);
    if (pasteRightAction_) pasteRightAction_->setEnabled(!running);
    if (compareClipAction_) compareClipAction_->setEnabled(!running);
    recompareAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    exportButton_->setEnabled(!running && comparisonAvailable_);
    if (printPreviewAction_) printPreviewAction_->setEnabled(canPrint());
    if (exportPdfAction_) exportPdfAction_->setEnabled(canPrint());
    editButton_->setEnabled(!running);
    previousSectionAction_->setEnabled(!running && !differences_.isEmpty());
    nextSectionAction_->setEnabled(!running && !differences_.isEmpty());
    previousDifferenceAction_->setEnabled(!running && !differences_.isEmpty());
    nextDifferenceAction_->setEnabled(!running && !differences_.isEmpty());
    differenceListButton_->setEnabled(!running && comparisonAvailable_ && !differences_.isEmpty());
    for (QAction* action : filterActions_) {
        action->setEnabled(!running && comparisonAvailable_ && !inlineEditing_);
    }
    overview_->setEnabled(!running && comparisonAvailable_ && !differences_.isEmpty());
    progressBar_->setVisible(running);
    setInlineDirty();
    updateCopyActions();
    syncBookmarks();
    syncAlign();
    const bool isRecompareEnabled = recompareAction_ && recompareAction_->isEnabled();
    if (wasRecompareEnabled != isRecompareEnabled) {
        emit recompareAvailabilityChanged();
    }
}

void TextCompareDialog::showDifferencePreview(int row)
{
    if (row < 0 || row >= differences_.size()) {
        currentDifference_ = -1;
        if (!previewDocumentsLoaded_) {
            leftPreview_->clear();
            rightPreview_->clear();
        } else {
            leftPreview_->setExtraSelections(QList<QTextEdit::ExtraSelection>());
            rightPreview_->setExtraSelections(QList<QTextEdit::ExtraSelection>());
        }
        differencePositionLabel_->setText(!comparisonAvailable_
                                              ? (thread_ ? text("正在比较")
                                                         : text("尚未比较"))
                                              : (differences_.isEmpty()
                                                     ? text("没有差异")
                                                     : text("请选择差异")));
        differenceDetailLabel_->hide();
        leftLineDetailLabel_->setText(text("» -"));
        rightLineDetailLabel_->setText(text("» -"));
        leftRulerLabel_->setText(text("-:-"));
        rightRulerLabel_->setText(text("-:-"));
        overview_->setSelectedIndex(-1);
        gutter_->setCurrentRow(-1);
        updateCopyActions();
        return;
    }
    const textcompare::TextDifference& difference = differences_.at(row);
    if (currentDifference_ != row) {
        currentInlineIndex_ = 0;
    }
    currentDifference_ = row;
    differencePositionLabel_->setText(
        text("差异 %1 / %2 · A 行 %3 · B 行 %4")
            .arg(row + 1)
            .arg(differences_.size())
            .arg(lineText(difference.lineA))
            .arg(lineText(difference.lineB)));
    overview_->setSelectedIndex(row);
    gutter_->setCurrentRow(row);
    setLineDetails(row);
    if (previewDocumentsLoaded_) {
        applyDifferenceHighlights(row);
        updateOverviewViewport();
        updateCopyActions();
        return;
    }
    leftPreview_->setPlainText(difference.textA);
    rightPreview_->setPlainText(difference.textB);
    leftPreview_->setSourceLines(QVector<quint64>(1, difference.lineA));
    rightPreview_->setSourceLines(QVector<quint64>(1, difference.lineB));
    applyDifferenceHighlights(row);
    updateOverviewViewport();
    updateCopyActions();
}

bool TextCompareDialog::loadPreviewDocuments()
{
    if (leftSyntaxHighlighter_) leftSyntaxHighlighter_->setFilePath(comparedLeftPath_);
    if (rightSyntaxHighlighter_) rightSyntaxHighlighter_->setFilePath(comparedRightPath_);
    differenceBlockA_.fill(-1, differences_.size());
    differenceBlockB_.fill(-1, differences_.size());
    const QFileInfo leftInfo(comparedLeftPath_);
    const QFileInfo rightInfo(comparedRightPath_);
    if (!leftInfo.exists() || !rightInfo.exists() || leftInfo.size() < 0 || rightInfo.size() < 0
        || static_cast<quint64>(leftInfo.size()) + static_cast<quint64>(rightInfo.size())
            > kMaximumPreviewBytes) {
        leftPreview_->setSourceLines(QVector<quint64>(1, 1));
        rightPreview_->setSourceLines(QVector<quint64>(1, 1));
        return false;
    }
    textedit::TextDocumentSnapshot left;
    textedit::TextDocumentSnapshot right;
    QString error;
    if (!textedit::loadTextDocument(comparedLeftPath_, kMaximumPreviewBytes, &left, &error)
        || !textedit::loadTextDocument(comparedRightPath_, kMaximumPreviewBytes, &right, &error)) {
        return false;
    }
    activeStructuredFormat_ = textcompare::StructuredFormat::None;
    normalizedLeftText_.clear();
    normalizedRightText_.clear();
    if (comparedOptions_.structuredFormat != textcompare::StructuredFormat::None) {
        textcompare::StructuredFormat effFormat = comparedOptions_.structuredFormat;
        if (effFormat == textcompare::StructuredFormat::Auto) {
            effFormat = textcompare::detectStructuredFormat(comparedLeftPath_);
            if (effFormat == textcompare::StructuredFormat::None) {
                effFormat = textcompare::detectStructuredFormat(comparedRightPath_);
            }
        }
        if (effFormat != textcompare::StructuredFormat::None) {
            bool anyFormatted = false;
            QString formatted;
            if (textcompare::preprocessStructuredText(left.text, effFormat, &formatted)) {
                left.text = formatted;
                normalizedLeftText_ = formatted;
                anyFormatted = true;
            }
            if (textcompare::preprocessStructuredText(right.text, effFormat, &formatted)) {
                right.text = formatted;
                normalizedRightText_ = formatted;
                anyFormatted = true;
            }
            if (anyFormatted) {
                activeStructuredFormat_ = effFormat;
            }
        }
    }
    updateStructuredUi();
    if (!maxDifferencesReached_) {
        AlignedTextPreview aligned = alignTextPreview(left.text, right.text, differences_);
        const bool manualAlignmentValid = manualAlignments_.isEmpty()
            || applyManualAlignments(&aligned, manualAlignments_);
        if (aligned.valid && manualAlignmentValid) {
            leftPreview_->setPlainText(aligned.textA);
            rightPreview_->setPlainText(aligned.textB);
            leftPreview_->setSourceLines(aligned.linesA);
            rightPreview_->setSourceLines(aligned.linesB);
            differenceBlockA_ = aligned.differenceBlocksA;
            differenceBlockB_ = aligned.differenceBlocksB;
            return true;
        }
    }

    leftPreview_->setPlainText(left.text);
    rightPreview_->setPlainText(right.text);
    QVector<quint64> linesA;
    QVector<quint64> linesB;
    linesA.reserve(leftPreview_->document()->blockCount());
    linesB.reserve(rightPreview_->document()->blockCount());
    for (int line = 1; line <= leftPreview_->document()->blockCount(); ++line) {
        linesA.append(static_cast<quint64>(line));
    }
    for (int line = 1; line <= rightPreview_->document()->blockCount(); ++line) {
        linesB.append(static_cast<quint64>(line));
    }
    leftPreview_->setSourceLines(linesA);
    rightPreview_->setSourceLines(linesB);
    for (int i = 0; i < differences_.size(); ++i) {
        const textcompare::TextDifference& difference = differences_.at(i);
        const quint64 lineA = difference.lineA != 0
            ? difference.lineA : difference.insertionLineA;
        const quint64 lineB = difference.lineB != 0
            ? difference.lineB : difference.insertionLineB;
        differenceBlockA_[i] = lineA == 0 ? -1 : static_cast<int>(lineA - 1);
        differenceBlockB_[i] = lineB == 0 ? -1 : static_cast<int>(lineB - 1);
    }
    return true;
}

void TextCompareDialog::applyPreviewFilter(int filter)
{
    previewFilter_ = filter;
    for (int i = 0; i < 4; ++i) filterActions_[i]->setChecked(filter == i);

    const int leftCount = leftPreview_->document()->blockCount();
    const int rightCount = rightPreview_->document()->blockCount();
    QVector<bool> leftVisible(leftCount, filter == 0 || filter == 2);
    QVector<bool> rightVisible(rightCount, filter == 0 || filter == 2);
    QVector<bool> leftDifference(leftCount, false);
    QVector<bool> rightDifference(rightCount, false);
    for (int i = 0; i < differences_.size(); ++i) {
        const int blockA = previewDocumentsLoaded_ ? differenceBlockA_.value(i, -1)
                                                   : (i == currentDifference_ ? 0 : -1);
        const int blockB = previewDocumentsLoaded_ ? differenceBlockB_.value(i, -1)
                                                   : (i == currentDifference_ ? 0 : -1);
        if (blockA >= 0 && blockA < leftCount) leftDifference[blockA] = true;
        if (blockB >= 0 && blockB < rightCount) rightDifference[blockB] = true;
    }
    if (filter == 1) {
        leftVisible = leftDifference;
        rightVisible = rightDifference;
    } else if (filter == 2) {
        for (int i = 0; i < leftCount; ++i) leftVisible[i] = !leftDifference.at(i);
        for (int i = 0; i < rightCount; ++i) rightVisible[i] = !rightDifference.at(i);
    } else if (filter == 3) {
        leftVisible.fill(false);
        rightVisible.fill(false);
        for (int i = 0; i < leftCount; ++i) {
            if (!leftDifference.at(i)) continue;
            for (int block = (std::max)(0, i - 3);
                 block <= (std::min)(leftCount - 1, i + 3); ++block) {
                leftVisible[block] = true;
            }
        }
        for (int i = 0; i < rightCount; ++i) {
            if (!rightDifference.at(i)) continue;
            for (int block = (std::max)(0, i - 3);
                 block <= (std::min)(rightCount - 1, i + 3); ++block) {
                rightVisible[block] = true;
            }
        }
    }
    leftPreview_->setVisibleBlocks(leftVisible);
    rightPreview_->setVisibleBlocks(rightVisible);
    gutter_->update();
    updateOverviewViewport();
    leftPreview_->placeCopy();
    rightPreview_->placeCopy();
}

void TextCompareDialog::updateOverviewViewport()
{
    quint64 totalUnits = 0;
    if (overviewUsesPreviewLines_ && previewDocumentsLoaded_) {
        totalUnits = static_cast<quint64>((std::max)(
            leftPreview_->document()->blockCount(),
            rightPreview_->document()->blockCount()));
    } else {
        const qint64 leftSize = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size());
        const qint64 rightSize = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
        totalUnits = static_cast<quint64>((std::max)(leftSize, rightSize));
    }
    if (totalUnits == 0) {
        overview_->setViewport(0, 0);
        return;
    }
    QScrollBar* scroll = leftPreview_->verticalScrollBar();
    const quint64 extent = static_cast<quint64>(scroll->maximum() + scroll->pageStep());
    const quint64 logicalOffset = scroll->maximum() == 0
        ? 0
        : static_cast<quint64>(scroll->value()) * totalUnits
            / static_cast<quint64>(scroll->maximum());
    const quint64 visibleBytes = extent == 0
        ? totalUnits
        : (std::max)(quint64(1), static_cast<quint64>(scroll->pageStep())
            * totalUnits / extent);
    overview_->setViewport(logicalOffset, visibleBytes);
}

void TextCompareDialog::setLineDetails(int row)
{
    if (row < 0 || row >= differences_.size()) {
        leftLineDetailLabel_->setText(text("» -"));
        rightLineDetailLabel_->setText(text("» -"));
        leftRulerLabel_->setText(text("-:-"));
        rightRulerLabel_->setText(text("-:-"));
        if (detailAlignView_) {
            detailAlignView_->clear();
            detailAlignView_->setExtraSelections({});
        }
        currentInlineDiff_ = textcompare::InlineDifference();
        currentInlineIndex_ = -1;
        updateInlineNavControls();
        return;
    }
    const textcompare::TextDifference& difference = differences_.at(row);
    const bool showHex = hexDetailsAction_->isChecked();
    const bool showAlignment = alignmentDetailsAction_->isChecked();
    QString leftText = difference.textA;
    QString rightText = difference.textB;
    if (previewDocumentsLoaded_) {
        const QTextBlock leftBlock = leftPreview_->document()->findBlockByNumber(
            differenceBlockA_.value(row, -1));
        const QTextBlock rightBlock = rightPreview_->document()->findBlockByNumber(
            differenceBlockB_.value(row, -1));
        if (difference.lineA > 0 && leftBlock.isValid()) leftText = leftBlock.text();
        if (difference.lineB > 0 && rightBlock.isValid()) rightText = rightBlock.text();
    }
    QString leftValue;
    QString rightValue;
    if (showAlignment && difference.lineA > 0 && difference.lineB > 0) {
        const textcompare::InlineAlignment alignment = textcompare::alignInlineText(
            leftText, rightText, comparedOptions_, 96);
        leftValue = alignment.textA;
        rightValue = alignment.textB;
    } else {
        leftValue = difference.lineA == 0 ? text("<缺失>")
            : (showHex ? hexDetail(leftText) : boundedLineDetail(leftText));
        rightValue = difference.lineB == 0 ? text("<缺失>")
            : (showHex ? hexDetail(rightText) : boundedLineDetail(rightText));
    }
    const QString valuePrefix = showHex ? text("» UTF-8 ")
        : (showAlignment ? text("» 对齐 ") : text("» "));
    leftLineDetailLabel_->setText(valuePrefix + leftValue);
    rightLineDetailLabel_->setText(valuePrefix + rightValue);
    leftRulerLabel_->setText(difference.lineA == 0
        ? text("-:-")
        : text("%1:1").arg(difference.lineA));
    rightRulerLabel_->setText(difference.lineB == 0
        ? text("-:-")
        : text("%1:1").arg(difference.lineB));
    const QString detailToolTip = showAlignment
        ? text("字符对齐详情；· 表示该侧缺少字符；编辑请使用编辑菜单中的主窗格编辑")
        : QString();
    leftLineDetailLabel_->setToolTip(showAlignment ? detailToolTip
        : text("A 行 %1：%2").arg(lineText(difference.lineA),
                                showHex ? leftValue : leftText));
    rightLineDetailLabel_->setToolTip(showAlignment ? detailToolTip
        : text("B 行 %1：%2").arg(lineText(difference.lineB),
                                showHex ? rightValue : rightText));
    if (detailAlignView_) {
        const QString fullA = difference.lineA == 0 ? text("<缺失>") : leftText;
        const QString fullB = difference.lineB == 0 ? text("<缺失>") : rightText;
        const QString movedTag = difference.moved
            ? text("[已移动↔L%1] ").arg(difference.movedPairLine)
            : QString();
        const QString prefixA = movedTag + text("A %1 | ").arg(lineText(difference.lineA));
        const QString prefixB = movedTag + text("B %1 | ").arg(lineText(difference.lineB));
        detailAlignView_->setPlainText(prefixA + fullA + QLatin1Char('\n') + prefixB + fullB);
        QList<QTextEdit::ExtraSelection> sels;
        if (difference.lineA > 0 && difference.lineB > 0) {
            const textcompare::InlineDifference inl = textcompare::compareInlineText(
                leftText, rightText, comparedOptions_);
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            QTextCharFormat redFmt;
            redFmt.setBackground(dark ? QColor(110, 38, 42) : QColor(255, 200, 204));
            redFmt.setForeground(dark ? QColor(255, 210, 210) : QColor(150, 20, 25));
            QTextCharFormat blueFmt;
            blueFmt.setBackground(dark ? QColor(30, 62, 108) : QColor(198, 226, 255));
            blueFmt.setForeground(dark ? QColor(208, 232, 255) : QColor(18, 70, 145));
            const QTextBlock b0 = detailAlignView_->document()->findBlockByNumber(0);
            const QTextBlock b1 = detailAlignView_->document()->findBlockByNumber(1);
            for (int idx = 0; idx < inl.rangesA.size(); ++idx) {
                const auto& r = inl.rangesA.at(idx);
                QTextEdit::ExtraSelection s;
                s.format = redFmt;
                if (idx == currentInlineIndex_) {
                    s.format.setFontUnderline(true);
                    s.format.setFontWeight(QFont::Bold);
                }
                s.cursor = QTextCursor(b0);
                s.cursor.setPosition(b0.position() + prefixA.size() + r.start);
                s.cursor.setPosition(b0.position() + prefixA.size() + r.start + r.length,
                                     QTextCursor::KeepAnchor);
                sels.append(s);
            }
            for (int idx = 0; idx < inl.rangesB.size(); ++idx) {
                const auto& r = inl.rangesB.at(idx);
                QTextEdit::ExtraSelection s;
                s.format = blueFmt;
                if (idx == currentInlineIndex_) {
                    s.format.setFontUnderline(true);
                    s.format.setFontWeight(QFont::Bold);
                }
                s.cursor = QTextCursor(b1);
                s.cursor.setPosition(b1.position() + prefixB.size() + r.start);
                s.cursor.setPosition(b1.position() + prefixB.size() + r.start + r.length,
                                     QTextCursor::KeepAnchor);
                sels.append(s);
            }
        }
        detailAlignView_->setExtraSelections(sels);
    }
}

int TextCompareDialog::inlineSegmentCount() const
{
    return qMax(currentInlineDiff_.rangesA.size(), currentInlineDiff_.rangesB.size());
}

void TextCompareDialog::updateInlineNavControls()
{
    const int total = inlineSegmentCount();
    const bool hasMultiple = total > 1;
    if (prevInlineDiffButton_) {
        prevInlineDiffButton_->setEnabled(hasMultiple);
        prevInlineDiffButton_->setVisible(hasMultiple);
    }
    if (nextInlineDiffButton_) {
        nextInlineDiffButton_->setEnabled(hasMultiple);
        nextInlineDiffButton_->setVisible(hasMultiple);
    }
    if (prevInlineDiffAction_) prevInlineDiffAction_->setEnabled(hasMultiple);
    if (nextInlineDiffAction_) nextInlineDiffAction_->setEnabled(hasMultiple);
    if (inlineDiffPosLabel_) {
        inlineDiffPosLabel_->setText(total > 0 && currentInlineIndex_ >= 0
            ? text("行内 %1 / %2").arg(currentInlineIndex_ + 1).arg(total)
            : text("行内 0 / 0"));
        inlineDiffPosLabel_->setVisible(hasMultiple);
    }
    if (detailArea_) {
        detailArea_->setFixedHeight(hasMultiple ? 124 : 104);
    }
}

void TextCompareDialog::stepInlineDifference(int delta)
{
    const int total = inlineSegmentCount();
    if (total <= 0 || currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    if (currentInlineIndex_ < 0) currentInlineIndex_ = 0;
    else currentInlineIndex_ = (currentInlineIndex_ + delta + total) % total;
    setLineDetails(currentDifference_);
    applyDifferenceHighlights(currentDifference_);
    focusCurrentInlineSegment();
}

void TextCompareDialog::focusCurrentInlineSegment()
{
    updateInlineNavControls();
    const int total = inlineSegmentCount();
    if (total <= 0 || currentInlineIndex_ < 0
        || currentDifference_ < 0 || currentDifference_ >= differences_.size()) {
        return;
    }
    const int idxA = currentInlineDiff_.rangesA.isEmpty()
        ? -1 : qMin(currentInlineIndex_, currentInlineDiff_.rangesA.size() - 1);
    const int idxB = currentInlineDiff_.rangesB.isEmpty()
        ? -1 : qMin(currentInlineIndex_, currentInlineDiff_.rangesB.size() - 1);
    if (idxA >= 0) {
        const auto& rA = currentInlineDiff_.rangesA.at(idxA);
        const QTextBlock blockA = previewDocumentsLoaded_
            ? leftPreview_->document()->findBlockByNumber(differenceBlockA_.value(currentDifference_, -1))
            : leftPreview_->document()->firstBlock();
        if (blockA.isValid()) {
            QTextCursor c(blockA);
            c.setPosition(blockA.position() + rA.start);
            leftPreview_->setTextCursor(c);
            leftPreview_->ensureCursorVisible();
        }
        leftRulerLabel_->setText(text("%1:%2")
            .arg(differences_.at(currentDifference_).lineA)
            .arg(rA.start + 1));
    }
    if (idxB >= 0) {
        const auto& rB = currentInlineDiff_.rangesB.at(idxB);
        const QTextBlock blockB = previewDocumentsLoaded_
            ? rightPreview_->document()->findBlockByNumber(differenceBlockB_.value(currentDifference_, -1))
            : rightPreview_->document()->firstBlock();
        if (blockB.isValid()) {
            QTextCursor c(blockB);
            c.setPosition(blockB.position() + rB.start);
            rightPreview_->setTextCursor(c);
            rightPreview_->ensureCursorVisible();
        }
        rightRulerLabel_->setText(text("%1:%2")
            .arg(differences_.at(currentDifference_).lineB)
            .arg(rB.start + 1));
    }
    if (detailAlignView_ && detailAlignView_->document()->blockCount() >= 2) {
        const int targetCol = idxA >= 0
            ? currentInlineDiff_.rangesA.at(idxA).start
            : (idxB >= 0 ? currentInlineDiff_.rangesB.at(idxB).start : 0);
        const QTextBlock b0 = detailAlignView_->document()->firstBlock();
        const int sep = b0.text().indexOf(QLatin1String(" | "));
        const int prefixLen = sep >= 0 ? sep + 3 : 0;
        QTextCursor dc(b0);
        dc.setPosition(qMin(b0.position() + prefixLen + targetCol,
                            b0.position() + b0.text().size()));
        detailAlignView_->setTextCursor(dc);
        detailAlignView_->ensureCursorVisible();
    }
}

void TextCompareDialog::updateStructuredUi()
{
    const bool active = activeStructuredFormat_ != textcompare::StructuredFormat::None
        && (!normalizedLeftText_.isEmpty() || !normalizedRightText_.isEmpty());
    if (structuredBadgeLabel_) {
        if (active) {
            QString fmtName;
            switch (activeStructuredFormat_) {
            case textcompare::StructuredFormat::Json: fmtName = QStringLiteral("JSON"); break;
            case textcompare::StructuredFormat::Xml: fmtName = QStringLiteral("XML"); break;
            case textcompare::StructuredFormat::Ini: fmtName = QStringLiteral("INI"); break;
            default: fmtName = textcompare::structuredFormatLabel(activeStructuredFormat_); break;
            }
            structuredBadgeLabel_->setText(text("结构化：%1").arg(fmtName));
            structuredBadgeLabel_->setToolTip(
                text("当前已按 %1 规范化排序与缩进对比，可通过“导出规范化文件”保存规范化结果").arg(fmtName));
            structuredBadgeLabel_->show();
        } else {
            structuredBadgeLabel_->hide();
            structuredBadgeLabel_->clear();
        }
    }
    const bool canExport = !thread_ && active;
    if (exportNormalizedButton_) exportNormalizedButton_->setEnabled(canExport);
    if (exportNormalizedAction_) exportNormalizedAction_->setEnabled(canExport);
}

bool TextCompareDialog::exportNormalizedFiles(const QString& leftOutPath,
                                              const QString& rightOutPath,
                                              QString* error) const
{
    if (activeStructuredFormat_ == textcompare::StructuredFormat::None
        || (normalizedLeftText_.isEmpty() && normalizedRightText_.isEmpty())) {
        if (error) *error = text("当前未启用结构化预处理，没有可导出的规范化结果。");
        return false;
    }
    if (!leftOutPath.trimmed().isEmpty() && !normalizedLeftText_.isEmpty()) {
        if (!atomicwriter::writeTextWithEncoding(
                leftOutPath, normalizedLeftText_, textcodec::Encoding::Utf8, false,
                QByteArray("\n"), error)) {
            return false;
        }
    }
    if (!rightOutPath.trimmed().isEmpty() && !normalizedRightText_.isEmpty()) {
        if (!atomicwriter::writeTextWithEncoding(
                rightOutPath, normalizedRightText_, textcodec::Encoding::Utf8, false,
                QByteArray("\n"), error)) {
            return false;
        }
    }
    return true;
}

void TextCompareDialog::promptExportNormalized()
{
    if (activeStructuredFormat_ == textcompare::StructuredFormat::None
        || (normalizedLeftText_.isEmpty() && normalizedRightText_.isEmpty())) {
        QMessageBox::information(this, text("导出规范化文件"),
                                 text("当前未处于 JSON / XML / INI 结构化对比状态。"));
        return;
    }
    const QString dir = QFileDialog::getExistingDirectory(
        this, text("选择规范化文件导出目录"),
        QFileInfo(comparedLeftPath_).absolutePath());
    if (dir.isEmpty()) return;
    const QFileInfo li(comparedLeftPath_);
    const QFileInfo ri(comparedRightPath_);
    const QString ext = li.suffix().isEmpty() ? QStringLiteral("txt") : li.suffix();
    const QString leftBase = li.completeBaseName().isEmpty() ? QStringLiteral("left") : li.completeBaseName();
    const QString rightBase = ri.completeBaseName().isEmpty() ? QStringLiteral("right") : ri.completeBaseName();
    const QString leftOut = QDir(dir).filePath(leftBase + QStringLiteral(".normalized.") + ext);
    const QString rightOut = QDir(dir).filePath(rightBase + QStringLiteral(".normalized.") + ext);
    QString err;
    if (!exportNormalizedFiles(leftOut, rightOut, &err)) {
        QMessageBox::critical(this, text("导出规范化文件失败"), err);
        return;
    }
    statusLabel_->setText(text("已导出规范化文件到：%1").arg(QDir::toNativeSeparators(dir)));
}

void TextCompareDialog::applyDifferenceHighlights(int row)
{
    QList<QTextEdit::ExtraSelection> leftSelections;
    QList<QTextEdit::ExtraSelection> rightSelections;
    int inlineStartA = -1;
    int inlineStartB = -1;
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor differenceBackground = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor differenceText = dark ? QColor(255, 138, 138) : QColor(252, 48, 48);
    const QColor minorBackground = apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
    const QColor minorText = dark ? QColor(125, 211, 252) : QColor(29, 78, 216);
    const auto addSelection = [](QPlainTextEdit* preview,
                                 int blockNumber,
                                 const QColor& color,
                                 const QColor& foreground,
                                 bool missing,
                                 QList<QTextEdit::ExtraSelection>* selections) {
        if (blockNumber < 0 || blockNumber >= preview->document()->blockCount()) return;
        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(preview->document()->findBlockByNumber(
            blockNumber));
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.format.setBackground(missing
            ? QBrush(QColor(155, 155, 155), Qt::BDiagPattern)
            : QBrush(color));
        if (!missing && foreground.isValid()) {
            selection.format.setForeground(foreground);
        }
        selections->append(selection);
    };
    if (previewDocumentsLoaded_) {
        for (int i = 0; i < differences_.size(); ++i) {
            const textcompare::TextDifference& difference = differences_.at(i);
            const QColor bg = difference.minor ? minorBackground : differenceBackground;
            const QColor fgBase = difference.minor ? minorText : differenceText;
            const QColor foreground = difference.kind == textcompare::Modified
                ? QColor() : fgBase;
            addSelection(leftPreview_, differenceBlockA_.value(i, -1),
                         bg, foreground,
                         difference.lineA == 0, &leftSelections);
            addSelection(rightPreview_, differenceBlockB_.value(i, -1),
                         bg, foreground,
                         difference.lineB == 0, &rightSelections);
        }
    } else if (row >= 0 && row < differences_.size()) {
        const textcompare::TextDifference& difference = differences_.at(row);
        const QColor bg = difference.minor ? minorBackground : differenceBackground;
        const QColor fgBase = difference.minor ? minorText : differenceText;
        const QColor foreground = difference.kind == textcompare::Modified
            ? QColor() : fgBase;
        addSelection(leftPreview_, 0, bg, foreground,
                     difference.lineA == 0, &leftSelections);
        addSelection(rightPreview_, 0, bg, foreground,
                     difference.lineB == 0, &rightSelections);
    }
    if (row >= 0 && row < differences_.size()) {
        const textcompare::TextDifference& current = differences_.at(row);
        if (current.kind == textcompare::Modified) {
            const QTextBlock leftBlock = previewDocumentsLoaded_
                ? leftPreview_->document()->findBlockByNumber(differenceBlockA_.value(row, -1))
                : leftPreview_->document()->firstBlock();
            const QTextBlock rightBlock = previewDocumentsLoaded_
                ? rightPreview_->document()->findBlockByNumber(differenceBlockB_.value(row, -1))
                : rightPreview_->document()->firstBlock();
            const QString leftText = leftBlock.isValid() ? leftBlock.text() : current.textA;
            const QString rightText = rightBlock.isValid() ? rightBlock.text() : current.textB;
            const textcompare::TextCompareOptions inlineOpts = current.minor
                ? textcompare::TextCompareOptions() : comparedOptions_;
            const textcompare::InlineDifference inlineDifference = textcompare::compareInlineText(
                leftText, rightText, inlineOpts);
            currentInlineDiff_ = inlineDifference;
            const int segmentCount = qMax(inlineDifference.rangesA.size(),
                                          inlineDifference.rangesB.size());
            if (segmentCount <= 0) {
                currentInlineIndex_ = -1;
            } else if (currentInlineIndex_ < 0 || currentInlineIndex_ >= segmentCount) {
                currentInlineIndex_ = 0;
            }
            updateInlineNavControls();
            const QColor inlineBg = current.minor ? minorBackground : differenceBackground;
            const QColor inlineFg = current.minor ? minorText : differenceText;
            const int activeInlineIdx = currentInlineIndex_;
            const auto addInline = [activeInlineIdx](QPlainTextEdit* preview,
                                      const QTextBlock& block,
                                      const QVector<textcompare::InlineDifferenceRange>& ranges,
                                      const QColor& background,
                                      const QColor& foreground,
                                      QList<QTextEdit::ExtraSelection>* selections) {
                if (!block.isValid()) return;
                for (int idx = 0; idx < ranges.size(); ++idx) {
                    const textcompare::InlineDifferenceRange& range = ranges.at(idx);
                    QTextEdit::ExtraSelection selection;
                    selection.cursor = QTextCursor(preview->document());
                    selection.cursor.setPosition(block.position() + range.start);
                    selection.cursor.setPosition(block.position() + range.start + range.length,
                                                 QTextCursor::KeepAnchor);
                    selection.format.setBackground(background);
                    selection.format.setForeground(foreground);
                    if (idx == activeInlineIdx) {
                        selection.format.setFontUnderline(true);
                        selection.format.setFontWeight(QFont::Bold);
                    }
                    selections->append(selection);
                }
            };
            addInline(leftPreview_, leftBlock, inlineDifference.rangesA,
                      inlineBg, inlineFg, &leftSelections);
            addInline(rightPreview_, rightBlock, inlineDifference.rangesB,
                      inlineBg, inlineFg, &rightSelections);
            if (!inlineDifference.rangesA.isEmpty()) {
                const int idxA = activeInlineIdx >= 0
                    ? qMin(activeInlineIdx, inlineDifference.rangesA.size() - 1) : 0;
                inlineStartA = inlineDifference.rangesA.at(idxA).start;
            }
            if (!inlineDifference.rangesB.isEmpty()) {
                const int idxB = activeInlineIdx >= 0
                    ? qMin(activeInlineIdx, inlineDifference.rangesB.size() - 1) : 0;
                inlineStartB = inlineDifference.rangesB.at(idxB).start;
            }

            const textcompare::InlineDifferenceRange firstA = inlineDifference.rangesA.isEmpty()
                ? textcompare::InlineDifferenceRange() : inlineDifference.rangesA.first();
            const textcompare::InlineDifferenceRange firstB = inlineDifference.rangesB.isEmpty()
                ? textcompare::InlineDifferenceRange() : inlineDifference.rangesB.first();
            const QString columnA = firstA.length == 0 ? text("-")
                : QStringLiteral("%1-%2").arg(firstA.start + 1).arg(firstA.start + firstA.length);
            const QString columnB = firstB.length == 0 ? text("-")
                : QStringLiteral("%1-%2").arg(firstB.start + 1).arg(firstB.start + firstB.length);
            const QString detail = text("当前行内差异：%1 段 · A 列 %2 · B 列 %3%4")
                .arg(segmentCount)
                .arg(columnA)
                .arg(columnB)
                .arg(inlineDifference.boundedFallback ? text(" · 超长范围已采用有界高亮") : QString());
            differenceDetailLabel_->setText(detail);
            differenceDetailLabel_->setToolTip(detail);
        } else {
            currentInlineDiff_ = textcompare::InlineDifference();
            currentInlineIndex_ = -1;
            updateInlineNavControls();
            differenceDetailLabel_->setText(current.kind == textcompare::LeftOnly
                ? text("当前差异详情：整行仅左侧存在")
                : text("当前差异详情：整行仅右侧存在"));
            differenceDetailLabel_->setToolTip(differenceDetailLabel_->text());
        }
        differenceDetailLabel_->hide();
    }
    leftPreview_->setExtraSelections(leftSelections);
    rightPreview_->setExtraSelections(rightSelections);
    if (row < 0 || row >= differences_.size()) return;
    if (previewDocumentsLoaded_ && differenceBlockA_.value(row, -1) >= 0) {
        QTextCursor cursor(leftPreview_->document()->findBlockByNumber(
            differenceBlockA_.at(row)));
        if (inlineStartA >= 0) cursor.setPosition(cursor.position() + inlineStartA);
        leftPreview_->setTextCursor(cursor);
        leftPreview_->centerCursor();
    }
    if (previewDocumentsLoaded_ && differenceBlockB_.value(row, -1) >= 0) {
        QTextCursor cursor(rightPreview_->document()->findBlockByNumber(
            differenceBlockB_.at(row)));
        if (inlineStartB >= 0) cursor.setPosition(cursor.position() + inlineStartB);
        rightPreview_->setTextCursor(cursor);
        rightPreview_->centerCursor();
    }
}
