#ifndef BFC_FOLDERTREECONTROLLER_H
#define BFC_FOLDERTREECONTROLLER_H

#include "foldercomparer.h"

#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <optional>

class FolderBreadcrumbBar;
class FolderResultModel;
class FolderStatusSpine;
class FolderSyncPanel;
class PairedResultView;
class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTableView;
class QToolButton;

struct FolderTreeFileItem {
    QString relPath;
    QString leftPath;
    QString rightPath;
    foldercompare::EntryStatus status = foldercompare::Equal;
    bool valid() const { return !leftPath.isEmpty() || !rightPath.isEmpty(); }
};

struct FolderTreeWidgets {
    PairedResultView* pairedResults = nullptr;
    QTableView* table = nullptr;
    QComboBox* filterCombo = nullptr;
    FolderBreadcrumbBar* breadcrumbBar = nullptr;
    FolderStatusSpine* statusSpine = nullptr;
    QLabel* statusLabel = nullptr;
    QPlainTextEdit* logView = nullptr;
    QLineEdit* excludeEdit = nullptr;
    FolderSyncPanel* syncPanel = nullptr;
    QAction* filterActions[8] = {};
    QToolButton* activeFilterBadge = nullptr;
};

class FolderTreeController : public QObject {
    Q_OBJECT

public:
    explicit FolderTreeController(QObject* parent = nullptr);

    void attachWidgets(const FolderTreeWidgets& widgets);

    QVector<foldercompare::FolderEntry>& entries() { return entries_; }
    const QVector<foldercompare::FolderEntry>& entries() const { return entries_; }
    FolderResultModel* model() const { return model_; }

    QVector<int> indicesUnderDir(const QString& dirRel) const;
    QVector<int> selectedIndices() const;

    FolderTreeFileItem findFile(const QString& leftPath, const QString& rightPath) const;
    FolderTreeFileItem findByRel(const QString& relPath) const;
    FolderTreeFileItem stepDiffFile(const QString& currentRel, int dir) const;
    bool selectRel(const QString& relPath);
    void diffPos(const QString& currentRel, int* pos, int* total) const;

    int selectNewer(bool rightSide, qint64 tolMs, bool ignoreDst);
    int selectOrphans(bool rightSide);
    int selectDifferences();
    int selectAllNewer(qint64 tolMs, bool ignoreDst);
    int selectAllOrphans();

    void applyFilter(int index);
    void refreshTable();
    bool applyQuickExclude(const QString& pattern,
                           bool isBusy,
                           const std::function<foldercompare::FolderCompareOptions()>& buildOptions,
                           const std::function<void()>& updateSyncPreviewCb);

    void updateBreadcrumbBar(const QString& leftRoot, const QString& rightRoot);
    std::optional<QPair<QString, QString>> resolveSubfolderBase(
        const QString& dirRel,
        const QString& leftRoot,
        const QString& rightRoot,
        bool isBusy);
    std::optional<QPair<QString, QString>> resolveBaseLevel(int levelIndex, bool isBusy);
    std::optional<QPair<QString, QString>> resolveParentBase(
        const QString& leftRoot,
        const QString& rightRoot,
        bool isBusy);

    void installCrossSideDragDrop(QWidget* dragTokenOwner,
                                  const std::function<bool()>& isBusyFn,
                                  const std::function<void(int, int, bool)>& onDropFn);

signals:
    void copyButtonsUpdateRequested();

private:
    FolderTreeWidgets ui_;
    QVector<foldercompare::FolderEntry> entries_;
    FolderResultModel* model_ = nullptr;
    QObject* dragDropFilter_ = nullptr;
    QString baseAnchorLeft_;
    QString baseAnchorRight_;
    QStringList baseSubSegments_;
};

#endif // BFC_FOLDERTREECONTROLLER_H
