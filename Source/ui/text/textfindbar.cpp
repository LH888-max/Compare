#include "textfindbar.h"
#include "apptheme.h"
#include "i18n.h"

#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>


TextFindBar::TextFindBar(QWidget* parent)
    : QFrame(parent),
      findEdit_(new QLineEdit(this)),
      prevButton_(new QToolButton(this)),
      nextButton_(new QToolButton(this)),
      scopeCombo_(new QComboBox(this)),
      caseCheck_(new QToolButton(this)),
      wholeWordCheck_(new QToolButton(this)),
      regexCheck_(new QToolButton(this)),
      diffOnlyCheck_(new QToolButton(this)),
      statusLabel_(new QLabel(this)),
      closeButton_(new QToolButton(this)),
      replaceRow_(new QWidget(this)),
      replaceEdit_(new QLineEdit(replaceRow_)),
      replaceOneButton_(new QPushButton(i18n::tr("替换"), replaceRow_)),
      replaceAllButton_(new QPushButton(i18n::tr("全部替换"), replaceRow_))
{
    setObjectName(QStringLiteral("textFindBar"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 5, 10, 5);
    root->setSpacing(5);

    auto* findLayout = new QHBoxLayout;
    findLayout->setContentsMargins(0, 0, 0, 0);
    findLayout->setSpacing(6);

    auto* findLabel = new QLabel(i18n::tr("查找："), this);
    findEdit_->setObjectName(QStringLiteral("textFindEdit"));
    findEdit_->setPlaceholderText(
        i18n::tr("输入查找内容（Enter 下一个，Shift+Enter 上一个，Esc 关闭）"));
    findEdit_->setClearButtonEnabled(true);

    prevButton_->setObjectName(QStringLiteral("textFindPrevButton"));
    prevButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    prevButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    prevButton_->setIconSize(QSize(12, 12));
    prevButton_->setText(i18n::tr("上一个"));
    prevButton_->setAutoRaise(true);
    nextButton_->setObjectName(QStringLiteral("textFindNextButton"));
    nextButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    nextButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    nextButton_->setIconSize(QSize(12, 12));
    nextButton_->setText(i18n::tr("下一个"));
    nextButton_->setAutoRaise(true);

    scopeCombo_->setObjectName(QStringLiteral("textFindScope"));
    scopeCombo_->addItem(i18n::tr("当前窗格"), static_cast<int>(Scope::ActivePane));
    scopeCombo_->addItem(i18n::tr("双侧窗格"), static_cast<int>(Scope::BothPanes));
    scopeCombo_->addItem(i18n::tr("仅左侧"), static_cast<int>(Scope::LeftOnly));
    scopeCombo_->addItem(i18n::tr("仅右侧"), static_cast<int>(Scope::RightOnly));
    scopeCombo_->setToolTip(i18n::tr("选择在当前焦点窗格、左右双侧或指定单侧查找"));

    const auto initPill = [](QToolButton* btn, const QString& objName, const QString& glyph,
                             const QString& tip, const QString& acc) {
        btn->setObjectName(objName);
        btn->setText(glyph);
        btn->setCheckable(true);
        btn->setAutoRaise(true);
        btn->setProperty("findOptionPill", true);
        btn->setToolTip(tip);
        btn->setAccessibleName(acc);
    };
    initPill(caseCheck_, QStringLiteral("textFindCase"), QStringLiteral("Aa"),
             i18n::tr("区分大小写"), i18n::tr("区分大小写"));
    initPill(wholeWordCheck_, QStringLiteral("textFindWholeWord"), QStringLiteral("\\b"),
             i18n::tr("整词匹配（仅匹配完整单词边界）"), i18n::tr("整词"));
    initPill(regexCheck_, QStringLiteral("textFindRegex"), QStringLiteral(".*"),
             i18n::tr("使用正则表达式"), i18n::tr("正则"));
    initPill(diffOnlyCheck_, QStringLiteral("textFindDiffOnly"), i18n::tr("仅差异"),
             i18n::tr("仅在差异行内查找与替换"), i18n::tr("仅差异行"));
    statusLabel_->setObjectName(QStringLiteral("textFindStatus"));

    closeButton_->setObjectName(QStringLiteral("textFindCloseButton"));
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeButton_->setIconSize(QSize(12, 12));
    closeButton_->setToolTip(i18n::tr("关闭查找栏 (Esc)"));
    closeButton_->setAutoRaise(true);

    findLayout->addWidget(findLabel);
    findLayout->addWidget(findEdit_, 1);
    findLayout->addWidget(prevButton_);
    findLayout->addWidget(nextButton_);
    findLayout->addWidget(scopeCombo_);
    findLayout->addWidget(caseCheck_);
    findLayout->addWidget(wholeWordCheck_);
    findLayout->addWidget(regexCheck_);
    findLayout->addWidget(diffOnlyCheck_);
    findLayout->addWidget(statusLabel_);
    findLayout->addWidget(closeButton_);
    root->addLayout(findLayout);

    replaceRow_->setObjectName(QStringLiteral("textReplaceRow"));
    auto* replaceLayout = new QHBoxLayout(replaceRow_);
    replaceLayout->setContentsMargins(0, 0, 0, 0);
    replaceLayout->setSpacing(6);
    auto* replaceLabel = new QLabel(i18n::tr("替换："), replaceRow_);
    replaceEdit_->setObjectName(QStringLiteral("textReplaceEdit"));
    replaceEdit_->setPlaceholderText(i18n::tr("替换为（支持正则捕获组 $1 / \\1、\\n、\\t 或普通文本）"));
    replaceEdit_->setClearButtonEnabled(true);
    replaceOneButton_->setObjectName(QStringLiteral("textReplaceOneButton"));
    replaceOneButton_->setProperty("compactAction", true);
    replaceAllButton_->setObjectName(QStringLiteral("textReplaceAllButton"));
    replaceAllButton_->setProperty("compactAction", true);
    replaceLayout->addWidget(replaceLabel);
    replaceLayout->addWidget(replaceEdit_, 1);
    replaceLayout->addWidget(replaceOneButton_);
    replaceLayout->addWidget(replaceAllButton_);
    replaceRow_->hide();
    root->addWidget(replaceRow_);

    hide();

    connect(findEdit_, &QLineEdit::returnPressed, this, [this]() {
        emit findRequested(QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier));
    });
    auto* debounceTimer = new QTimer(this);
    debounceTimer->setSingleShot(true);
    debounceTimer->setInterval(120);
    connect(debounceTimer, &QTimer::timeout, this, &TextFindBar::criteriaChanged);
    connect(findEdit_, &QLineEdit::textChanged, debounceTimer, QOverload<>::of(&QTimer::start));
    connect(prevButton_, &QToolButton::clicked, this, [this]() { emit findRequested(true); });
    connect(nextButton_, &QToolButton::clicked, this, [this]() { emit findRequested(false); });
    connect(scopeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { emit criteriaChanged(); });
    connect(caseCheck_, &QToolButton::toggled, this, [this](bool) { emit criteriaChanged(); });
    connect(wholeWordCheck_, &QToolButton::toggled, this, [this](bool) { emit criteriaChanged(); });
    connect(regexCheck_, &QToolButton::toggled, this, [this](bool) { emit criteriaChanged(); });
    connect(diffOnlyCheck_, &QToolButton::toggled, this, [this](bool) { emit criteriaChanged(); });
    connect(replaceOneButton_, &QPushButton::clicked, this, [this]() { emit replaceRequested(false); });
    connect(replaceAllButton_, &QPushButton::clicked, this, [this]() { emit replaceRequested(true); });
    connect(replaceEdit_, &QLineEdit::returnPressed, this, [this]() { emit replaceRequested(false); });
    connect(closeButton_, &QToolButton::clicked, this, &TextFindBar::closeBar);
}

