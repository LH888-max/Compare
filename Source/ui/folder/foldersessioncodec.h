#ifndef BFC_FOLDERSESSIONCODEC_H
#define BFC_FOLDERSESSIONCODEC_H

#include "folderadvancedfilterdialog.h"
#include "foldercomparer.h"
#include "folderscancache.h"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>

class FolderResultModel;
class FolderSyncPanel;
class QCheckBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QWidget;

namespace comparetask {
class AsyncTaskHost;
}

struct FolderSessionWidgets {
    QWidget* hostWidget = nullptr;
    QLineEdit* leftEdit = nullptr;
    QLineEdit* rightEdit = nullptr;
    QLineEdit* includeEdit = nullptr;
    QLineEdit* excludeEdit = nullptr;
    QCheckBox* exactCheck = nullptr;
    QCheckBox* hiddenCheck = nullptr;
    QCheckBox* emptyDirsCheck = nullptr;
    QCheckBox* modifiedTimeCheck = nullptr;
    QCheckBox* ignoreDstCheck = nullptr;
    QCheckBox* rulesCompareCheck = nullptr;
    QCheckBox* rulesIgnoreWsCheck = nullptr;
    QCheckBox* rulesIgnoreCaseCheck = nullptr;
    QCheckBox* rulesIgnoreEolCheck = nullptr;
    QCheckBox* rulesIgnoreCommentsCheck = nullptr;
    QCheckBox* rulesStructuredCheck = nullptr;
    QLineEdit* rulesIgnoreRegexEdit = nullptr;
    QCheckBox* expandArchivesCheck = nullptr;
    QCheckBox* compareAttributesCheck = nullptr;
    QCheckBox* compareSymlinksCheck = nullptr;
    QCheckBox* compareFileVersionsCheck = nullptr;
    QSpinBox* modifiedTimeToleranceSpin = nullptr;
    QLineEdit* quickFilterEdit = nullptr;
    FolderSyncPanel* syncPanel = nullptr;
    QPushButton* alignOverridesButton = nullptr;
    QPushButton* advancedFiltersButton = nullptr;
    QProgressBar* progressBar = nullptr;
    QLabel* statusLabel = nullptr;
    QCheckBox* ignoreFolderStructureCheck = nullptr;
};

class FolderSessionCodec : public QObject {
    Q_OBJECT

public:
    explicit FolderSessionCodec(QObject* parent = nullptr);
    ~FolderSessionCodec() override;

    void attachWidgets(const FolderSessionWidgets& widgets);

    bool isRunning() const;
    void requestCancel();
    void cancelAndWait();

    QVector<foldercompare::AlignmentOverrideRule> alignmentOverrides() const { return alignmentOverrides_; }
    void setAlignmentOverrides(const QVector<foldercompare::AlignmentOverrideRule>& rules);
    bool editAlignmentOverrides(bool isBusy);

    FolderAdvancedFilterConfig advancedFilter() const { return advancedFilter_; }
    void setAdvancedFilter(const FolderAdvancedFilterConfig& config);
    bool editAdvancedFilters(bool isBusy);

    std::shared_ptr<foldercompare::FolderScanCache> scanCache() const { return scanCache_; }
    void invalidateScanCache();

    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, bool isBusy, bool syncFocusedMode, QString* error);
    foldercompare::FolderCompareOptions buildCurrentCompareOptions(bool bypassScanCache = false) const;

    void saveSnapshot(bool rightSide, bool isBusy, const std::function<void(bool)>& setRunning);
    void loadSnapshot(bool rightSide,
                      bool isBusy,
                      const std::function<void(bool, const QString&)>& setInputPath,
                      const std::function<void()>& startCompare);

    void exportReport(const QVector<foldercompare::FolderEntry>& entries,
                      FolderResultModel* model,
                      const QString& leftRoot,
                      const QString& rightRoot) const;
    bool exportPdfReport(const QVector<foldercompare::FolderEntry>& entries,
                         FolderResultModel* model,
                         const QString& leftRoot,
                         const QString& rightRoot,
                         const QString& path,
                         QString* error) const;
    void printPreview(const QVector<foldercompare::FolderEntry>& entries,
                      FolderResultModel* model,
                      const QString& leftRoot,
                      const QString& rightRoot) const;
    void promptExportPdf(const QVector<foldercompare::FolderEntry>& entries,
                         FolderResultModel* model,
                         const QString& leftRoot,
                         const QString& rightRoot) const;

    bool exportCascadeHtmlReportTo(const QVector<foldercompare::FolderEntry>& entries,
                                   FolderResultModel* model,
                                   const QString& leftRoot,
                                   const QString& rightRoot,
                                   const QString& path,
                                   QString* error) const;
    bool exportFolderPatchTo(const QVector<foldercompare::FolderEntry>& entries,
                             FolderResultModel* model,
                             const QString& leftRoot,
                             const QString& rightRoot,
                             const QString& path,
                             QString* error) const;
    void promptExportCascadeHtml(const QVector<foldercompare::FolderEntry>& entries,
                                 FolderResultModel* model,
                                 const QString& leftRoot,
                                 const QString& rightRoot,
                                 bool isBusy,
                                 const std::function<void(bool)>& setRunning);
    void promptExportFolderPatch(const QVector<foldercompare::FolderEntry>& entries,
                                 FolderResultModel* model,
                                 const QString& leftRoot,
                                 const QString& rightRoot,
                                 bool isBusy,
                                 const std::function<void(bool)>& setRunning);

private:
    QVector<foldercompare::FolderEntry> filteredEntries(
        const QVector<foldercompare::FolderEntry>& entries,
        FolderResultModel* model) const;

    FolderSessionWidgets ui_;
    comparetask::AsyncTaskHost* snapshotTaskHost_ = nullptr;
    QVector<foldercompare::AlignmentOverrideRule> alignmentOverrides_;
    FolderAdvancedFilterConfig advancedFilter_;
    std::shared_ptr<foldercompare::FolderScanCache> scanCache_;
};

#endif // BFC_FOLDERSESSIONCODEC_H
