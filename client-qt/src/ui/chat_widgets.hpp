#pragma once

#include "models.hpp"

#include <QFrame>
#include <QHash>
#include <QImage>
#include <QListView>
#include <QTextEdit>
#include <QVector>
#include <QWidget>

class QGridLayout;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QSplitter;
class QStackedWidget;
class QToolButton;

namespace lanwechat::ui {

struct StagedItem {
    bool isImage = false;
    QString path;
    QImage image;
    QString name;
    qint64 size = 0;
};

class ChatTitleBar : public QWidget {
    Q_OBJECT
public:
    explicit ChatTitleBar(QWidget* parent = nullptr);
    void setConversation(const QString& title, const QString& subtitle, bool group);
    void setConnectionState(const QString& state);
    void setBackVisible(bool visible);

signals:
    void searchClicked();
    void moreClicked();
    void titleClicked();
    void backClicked();

private:
    QLabel* title_;
    QLabel* subtitle_;
    QToolButton* search_;
    QToolButton* more_;
    QToolButton* back_;
    bool group_ = false;
};

class EmojiPanel : public QFrame {
    Q_OBJECT
public:
    explicit EmojiPanel(QWidget* parent = nullptr);
    void popupAt(QWidget* anchor);

signals:
    void emojiPicked(const QString& emoji);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    void pickEmoji(const QString& emoji);
    void rebuildRecent();
    void applyTheme();

    QScrollArea* scroll_ = nullptr;
    QWidget* content_ = nullptr;
    QGridLayout* recentGrid_ = nullptr;
    QLabel* recentLabel_ = nullptr;
    QLabel* allLabel_ = nullptr;
    QWidget* bottomBar_ = nullptr;
    QVector<QWidget*> sectionAnchors_;
    QVector<QToolButton*> categoryTabs_;
    QVector<QToolButton*> emojiButtons_;
    static QStringList recentEmojis_;
};

class ChatInputEdit : public QTextEdit {
    Q_OBJECT
public:
    explicit ChatInputEdit(QWidget* parent = nullptr);
    void setEnterSends(bool v) { enterSends_ = v; }
    bool enterSends() const { return enterSends_; }

signals:
    void sendRequested();
    void imagePasted(const QImage& image);
    void filesPasted(const QStringList& paths);
    void filesDropped(const QStringList& paths);
    void imageDropped(const QImage& image);
    void typingChanged(bool typing);

protected:
    void keyPressEvent(QKeyEvent* e) override;
    void insertFromMimeData(const QMimeData* source) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;

private:
    bool enterSends_ = true;
};

class ChatInputPanel : public QWidget {
    Q_OBJECT
public:
    explicit ChatInputPanel(QWidget* parent = nullptr);
    void setReply(const QString& uuid, const QString& name, const QString& preview);
    void clearReply();
    QString replyUuid() const { return replyUuid_; }
    void setEnterSends(bool v);
    void setEnabledForChat(bool v);
    void setDraft(const QString& text);
    QString text() const;
    void setText(const QString& text);
    void focusInput();
    void insertEmoji(const QString& emoji);
    void stageFiles(const QStringList& paths);
    void stageImage(const QImage& image, const QString& label = QString());
    QVector<StagedItem> stagedItems() const { return stagedItems_; }
    void setStagedItems(const QVector<StagedItem>& items);
    void clearStagedFiles();

signals:
    void sendText(const QString& text, const QString& replyUuid);
    void sendFiles(const QStringList& paths);
    void sendImage(const QImage& image);
    void pickImageRequested();
    void pickFilesRequested();
    void screenshotRequested();
    void historyRequested();
    void stagedChanged();

private:
    void submit();
    void updateHeight();
    void updateSendButtonState();
    void rebuildStagedTray();
    void positionEmojiPanel();

