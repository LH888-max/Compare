#ifndef BFC_HELPNAVIGATION_H
#define BFC_HELPNAVIGATION_H

#include <QModelIndex>
#include <QSortFilterProxyModel>
#include <QString>
#include <QStyledItemDelegate>

namespace helpnav {

constexpr int kTopicIdRole = Qt::UserRole + 1;
constexpr int kSearchCorpusRole = Qt::UserRole + 2;
constexpr int kIconIdRole = Qt::UserRole + 3;

class HelpNavItemDelegate final : public QStyledItemDelegate {
public:
    explicit HelpNavItemDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

protected:
    void initStyleOption(QStyleOptionViewItem* option,
                         const QModelIndex& index) const override;
    bool helpEvent(QHelpEvent* event,
                   QAbstractItemView* view,
                   const QStyleOptionViewItem& option,
                   const QModelIndex& index) override;
};

class TopicFilterProxyModel final : public QSortFilterProxyModel {
public:
    explicit TopicFilterProxyModel(QObject* parent = nullptr);

    void setQuery(const QString& query);
    int visibleTopicCount() const;
    QModelIndex findTopicProxyIndex(const QString& topicId) const;
    QModelIndex firstVisibleTopicIndex() const;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
    QString query_;
};

} // namespace helpnav

#endif // BFC_HELPNAVIGATION_H
