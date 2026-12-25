#ifndef BFC_PATHHISTORY_H
#define BFC_PATHHISTORY_H

#include <QString>
#include <QStringList>

class QLineEdit;

namespace pathhistory {

void install(QLineEdit* edit, const QString& bucket = QString());
void recordForEdit(QLineEdit* edit, const QString& path = QString());
void record(const QString& bucket, const QString& path);
QStringList recent(const QString& bucket);

} // namespace pathhistory

#endif // BFC_PATHHISTORY_H
