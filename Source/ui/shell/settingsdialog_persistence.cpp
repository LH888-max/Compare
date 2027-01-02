#include "settingsdialog.h"
#include "apptheme.h"

#include "colorswatchwidget.h"
#include "formatregistry.h"
#include "i18n.h"
#include "preferencesbus.h"
#include "sessiondefaults.h"
#include "settingsstore.h"

#include <QCheckBox>
#include "applecolordialog.h"
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSlider>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextDocument>


const QVector<apptheme::DiffColorRole>& SettingsDialog::orderedDiffRoles()
{
    static const QVector<apptheme::DiffColorRole> kRoles = {
        apptheme::DiffColorRole::Equal, apptheme::DiffColorRole::Different,
        apptheme::DiffColorRole::LeftOnly, apptheme::DiffColorRole::RightOnly,
        apptheme::DiffColorRole::Conflict, apptheme::DiffColorRole::MinorDiff,
        apptheme::DiffColorRole::Moved
    };
    return kRoles;
}

void SettingsDialog::ensureFontFamiliesLoaded()
{
    if (fontFamiliesLoaded_ || !monoFamilyCombo_) {
        return;
    }
    fontFamiliesLoaded_ = true;
    const QString currentFam = monoFamilyCombo_->currentData().toString();
    const QSignalBlocker blocker(monoFamilyCombo_);
    monoFamilyCombo_->clear();
    monoFamilyCombo_->addItem(i18n::tr("自动推荐（Cascadia Mono 优先）"), QString());
    const QStringList allFamilies = QFontDatabase::families();
    const QStringList preferred = {
        QStringLiteral("Cascadia Mono"),
        QStringLiteral("JetBrains Mono"),
        QStringLiteral("Consolas"),
        QStringLiteral("Sarasa Mono SC"),
        QStringLiteral("Fira Code"),
        QStringLiteral("Courier New")
    };
    QSet<QString> addedLower;
    for (const QString& fam : preferred) {
        if (allFamilies.contains(fam, Qt::CaseInsensitive)) {
            monoFamilyCombo_->addItem(fam, fam);
            addedLower.insert(fam.toLower());
        }
    }
    QStringList extraFixed;
    for (const QString& fam : allFamilies) {
        if (fam.startsWith(QLatin1Char('@')) || addedLower.contains(fam.toLower())) {
            continue;
        }
        if (QFontDatabase::isFixedPitch(fam)) {
            extraFixed.append(fam);
            addedLower.insert(fam.toLower());
        }
    }
    extraFixed.sort(Qt::CaseInsensitive);
    for (const QString& fam : extraFixed) {
        monoFamilyCombo_->addItem(fam, fam);
    }
    if (!currentFam.isEmpty() && monoFamilyCombo_->findData(currentFam) < 0) {
        monoFamilyCombo_->addItem(currentFam, currentFam);
    }
    const int idx = monoFamilyCombo_->findData(currentFam);
    monoFamilyCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
}

void SettingsDialog::updateFontPreview()
{
    const int pt = monoSizeSlider_->value();
    monoSizeLabel_->setText(QStringLiteral("%1 pt").arg(pt));
    QFont previewFont = apptheme::monoFont(pt);
    const QString fam = monoFamilyCombo_->currentData().toString().trimmed();
    if (!fam.isEmpty()) {
        previewFont.setFamily(fam);
    }
    fontPreview_->setFont(previewFont);
    if (fontPreview_->document()) {
        fontPreview_->document()->setDefaultFont(previewFont);
    }
}

void SettingsDialog::saveAppearanceSettings()
{
    if (themeCombo_) {
        apptheme::setMode(apptheme::parseMode(themeCombo_->currentData().toString()));
    }
    if (accentCombo_) {
        apptheme::setAccentMode(apptheme::parseAccentMode(accentCombo_->currentData().toString()));
    }
    if (languageCombo_) {
        settingsstore::writeLanguage(languageCombo_->currentData().toString());
    }
    if (smoothScrollCheck_) {
        apptheme::setSmoothScrolling(smoothScrollCheck_->isChecked());
    }
    if (classicMenuCheck_) {
        apptheme::setClassicMenu(classicMenuCheck_->isChecked());
    }
    if (startupCombo_) {
        apptheme::setStartupPage(startupCombo_->currentData().toString());
    }
    if (singleInstanceCheck_) {
        apptheme::setSingleInstance(singleInstanceCheck_->isChecked());
    }
    if (autoReloadCheck_) {
        settingsstore::writeAutoReloadExternalChanges(autoReloadCheck_->isChecked());
    }
    if (monoFamilyCombo_) {
        apptheme::setMonoFontFamily(monoFamilyCombo_->currentData().toString());
    }
    if (monoSizeSlider_) {
        apptheme::setMonoFontSize(monoSizeSlider_->value());
    }
}