    QFrame* composerBox_ = nullptr;
    QWidget* replyBanner_;
    QLabel* replyLabel_;
    QToolButton* replyClose_;
    QToolButton* emojiBtn_;
    QToolButton* imageBtn_;
    QToolButton* fileBtn_;
    QToolButton* shotBtn_;
    QToolButton* historyBtn_;
    QLabel* stagedSummary_ = nullptr;
    QToolButton* clearStagedBtn_ = nullptr;
    QScrollArea* stagedScroll_ = nullptr;
    QWidget* stagedContainer_ = nullptr;
    QHBoxLayout* stagedLayout_ = nullptr;
    ChatInputEdit* edit_;
    QPushButton* sendBtn_;
    EmojiPanel* emojiPanel_;
    QVector<StagedItem> stagedItems_;
    QString replyUuid_;
    bool enabled_ = false;
};

class MessageListView : public QListView {
    Q_OBJECT
public:
    explicit MessageListView(QWidget* parent = nullptr);
    void setConversation(const QString& convId, bool group);
    MessageListModel* messages() const { return model_; }
    void scrollToBottom(bool force = false);
    void scrollToMessage(const QString& uuid);
    bool isNearBottom() const;
    void notifyNewMessage();

signals:
    void loadMoreRequested(const QString& convId, qint64 beforeTs);
    void messageAction(const lanwechat::ipc::Message& msg, MsgAction action);
    void contextMenuRequested(const QPoint& globalPos, const QModelIndex& index);
    void filesDropped(const QStringList& paths);
    void imageDropped(const QImage& image);

protected:
    void resizeEvent(QResizeEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    MessageListModel* model_;
    MessageItemDelegate* delegate_;
    QToolButton* scrollBtn_;
    QTimer* highlightTimer_ = nullptr;
    QString convId_;
    bool group_ = false;
    int insertFirst_ = -1;
    int oldMax_ = 0;
    int oldVal_ = 0;
    bool nearBeforeInsert_ = false;
};

class ChatPanel : public QWidget {
    Q_OBJECT
public:
    explicit ChatPanel(QWidget* parent = nullptr);

    void setConversation(const ipc::Conversation& conv, bool group);
    void clearConversation();
    void setMessages(const QVector<ipc::Message>& messages, bool hasMore);
    void appendMessage(const ipc::Message& msg);
    void updateMessage(const ipc::Message& msg);
    void prependMessages(const QVector<ipc::Message>& messages, bool hasMore);
    void removeMessage(const QString& uuid);
    void updateConversationMeta(const ipc::Conversation& conv, bool group);
    void updateTransfer(const QString& attachmentId, const QString& msgUuid, quint64 transferred,
                        quint64 total, const QString& state, const QString& error);
    void scrollToMessage(const QString& uuid);
    bool hasMessage(const QString& uuid) const;
    void setReplyTarget(const ipc::Message& msg);
    void setReeditText(const QString& text);
    void setDraft(const QString& text);
    void setEnterSends(bool v);
    void setConnectionState(const QString& state);
    void setGroup(const bool group);
    void focusInput();
    void stageFiles(const QStringList& paths);
    void stageImage(const QImage& image, const QString& label = QString());
    QString convId() const { return convId_; }
    QString currentText() const;
    void restoreText(const QString& text);
    bool isGroup() const { return group_; }
    qint64 firstLocalId() const;
    qint64 lastLocalId() const;
    QVector<ipc::Message> allMessages() const;
    ChatTitleBar* titleBar() const { return title_; }
    QWidget* emptyPage() const { return emptyPage_; }

signals:
    void sendText(const QString& convId, const QString& text, const QString& replyUuid);
    void sendFiles(const QString& convId, const QStringList& paths);
    void sendImage(const QString& convId, const QImage& image);
    void pickImage(const QString& convId);
    void pickFiles(const QString& convId);
    void loadMore(const QString& convId, qint64 beforeTs);
    void markRead(const QString& convId);
    void messageAction(const lanwechat::ipc::Message& msg, MsgAction action);
    void messageContextMenu(const QPoint& globalPos, const lanwechat::ipc::Message& msg);
    void searchRequested();
    void infoRequested(const QString& convId, bool group);
    void screenshotRequested();
    void historyRequested();

private:
    QWidget* emptyPage_;
    QWidget* chatPage_;
    QStackedWidget* stack_;
    ChatTitleBar* title_;
    QSplitter* splitter_ = nullptr;
    MessageListView* list_;
    ChatInputPanel* input_;
    QString convId_;
    bool group_ = false;
    QHash<QString, QVector<StagedItem>> stagedByConv_;
};

} // namespace lanwechat::ui
