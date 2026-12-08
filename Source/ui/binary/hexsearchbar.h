#ifndef HEXSEARCHBAR_H
#define HEXSEARCHBAR_H

#include <QByteArray>
#include <QFrame>
#include <QString>

class QComboBox;
class QLabel;
class QLineEdit;
class QToolButton;
class QWidget;

class HexSearchBar : public QFrame {
    Q_OBJECT

public:
    explicit HexSearchBar(QWidget* parent = nullptr);

    void open(bool showReplace = false);
    void closeBar();
    void setReplaceVisible(bool visible);
    bool isReplaceVisible() const;

    bool targetLeft() const;
    void setTargetLeft(bool left);
    bool isHexFormat() const;
    QString patternText() const;
    void setPatternText(const QString& text);
    QString replacementText() const;
    void setReplacementText(const QString& text);

    void setStatusMessage(const QString& message, bool isError = false);
    void setBusy(bool busy);
    void setReplaceActionsEnabled(bool hasMatch, bool busy);

    static bool parseHexPattern(const QString& input,
                                QByteArray* pattern,
                                QString* error);
    static bool parseHexSearchPattern(const QString& input,
                                      QByteArray* pattern,
                                      QByteArray* mask,
                                      QString* error);

signals:
    void findRequested(bool backwards);
    void replaceCurrentRequested();
    void replaceAllRequested();
    void closed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QComboBox* targetCombo_ = nullptr;
    QComboBox* formatCombo_ = nullptr;
    QLineEdit* searchEdit_ = nullptr;
    QToolButton* prevButton_ = nullptr;
    QToolButton* nextButton_ = nullptr;
    QToolButton* toggleReplaceButton_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QToolButton* closeButton_ = nullptr;
    QWidget* replaceRow_ = nullptr;
    QLineEdit* replaceEdit_ = nullptr;
    QToolButton* replaceOneButton_ = nullptr;
    QToolButton* replaceAllButton_ = nullptr;
};

#endif // HEXSEARCHBAR_H
