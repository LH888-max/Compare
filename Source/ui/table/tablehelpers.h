#ifndef TABLEHELPERS_H
#define TABLEHELPERS_H

#include <QString>
#include "tablecomparer.h"

class PairedResultView;
class TableGridView;

namespace tableui {

QString sourceInfo(const QString& leftPath,
                   const QString& rightPath,
                   const tablecompare::TableCompareOptions& options,
                   const tablecompare::TableCompareResult& result);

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
