#ifndef TABLEADAPTER_H
#define TABLEADAPTER_H

#include "tablecomparer.h"
#include "taskframework.h"

namespace comparetask {

class TableCompareAdapter final : public CompareAdapter {
public:
    Kind kind() const override;
    bool open(const QString &left, const QString &right, QString *error = nullptr) override;
    bool run(TaskContext &context) override;
    tablecompare::TableCompareResult compare(TaskContext &context,
        const tablecompare::TableCompareOptions &options,
        tablecompare::ProgressCallback progress = {}) const;
    tablecompare::TableCompareResult compare(const tablecompare::CancelCallback &shouldCancel,
        const tablecompare::TableCompareOptions &options,
        tablecompare::ProgressCallback progress = {}) const;

private:
    QString left_;
    QString right_;
};

} // namespace comparetask

#endif // TABLEADAPTER_H
