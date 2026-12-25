#ifndef FOLDERFILTERBAR_H
#define FOLDERFILTERBAR_H

#include <QString>
#include <QStringList>
#include <QWidget>

class QComboBox;
class QLineEdit;
class QToolButton;

class FolderFilterBar : public QWidget {
    Q_OBJECT

public:
    explicit FolderFilterBar(QWidget* parent = nullptr);

    QLineEdit* lineEdit() const;
    QString text() const;
    void setText(const QString& pattern);
    void setControlsEnabled(bool enabled);
    QStringList history() const;
    void recordHistory(const QString& pattern);

signals:
    void filterTextChanged(const QString& pattern);
    void excludePresetRequested(const QString& excludePattern);
    void includePresetRequested(const QString& includePattern);
    void clearRulesRequested();
    void advancedFilterRequested();
    void selectDifferencesRequested();
    void selectAllNewerRequested();
    void selectAllOrphansRequested();

private:
    void loadHistory();
    void saveHistory(const QStringList& entries);

    QComboBox* combo_ = nullptr;
    QToolButton* presetButton_ = nullptr;
};

#endif // FOLDERFILTERBAR_H
