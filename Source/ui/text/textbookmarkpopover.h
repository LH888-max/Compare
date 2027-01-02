#ifndef BFC_TEXTBOOKMARKPOPOVER_H
#define BFC_TEXTBOOKMARKPOPOVER_H

#include <QFrame>
#include <QMap>
#include <QString>
#include <QVector>
#include <functional>

class QLabel;
class QListWidget;
class QPushButton;
class TextPreviewEdit;

class TextBookmarkPopover final : public QFrame {
    Q_OBJECT

public:
    struct BookmarkEntry {
        int number = 0;
        quint64 line1Based = 0;
        QString leftSnippet;
        QString rightSnippet;
    };

    explicit TextBookmarkPopover(QWidget* parent = nullptr);

    void setEntries(const QVector<BookmarkEntry>& entries, bool canToggleCurrentLine);
    void showAnchoredTo(QWidget* anchor);
    int entryCount() const;

    static void showForPage(QWidget* owner,
                            QWidget* anchor,
                            const QMap<int, quint64>& bookmarks,
                            TextPreviewEdit* leftPreview,
                            TextPreviewEdit* rightPreview,
                            bool canToggleCurrent,
                            const std::function<void(int)>& onJump,
                            const std::function<void()>& onToggleCurrent,
                            const std::function<void(int)>& onRemove,
                            const std::function<void()>& onClearAll);

signals:
    void jumpRequested(int bookmarkNumber);
    void removeRequested(int bookmarkNumber);
    void toggleCurrentRequested();
    void clearAllRequested();

private:
    QLabel* titleLabel_ = nullptr;
    QListWidget* listWidget_ = nullptr;
    QPushButton* toggleCurrentButton_ = nullptr;
    QPushButton* clearAllButton_ = nullptr;
};

#endif // BFC_TEXTBOOKMARKPOPOVER_H
