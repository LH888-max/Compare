#ifndef BFC_TABLEEDITCONTROLLER_H
#define BFC_TABLEEDITCONTROLLER_H

#include "atomicdocumentwriter.h"
#include "tablecomparer.h"
#include "tablesheetcoordinator.h"

#include <QJsonObject>
#include <QObject>
#include <QPair>
#include <QTemporaryDir>
#include <QVector>
#include <functional>
#include <memory>

namespace comparetask {
class AsyncTaskHost;
}
class PairedResultView;
class QLabel;
class QSplitter;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;
class TableGridView;
class TableResultModel;

class TableEditAndExportController : public QObject {
    Q_OBJECT

public:
    struct WriteContext {
        QString leftPath;
        QString rightPath;
        tablecompare::TableCompareOptions options;
        tablecompare::TableCompareResult result;
        atomicwriter::FileSnapshot leftSnap;
        atomicwriter::FileSnapshot rightSnap;
        int leftOriginRow = 1;
        int leftOriginCol = 1;
        int rightOriginRow = 1;
        int rightOriginCol = 1;
    };

    explicit TableEditAndExportController(QObject* parent = nullptr);

    int physicalColumnForSide(const WriteContext& ctx, int logicalCol, bool rightSide) const;
    bool isSideEditable(const WriteContext& ctx, bool rightSide) const;
    QString effectiveSheetForSide(const WriteContext& ctx, bool rightSide) const;
    bool readFullCellForSide(const WriteContext& ctx,
                             const tablecompare::TableDifference& diff,
                             int logicalCol,
                             bool rightSide,
                             QString* valueOut,
                             QString* error) const;

    void startCopyGridCellTask(comparetask::AsyncTaskHost* taskHost,
                               const WriteContext& ctx,
                               const tablecompare::TableDifference& diff,
                               int dataCol,
                               bool leftToRight,
                               const std::function<void(bool ok, const QString& err, bool dstRight,
                                                        const atomicwriter::FileSnapshot& snap,
                                                        quint64 dstRow, int dstPhysCol)>& onDone,
                               QString* immediateErrorOut,
                               quint64 dstInsertRow1Based = 0);

    void startCopyGridRowTask(comparetask::AsyncTaskHost* taskHost,
                              const WriteContext& ctx,
                              const tablecompare::TableDifference& diff,
                              int dataColCount,
                              bool leftToRight,
                              const std::function<void(bool ok, const QString& err, bool dstRight,
                                                       const atomicwriter::FileSnapshot& snap,
                                                       quint64 dstRow)>& onDone,
                              QString* immediateErrorOut,
                              quint64 dstInsertRow1Based = 0);

    void startDeleteGridRowTask(comparetask::AsyncTaskHost* taskHost,
                                const WriteContext& ctx,
                                bool rightSide,
                                quint64 targetRow1Based,
                                const std::function<void(bool ok, const QString& err, bool dstRight,
                                                         const atomicwriter::FileSnapshot& snap,
                                                         quint64 deletedRow)>& onDone,
                                QString* immediateErrorOut);

    void startWriteSideCellsTask(comparetask::AsyncTaskHost* taskHost,
                                 const WriteContext& ctx,
                                 bool rightSide,
                                 quint64 targetRow1Based,
                                 const QVector<QPair<int, QString>>& logicalColValues,
                                 const std::function<void(bool ok, const QString& err, bool dstRight,
                                                          const atomicwriter::FileSnapshot& snap)>& onDone,
                                 QString* immediateErrorOut);

    bool pasteTableText(bool rightSide,
                        const QString& rawText,
                        QComboBox* delimiterCombo,
                        QWidget* fixedWidthsEdit,
                        QWidget* autoDetectWidthsBtn,
                        QString* filePathOut,
                        QString* statusOut);

    static void updateCellDetail(QWidget* detailPane,
                                 QLabel* detailTitleLabel,
                                 QTreeWidget* detailTree,
                                 QSplitter* contentSplitter,
                                 bool detailChecked,
                                 bool gridMode,
                                 TableGridView* gridView,
                                 TableResultModel* model,
                                 const tablecompare::TableDifference* diff,
                                 const tablecompare::TableTextArena* arena = nullptr,
                                 const QSet<int>& unimportantColumns = {});

    struct ColumnsMenuCallbacks {
        std::function<bool(int)> setPrimaryKey;
        std::function<bool()> clearPrimaryKey;
        std::function<bool(int, bool)> setAdditionalKey;
        std::function<bool(int, bool)> setIgnored;
        std::function<bool(int, bool)> setUnimportant;
        std::function<bool(int, int)> setRuleType;
        std::function<bool(int, double)> setNumericTolerance;
        std::function<bool(int, double)> setNumericRelativeTolerance;
        std::function<bool(int, qint64)> setDateTimeTolerance;
        std::function<bool(int)> resetColumnRules;
        std::function<void()> resetLayout;
        std::function<void()> scheduleCompare;
    };

    static void showColumnsMenu(QWidget* parent,
                                const QPoint& globalPos,
                                bool gridMode,
                                bool rightPane,
                                int dataColumn,
                                TableGridView* gridView,
                                PairedResultView* pairedResults,
                                TableResultModel* model,
                                const TableSheetCoordinator* sheets,
                                const TableSheetCoordinator::OptionsControls& opts,
                                const ColumnsMenuCallbacks& cb);

    struct DetailMenuCallbacks {
        std::function<void(QTreeWidgetItem*, bool)> editCell;
        std::function<void(QTreeWidgetItem*, bool)> copyCell;
        std::function<void(int)> ignoreColumn;
        std::function<void(int, bool)> setUnimportant;
    };

    static void showDetailContextMenu(QWidget* parent,
                                      QTreeWidget* detailTree,
                                      const QPoint& pos,
                                      bool busy,
                                      bool leftEditable,
                                      bool rightEditable,
                                      const QSet<int>& unimportantColumns,
                                      const DetailMenuCallbacks& cb);

    static void exportReport(QWidget* parent, const WriteContext& ctx, QString* statusOut);
    static void printPreview(QWidget* parent, const WriteContext& ctx);
    static bool promptExportPdf(QWidget* parent, const WriteContext& ctx, QString* savedPathOut);
    static bool exportPdfReport(const WriteContext& ctx, const QString& path, QString* error);

    static QJsonObject buildSessionState(const TableSheetCoordinator::OptionsControls& c,
                                         bool gridMode,
                                         bool ignoreMinor = false,
                                         const QVector<int>& hiddenDataCols = {},
                                         const QVector<int>& dataColOrder = {});
    static void restoreSessionState(const TableSheetCoordinator::OptionsControls& c,
                                    const QJsonObject& state,
                                    QWidget* fixedWidthsEdit,
                                    QWidget* autoDetectWidthsBtn,
                                    bool* gridModeOut,
                                    bool* ignoreMinorOut = nullptr,
                                    QSet<int>* hiddenDataColsOut = nullptr,
                                    QVector<int>* dataColOrderOut = nullptr);

private:
    std::unique_ptr<QTemporaryDir> clipboardTempDir_;
};

#endif // BFC_TABLEEDITCONTROLLER_H
