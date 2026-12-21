#ifndef TABLEHELPERS_H
#define TABLEHELPERS_H

#include <QIcon>
#include <QString>
#include "tablecomparer.h"

class PairedResultView;
class QTabBar;
class TableGridView;

namespace tableui {

QString sourceInfo(const QString& leftPath,
                   const QString& rightPath,
                   const tablecompare::TableCompareOptions& options,
                   const tablecompare::TableCompareResult& result);

QString editHintText(const QString& leftPath,
                     const QString& rightPath,
                     bool leftEditable,
                     bool rightEditable,
                     bool fixedWidth);

QIcon sheetTabStatusIcon(bool hasRun, bool failed, bool differs, bool dark);

int appendSheetTab(QTabBar* tabs,
                   const QString& label,
                   const QString& tip,
                   bool hasRun,
                   bool failed,
                   bool differs,
                   bool dark);

bool detectSmartHasHeader(const QString& leftPath,
                          char delimiter,
                          const QString& leftSheet,
                          int leftHtmlTable);

void syncNavigationBar(TableGridView* gridView,
                       PairedResultView* pairedResults,
                       bool gridMode,
                       quint64 totalDifferencesFound,
                       bool hasResult);

void wireNavigationButtons(QObject* owner,
                           TableGridView* gridView,
                           PairedResultView* pairedResults,
                           const bool* gridModePtr);

} // namespace tableui

#endif // TABLEHELPERS_H
