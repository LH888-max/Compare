#ifndef BFC_FOLDERQUICKPREVIEWPANE_H
#define BFC_FOLDERQUICKPREVIEWPANE_H

#include "foldercomparer.h"

#include <QSet>
#include <QString>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QTimer;
class QToolButton;

namespace comparetask {
class AsyncTaskHost;
}

class FolderQuickPreviewPane final : public QWidget {
    Q_OBJECT

public:
    explicit FolderQuickPreviewPane(QWidget* parent = nullptr);
    ~FolderQuickPreviewPane() override;

    bool isExpanded() const;
    void setExpanded(bool expanded);

    void previewEntry(const foldercompare::FolderEntry& entry,
                      const foldercompare::FolderCompareOptions& options,
                      bool immediate = false);
    void previewDirectory(const QString& dirRel,
                          const foldercompare::DirectorySummary& summary);
    void clearPreview(const QString& hint = QString());
    void applyTheme();

signals:
    void openFullRequested();
    void closeRequested();

private:
    struct PendingRequest {
        foldercompare::FolderEntry entry;
        foldercompare::FolderCompareOptions options;
        bool valid = false;
    };

    void runPendingPreview();
    void applyHighlights(QPlainTextEdit* edit, const QSet<int>& diffLines, bool leftSide);

    QLabel* titleLabel_ = nullptr;
    QLabel* badgeLabel_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QPushButton* openFullButton_ = nullptr;
    QToolButton* closeButton_ = nullptr;
    QSplitter* viewSplitter_ = nullptr;
    QPlainTextEdit* leftEdit_ = nullptr;
    QPlainTextEdit* rightEdit_ = nullptr;
    QTimer* debounceTimer_ = nullptr;
    comparetask::AsyncTaskHost* taskHost_ = nullptr;
    PendingRequest pending_;
    QSet<int> lastLeftDiffLines_;
    QSet<int> lastRightDiffLines_;
    quint64 generation_ = 0;
    bool expanded_ = false;
    bool syncingScroll_ = false;
};

#endif // BFC_FOLDERQUICKPREVIEWPANE_H