void TextFindBar::keyPressEvent(QKeyEvent* event)
{
    if (event && event->key() == Qt::Key_Escape) {
        closeBar();
        event->accept();
        return;
    }
    QFrame::keyPressEvent(event);
}

void TextFindBar::open(bool withReplace)
{
    show();
    replaceRow_->setVisible(withReplace);
    findEdit_->setFocus(Qt::ShortcutFocusReason);
    findEdit_->selectAll();
}

void TextFindBar::setNeedle(const QString& text)
{
    findEdit_->setText(text);
}

void TextFindBar::closeBar()
{
    hide();
    replaceRow_->hide();
    emit closed();
}

QString TextFindBar::needle() const
{
    return findEdit_->text();
}

QString TextFindBar::replacement() const
{
    return replaceEdit_->text();
}

bool TextFindBar::caseSensitive() const
{
    return caseCheck_->isChecked();
}

bool TextFindBar::wholeWord() const
{
    return wholeWordCheck_->isChecked();
}

bool TextFindBar::useRegex() const
{
    return regexCheck_->isChecked();
}

bool TextFindBar::diffLinesOnly() const
{
    return diffOnlyCheck_->isVisibleTo(this) && diffOnlyCheck_->isChecked();
}

void TextFindBar::setDiffLinesOnly(bool enabled)
{
    diffOnlyCheck_->setChecked(enabled);
}

