#ifndef BFC_JSONL_TABLE_ADAPTER_H
#define BFC_JSONL_TABLE_ADAPTER_H

#include <QString>

#include <functional>

namespace jsonlcompare {

using CancelCallback = std::function<bool()>;

bool isJsonlPath(const QString& path);

bool convertToTsv(const QString& jsonlPath,
                  const QString& tsvPath,
                  QString* error = nullptr,
                  CancelCallback shouldCancel = CancelCallback());

} // namespace jsonlcompare

#endif // BFC_JSONL_TABLE_ADAPTER_H
