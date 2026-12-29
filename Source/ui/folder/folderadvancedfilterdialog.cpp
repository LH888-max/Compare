#include "folderadvancedfilterdialog.h"
#include "preferencesbus.h"
#include "toggleswitch.h"
#include "i18n.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include <cmath>

namespace {


QFrame* makeDivider(QWidget* parent)
{
    auto* line = new QFrame(parent);
    line->setProperty("unifiedDivider", true);
    line->setFrameShape(QFrame::HLine);
    return line;
}

QFrame* makeUnifiedGroup(QWidget* parent, QVBoxLayout** outLayout)
{
    auto* box = new QFrame(parent);
    box->setProperty("unifiedGroup", true);
    auto* lay = new QVBoxLayout(box);
    lay->setContentsMargins(14, 10, 14, 10);
    lay->setSpacing(8);
    if (outLayout) *outLayout = lay;
    return box;
}

QLabel* makeGroupHeader(const QString& title, QWidget* parent)
{
    auto* lbl = new QLabel(title, parent);
    lbl->setProperty("role", QStringLiteral("groupHeader"));
    return lbl;
}

QComboBox* makeAttrCombo(const QString& objectName, QWidget* parent)
{
    auto* combo = new QComboBox(parent);
    combo->setObjectName(objectName);
    combo->setMinimumWidth(148);
    combo->addItems({i18n::tr("不限"), i18n::tr("必须包含"), i18n::tr("必须排除")});
    return combo;
}

int attrStateFromFilter(const foldercompare::AttributeFilter& filter, quint32 flag)
{
    if ((filter.includeMask & flag) != 0u) return 1;
    if ((filter.excludeMask & flag) != 0u) return 2;
    return 0;
}

void applyAttrState(int state, quint32 flag, foldercompare::AttributeFilter* out)
{
    if (state == 1) {
        out->includeMask |= flag;
    } else if (state == 2) {
        out->excludeMask |= flag;
    }
}

constexpr qint64 kKB = 1024ll;
constexpr qint64 kMB = 1024ll * 1024ll;
constexpr qint64 kGB = 1024ll * 1024ll * 1024ll;
constexpr qint64 kMaxSafeFilterBytes = 9007199254740991ll; // IEEE-754 max safe integer (matches compareworkspace)

} // namespace

bool FolderAdvancedFilterConfig::isActive() const
{
    return activeRuleCount() > 0;
}

int FolderAdvancedFilterConfig::activeRuleCount() const
{
    int count = 0;
    if (minFileSizeBytes >= 0) ++count;
    if (maxFileSizeBytes >= 0) ++count;
    if (minModifiedMs >= 0) ++count;
    if (maxModifiedMs >= 0) ++count;
    if (attributeFilter.isActive()) ++count;
    return count;
}

