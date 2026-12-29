#ifndef BFC_FOLDERFINDINFILESPANEL_H
#define BFC_FOLDERFINDINFILESPANEL_H

#include "foldercomparer.h"

#include <QAbstractItemModel>
#include <QFrame>
#include <QString>
#include <QVector>
#include <QtGlobal>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QModelIndex;
class QPushButton;
class QToolButton;
class QTreeView;

namespace comparetask {
class AsyncTaskHost;
}

class FolderFindResultModel : public QAbstractItemModel {
    Q_OBJECT

public:
    struct LineMatch {
        quint64 line1Based = 1;
        bool rightSide = false;
        QString linePreview;
    };

    struct FileMatches {
        QString relPath;
        QString leftPath;
        QString rightPath;
        QVector<LineMatch> matches;
    };

    explicit FolderFindResultModel(QObject* parent = nullptr);

    void clear();
    void appendBatch(QVector<FileMatches>&& batch);

    int fileCount() const { return files_.size(); }
    int totalMatchCount() const { return totalMatches_; }
    const FileMatches* fileAt(int fileRow) const;
    const LineMatch* matchAt(int fileRow, int matchRow) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

private:
    QVector<FileMatches> files_;
    int totalMatches_ = 0;
};

class FolderFindInFilesPanel : public QFrame {
    Q_OBJECT

public:
    enum Scope {
        DiffsOnly = 0,
        OrphansOnly = 1,
        DiffsAndOrphans = 2,
        AllFiles = 3
    };

    explicit FolderFindInFilesPanel(QWidget* parent = nullptr);
    ~FolderFindInFilesPanel() override;

    void setEntries(const QVector<foldercompare::FolderEntry>& entries);
    void focusQueryInput();
    void startSearch();
    void stopSearch();
    bool isSearching() const;
    int fileCount() const;
    int totalMatchCount() const;
    Q_INVOKABLE bool activateMatch(int fileRow, int matchRow);

signals:
    void closeRequested();
    void entrySelected(const QString& relPath);
    void matchActivated(const QString& relPath,
                        const QString& leftPath,
                        const QString& rightPath,
                        bool rightSide,
                        quint64 line1Based);

private:
    void setSearchingUi(bool running);
    void onTreeClicked(const QModelIndex& index);
    void onTreeActivated(const QModelIndex& index);

    QLineEdit* queryEdit_ = nullptr;
    QComboBox* scopeCombo_ = nullptr;
    QCheckBox* regexCheck_ = nullptr;
    QCheckBox* caseCheck_ = nullptr;
    QPushButton* startBtn_ = nullptr;
    QPushButton* stopBtn_ = nullptr;
    QToolButton* closeBtn_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QTreeView* treeView_ = nullptr;
    FolderFindResultModel* model_ = nullptr;
    comparetask::AsyncTaskHost* taskHost_ = nullptr;
    QVector<foldercompare::FolderEntry> entries_;
    quint64 generation_ = 0;
};

#endif // BFC_FOLDERFINDINFILESPANEL_H
