#ifndef BFC_TEXTCOMPAREVIEWS_H
#define BFC_TEXTCOMPAREVIEWS_H

#include "textcomparer.h"

#include <QAbstractTableModel>
#include <QIcon>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

#include <functional>

class QLabel;
class QToolButton;
class TextPreviewEdit;

class TextTitle : public QWidget {
public:
    explicit TextTitle(QWidget* parent);

    void setTitle(const QString& title);
    void setIcon(const QIcon& icon);
    void updateMaximizeButton();

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QLabel* iconLabel_;
    QLabel* titleLabel_;
    QToolButton* minimizeButton_;
    QToolButton* maximizeButton_;
    QToolButton* closeButton_;
    QPoint dragOffset_;
    bool dragging_;
};

class TextDiffGutter : public QWidget {
public:
    struct Section {
        int firstA;
        int lastA;
        int firstB;
        int lastB;
        int firstRow;
        int lastRow;
        bool minor;
        bool moved;
    };

    TextDiffGutter(TextPreviewEdit* left, TextPreviewEdit* right, QWidget* parent);

    void setSelectHandler(const std::function<void(int)>& handler);
    void setResetSplitHandler(const std::function<void()>& handler);
    void setHoveredSection(int index);
    void setRows(const QVector<textcompare::TextDifference>& differences,
                 const QVector<int>& blocksA,
                 const QVector<int>& blocksB);
    void setCurrentRow(int row);
    void refreshLayout();
    int visibleSectionCount() const;
    int sectionIndexAtPoint(const QPointF& pos) const;

protected:
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    struct ViewportCtx {
        int visFirstA = 0;
        int visLastA = -1;
        int visFirstB = 0;
        int visLastB = -1;
        int vpHA = 1;
        int vpHB = 1;
        int offA = 0;
        int offB = 0;
    };

    bool buildViewportCtx(ViewportCtx* ctx) const;
    bool sectionSpan(int index, const ViewportCtx& ctx,
                     int* topA, int* bottomA, int* topB, int* bottomB) const;
    int sectionAtPoint(const QPointF& pos) const;

    TextPreviewEdit* left_;
    TextPreviewEdit* right_;
    QVector<int> blocksA_;
    QVector<int> blocksB_;
    QVector<Section> sections_;
    std::function<void(int)> selectHandler_;
    std::function<void()> resetSplitHandler_;
    int currentRow_;
    int hoveredSection_;
};

class TextResultModel : public QAbstractTableModel {
public:
    TextResultModel(QVector<textcompare::TextDifference>* differences, QObject* parent);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    void setRows(const QVector<textcompare::TextDifference>& rows);

private:
    QVector<textcompare::TextDifference>* differences_;
};

#endif // BFC_TEXTCOMPAREVIEWS_H
