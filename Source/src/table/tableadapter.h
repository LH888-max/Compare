#ifndef TABLEADAPTER_H
#define TABLEADAPTER_H

#include "tablecomparer.h"

namespace tableadapter {

class TableFileComparer final {
public:
    bool open(const QString &left, const QString &right, QString *error = nullptr);
    tablecompare::TableCompareResult compare(const tablecompare::CancelCallback &shouldCancel,
        const tablecompare::TableCompareOptions &options,
        tablecompare::ProgressCallback progress = {}) const;

private:
    QString left_;
    QString right_;
};

} // namespace tableadapter

#endif // TABLEADAPTER_H
