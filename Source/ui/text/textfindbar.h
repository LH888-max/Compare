#ifndef TEXTFINDBAR_H
#define TEXTFINDBAR_H

#include <QFrame>
#include <QPair>
#include <QRegularExpressionMatch>
#include <QString>
#include <QVector>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QWidget;

class TextFindBar : public QFrame {
    Q_OBJECT

public:
    enum class Scope {
        ActivePane = 0,
        BothPanes = 1,
        LeftOnly = 2,
        RightOnly = 3
    };

    explicit TextFindBar(QWidget* parent = nullptr);

    void open(bool withReplace = false);
    void closeBar();

    QString needle() const;
    void setNeedle(const QString& text);
    QString replacement() const;
    bool caseSensitive() const;
    bool wholeWord() const;
    bool useRegex() const;
    bool diffLinesOnly() const;
    void setDiffLinesOnly(bool enabled);
    void setDiffLinesOnlyVisible(bool visible);
    Scope scope() const;
    void setScope(Scope scope);
    void setCustomScopes(const QVector<QPair<QString, int>>& scopes, int defaultId);
    int scopeId() const;

    void setStatusText(const QString& text);
    void clearStatus();

    static QString expandRegexReplacement(const QString& tpl, const QRegularExpressionMatch& match);

signals:
    void findRequested(bool backwards);
    void replaceRequested(bool replaceAll);
    void criteriaChanged();
    void closed();

protected:
    void keyPressEvent(QKeyEvent* event) override;

private:
    QLineEdit* findEdit_;
    QToolButton* prevButton_;
    QToolButton* nextButton_;
    QComboBox* scopeCombo_;
    QToolButton* caseCheck_;
    QToolButton* wholeWordCheck_;
    QToolButton* regexCheck_;
    QToolButton* diffOnlyCheck_;
    QLabel* statusLabel_;
    QToolButton* closeButton_;
    QWidget* replaceRow_;
    QLineEdit* replaceEdit_;
    QPushButton* replaceOneButton_;
    QPushButton* replaceAllButton_;
};

#endif // TEXTFINDBAR_H
