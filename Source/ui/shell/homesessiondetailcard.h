#ifndef HOMESESSIONDETAILCARD_H
#define HOMESESSIONDETAILCARD_H

#include <QFrame>
#include <QString>
#include <QVariantMap>

class QLabel;
class QLineEdit;
class QPushButton;
class QWidget;

class HomeSessionDetailCard final : public QFrame {
    Q_OBJECT

public:
    explicit HomeSessionDetailCard(QWidget* parent = nullptr);

    void setSelection(const QString& group,
                      int index,
                      const QVariantMap& entry,
                      bool hasSelection);
    void applyTheme();

signals:
    void openRequested(const QString& group, int sourceIndex);
    void editRequested(const QString& group, int sourceIndex);
    void renameRequested(int sourceIndex, const QString& newTitle);
    void lockRequested(int sourceIndex, bool locked);
    void inheritRulesToggled(int sourceIndex, bool inherit);
    void deleteRequested(int sourceIndex);

private:
    QString selectedGroup_;
    int selectedIndex_ = -1;
    QVariantMap entry_;
    bool hasSelection_ = false;

    QLabel* titleLabel_ = nullptr;
    QLabel* typeBadge_ = nullptr;
    QLabel* folderRuleBadge_ = nullptr;
    QLabel* emptyTypeLabel_ = nullptr;
    QWidget* pathsContainer_ = nullptr;
    QLabel* leftPathLabel_ = nullptr;
    QLabel* rightPathLabel_ = nullptr;
    QPushButton* openBtn_ = nullptr;
    QPushButton* editBtn_ = nullptr;

    QWidget* savedActionsRow_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QPushButton* renameBtn_ = nullptr;
    QPushButton* lockBtn_ = nullptr;
    QPushButton* inheritBtn_ = nullptr;
    QPushButton* deleteBtn_ = nullptr;
};

#endif // HOMESESSIONDETAILCARD_H
