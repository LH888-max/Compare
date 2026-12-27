#ifndef BFC_TABLESHEETCOORDINATOR_H
#define BFC_TABLESHEETCOORDINATOR_H

#include "atomicdocumentwriter.h"
#include "tablecomparer.h"

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVector>

namespace comparetask {
class AsyncTaskHost;
}
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QSpinBox;
class QTabBar;

class TableSheetCoordinator : public QObject {
    Q_OBJECT

public:
    struct SheetRun {
        QString leftSheet;
        QString rightSheet;
        tablecompare::TableCompareOptions options;
        tablecompare::TableCompareResult result;
        atomicwriter::FileSnapshot leftSnap;
        atomicwriter::FileSnapshot rightSnap;
        int leftRow = 1;
        int leftCol = 1;
        int rightRow = 1;
        int rightCol = 1;
    };

    struct OptionsControls {
        QLineEdit* leftEdit = nullptr;
        QLineEdit* rightEdit = nullptr;
        QComboBox* leftSheetCombo = nullptr;
        QComboBox* rightSheetCombo = nullptr;
        QComboBox* mergeModeCombo = nullptr;
        QComboBox* formulaModeCombo = nullptr;
        QComboBox* delimiterCombo = nullptr;
        QLineEdit* fixedWidthsEdit = nullptr;
        QCheckBox* headerCheck = nullptr;
        QCheckBox* alignColumnsCheck = nullptr;
        QSpinBox* keyColumnSpin = nullptr;
        QLineEdit* additionalKeyColumnsEdit = nullptr;
        QCheckBox* whitespaceCheck = nullptr;
        QCheckBox* caseCheck = nullptr;
        QLineEdit* ignoredColumnsEdit = nullptr;
        QLineEdit* unimportantColumnsEdit = nullptr;
        QLineEdit* columnMappingEdit = nullptr;
        QLineEdit* columnRulesEdit = nullptr;
        QDoubleSpinBox* numericToleranceSpin = nullptr;
        QSpinBox* dateTimeToleranceSpin = nullptr;
        QCheckBox* sortCheck = nullptr;
        QCheckBox* alignUnsortedCheck = nullptr;
        QSpinBox* sortMemorySpin = nullptr;
        QLineEdit* sortTemporaryEdit = nullptr;
        QSpinBox* lookaheadSpin = nullptr;
        QSpinBox* recordSizeSpin = nullptr;
        QSpinBox* maxDifferencesSpin = nullptr;
        QCheckBox* stopAtMaxCheck = nullptr;
    };

    enum ColumnKind { AutoKind = 0, TextKind = 1, NumberKind = 2, DateKind = 3 };

    explicit TableSheetCoordinator(QObject* parent = nullptr);
    ~TableSheetCoordinator() override;

    void clearRuns();
    const QVector<SheetRun>& runs() const { return sheetRuns_; }
    void setRuns(const QVector<SheetRun>& runs) { sheetRuns_ = runs; }
    int activeRunIndex() const { return activeSheetRun_; }
    void setActiveRunIndex(int idx) { activeSheetRun_ = idx; }
    const QStringList& leftSheets() const { return leftSheets_; }
    const QStringList& rightSheets() const { return rightSheets_; }
    void setUserTouchedHeader(bool v) { userTouchedHeader_ = v; }
    bool userTouchedHeader() const { return userTouchedHeader_; }
    void setUserTouchedDelimiter(bool v) { userTouchedDelimiter_ = v; }
    void setUserTouchedAlignColumns(bool v) { userTouchedAlignColumns_ = v; if (v) autoAppliedAlignColumns_ = false; }
    void setUserTouchedKeyColumn(bool v) { userTouchedKeyColumn_ = v; if (v) autoAppliedKeyColumn_ = false; }

