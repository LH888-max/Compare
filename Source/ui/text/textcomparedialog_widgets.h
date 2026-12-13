#ifndef TEXTCOMPAREDIALOG_WIDGETS_H
#define TEXTCOMPAREDIALOG_WIDGETS_H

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

#endif // TEXTCOMPAREDIALOG_WIDGETS_H
