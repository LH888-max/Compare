#ifndef BFC_SCRIPTENGINE_REPORTS_H
#define BFC_SCRIPTENGINE_REPORTS_H

#include "scriptengine.h"
#include "textcomparer.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace scriptengine {
namespace detail {

int executeTextReport(const QStringList& tokens,
                      int lineNo,
                      const textcompare::TextCompareOptions& textOpts,
                      bool dryRun,
                      QStringList* logs,
                      ScriptResult* result);

int executeTableReport(const QStringList& tokens,
                       int lineNo,
                       bool dryRun,
                       QStringList* logs,
                       ScriptResult* result);

int executeHexReport(const QStringList& tokens,
                     int lineNo,
                     bool dryRun,
                     QStringList* logs,
                     ScriptResult* result);

int executePictureReport(const QStringList& tokens,
                         int lineNo,
                         bool dryRun,
                         QStringList* logs,
                         ScriptResult* result);

} // namespace detail
} // namespace scriptengine

#endif // BFC_SCRIPTENGINE_REPORTS_H
