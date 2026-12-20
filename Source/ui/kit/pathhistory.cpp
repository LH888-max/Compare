#include "pathhistory.h"
#include "apptheme.h"
#include "settingsstore.h"

#include <QAction>
#include <QCompleter>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QSettings>
#include <QStringListModel>

namespace {

constexpr int kMaxHistoryItems = 12;

QString bucketKey(const QString& bucket)
{
    const QString cleaned = bucket.trimmed().isEmpty() ? QStringLiteral("global") : bucket.trimmed();
    return QStringLiteral("pathHistory/%1").arg(cleaned);
}

QStringList loadBucket(const QString& bucket)
{
    const QSettings s = settingsstore::open();
    QStringList items = s.value(bucketKey(bucket)).toStringList();
    items.removeAll(QString());
    if (items.size() > kMaxHistoryItems) items = items.mid(0, kMaxHistoryItems);
    return items;
}

void saveBucket(const QString& bucket, const QStringList& items)
{
    QSettings s = settingsstore::open();
    s.setValue(bucketKey(bucket), items);
    s.sync();
}

} // namespace

namespace pathhistory {

QStringList recent(const QString& bucket)
{
    return loadBucket(bucket);
}

void record(const QString& bucket, const QString& path)
{
    const QString trimmed = QDir::toNativeSeparators(path.trimmed());
    if (trimmed.isEmpty() || !QFileInfo::exists(trimmed)) return;
    QStringList items = loadBucket(bucket);
    for (int i = items.size() - 1; i >= 0; --i) {
        if (items.at(i).compare(trimmed, Qt::CaseInsensitive) == 0) {
            items.removeAt(i);
        }
    }
    items.prepend(trimmed);
    if (items.size() > kMaxHistoryItems) items = items.mid(0, kMaxHistoryItems);
    saveBucket(bucket, items);
}

void install(QLineEdit* edit, const QString& bucket)
{
    if (!edit || edit->property("bfcPathHistoryInstalled").toBool()) return;
    edit->setProperty("bfcPathHistoryInstalled", true);
    const QString key = bucket.trimmed().isEmpty()
        ? (edit->objectName().isEmpty() ? QStringLiteral("global") : edit->objectName())
        : bucket.trimmed();

    auto* model = new QStringListModel(loadBucket(key), edit);
    auto* completer = new QCompleter(model, edit);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    edit->setCompleter(completer);

    QAction* dropAction = edit->addAction(
        apptheme::icon(apptheme::IconId::Sessions), QLineEdit::TrailingPosition);
    dropAction->setObjectName(QStringLiteral("pathHistoryAction"));
    dropAction->setToolTip(QString::fromUtf8("最近路径历史"));
    dropAction->setVisible(true);

    QPointer<QLineEdit> safeEdit(edit);
    QPointer<QStringListModel> safeModel(model);
    QPointer<QAction> safeAction(dropAction);

    const auto refreshModel = [key, safeModel, safeAction]() {
        if (!safeModel) return;
        const QStringList items = loadBucket(key);
        safeModel->setStringList(items);
        if (safeAction) safeAction->setVisible(true);
    };

    QObject::connect(edit, &QLineEdit::editingFinished, edit, [key, safeEdit, refreshModel]() {
        if (!safeEdit) return;
        const QString txt = safeEdit->text().trimmed();
        if (!txt.isEmpty() && QFileInfo::exists(txt)) {
            record(key, txt);
            refreshModel();
        }
    });

    QObject::connect(dropAction, &QAction::triggered, edit, [key, safeEdit, refreshModel]() {
        if (!safeEdit) return;
        const QStringList items = loadBucket(key);
        QMenu menu(safeEdit);
        if (items.isEmpty()) {
            QAction* emptyAct = menu.addAction(QString::fromUtf8("暂无最近路径记录"));
            emptyAct->setEnabled(false);
        } else {
            for (const QString& path : items) {
                QAction* act = menu.addAction(path);
                QObject::connect(act, &QAction::triggered, safeEdit, [safeEdit, path]() {
                    if (!safeEdit) return;
                    safeEdit->setText(path);
                    emit safeEdit->returnPressed();
                });
            }
            menu.addSeparator();
            QAction* clearAct = menu.addAction(QString::fromUtf8("清空此栏历史"));
            QObject::connect(clearAct, &QAction::triggered, safeEdit, [key, refreshModel]() {
                saveBucket(key, {});
                refreshModel();
            });
        }
        menu.exec(safeEdit->mapToGlobal(QPoint(0, safeEdit->height())));
    });
}

} // namespace pathhistory
