#pragma once

#include "ipc/pb_wire.hpp"

#include <QAbstractListModel>
#include <QStyledItemDelegate>
#include <QVector>
#include <functional>

namespace lanwechat::ui {

QString formatSessionTime(qint64 ms);
QString formatMessageTime(qint64 ms);
QString formatFileSize(quint64 bytes);

class SessionListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role {
        ConvIdRole = Qt::UserRole + 1,
        TitleRole,
        PreviewRole,
        TimeRole,
        UnreadRole,
        PinnedRole,
        MutedRole,
        DraftRole,
        TypeRole,
        PeerRole,
    };

    explicit SessionListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;

    void setConversations(const QVector<ipc::Conversation>& convs);
    void upsert(const ipc::Conversation& conv);
    void remove(const QString& convId);
    int indexOf(const QString& convId) const;
    const ipc::Conversation& at(int row) const;
    QVector<ipc::Conversation> conversations() const { return rows_; }
    int totalUnread() const;

signals:
    void changed();

private:
    void sortRows();
    QVector<ipc::Conversation> rows_;
};

class MessageListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role { UuidRole = Qt::UserRole + 1, SenderRole, StatusRole, MineRole };

    explicit MessageListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;

    void setMessages(const QVector<ipc::Message>& messages);
    void prependMessages(const QVector<ipc::Message>& messages, bool hasMore);
    void appendMessage(const ipc::Message& msg);
    bool updateMessage(const ipc::Message& msg);
    void removeMessage(const QString& uuid);
    void clear();
    void setHasMore(bool v) { hasMore_ = v; }
    bool hasMore() const { return hasMore_; }

    const ipc::Message& at(int row) const;
    int indexOfUuid(const QString& uuid) const;
    int count() const { return rows_.size(); }
    QVector<ipc::Message> messages() const { return rows_; }
    qint64 lastTimestamp() const;
    qint64 firstTimestamp() const;

private:
    QVector<ipc::Message> rows_;
    bool hasMore_ = false;
};

class ContactListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role { UserIdRole = Qt::UserRole + 1, NickRole, RemarkRole, OnlineRole, VerifiedRole };

    explicit ContactListModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void setContacts(const QVector<ipc::Contact>& contacts);
    void upsert(const ipc::Contact& c);
    const ipc::Contact& at(int row) const;
    QVector<ipc::Contact> contacts() const { return rows_; }

private:
    QVector<ipc::Contact> rows_;
};

class AttachmentListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Role {
        AttachmentIdRole = Qt::UserRole + 1,
        FileNameRole,
        SizeRole,
        StateRole,
        PathRole,
        ImageRole,
    };

    explicit AttachmentListModel(QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    void setAttachments(const QVector<ipc::Attachment>& list);
    void upsert(const ipc::Attachment& a);
    const ipc::Attachment& at(int row) const;

private:
    QVector<ipc::Attachment> rows_;
};

class SessionItemDelegate : public QStyledItemDelegate {
public:
    explicit SessionItemDelegate(QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

enum class MsgAction { None, Avatar, Image, File, Retry, Pause, Resume, Reedit, Reply };

class MessageItemDelegate : public QStyledItemDelegate {
public:
    explicit MessageItemDelegate(MessageListModel* model, QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    bool editorEvent(QEvent* event, QAbstractItemModel* model, const QStyleOptionViewItem& option,
                     const QModelIndex& index) override;

    std::function<void(const ipc::Message&, MsgAction)> onAction;
    bool showSenderName = false;
    QString highlightUuid;

private:
    struct Layout {
        QRect row;
        QRect avatar;
        QRect name;
        QRect bubble;
        QRect text;
        QRect reply;
        QRect attachment;
        QRect fileAction;
        QRect status;
        QRect retry;
        QRect reedit;
        QRect image;
        bool system = false;
        bool showTime = false;
        int height = 60;
    };
    Layout layoutFor(const ipc::Message& msg, const QStyleOptionViewItem& option, int row) const;
    MessageListModel* model_;
};

} // namespace lanwechat::ui
