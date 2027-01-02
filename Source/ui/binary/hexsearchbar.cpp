#include "hexsearchbar.h"
#include "apptheme.h"
#include "i18n.h"

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>


HexSearchBar::HexSearchBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("hexSearchBar"));
    setFrameShape(QFrame::NoFrame);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(10, 5, 10, 5);
    rootLayout->setSpacing(5);

    auto* findRow = new QHBoxLayout();
    findRow->setContentsMargins(0, 0, 0, 0);
    findRow->setSpacing(6);

    targetCombo_ = new QComboBox(this);
    targetCombo_->setObjectName(QStringLiteral("hexSearchTarget"));
    targetCombo_->addItem(i18n::tr("左侧 A"), static_cast<int>(TargetMode::Left));
    targetCombo_->addItem(i18n::tr("右侧 B"), static_cast<int>(TargetMode::Right));
    targetCombo_->addItem(i18n::tr("两侧 A+B"), static_cast<int>(TargetMode::Both));
    targetCombo_->setMinimumHeight(24);
    targetCombo_->setMinimumWidth(94);
    targetCombo_->setMaximumWidth(128);

    formatCombo_ = new QComboBox(this);
    formatCombo_->setObjectName(QStringLiteral("hexSearchFormat"));
    formatCombo_->addItem(i18n::tr("十六进制"), static_cast<int>(SearchFormat::Hex));
    formatCombo_->addItem(i18n::tr("UTF-8 文本"), static_cast<int>(SearchFormat::Utf8));
    formatCombo_->addItem(QStringLiteral("UTF-16LE"), static_cast<int>(SearchFormat::Utf16Le));
    formatCombo_->addItem(QStringLiteral("UTF-16BE"), static_cast<int>(SearchFormat::Utf16Be));
    formatCombo_->setMinimumHeight(24);
    formatCombo_->setMinimumWidth(104);
    formatCombo_->setMaximumWidth(134);

    caseInsensitiveButton_ = new QToolButton(this);
    caseInsensitiveButton_->setObjectName(QStringLiteral("hexSearchIgnoreCaseButton"));
    caseInsensitiveButton_->setText(QStringLiteral("Aa"));
    caseInsensitiveButton_->setCheckable(true);
    caseInsensitiveButton_->setAutoRaise(true);
    caseInsensitiveButton_->setProperty("compactAction", true);
    caseInsensitiveButton_->setToolTip(i18n::tr("忽略字母大小写（文本 / UTF-16 模式生效）"));
    caseInsensitiveButton_->setEnabled(false);

    searchEdit_ = new QLineEdit(this);
    searchEdit_->setObjectName(QStringLiteral("hexSearchInput"));
    searchEdit_->setPlaceholderText(i18n::tr("查找字节（支持 ?? 通配，如 EB 9? ?? FF）"));
    searchEdit_->setMinimumHeight(24);
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->installEventFilter(this);

    prevButton_ = new QToolButton(this);
    prevButton_->setObjectName(QStringLiteral("hexFindPrevButton"));
    prevButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    prevButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    prevButton_->setIconSize(QSize(12, 12));
    prevButton_->setText(i18n::tr("上一个"));
    prevButton_->setToolTip(i18n::tr("查找上一个匹配 (Shift+F3)"));
    prevButton_->setAutoRaise(true);

    nextButton_ = new QToolButton(this);
    nextButton_->setObjectName(QStringLiteral("hexFindNextButton"));
    nextButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    nextButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    nextButton_->setIconSize(QSize(12, 12));
    nextButton_->setText(i18n::tr("下一个"));
    nextButton_->setToolTip(i18n::tr("查找下一个匹配 (F3 / Enter)"));
    nextButton_->setAutoRaise(true);

    toggleReplaceButton_ = new QToolButton(this);
    toggleReplaceButton_->setObjectName(QStringLiteral("hexToggleReplaceButton"));
    toggleReplaceButton_->setText(i18n::tr("替换"));
    toggleReplaceButton_->setCheckable(true);
    toggleReplaceButton_->setAutoRaise(true);
    toggleReplaceButton_->setToolTip(i18n::tr("展开或折叠替换栏 (Ctrl+H)"));

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName(QStringLiteral("hexSearchStatus"));
    statusLabel_->setMinimumWidth(0);

    closeButton_ = new QToolButton(this);
    closeButton_->setObjectName(QStringLiteral("hexSearchCloseButton"));
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeButton_->setIconSize(QSize(12, 12));
    closeButton_->setAutoRaise(true);
    closeButton_->setToolTip(i18n::tr("关闭查找栏 (Esc)"));

    findRow->addWidget(targetCombo_);
    findRow->addWidget(formatCombo_);
    findRow->addWidget(caseInsensitiveButton_);
    findRow->addWidget(searchEdit_, 1);
    findRow->addWidget(prevButton_);
    findRow->addWidget(nextButton_);
    findRow->addWidget(toggleReplaceButton_);
    findRow->addWidget(statusLabel_);
    findRow->addWidget(closeButton_);
    rootLayout->addLayout(findRow);

    replaceRow_ = new QWidget(this);
    replaceRow_->setObjectName(QStringLiteral("hexReplaceRow"));
    auto* replaceLayout = new QHBoxLayout(replaceRow_);
    replaceLayout->setContentsMargins(0, 0, 0, 0);
    replaceLayout->setSpacing(6);

    auto* replaceTitle = new QLabel(i18n::tr("替换为"), replaceRow_);
    replaceEdit_ = new QLineEdit(replaceRow_);
    replaceEdit_->setObjectName(QStringLiteral("hexReplaceInput"));
    replaceEdit_->setPlaceholderText(i18n::tr("输入十六进制字节（如 90 90；全部替换留空表示删除）"));
    replaceEdit_->setMinimumHeight(24);
    replaceEdit_->setClearButtonEnabled(true);
    replaceEdit_->installEventFilter(this);

    replaceOneButton_ = new QToolButton(replaceRow_);
    replaceOneButton_->setObjectName(QStringLiteral("hexReplaceOneButton"));
    replaceOneButton_->setText(i18n::tr("替换当前"));
    replaceOneButton_->setAutoRaise(true);
    replaceOneButton_->setEnabled(false);

    replaceAllButton_ = new QToolButton(replaceRow_);
    replaceAllButton_->setObjectName(QStringLiteral("hexReplaceAllButton"));
    replaceAllButton_->setText(i18n::tr("全部替换"));
    replaceAllButton_->setAutoRaise(true);
    replaceAllButton_->setEnabled(false);

    replaceLayout->addWidget(replaceTitle);
    replaceLayout->addWidget(replaceEdit_, 1);
    replaceLayout->addWidget(replaceOneButton_);
    replaceLayout->addWidget(replaceAllButton_);
    rootLayout->addWidget(replaceRow_);
    replaceRow_->hide();

    connect(formatCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this]() {
        const SearchFormat fmt = searchFormat();
        const bool hex = (fmt == SearchFormat::Hex);
        caseInsensitiveButton_->setEnabled(!hex);
        if (hex) {
            searchEdit_->setPlaceholderText(i18n::tr("查找字节（支持 ?? 通配，如 EB 9? ?? FF）"));
            replaceEdit_->setPlaceholderText(i18n::tr("输入十六进制字节（如 90 90；全部替换留空表示删除）"));
        } else if (fmt == SearchFormat::Utf16Le) {
            searchEdit_->setPlaceholderText(i18n::tr("查找 UTF-16LE 文本内容"));
            replaceEdit_->setPlaceholderText(i18n::tr("输入 UTF-16LE 替换文本（全部替换留空表示删除）"));
        } else if (fmt == SearchFormat::Utf16Be) {
            searchEdit_->setPlaceholderText(i18n::tr("查找 UTF-16BE 文本内容"));
            replaceEdit_->setPlaceholderText(i18n::tr("输入 UTF-16BE 替换文本（全部替换留空表示删除）"));
        } else {
            searchEdit_->setPlaceholderText(i18n::tr("查找 UTF-8 文本内容"));
            replaceEdit_->setPlaceholderText(i18n::tr("输入 UTF-8 替换文本（全部替换留空表示删除）"));
        }
    });
    connect(prevButton_, &QToolButton::clicked, this, [this]() {
        emit findRequested(true);
    });
    connect(nextButton_, &QToolButton::clicked, this, [this]() {
        emit findRequested(false);
    });
    connect(toggleReplaceButton_, &QToolButton::toggled, this, [this](bool checked) {
        replaceRow_->setVisible(checked);
    });
    connect(replaceOneButton_, &QToolButton::clicked,
            this, &HexSearchBar::replaceCurrentRequested);
    connect(replaceAllButton_, &QToolButton::clicked,
            this, &HexSearchBar::replaceAllRequested);
    connect(closeButton_, &QToolButton::clicked, this, &HexSearchBar::closeBar);

    hide();
}

