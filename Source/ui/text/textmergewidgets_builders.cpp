#include "textmergewidgets.h"
#include "i18n.h"
#include "workflowux.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSizePolicy>
#include <QSplitter>
#include <QVBoxLayout>

namespace textmergewidgets {

QWidget* createPathField(const QString& badge,
                         const QString& toolTip,
                         QLineEdit* edit,
                         QPushButton* button,
                         QWidget* parent,
                         QWidget* extraControl)
{
    auto* container = new QFrame(parent);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    auto* label = new QLabel(badge, container);
    label->setToolTip(toolTip);
    label->setAccessibleName(toolTip);
    label->setBuddy(edit);
    label->setProperty("paneHeader", true);
    workflowux::configurePathField(label, edit, button, toolTip + i18n::tr("路径"));
    label->setMinimumWidth(32);
    label->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    label->setAlignment(Qt::AlignCenter);
    edit->setMinimumWidth(0);
    layout->addWidget(label);
    layout->addWidget(edit, 1);
    if (extraControl) layout->addWidget(extraControl);
    layout->addWidget(button);
    return container;
}

QWidget* createSourcePane(const QString& title,
                          QPlainTextEdit* editor,
                          QWidget* parent,
                          QWidget* headerTrailing,
                          QWidget* headerExtra,
                          QWidget* trailingWidget)
{
    auto* pane = new QFrame(parent);
    pane->setProperty("surfacePane", true);
    auto* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (!title.isEmpty() || headerTrailing || headerExtra) {
        auto* headerRow = new QWidget(pane);
        auto* headerLayout = new QHBoxLayout(headerRow);
        headerLayout->setContentsMargins(8, 4, 8, 4);
        headerLayout->setSpacing(8);
        if (!title.isEmpty()) {
            auto* header = new QLabel(title, headerRow);
            header->setProperty("paneHeader", true);
            headerLayout->addWidget(header);
        }
        if (headerExtra) {
            headerExtra->setParent(headerRow);
            headerLayout->addWidget(headerExtra);
        }
        headerLayout->addStretch(1);
        if (headerTrailing) {
            headerTrailing->setParent(headerRow);
            headerLayout->addWidget(headerTrailing, 1);
        }
        layout->addWidget(headerRow);
        auto* divider = new QFrame(pane);
        divider->setProperty("unifiedDivider", true);
        layout->addWidget(divider);
    }
    if (trailingWidget) {
        auto* bodyRow = new QWidget(pane);
        auto* bodyLay = new QHBoxLayout(bodyRow);
        bodyLay->setContentsMargins(0, 0, 0, 0);
        bodyLay->setSpacing(0);
        bodyLay->addWidget(editor, 1);
        trailingWidget->setParent(bodyRow);
        bodyLay->addWidget(trailingWidget, 0);
        layout->addWidget(bodyRow, 1);
    } else {
        layout->addWidget(editor, 1);
    }
    return pane;
}

void updatePathGridStretch(QGridLayout* pathLayout, QSplitter* sourceSplitter)
{
    if (!pathLayout) return;
    int s0 = 1, s1 = 1, s2 = 1;
    if (sourceSplitter && sourceSplitter->sizes().size() == 3) {
        const QList<int> sizes = sourceSplitter->sizes();
        if (sizes.at(0) > 0 && sizes.at(1) > 0 && sizes.at(2) > 0) {
            s0 = sizes.at(0);
            s1 = sizes.at(1);
            s2 = sizes.at(2);
        }
    }
    pathLayout->setColumnStretch(0, s0);
    pathLayout->setColumnStretch(1, s1);
    pathLayout->setColumnStretch(2, s2);
}

} // namespace textmergewidgets

MergeConflictTableModel::MergeConflictTableModel(QObject* parent)
    : QAbstractTableModel(parent)
{
}

void MergeConflictTableModel::setRows(QVector<MergeConflictTableRow> rows)
{
    beginResetModel();
    rows_ = std::move(rows);
    endResetModel();
}

int MergeConflictTableModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

int MergeConflictTableModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 3;
}

QVariant MergeConflictTableModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || role != Qt::DisplayRole) return {};
    const int row = index.row();
    if (row < 0 || row >= rows_.size()) return {};
    const MergeConflictTableRow& item = rows_.at(row);
    switch (index.column()) {
    case 0:
        return QString::number(item.number);
    case 1:
        if (item.baseEndLine < item.baseStartLine) {
            return QString::number(item.baseStartLine);
        }
        return QStringLiteral("%1-%2").arg(item.baseStartLine).arg(item.baseEndLine);
    case 2:
        return i18n::tr("第 %1-%2 行").arg(item.outputStartLine).arg(item.outputEndLine);
    default:
        return {};
    }
}

QVariant MergeConflictTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    switch (section) {
    case 0:
        return i18n::tr("冲突序号");
    case 1:
        return i18n::tr("基准行范围");
    case 2:
        return i18n::tr("结果行范围");
    default:
        return {};
    }
}