void SettingsDialog::saveFormatSettings()
{
    for (int index = 0; index < formatChecks_.size() && index < formatIds_.size(); ++index) {
        const QString& id = formatIds_.at(index);
        formatregistry::setEnabled(id, formatChecks_.at(index)->isChecked());
        if (index < formatMaskEdits_.size() && id != QLatin1String("binary")) {
            const QStringList parsed = formatregistry::parseMaskString(
                formatMaskEdits_.at(index)->text());
            formatregistry::setMasks(
                id, parsed.isEmpty() ? formatregistry::defaultMasks(id) : parsed);
        }
    }
}

void SettingsDialog::resetFormatChecks()
{
    const QVector<formatregistry::Rule> defaults = formatregistry::defaultRules();
    for (int index = 0; index < formatChecks_.size() && index < formatIds_.size(); ++index) {
        for (const formatregistry::Rule& rule : defaults) {
            if (rule.id == formatIds_.at(index)) {
                formatChecks_.at(index)->setChecked(rule.defaultEnabled);
                if (index < formatMaskEdits_.size()) {
                    formatMaskEdits_.at(index)->setText(rule.masks.join(QLatin1Char(' ')));
                }
                break;
            }
        }
    }
}

void SettingsDialog::refreshSessionDefaultsTable()
{
    if (!defaultsTable_) return;
    const QStringList workflows = sessiondefaults::supportedWorkflowIds();
    defaultsTable_->setRowCount(workflows.size());
    bool anyCustom = false;
    for (int row = 0; row < workflows.size(); ++row) {
        const QString& wfId = workflows.at(row);
        const bool custom = sessiondefaults::hasDefaultState(wfId);
        anyCustom = anyCustom || custom;
        defaultsTable_->setItem(row, 0, new QTableWidgetItem(sessiondefaults::workflowDisplayName(wfId)));
        defaultsTable_->setItem(row, 1, new QTableWidgetItem(
            custom ? i18n::tr("已自定义（%1 项规则）").arg(sessiondefaults::customizedFieldCount(wfId))
                   : i18n::tr("出厂默认")));
        auto* btnWrap = new QWidget(defaultsTable_);
        auto* btnLay = new QHBoxLayout(btnWrap);
        btnLay->setContentsMargins(6, 4, 6, 4);
        auto* btn = new QPushButton(i18n::tr("恢复默认"), btnWrap);
        btn->setObjectName(QStringLiteral("clearDefault_") + wfId);
        btn->setProperty("compactAction", true);
        btn->setEnabled(custom);
        connect(btn, &QPushButton::clicked, this, [this, wfId]() {
            sessiondefaults::clearDefaultState(wfId);
            refreshSessionDefaultsTable();
        });
        btnLay->addWidget(btn);
        defaultsTable_->setCellWidget(row, 2, btnWrap);
    }
    if (clearAllDefaultsBtn_) {
        clearAllDefaultsBtn_->setEnabled(anyCustom);
    }
}

void SettingsDialog::checkShortcutConflicts()
{
    if (!shortcutTable_ || !shortcutConflictLabel_) return;
    QMap<QString, QVector<int>> bySeq;
    for (int i = 0; i < shortcutEdits_.size(); ++i) {
        const QString seq = shortcutEdits_.at(i)->keySequence().toString(QKeySequence::PortableText).trimmed();
        if (!seq.isEmpty()) bySeq[seq].append(i);
    }
    QStringList conflicts;
    for (int i = 0; i < shortcutEdits_.size(); ++i) {
        if (QTableWidgetItem* item = shortcutTable_->item(i, 0)) {
            item->setBackground(QBrush());
        }
    }
    for (auto it = bySeq.constBegin(); it != bySeq.constEnd(); ++it) {
        if (it.value().size() > 1) {
            conflicts << it.key();
            for (int row : it.value()) {
                if (QTableWidgetItem* item = shortcutTable_->item(row, 0)) {
                    const bool dark = apptheme::isDark();
                    QColor conflictBg = apptheme::tokens(dark).danger;
                    conflictBg.setAlpha(dark ? 56 : 36);
                    item->setBackground(conflictBg);
                }
            }
        }
    }
    if (conflicts.isEmpty()) {
        shortcutConflictLabel_->setVisible(false);
    } else {
        shortcutConflictLabel_->setText(i18n::tr("检测到快捷键冲突：%1（请调整后再保存）")
            .arg(conflicts.join(i18n::isEnglish() ? QStringLiteral(", ") : QStringLiteral("、"))));
        shortcutConflictLabel_->setVisible(true);
    }
}

