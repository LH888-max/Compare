#ifndef BFC_TEXTDIFFRIBBON_H
#define BFC_TEXTDIFFRIBBON_H

#include "textmerger.h"

#include <QColor>
#include <QPointF>
#include <QVector>
#include <QWidget>
#include <functional>

class MergeCodeEdit;
class QEvent;
class QMouseEvent;
class QPaintEvent;
class QPainter;
class QResizeEvent;

namespace textdiffribbon {

// Single source of truth for smooth Apple-styled 18px gutter Bezier diff ribbons.
void paintBezierRibbon(QPainter& painter,
                       qreal xLeft,
                       qreal xRight,
                       qreal topA,
                       qreal bottomA,
                       qreal topB,
                       qreal bottomB,
                       const QColor& baseColor,
                       bool current,
                       bool hovered,
                       bool dark);

} // namespace textdiffribbon

class MergeDiffGutter : public QWidget {
    Q_OBJECT

public:
    struct Section {
        int firstA = 0;
        int lastA = -1;
        int firstB = 0;
        int lastB = -1;
        int sectionIndex = -1;
        textmerge::SectionSource source = textmerge::SectionSource::Common;
    };

    MergeDiffGutter(MergeCodeEdit* leftPane,
                    MergeCodeEdit* rightPane,
                    bool rightGutter,
                    QWidget* parent = nullptr);

    void setSelectHandler(const std::function<void(int)>& handler);
    void setResetSplitHandler(const std::function<void()>& handler);
    void setSections(const QVector<textmerge::TextMergeSection>& sections, bool hasBase);
    void setCurrentSection(int sectionIndex);
    void setHoveredSection(int index);
    void refreshLayout();
    int sectionCount() const { return sections_.size(); }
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

    MergeCodeEdit* leftPane_ = nullptr;
    MergeCodeEdit* rightPane_ = nullptr;
    bool rightGutter_ = false;
    QVector<Section> sections_;
    std::function<void(int)> selectHandler_;
    std::function<void()> resetSplitHandler_;
    int currentSection_ = -1;
    int hoveredSection_ = -1;
};

#endif // BFC_TEXTDIFFRIBBON_H
