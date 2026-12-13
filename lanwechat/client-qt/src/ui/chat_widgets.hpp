#pragma once

#include "models.hpp"

#include <QFrame>
#include <QListView>
#include <QTextEdit>
#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;

namespace lanwechat::ui {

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
    void typingChanged(bool typing);

protected:
    void keyPressEvent(QKeyEvent* e) override;
    void insertFromMimeData(const QMimeData* source) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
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
    QStringList stagedFiles() const { return stagedFiles_; }
    void clearStagedFiles();

signals:
    void sendText(const QString& text, const QString& replyUuid);
    void sendFiles(const QStringList& paths);
    void filesDropped(const QStringList& paths);
    void sendImage(const QImage& image);
    void pickImageRequested();
    void screenshotRequested();
    void historyRequested();

private:
    void submit();
    void updateHeight();
    void updateStagedBar();
    void positionEmojiPanel();

    QWidget* replyBanner_;
    QLabel* replyLabel_;
    QToolButton* replyClose_;
    QToolButton* emojiBtn_;
    QToolButton* imageBtn_;
    QToolButton* fileBtn_;
    QToolButton* shotBtn_;
    QToolButton* historyBtn_;
    ChatInputEdit* edit_;
    QPushButton* sendBtn_;
    QLabel* hint_;
    EmojiPanel* emojiPanel_;
    QWidget* stagedBar_ = nullptr;
    QLabel* stagedTitle_ = nullptr;
    QListWidget* stagedList_ = nullptr;
    QStringList stagedFiles_;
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
    bool isNearBottom() const;
    void notifyNewMessage();

signals:
    void loadMoreRequested(const QString& convId, qint64 beforeTs);
    void messageAction(const lanwechat::ipc::Message& msg, MsgAction action);
    void contextMenuRequested(const QPoint& globalPos, const QModelIndex& index);

protected:
    void resizeEvent(QResizeEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;

private:
    MessageListModel* model_;
    MessageItemDelegate* delegate_;
    QToolButton* scrollBtn_;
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
    QString convId() const { return convId_; }
    QString currentText() const;
    void restoreText(const QString& text);
    bool isGroup() const { return group_; }
    qint64 firstLocalId() const;
    qint64 lastLocalId() const;
    QVector<ipc::Message> allMessages() const;

signals:
    void sendText(const QString& convId, const QString& text, const QString& replyUuid);
    void sendFiles(const QString& convId, const QStringList& paths);
    void sendImage(const QString& convId, const QImage& image);
    void pickImage(const QString& convId);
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
    MessageListView* list_;
    ChatInputPanel* input_;
    QString convId_;
    bool group_ = false;
};

} // namespace lanwechat::ui
