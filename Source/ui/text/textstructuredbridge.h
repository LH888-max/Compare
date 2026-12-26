#ifndef TEXTSTRUCTUREDBRIDGE_H
#define TEXTSTRUCTUREDBRIDGE_H

#include "textcomparer.h"
#include "texteditfile.h"

#include <QString>

class QAction;
class QLabel;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QWidget;
class StructuredTreePanel;

class TextStructuredBridge {
public:
    void setPanel(StructuredTreePanel* panel, QStackedWidget* viewStack);
    StructuredTreePanel* panel() const { return panel_; }

    bool isTreeMode() const { return treeMode_; }
    bool isTreeActive() const { return treeMode_ && panel_ != nullptr; }
    bool hasDirtySide() const;
    bool hasDirtySide(bool rightSide) const;
    bool hadSavedChanges() const { return saved_; }
    textcompare::StructuredFormat activeFormat() const { return activeFormat_; }
    bool hasNormalizedTexts() const { return !normalizedLeft_.isEmpty() || !normalizedRight_.isEmpty(); }
    void applyThemePalette();
    void clear();
    void stepDiff(int delta);

    void preprocessPair(const QString& leftPath,
                        const QString& rightPath,
                        textcompare::StructuredFormat requestedFormat,
                        QString* leftTextInOut,
                        QString* rightTextInOut);
    void applyPreprocessed(textcompare::StructuredFormat activeFormat,
                           const QString& normalizedLeft,
                           const QString& normalizedRight);

    void updateUi(QLabel* badgeLabel,
                  QPushButton* exportBtn,
                  QAction* exportAct,
                  bool comparisonRunning) const;

    bool reloadTree(QWidget* owner,
                    const QString& leftRaw,
                    const QString& rightRaw,
                    textcompare::StructuredFormat reqFmt,
                    const QString& leftPath,
                    const QString& rightPath,
                    QString* statusOut);

    bool saveTreeSide(QWidget* owner,
                      bool rightSide,
                      textedit::TextDocumentSnapshot* snapshot,
                      QString* inputPathInOut,
                      QString* comparedPathInOut,
                      QString* statusOut);

    bool exportNormalizedFiles(const QString& leftOutPath,
                               const QString& rightOutPath,
                               QString* error) const;
    void promptExportNormalized(QWidget* owner,
                                const QString& comparedLeftPath,
                                QString* statusOut) const;

    bool beginExitTreeMode(QWidget* owner,
                           QToolButton* toggleBtn,
                           QAction* toggleAct,
                           const std::function<bool(bool)>& saveSideFn,
                           const std::function<void()>& onDirtyChanged);
    bool setTreeMode(bool enabled,
                     QToolButton* toggleBtn,
                     QAction* toggleAct,
                     bool* outShouldRecompare);

private:
    StructuredTreePanel* panel_ = nullptr;
    QStackedWidget* viewStack_ = nullptr;
    textcompare::StructuredFormat activeFormat_ = textcompare::StructuredFormat::None;
    QString normalizedLeft_;
    QString normalizedRight_;
    bool treeMode_ = false;
    bool saved_ = false;
};

#endif // TEXTSTRUCTUREDBRIDGE_H
