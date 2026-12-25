#ifndef TEXTTASK_H
#define TEXTTASK_H

#include "asynctaskhost.h"
#include "textcomparer.h"

#include <QMetaType>
#include <QPair>
#include <QString>
#include <QVector>

#include <atomic>
#include <functional>

namespace texttask {

enum class TextInputOrigin {
    Unknown,
    DirectPage,
    FileDrop
};

enum class TextSessionOrigin {
    Live,
    SavedSession,
    WorkspaceRestore
};

struct TextTaskRequest {
    QString taskId;
    QString sessionId;
    quint64 generation = 0;
    QString leftPath;
    QString rightPath;
    textcompare::TextCompareOptions options;
};

struct TextTaskResult {
    QString taskId;
    QString sessionId;
    quint64 generation = 0;
    comparetask::TaskSummary taskSummary;
    textcompare::TextCompareResult comparison;
};

struct TextSessionState {
    QString leftPath;
    QString rightPath;
    textcompare::TextCompareOptions options;
    QVector<QPair<int, quint64> > bookmarks;
    bool dirty = false;
    quint64 generation = 0;
    TextInputOrigin leftInputOrigin = TextInputOrigin::Unknown;
    TextInputOrigin rightInputOrigin = TextInputOrigin::Unknown;
    TextSessionOrigin sessionOrigin = TextSessionOrigin::Live;
};

bool validateRequest(const TextTaskRequest& request, QString* error = nullptr);

using StateCallback = std::function<void(comparetask::TaskState)>;
using ProgressCallback = std::function<void(const textcompare::TextProgress&)>;

TextTaskResult executeTask(const TextTaskRequest& request,
                           const std::atomic_bool& canceled,
                           const StateCallback& onState = {},
                           const ProgressCallback& onProgress = {});

} // namespace texttask

Q_DECLARE_METATYPE(texttask::TextTaskRequest)
Q_DECLARE_METATYPE(texttask::TextTaskResult)
Q_DECLARE_METATYPE(texttask::TextSessionState)
Q_DECLARE_METATYPE(texttask::TextInputOrigin)
Q_DECLARE_METATYPE(texttask::TextSessionOrigin)

#endif // TEXTTASK_H
