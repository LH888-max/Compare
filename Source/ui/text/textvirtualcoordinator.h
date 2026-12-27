#ifndef BFC_TEXTVIRTUALCOORDINATOR_H
#define BFC_TEXTVIRTUALCOORDINATOR_H

#include "asynctaskhost.h"
#include "atomicdocumentwriter.h"
#include "pagedtextindex.h"
#include "pagedtextpatch.h"
#include "textcomparer.h"

#include <QFont>
#include <QObject>
#include <QString>
#include <QVector>

#include <memory>

class DiffOverviewWidget;
class QLabel;
class QSplitter;
class QWidget;
class TextFindBar;
class VirtualTextPane;

class TextVirtualCoordinator : public QObject {
    Q_OBJECT

public:
    explicit TextVirtualCoordinator(QWidget* parent = nullptr);
    ~TextVirtualCoordinator() override;

    QWidget* containerWidget() const { return container_; }
    VirtualTextPane* leftPane() const { return leftPane_; }
    VirtualTextPane* rightPane() const { return rightPane_; }
    QLabel* bannerLabel() const { return banner_; }

    bool isActive() const { return active_; }
    bool isIndexReady() const { return indexReady_; }
    bool isIndexing() const;
    bool isFinding() const;
    bool isSaving() const;
    bool isLastFocusedRight() const { return lastFocusedRight_; }
    bool isSideDirty(bool rightSide) const;
    bool hasUnsavedChanges() const;
    bool canUndo(bool rightSide) const;
    bool canRedo(bool rightSide) const;
    bool adoptDifferenceSection(int diffRow, bool leftToRight, QString* statusOut = nullptr);
    bool undoSide(bool rightSide, QString* statusOut = nullptr);
    bool redoSide(bool rightSide, QString* statusOut = nullptr);
    bool saveSide(bool rightSide, QString* statusOut = nullptr, QString* errorOut = nullptr);
    void saveSideAsync(bool rightSide);

    void activate(const QString& leftPath,
                  const QString& rightPath,
                  const QString& leftEncodingOverride,
                  const QString& rightEncodingOverride,
                  const QVector<textcompare::TextDifference>* differences,
                  const textcompare::TextCompareOptions& options,
                  int initialDiffRow);
    void deactivate();
    void cancelAndWait();

    void showDifference(int row);
    void scrollToByteOffset(quint64 byteOffset);
    void runStreamingFind(TextFindBar* findBar, bool backwards);
    void cancelStreamingFind();
    void goToLinePrompt(QWidget* parent, QString* statusOut);
    void syncOverviewViewport(DiffOverviewWidget* overview) const;
    void applyFont(const QFont& monoFont);
    void adjustFontSize(int deltaSteps);
    void applyTheme();
    void focusActivePane();

signals:
    void statusMessage(const QString& message);
    void cursorPositionChanged(bool rightSide, quint64 line1, int col1);
    void overviewViewportChanged(quint64 topByteOffset, quint64 visibleBytes);
    void differenceSelected(int row);
    void findRequested();
    void goToLineRequested();
    void openBinaryOffsetsRequested(quint64 leftOffset, quint64 rightOffset);
    void indexReadyChanged(bool ready);
    void dirtyChanged(bool dirty);
    void sideSaved(bool rightSide);
    void saveFailed(bool rightSide, const QString& error);
    void adoptDifferenceRequested(bool leftToRight);
    void saveSideRequested(bool rightSide);

private:
    void syncPeerVerticalScroll(VirtualTextPane* sourcePane, VirtualTextPane* peerPane, quint64 firstLine);
    void emitViewportMetrics();
    void updateBannerSummary();

    QWidget* container_ = nullptr;
    QLabel* banner_ = nullptr;
    QSplitter* splitter_ = nullptr;
    VirtualTextPane* leftPane_ = nullptr;
    VirtualTextPane* rightPane_ = nullptr;

    comparetask::AsyncTaskHost* indexHost_ = nullptr;
    comparetask::AsyncTaskHost* findHost_ = nullptr;
    comparetask::AsyncTaskHost* saveHost_ = nullptr;
    quint64 indexGen_ = 0;
    quint64 findGen_ = 0;
    quint64 saveGen_ = 0;

    bool active_ = false;
    bool indexReady_ = false;
    bool syncingScroll_ = false;
    bool lastFocusedRight_ = false;
    int pendingDiffRow_ = -1;

    QString leftPath_;
    QString rightPath_;
    QString leftEncodingOverride_;
    QString rightEncodingOverride_;
    std::shared_ptr<textwindow::PagedTextPatch> leftPatch_;
    std::shared_ptr<textwindow::PagedTextPatch> rightPatch_;
    const QVector<textcompare::TextDifference>* differences_ = nullptr;
    textcompare::TextCompareOptions options_;
};

#endif // BFC_TEXTVIRTUALCOORDINATOR_H