void HexSearchBar::open(bool showReplace)
{
    show();
    toggleReplaceButton_->setChecked(showReplace);
    replaceRow_->setVisible(showReplace);
    if (showReplace && !searchEdit_->text().trimmed().isEmpty()) {
        replaceEdit_->setFocus(Qt::ShortcutFocusReason);
        replaceEdit_->selectAll();
    } else {
        searchEdit_->setFocus(Qt::ShortcutFocusReason);
        searchEdit_->selectAll();
    }
}

void HexSearchBar::closeBar()
{
    if (!isVisible()) {
        return;
    }
    hide();
    emit closed();
}

void HexSearchBar::setReplaceVisible(bool visible)
{
    toggleReplaceButton_->setChecked(visible);
    replaceRow_->setVisible(visible);
}

bool HexSearchBar::isReplaceVisible() const
{
    return replaceRow_->isVisible();
}

HexSearchBar::TargetMode HexSearchBar::targetMode() const
{
    return static_cast<TargetMode>(targetCombo_->currentData().toInt());
}

void HexSearchBar::setTargetMode(TargetMode mode)
{
    const int idx = targetCombo_->findData(static_cast<int>(mode));
    if (idx >= 0) targetCombo_->setCurrentIndex(idx);
}

bool HexSearchBar::targetLeft() const
{
    return targetMode() != TargetMode::Right;
}

