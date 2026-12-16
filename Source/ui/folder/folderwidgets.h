#ifndef FOLDERWIDGETS_H
#define FOLDERWIDGETS_H

#include <QStringList>
#include <QWidget>

#include <functional>

class PairedResultView;
class QHBoxLayout;
class QPushButton;
class QToolButton;

class FolderStatusSpine : public QWidget {
    Q_OBJECT

public:
    enum SpineKind {
        Equal = 0,
        Different = 1,
        LeftToRight = 2,
        RightToLeft = 3,
        ErrorOrDelete = 4
    };

    using ContextMenuCallback = std::function<void(int row, const QPoint& globalPos)>;

    explicit FolderStatusSpine(PairedResultView* paired, QWidget* parent = nullptr);

    void bindModel();
    void setContextMenuCallback(ContextMenuCallback cb);
    Q_INVOKABLE QString symbolAtRow(int row) const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    bool event(QEvent* event) override;

private:
    int headerHeight() const;
    int rowAtY(int y) const;

    PairedResultView* paired_ = nullptr;
    ContextMenuCallback contextMenuCallback_;
    int hoveredRow_ = -1;
};

class FolderBreadcrumbBar : public QWidget {
    Q_OBJECT

public:
    explicit FolderBreadcrumbBar(QWidget* parent = nullptr);

    void setPathTrail(const QString& rootLabel,
                      const QStringList& relativeSegments,
                      bool canGoUp);
    Q_INVOKABLE QStringList segments() const { return segments_; }
    QToolButton* upButton() const { return upButton_; }

signals:
    void upRequested();
    void levelSelected(int levelIndex);

private:
    QToolButton* upButton_ = nullptr;
    QHBoxLayout* trailLayout_ = nullptr;
    QWidget* trailHost_ = nullptr;
    QStringList segments_;
};

#endif // FOLDERWIDGETS_H