FolderAdvancedFilterDialog::FolderAdvancedFilterDialog(const FolderAdvancedFilterConfig& initial,
                                                       QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("folderAdvancedFilterDialog"));
    setWindowTitle(i18n::tr("高级文件夹过滤"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("cookbook_filters"), QStringLiteral("advanced_filter"));
    setWindowModality(Qt::WindowModal);
    resize(500, 470);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(10);

    auto* intro = new QLabel(i18n::tr("按文件大小范围、修改日期与 NTFS 属性精确筛选对比条目："), this);
    intro->setProperty("role", QStringLiteral("strongTitle"));
    lay->addWidget(intro);

    // 1. File size range group
    QVBoxLayout* sizeLay = nullptr;
    auto* sizeBox = makeUnifiedGroup(this, &sizeLay);
    auto buildSizeRow = [sizeBox](const QString& label,
                                  const QString& checkName,
                                  const QString& spinName,
                                  const QString& unitName,
                                  QCheckBox** outCheck,
                                  QDoubleSpinBox** outSpin,
                                  QComboBox** outUnit) {
        auto* row = new QHBoxLayout;
        auto* chk = new ToggleSwitch(label, sizeBox);
        chk->setObjectName(checkName);
        auto* spin = new QDoubleSpinBox(sizeBox);
        spin->setObjectName(spinName);
        spin->setDecimals(2);
        spin->setRange(0.0, 999999999.0);
        spin->setMinimumWidth(120);
        spin->setEnabled(false);
        auto* unit = new QComboBox(sizeBox);
        unit->setObjectName(unitName);
        unit->addItems({QStringLiteral("B"), QStringLiteral("KB"),
                        QStringLiteral("MB"), QStringLiteral("GB")});
        unit->setMinimumWidth(68);
        unit->setEnabled(false);
        QObject::connect(chk, &QCheckBox::toggled, spin, &QDoubleSpinBox::setEnabled);
        QObject::connect(chk, &QCheckBox::toggled, unit, &QComboBox::setEnabled);
        row->addWidget(chk, 1);
        row->addWidget(spin);
        row->addWidget(unit);
        *outCheck = chk;
        *outSpin = spin;
        *outUnit = unit;
        return row;
    };
    sizeLay->addLayout(buildSizeRow(i18n::tr("最小文件大小"),
                                    QStringLiteral("folderFilterMinSizeCheck"),
                                    QStringLiteral("folderFilterMinSizeSpin"),
                                    QStringLiteral("folderFilterMinSizeUnit"),
                                    &minSizeCheck_, &minSizeSpin_, &minSizeUnit_));
    sizeLay->addWidget(makeDivider(sizeBox));
    sizeLay->addLayout(buildSizeRow(i18n::tr("最大文件大小"),
                                    QStringLiteral("folderFilterMaxSizeCheck"),
                                    QStringLiteral("folderFilterMaxSizeSpin"),
                                    QStringLiteral("folderFilterMaxSizeUnit"),
                                    &maxSizeCheck_, &maxSizeSpin_, &maxSizeUnit_));
    lay->addWidget(makeGroupHeader(i18n::tr("文件大小范围"), this));
    lay->addWidget(sizeBox);

    // 2. Modified date range group
    QVBoxLayout* dateLay = nullptr;
    auto* dateBox = makeUnifiedGroup(this, &dateLay);
    auto buildDateRow = [dateBox](const QString& label,
                                  const QString& checkName,
                                  const QString& editName,
                                  QCheckBox** outCheck,
                                  QDateTimeEdit** outEdit) {
        auto* row = new QHBoxLayout;
        auto* chk = new ToggleSwitch(label, dateBox);
        chk->setObjectName(checkName);
        auto* edit = new QDateTimeEdit(QDateTime::currentDateTime(), dateBox);
        edit->setObjectName(editName);
        edit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        edit->setCalendarPopup(true);
        edit->setMinimumWidth(190);
        edit->setEnabled(false);
        QObject::connect(chk, &QCheckBox::toggled, edit, &QDateTimeEdit::setEnabled);
        row->addWidget(chk, 1);
        row->addWidget(edit);
        *outCheck = chk;
        *outEdit = edit;
        return row;
    };
    dateLay->addLayout(buildDateRow(i18n::tr("修改时间不早于"),
                                    QStringLiteral("folderFilterMinDateCheck"),
                                    QStringLiteral("folderFilterMinDateEdit"),
                                    &minDateCheck_, &minDateEdit_));
    dateLay->addWidget(makeDivider(dateBox));
    dateLay->addLayout(buildDateRow(i18n::tr("修改时间不晚于"),
                                    QStringLiteral("folderFilterMaxDateCheck"),
                                    QStringLiteral("folderFilterMaxDateEdit"),
                                    &maxDateCheck_, &maxDateEdit_));
    lay->addWidget(makeGroupHeader(i18n::tr("修改日期范围"), this));
    lay->addWidget(dateBox);

    // 3. NTFS attributes group
    QVBoxLayout* attrLay = nullptr;
    auto* attrBox = makeUnifiedGroup(this, &attrLay);
    auto addAttrRow = [attrBox, attrLay](const QString& label, QComboBox* combo, bool dividerAfter) {
        auto* row = new QHBoxLayout;
        row->addWidget(new QLabel(label, attrBox), 1);
        row->addWidget(combo);
        attrLay->addLayout(row);
        if (dividerAfter) attrLay->addWidget(makeDivider(attrBox));
    };
    attrReadOnlyCombo_ = makeAttrCombo(QStringLiteral("folderFilterAttrR"), attrBox);
    attrHiddenCombo_ = makeAttrCombo(QStringLiteral("folderFilterAttrH"), attrBox);
    attrSystemCombo_ = makeAttrCombo(QStringLiteral("folderFilterAttrS"), attrBox);
    attrArchiveCombo_ = makeAttrCombo(QStringLiteral("folderFilterAttrA"), attrBox);
    addAttrRow(i18n::tr("只读属性 (R)"), attrReadOnlyCombo_, true);
    addAttrRow(i18n::tr("隐藏属性 (H)"), attrHiddenCombo_, true);
    addAttrRow(i18n::tr("系统属性 (S)"), attrSystemCombo_, true);
    addAttrRow(i18n::tr("存档属性 (A)"), attrArchiveCombo_, false);
    lay->addWidget(makeGroupHeader(i18n::tr("NTFS 文件属性"), this));
    lay->addWidget(attrBox);

    lay->addStretch(1);

    auto* btnRow = new QHBoxLayout;
    auto* resetBtn = new QPushButton(i18n::tr("重置全部"), this);
    resetBtn->setObjectName(QStringLiteral("folderFilterResetButton"));
    connect(resetBtn, &QPushButton::clicked, this, &FolderAdvancedFilterDialog::resetAll);
    btnRow->addWidget(resetBtn);
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(i18n::tr("取消"), this);
    auto* okBtn = new QPushButton(i18n::tr("应用过滤"), this);
    okBtn->setObjectName(QStringLiteral("folderFilterOkButton"));
    okBtn->setProperty("primaryAction", true);
    okBtn->setDefault(true);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(okBtn, &QPushButton::clicked, this, &FolderAdvancedFilterDialog::tryAccept);
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
    lay->addLayout(btnRow);

    loadConfig(initial);
}