bool SettingsDialog::previewPaletteDark() const
{
    if (!themeCombo_) return apptheme::isDark();
    return apptheme::isDark(apptheme::parseMode(themeCombo_->currentData().toString()));
}

void SettingsDialog::openPalettePicker(int index)
{
    const bool dark = previewPaletteDark();
    QVector<QColor>& bucket = dark ? pendingDiffColorsDark_ : pendingDiffColorsLight_;
    if (index < 0 || index >= bucket.size()) return;
    const QColor picked = AppleColorDialog::getColor(bucket.at(index), this, i18n::tr("选择差异高亮色"), false);
    if (picked.isValid()) {
        bucket[index] = picked;
        if (dark) paletteDirtyDark_ = true;
        else paletteDirtyLight_ = true;
        refreshPaletteSwatches();
    }
}

void SettingsDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        checkShortcutConflicts();
        refreshPaletteSwatches();
    }
}

bool SettingsDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        const auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            const int idx = paletteColorPreviews_.indexOf(qobject_cast<ColorSwatchWidget*>(watched));
            if (idx >= 0) {
                openPalettePicker(idx);
                return true;
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

void SettingsDialog::refreshPaletteSwatches()
{
    const bool dark = previewPaletteDark();
    const QVector<QColor>& bucket = dark ? pendingDiffColorsDark_ : pendingDiffColorsLight_;
    for (int i = 0; i < paletteSwatches_.size() && i < bucket.size(); ++i) {
        const QColor& c = bucket.at(i);
        if (i < paletteColorPreviews_.size() && paletteColorPreviews_.at(i)) {
            paletteColorPreviews_.at(i)->setColor(c);
        }
        paletteSwatches_.at(i)->setText(c.name(QColor::HexRgb).toUpper());
    }
}

void SettingsDialog::savePaletteAndShortcuts()
{
    const auto& roles = orderedDiffRoles();
    if (paletteDirtyLight_) {
        for (int i = 0; i < roles.size() && i < pendingDiffColorsLight_.size(); ++i)
            apptheme::setDiffColor(roles.at(i), pendingDiffColorsLight_.at(i), false);
    }
    if (paletteDirtyDark_) {
        for (int i = 0; i < roles.size() && i < pendingDiffColorsDark_.size(); ++i)
            apptheme::setDiffColor(roles.at(i), pendingDiffColorsDark_.at(i), true);
    }
    for (int i = 0; i < shortcutIds_.size() && i < shortcutEdits_.size(); ++i) {
        const QString seq = shortcutEdits_.at(i)->keySequence().toString(QKeySequence::PortableText).trimmed();
        if (!seq.isEmpty()) apptheme::setCustomShortcut(shortcutIds_.at(i), seq);
    }
}

void SettingsDialog::reloadFromPreferences()
{
    reloadingPreferences_ = true;
    if (themeCombo_) { const int idx = themeCombo_->findData(apptheme::modeKey(apptheme::currentMode())); themeCombo_->setCurrentIndex(idx >= 0 ? idx : 0); }
    if (accentCombo_) { const int idx = accentCombo_->findData(apptheme::accentModeKey(apptheme::currentAccentMode())); accentCombo_->setCurrentIndex(idx >= 0 ? idx : 0); }
    initialThemeMode_ = apptheme::currentMode();
    initialAccentMode_ = apptheme::currentAccentMode();
    livePreviewActive_ = false;
    reloadingPreferences_ = false;
    if (languageCombo_) { const int idx = languageCombo_->findData(settingsstore::readLanguage()); languageCombo_->setCurrentIndex(idx >= 0 ? idx : 1); }
    if (smoothScrollCheck_) smoothScrollCheck_->setChecked(apptheme::smoothScrolling());
    if (classicMenuCheck_) classicMenuCheck_->setChecked(apptheme::classicMenu());
    if (startupCombo_) { const int idx = startupCombo_->findData(apptheme::startupPage()); startupCombo_->setCurrentIndex(idx >= 0 ? idx : 0); }
    if (singleInstanceCheck_) singleInstanceCheck_->setChecked(apptheme::singleInstance());
    if (autoReloadCheck_) autoReloadCheck_->setChecked(settingsstore::readAutoReloadExternalChanges());
    if (monoFamilyCombo_) {
        const QString fam = apptheme::monoFontFamily();
        if (!fam.isEmpty() && monoFamilyCombo_->findData(fam) < 0) monoFamilyCombo_->addItem(fam, fam);
        const int idx = monoFamilyCombo_->findData(fam);
        monoFamilyCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (monoSizeSlider_) monoSizeSlider_->setValue(apptheme::monoFontSize());
    updateFontPreview();

    const auto& roles = orderedDiffRoles();
    for (int i = 0; i < roles.size() && i < pendingDiffColorsLight_.size(); ++i) {
        pendingDiffColorsLight_[i] = apptheme::diffColor(roles.at(i), false);
        pendingDiffColorsDark_[i] = apptheme::diffColor(roles.at(i), true);
    }
    paletteDirtyLight_ = false;
    paletteDirtyDark_ = false;
    refreshPaletteSwatches();

    const QVector<formatregistry::Rule> formatRules = formatregistry::rules();
    for (int i = 0; i < formatIds_.size() && i < formatChecks_.size(); ++i) {
        for (const formatregistry::Rule& r : formatRules) {
            if (r.id == formatIds_.at(i)) {
                formatChecks_.at(i)->setChecked(r.enabled);
                if (i < formatMaskEdits_.size()) {
                    formatMaskEdits_.at(i)->setText(r.masks.join(QLatin1Char(' ')));
                }
                break;
            }
        }
    }
    for (int i = 0; i < shortcutIds_.size() && i < shortcutEdits_.size(); ++i) {
        shortcutEdits_.at(i)->setKeySequence(QKeySequence(apptheme::customShortcut(shortcutIds_.at(i))));
    }
    checkShortcutConflicts();
    refreshSessionDefaultsTable();
}

void SettingsDialog::accept()
{
    checkShortcutConflicts();
    if (shortcutConflictLabel_ && shortcutConflictLabel_->isVisible()) {
        QMessageBox::warning(this, i18n::tr("快捷键冲突"), shortcutConflictLabel_->text());
        return;
    }
    const apptheme::Mode prevMode = initialThemeMode_;
    const apptheme::AccentMode prevAccent = initialAccentMode_;
    const QString prevFontFam = apptheme::monoFontFamily();
    const int prevFontSize = apptheme::monoFontSize();
    const QString prevEffectiveLang = i18n::activeLanguage();
    livePreviewActive_ = false;
    {
        const settingsstore::BatchWriteScope batch;
        saveAppearanceSettings();
        saveFormatSettings();
        savePaletteAndShortcuts();
    }
    const bool languageChanged = languageCombo_
        && (i18n::resolveEffectiveLanguage(languageCombo_->currentData().toString()) != prevEffectiveLang);
    auto& bus = PreferencesBus::instance();
    bus.notifyFormatsChanged();
    if (apptheme::currentMode() != prevMode || apptheme::currentAccentMode() != prevAccent) {
        bus.notifyThemeChanged();
    }
    if (paletteDirtyLight_ || paletteDirtyDark_) {
        bus.notifyPaletteChanged();
    }
    if (apptheme::monoFontFamily() != prevFontFam || apptheme::monoFontSize() != prevFontSize) {
        bus.notifyFontChanged();
    }
    bus.notifyShortcutsChanged();
    QDialog::accept();
    if (languageChanged) {
        emit languageRestartRequested();
    }
}

SettingsDialog::~SettingsDialog()
{
    rollbackLivePreview(false);
}

void SettingsDialog::rollbackLivePreview(bool synchronousNotify)
{
    if (!livePreviewActive_) {
        return;
    }
    livePreviewActive_ = false;
    if (apptheme::currentMode() != initialThemeMode_
        || apptheme::currentAccentMode() != initialAccentMode_) {
        apptheme::setMode(initialThemeMode_);
        apptheme::setAccentMode(initialAccentMode_);
        if (synchronousNotify) {
            PreferencesBus::instance().notifyThemeChanged();
        } else if (!QCoreApplication::closingDown()) {
            QMetaObject::invokeMethod(&PreferencesBus::instance(), []() {
                if (!QCoreApplication::closingDown()) {
                    PreferencesBus::instance().notifyThemeChanged();
                }
            }, Qt::QueuedConnection);
        }
    }
}

void SettingsDialog::reject()
{
    rollbackLivePreview(true);
    QDialog::reject();
}
