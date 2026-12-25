#ifndef BFC_FOLDERADVANCEDFILTERDIALOG_H
#define BFC_FOLDERADVANCEDFILTERDIALOG_H

#include "foldercomparer.h"

#include <QDialog>
#include <QtGlobal>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QDoubleSpinBox;

struct FolderAdvancedFilterConfig {
    qint64 minFileSizeBytes = -1;
    qint64 maxFileSizeBytes = -1;
    qint64 minModifiedMs = -1;
    qint64 maxModifiedMs = -1;
    foldercompare::AttributeFilter attributeFilter;

    bool isActive() const;
    int activeRuleCount() const;
};

class FolderAdvancedFilterDialog : public QDialog {
    Q_OBJECT

public:
    explicit FolderAdvancedFilterDialog(const FolderAdvancedFilterConfig& initial,
                                        QWidget* parent = nullptr);

    FolderAdvancedFilterConfig config() const;

private slots:
    void resetAll();
    void tryAccept();

private:
    void loadConfig(const FolderAdvancedFilterConfig& cfg);
    static void setBytesToSpin(qint64 bytes, QCheckBox* check, QDoubleSpinBox* spin, QComboBox* unit);
    static qint64 readBytesFromSpin(const QCheckBox* check,
                                    const QDoubleSpinBox* spin,
                                    const QComboBox* unit);

    QCheckBox* minSizeCheck_ = nullptr;
    QDoubleSpinBox* minSizeSpin_ = nullptr;
    QComboBox* minSizeUnit_ = nullptr;
    QCheckBox* maxSizeCheck_ = nullptr;
    QDoubleSpinBox* maxSizeSpin_ = nullptr;
    QComboBox* maxSizeUnit_ = nullptr;
    QCheckBox* minDateCheck_ = nullptr;
    QDateTimeEdit* minDateEdit_ = nullptr;
    QCheckBox* maxDateCheck_ = nullptr;
    QDateTimeEdit* maxDateEdit_ = nullptr;
    QComboBox* attrReadOnlyCombo_ = nullptr;
    QComboBox* attrHiddenCombo_ = nullptr;
    QComboBox* attrSystemCombo_ = nullptr;
    QComboBox* attrArchiveCombo_ = nullptr;
};

#endif // BFC_FOLDERADVANCEDFILTERDIALOG_H