void FolderAdvancedFilterDialog::setBytesToSpin(qint64 bytes,
                                                QCheckBox* check,
                                                QDoubleSpinBox* spin,
                                                QComboBox* unit)
{
    if (bytes < 0) {
        check->setChecked(false);
        spin->setValue(0.0);
        unit->setCurrentIndex(1); // KB default
        return;
    }
    check->setChecked(true);
    if (bytes > 0 && (bytes % kGB) == 0) {
        unit->setCurrentIndex(3);
        spin->setValue(static_cast<double>(bytes / kGB));
    } else if (bytes > 0 && (bytes % kMB) == 0) {
        unit->setCurrentIndex(2);
        spin->setValue(static_cast<double>(bytes / kMB));
    } else if (bytes > 0 && (bytes % kKB) == 0) {
        unit->setCurrentIndex(1);
        spin->setValue(static_cast<double>(bytes / kKB));
    } else if (bytes > 999999999ll) {
        if (bytes >= kGB) {
            unit->setCurrentIndex(3);
            spin->setValue(static_cast<double>(bytes) / static_cast<double>(kGB));
        } else if (bytes >= kMB) {
            unit->setCurrentIndex(2);
            spin->setValue(static_cast<double>(bytes) / static_cast<double>(kMB));
        } else {
            unit->setCurrentIndex(1);
            spin->setValue(static_cast<double>(bytes) / static_cast<double>(kKB));
        }
    } else {
        unit->setCurrentIndex(0);
        spin->setValue(static_cast<double>(bytes));
    }
}

qint64 FolderAdvancedFilterDialog::readBytesFromSpin(const QCheckBox* check,
                                                     const QDoubleSpinBox* spin,
                                                     const QComboBox* unit)
{
    if (!check || !check->isChecked() || !spin || !unit) {
        return -1;
    }
    qint64 mult = 1;
    switch (unit->currentIndex()) {
    case 1: mult = kKB; break;
    case 2: mult = kMB; break;
    case 3: mult = kGB; break;
    default: mult = 1; break;
    }
    const double raw = spin->value() * static_cast<double>(mult);
    if (raw < 0.0) return 0;
    if (raw >= static_cast<double>(kMaxSafeFilterBytes)) return kMaxSafeFilterBytes;
    return static_cast<qint64>(std::llround(raw));
}