void TextFindBar::setDiffLinesOnlyVisible(bool visible)
{
    diffOnlyCheck_->setVisible(visible);
    if (!visible) diffOnlyCheck_->setChecked(false);
}

TextFindBar::Scope TextFindBar::scope() const
{
    return static_cast<Scope>(scopeCombo_->currentData().toInt());
}

void TextFindBar::setScope(Scope scope)
{
    const int idx = scopeCombo_->findData(static_cast<int>(scope));
    if (idx >= 0) scopeCombo_->setCurrentIndex(idx);
}

void TextFindBar::setCustomScopes(const QVector<QPair<QString, int>>& scopes, int defaultId)
{
    scopeCombo_->blockSignals(true);
    scopeCombo_->clear();
    for (const auto& entry : scopes) {
        scopeCombo_->addItem(entry.first, entry.second);
    }
    const int idx = scopeCombo_->findData(defaultId);
    if (idx >= 0) scopeCombo_->setCurrentIndex(idx);
    scopeCombo_->setToolTip(i18n::tr("选择要查找的目标窗格范围"));
    scopeCombo_->blockSignals(false);
}

int TextFindBar::scopeId() const
{
    return scopeCombo_->currentData().toInt();
}

void TextFindBar::setStatusText(const QString& value)
{
    statusLabel_->setText(value);
}

void TextFindBar::clearStatus()
{
    statusLabel_->clear();
}

QString TextFindBar::expandRegexReplacement(const QString& tpl, const QRegularExpressionMatch& match)
{
    QString out;
    out.reserve(tpl.size() + 16);
    const int n = tpl.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = tpl.at(i);
        if (ch == QLatin1Char('$') && i + 1 < n) {
            const QChar next = tpl.at(i + 1);
            if (next == QLatin1Char('$')) {
                out.append(QLatin1Char('$'));
                ++i;
                continue;
            }
            if (next.isDigit()) {
                int idx = next.digitValue();
                int advance = 1;
                if (i + 2 < n && tpl.at(i + 2).isDigit()) {
                    const int two = idx * 10 + tpl.at(i + 2).digitValue();
                    if (two <= match.lastCapturedIndex()) {
                        idx = two;
                        advance = 2;
                    }
                }
                if (idx >= 0 && idx <= match.lastCapturedIndex()) {
                    out.append(match.captured(idx));
                }
                i += advance;
                continue;
            }
            if (next == QLatin1Char('{')) {
                const int close = tpl.indexOf(QLatin1Char('}'), i + 2);
                if (close > i + 2) {
                    const QString key = tpl.mid(i + 2, close - (i + 2));
                    bool ok = false;
                    const int idx = key.toInt(&ok);
                    if (ok && idx >= 0 && idx <= match.lastCapturedIndex()) {
                        out.append(match.captured(idx));
                    } else if (!ok) {
                        const QString named = match.captured(key);
                        if (!named.isNull()) out.append(named);
                    }
                    i = close;
                    continue;
                }
            }
        } else if (ch == QLatin1Char('\\') && i + 1 < n) {
            const QChar next = tpl.at(i + 1);
            if (next == QLatin1Char('\\')) {
                out.append(QLatin1Char('\\'));
                ++i;
                continue;
            }
            if (next == QLatin1Char('n')) {
                out.append(QLatin1Char('\n'));
                ++i;
                continue;
            }
            if (next == QLatin1Char('r')) {
                out.append(QLatin1Char('\r'));
                ++i;
                continue;
            }
            if (next == QLatin1Char('t')) {
                out.append(QLatin1Char('\t'));
                ++i;
                continue;
            }
            if (next.isDigit()) {
                const int idx = next.digitValue();
                if (idx >= 0 && idx <= match.lastCapturedIndex()) {
                    out.append(match.captured(idx));
                }
                ++i;
                continue;
            }
        }
        out.append(ch);
    }
    return out;
}