    void refreshSheets(const QString& leftPathRaw,
                       const QString& rightPathRaw,
                       bool restoring,
                       QWidget* sheetBar,
                       QWidget* leftSheetLabel,
                       QWidget* rightSheetLabel,
                       QComboBox* leftSheetCombo,
                       QComboBox* rightSheetCombo,
                       QTabBar* sheetTabs,
                       bool dark);

    void refreshSheetTabs(QTabBar* sheetTabs,
                          QComboBox* leftSheetCombo,
                          QComboBox* rightSheetCombo,
                          bool dark) const;

    bool startWorkbookCompare(comparetask::AsyncTaskHost* taskHost,
                              const QString& leftPath,
                              const QString& rightPath,
                              const tablecompare::TableCompareOptions& base,
                              const std::function<void(int current, int total, const QString& msg)>& onProgress,
                              const std::function<void(bool canceled, const QString& error, int showIndex)>& onFinished,
                              QComboBox* leftSheetCombo,
                              QComboBox* rightSheetCombo);

    bool parseKeyColumns(const QSpinBox* keyColumnSpin,
                         const QLineEdit* additionalKeyColumnsEdit,
                         QVector<int>* columns,
                         QString* error) const;
    bool parseIgnoredColumns(const QLineEdit* ignoredColumnsEdit,
                             const QVector<int>& keyColumns,
                             QSet<int>* columns,
                             QString* error) const;
    bool parseUnimportantColumns(const QLineEdit* unimportantColumnsEdit,
                                 const QVector<int>& keyColumns,
                                 QSet<int>* columns,
                                 QString* error) const;

    bool buildCompareOptions(const OptionsControls& c,
                             bool busy,
                             bool restoring,
                             tablecompare::TableCompareOptions* optionsOut,
                             QString* titleOut,
                             QString* errorOut);

    bool setDataColumnIgnored(const OptionsControls& c, int columnIndex, bool ignored, QString* errorOut);
    bool setDataColumnUnimportant(const OptionsControls& c, int columnIndex, bool unimportant, QString* errorOut);
    bool setPrimaryKeyColumn(const OptionsControls& c, int columnIndex, QString* errorOut);
    bool clearPrimaryKeyColumn(const OptionsControls& c);
    bool setAdditionalKeyColumn(const OptionsControls& c, int columnIndex, bool enabled, QString* errorOut);
    bool setColumnRuleType(const OptionsControls& c, int columnIndex, int kind);
    bool setColumnNumericTolerance(const OptionsControls& c, int columnIndex, double tolerance);
    bool setColumnDateTimeTolerance(const OptionsControls& c, int columnIndex, qint64 seconds);
    bool resetColumnRules(const OptionsControls& c, int columnIndex, QString* errorOut);

    static int ruleKind(const QString& raw, int column);
    static QString ruleToleranceText(const QString& raw, int column, int* kindOut = nullptr);
    static QString shiftColumnListText(const QString& raw, int delta);
    static bool isSchemaTab(const SheetRun& run, int index, int totalCount,
                            const QString& leftPath, const QString& rightPath);

private:
    QVector<SheetRun> sheetRuns_;
    int activeSheetRun_ = -1;
    QStringList leftSheets_;
    QStringList rightSheets_;
    QString lastSheetLeftPath_;
    QString lastSheetRightPath_;
    QString lastAutoHeaderKey_;
    QString lastAutoDelimKey_;
    QString lastAutoSmartKey_;
    QString lastAutoPairKey_;
    bool userTouchedHeader_ = false;
    bool userTouchedDelimiter_ = false;
    bool userTouchedAlignColumns_ = false;
    bool userTouchedKeyColumn_ = false;
    bool autoAppliedAlignColumns_ = false;
    bool autoAppliedKeyColumn_ = false;
    comparetask::AsyncTaskHost* sheetProbeHost_ = nullptr;
    quint64 sheetProbeGen_ = 0;
};

#endif // BFC_TABLESHEETCOORDINATOR_H