void FolderAdvancedFilterDialog::loadConfig(const FolderAdvancedFilterConfig& cfg)
{
    setBytesToSpin(cfg.minFileSizeBytes, minSizeCheck_, minSizeSpin_, minSizeUnit_);
    setBytesToSpin(cfg.maxFileSizeBytes, maxSizeCheck_, maxSizeSpin_, maxSizeUnit_);

    if (cfg.minModifiedMs >= 0) {
        minDateCheck_->setChecked(true);
        minDateEdit_->setDateTime(QDateTime::fromMSecsSinceEpoch(cfg.minModifiedMs));
    } else {
        minDateCheck_->setChecked(false);
        minDateEdit_->setDateTime(QDateTime::currentDateTime().addDays(-7));
    }
    if (cfg.maxModifiedMs >= 0) {
        maxDateCheck_->setChecked(true);
        maxDateEdit_->setDateTime(QDateTime::fromMSecsSinceEpoch(cfg.maxModifiedMs));
    } else {
        maxDateCheck_->setChecked(false);
        maxDateEdit_->setDateTime(QDateTime::currentDateTime());
    }

    attrReadOnlyCombo_->setCurrentIndex(attrStateFromFilter(cfg.attributeFilter, foldercompare::AttrReadOnly));
    attrHiddenCombo_->setCurrentIndex(attrStateFromFilter(cfg.attributeFilter, foldercompare::AttrHidden));
    attrSystemCombo_->setCurrentIndex(attrStateFromFilter(cfg.attributeFilter, foldercompare::AttrSystem));
    attrArchiveCombo_->setCurrentIndex(attrStateFromFilter(cfg.attributeFilter, foldercompare::AttrArchive));
}

FolderAdvancedFilterConfig FolderAdvancedFilterDialog::config() const
{
    FolderAdvancedFilterConfig cfg;
    cfg.minFileSizeBytes = readBytesFromSpin(minSizeCheck_, minSizeSpin_, minSizeUnit_);
    cfg.maxFileSizeBytes = readBytesFromSpin(maxSizeCheck_, maxSizeSpin_, maxSizeUnit_);
    cfg.minModifiedMs = minDateCheck_->isChecked()
        ? minDateEdit_->dateTime().toMSecsSinceEpoch() : -1;
    cfg.maxModifiedMs = maxDateCheck_->isChecked()
        ? maxDateEdit_->dateTime().toMSecsSinceEpoch() : -1;
    applyAttrState(attrReadOnlyCombo_->currentIndex(), foldercompare::AttrReadOnly, &cfg.attributeFilter);
    applyAttrState(attrHiddenCombo_->currentIndex(), foldercompare::AttrHidden, &cfg.attributeFilter);
    applyAttrState(attrSystemCombo_->currentIndex(), foldercompare::AttrSystem, &cfg.attributeFilter);
    applyAttrState(attrArchiveCombo_->currentIndex(), foldercompare::AttrArchive, &cfg.attributeFilter);
    return cfg;
}

void FolderAdvancedFilterDialog::resetAll()
{
    loadConfig(FolderAdvancedFilterConfig{});
}

void FolderAdvancedFilterDialog::tryAccept()
{
    const FolderAdvancedFilterConfig cfg = config();
    if (cfg.minFileSizeBytes >= 0 && cfg.maxFileSizeBytes >= 0
        && cfg.minFileSizeBytes > cfg.maxFileSizeBytes) {
        QMessageBox::warning(this, i18n::tr("文件大小范围无效"),
                             i18n::tr("最小文件大小不能大于最大文件大小。"));
        return;
    }
    if (cfg.minModifiedMs >= 0 && cfg.maxModifiedMs >= 0
        && cfg.minModifiedMs > cfg.maxModifiedMs) {
        QMessageBox::warning(this, i18n::tr("修改日期范围无效"),
                             i18n::tr("起始修改时间不能晚于结束修改时间。"));
        return;
    }
    accept();
}