void HexSearchBar::setTargetLeft(bool left)
{
    if (targetMode() == TargetMode::Both) return;
    setTargetMode(left ? TargetMode::Left : TargetMode::Right);
}

HexSearchBar::SearchFormat HexSearchBar::searchFormat() const
{
    return static_cast<SearchFormat>(formatCombo_->currentData().toInt());
}

void HexSearchBar::setSearchFormat(SearchFormat fmt)
{
    const int idx = formatCombo_->findData(static_cast<int>(fmt));
    if (idx >= 0) formatCombo_->setCurrentIndex(idx);
}

bool HexSearchBar::isHexFormat() const
{
    return searchFormat() == SearchFormat::Hex;
}

bool HexSearchBar::isCaseInsensitive() const
{
    return caseInsensitiveButton_ && caseInsensitiveButton_->isChecked() && !isHexFormat();
}

void HexSearchBar::setCaseInsensitive(bool enabled)
{
    if (caseInsensitiveButton_) caseInsensitiveButton_->setChecked(enabled);
}

void HexSearchBar::encodeTextSearchPattern(const QString& input,
                                           SearchFormat format,
                                           bool caseInsensitive,
                                           QByteArray* pattern,
                                           QByteArray* mask)
{
    if (!pattern) return;
    pattern->clear();
    if (mask) mask->clear();

    bool anyMask = false;
    auto isAsciiLetter = [](unsigned char b) -> bool {
        return (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z');
    };

    if (format == SearchFormat::Utf8) {
        const QByteArray raw = input.toUtf8();
        pattern->reserve(raw.size());
        if (mask) mask->reserve(raw.size());
        for (char ch : raw) {
            const unsigned char b = static_cast<unsigned char>(ch);
            if (caseInsensitive && isAsciiLetter(b)) {
                pattern->append(static_cast<char>(b & 0xDFu));
                if (mask) mask->append(static_cast<char>(0xDFu));
                anyMask = true;
            } else {
                pattern->append(static_cast<char>(b));
                if (mask) mask->append(static_cast<char>(0xFFu));
            }
        }
    } else {
        const bool be = (format == SearchFormat::Utf16Be);
        pattern->reserve(input.size() * 2);
        if (mask) mask->reserve(input.size() * 2);
        for (QChar ch : input) {
            const quint16 u = ch.unicode();
            const unsigned char hi = static_cast<unsigned char>((u >> 8) & 0xFFu);
            const unsigned char lo = static_cast<unsigned char>(u & 0xFFu);
            const bool ciAscii = caseInsensitive && hi == 0 && isAsciiLetter(lo);
            const unsigned char patLo = ciAscii ? static_cast<unsigned char>(lo & 0xDFu) : lo;
            const unsigned char maskLo = ciAscii ? 0xDFu : 0xFFu;
            if (ciAscii) anyMask = true;
            if (be) {
                pattern->append(static_cast<char>(hi));
                pattern->append(static_cast<char>(patLo));
                if (mask) {
                    mask->append(static_cast<char>(0xFFu));
                    mask->append(static_cast<char>(maskLo));
                }
            } else {
                pattern->append(static_cast<char>(patLo));
                pattern->append(static_cast<char>(hi));
                if (mask) {
                    mask->append(static_cast<char>(maskLo));
                    mask->append(static_cast<char>(0xFFu));
                }
            }
        }
    }
    if (mask && !anyMask) {
        mask->clear();
    }
}

bool HexSearchBar::buildSearchPattern(QByteArray* pattern,
                                      QByteArray* mask,
                                      QString* error) const
{
    const QString input = patternText();
    const SearchFormat fmt = searchFormat();
    if (fmt == SearchFormat::Hex) {
        return parseHexSearchPattern(input, pattern, mask, error);
    }
    if (input.isEmpty()) {
        if (error) *error = i18n::tr("搜索文本不能为空");
        return false;
    }
    encodeTextSearchPattern(input, fmt, isCaseInsensitive(), pattern, mask);
    return !pattern->isEmpty();
}

bool HexSearchBar::buildReplacementBytes(bool allowEmpty,
                                         QByteArray* replacement,
                                         QString* error) const
{
    if (!replacement) return false;
    replacement->clear();
    const QString input = replacementText();
    const SearchFormat fmt = searchFormat();
    if (fmt == SearchFormat::Hex) {
        if (allowEmpty && input.trimmed().isEmpty()) {
            return true;
        }
        return parseHexPattern(input, replacement, error);
    }
    if (!allowEmpty && input.isEmpty()) {
        if (error) *error = i18n::tr("替换文本不能为空（如需删除请使用全部替换）");
        return false;
    }
    encodeTextSearchPattern(input, fmt, false, replacement, nullptr);
    return true;
}

QString HexSearchBar::patternText() const
{
    return searchEdit_->text();
}

void HexSearchBar::setPatternText(const QString& pattern)
{
    searchEdit_->setText(pattern);
}

QString HexSearchBar::replacementText() const
{
    return replaceEdit_->text();
}

void HexSearchBar::setReplacementText(const QString& replacement)
{
    replaceEdit_->setText(replacement);
}

void HexSearchBar::setStatusMessage(const QString& message, bool isError)
{
    statusLabel_->setText(message);
    statusLabel_->setToolTip(message);
    statusLabel_->setProperty("role", isError ? QStringLiteral("dangerText") : QString());
    statusLabel_->style()->unpolish(statusLabel_);
    statusLabel_->style()->polish(statusLabel_);
}

void HexSearchBar::setBusy(bool busy)
{
    targetCombo_->setEnabled(!busy);
    formatCombo_->setEnabled(!busy);
    if (caseInsensitiveButton_) caseInsensitiveButton_->setEnabled(!busy && !isHexFormat());
    searchEdit_->setEnabled(!busy);
    prevButton_->setEnabled(!busy);
    nextButton_->setEnabled(!busy);
    replaceEdit_->setEnabled(!busy);
    if (busy) {
        replaceOneButton_->setEnabled(false);
        replaceAllButton_->setEnabled(false);
    }
}

void HexSearchBar::setReplaceActionsEnabled(bool hasMatch, bool busy)
{
    replaceOneButton_->setEnabled(!busy && hasMatch);
    replaceAllButton_->setEnabled(!busy && hasMatch);
}

bool HexSearchBar::eventFilter(QObject* watched, QEvent* event)
{
    if (event && event->type() == QEvent::KeyPress
        && (watched == searchEdit_ || watched == replaceEdit_)) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            closeBar();
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            if (watched == searchEdit_) {
                emit findRequested(ke->modifiers().testFlag(Qt::ShiftModifier));
            } else {
                emit replaceCurrentRequested();
            }
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}

bool HexSearchBar::parseHexPattern(const QString& input,
                                   QByteArray* pattern,
                                   QString* error)
{
    QByteArray mask;
    if (!parseHexSearchPattern(input, pattern, &mask, error)) {
        return false;
    }
    if (!mask.isEmpty()) {
        if (error) {
            *error = i18n::tr("替换内容必须是确定的十六进制字节，不能包含 ? 通配符。");
        }
        return false;
    }
    return true;
}

bool HexSearchBar::parseHexSearchPattern(const QString& input,
                                         QByteArray* pattern,
                                         QByteArray* mask,
                                         QString* error)
{
    QString normalized = input.trimmed();
    normalized.replace(QStringLiteral("0x"), QString(), Qt::CaseInsensitive);

    QString digits;
    for (int i = 0; i < normalized.size(); ++i) {
        const QChar value = normalized.at(i);
        if (value.isSpace()
            || value == QLatin1Char(',')
            || value == QLatin1Char(':')
            || value == QLatin1Char('-')
            || value == QLatin1Char('_')) {
            continue;
        }
        if (!(value == QLatin1Char('?')
              || (value >= QLatin1Char('0') && value <= QLatin1Char('9'))
              || (value >= QLatin1Char('a') && value <= QLatin1Char('f'))
              || (value >= QLatin1Char('A') && value <= QLatin1Char('F')))) {
            if (error) {
                *error = i18n::tr("搜索内容只能包含 0-9、A-F、? 和分隔符。");
            }
            return false;
        }
        digits += value;
    }

    if (digits.isEmpty() || digits.size() % 2 != 0) {
        if (error) {
            *error = i18n::tr("十六进制内容不能为空，并且每个字节必须包含两位数字。");
        }
        return false;
    }

    pattern->clear();
    mask->clear();
    pattern->reserve(digits.size() / 2);
    mask->reserve(digits.size() / 2);
    bool hasWildcard = false;
    for (int i = 0; i < digits.size(); i += 2) {
        const QChar high = digits.at(i);
        const QChar low = digits.at(i + 1);
        bool highOk = high == QLatin1Char('?');
        bool lowOk = low == QLatin1Char('?');
        const uint highValue = highOk ? 0u : QString(high).toUInt(&highOk, 16);
        const uint lowValue = lowOk ? 0u : QString(low).toUInt(&lowOk, 16);
        if (!highOk || !lowOk) {
            if (error) {
                *error = i18n::tr("十六进制搜索内容无法解析。");
            }
            return false;
        }
        const unsigned char maskByte = static_cast<unsigned char>(
            (high == QLatin1Char('?') ? 0x00u : 0xF0u)
            | (low == QLatin1Char('?') ? 0x00u : 0x0Fu));
        const unsigned char patternByte = static_cast<unsigned char>(
            (highValue << 4) | lowValue);
        pattern->append(static_cast<char>(patternByte));
        mask->append(static_cast<char>(maskByte));
        hasWildcard = hasWildcard || maskByte != 0xFFu;
    }
    if (!hasWildcard) {
        mask->clear();
    }
    return true;
}
