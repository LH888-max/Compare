#include "archivesessionstate.h"

QJsonObject ArchiveSessionState::toJson() const
{
    return {
        {QStringLiteral("archiveLeftPath"), leftPath},
        {QStringLiteral("archiveRightPath"), rightPath},
        {QStringLiteral("archiveCompareTimestamps"), compareTimestamps}
    };
}

ArchiveSessionState ArchiveSessionState::fromJson(const QJsonObject& state)
{
    ArchiveSessionState s;
    s.leftPath = state.value(QStringLiteral("archiveLeftPath")).toString();
    s.rightPath = state.value(QStringLiteral("archiveRightPath")).toString();
    s.compareTimestamps = state.value(QStringLiteral("archiveCompareTimestamps")).toBool(false);
    return s;
}
