#include "texttask.h"

#include <QFileInfo>

namespace texttask {

bool validateRequest(const TextTaskRequest& request, QString* error)
{
    if (request.taskId.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("文本任务标识不能为空。");
        return false;
    }
    if (request.sessionId.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("文本会话标识不能为空。");
        return false;
    }
    if (request.generation == 0) {
        if (error) *error = QStringLiteral("文本任务代数无效。");
        return false;
    }
    const QFileInfo left(request.leftPath);
    const QFileInfo right(request.rightPath);
    if (!left.exists() || !right.exists() || !left.isFile() || !right.isFile()) {
        if (error) *error = QStringLiteral("左右输入必须是存在的普通文本文件。");
        return false;
    }
    return true;
}

} // namespace texttask
