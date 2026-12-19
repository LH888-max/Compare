#ifndef TABLEHELPERS_H
#define TABLEHELPERS_H

#include <QString>

class PairedResultView;
class TableGridView;

namespace tableui {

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
