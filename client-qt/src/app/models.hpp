#pragma once

#include "ipc/pb_wire.hpp"

#include <QAbstractListModel>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

namespace ipc = lanwechat::ipc;

namespace lw {

struct TransferView {
    QString stateText;
    QString actionText;
    QString actionKind; // pause | resume | retry | none
    double progress = 0.0;
    bool showProgress = false;
    bool failed = false;
    /// Attachment is permanently unavailable (expired past relay TTL or gone).
    bool unavailable = false;
    bool completed = false;
    bool active = false;
    bool paused = false;
};

TransferView describeAttachment(const ipc::Attachment& a);

class ConversationModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        ConvIdRole = Qt::UserRole + 1,
        TitleRole,
        PreviewRole,
        TimeRole,
        UnreadRole,
        UnreadTextRole,
        PinnedRole,
        MutedRole,
        DraftRole,
        IsGroupRole,
        PeerIdRole,
        AvatarKeyRole,
    };
    explicit ConversationModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setConversations(const QVector<ipc::Conversation>& rows);
    void refreshAll();
    void upsert(const ipc::Conversation& conv);
    void remove(const QString& convId);
    int indexOf(const QString& convId) const;
    bool contains(const QString& convId) const;
    const ipc::Conversation* at(int row) const;
    const ipc::Conversation* find(const QString& convId) const;
    const QVector<ipc::Conversation>& conversations() const { return rows_; }
    int totalUnread() const;

private:
    void sortRows();
    QVector<ipc::Conversation> rows_;
};

class MessageModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        UuidRole = Qt::UserRole + 1,
        ConvIdRole,
        SenderIdRole,
        SenderNameRole,
        TextRole,
        TimeTextRole,
        ShowTimeRole,
        IsMineRole,
        SystemRole,
        SendingRole,
        FailedRole,
        ReplyToUuidRole,
        ReplyPreviewRole,
        ReplySenderNameRole,
        ReplyImageUrlRole,
        HasReplyRole,
        HasAttachmentRole,
        IsImageRole,
        ImageUrlRole,
        ImageWRole,
        ImageHRole,
        FileNameRole,
        FileExtRole,
        FileSizeTextRole,
        TransferStateRole,
        TransferTextRole,
        TransferProgressRole,
        ShowProgressRole,
        ActionTextRole,
        ActionKindRole,
        AttachmentIdRole,
        LocalUrlRole,
        LocalPathRole,
        AttachmentErrorRole,
        ShowSenderNameRole,
        HighlightedRole,
        CanRevealRole,
        TransferUnavailableRole,
    };
    explicit MessageModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setMessages(const QVector<ipc::Message>& messages, bool hasMore);
    void prependMessages(const QVector<ipc::Message>& messages, bool hasMore);
    void appendMessage(const ipc::Message& msg);
    bool updateMessage(const ipc::Message& msg);
    void removeMessage(const QString& uuid);
    bool updateTransfer(const QString& attachmentId, const QString& msgUuid, quint64 transferred,
                        quint64 total, const QString& state, const QString& error);
    void clear();
    void setGroup(bool group);
    void setHighlight(const QString& uuid);
    void refreshAll();

    bool hasMore() const { return hasMore_; }
    const ipc::Message* at(int row) const;
    int indexOfUuid(const QString& uuid) const;
    bool hasMessage(const QString& uuid) const;
    qint64 firstLocalId() const;
    const QVector<ipc::Message>& messages() const { return rows_; }

private:
    QVariant roleFor(const ipc::Message& msg, int row, int role) const;
    bool computeShowTime(int row) const;
    void recomputeTimes();

    QVector<ipc::Message> rows_;
    bool hasMore_ = false;
    bool group_ = false;
    QString highlightUuid_;
};

class ContactModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        HeaderRole = Qt::UserRole + 1,
        UserIdRole,
        TitleRole,
        SubtitleRole,
        OnlineRole,
        IsSelfRole,
        VerifiedRole,
        GroupNameRole,
        AvatarKeyRole,
    };
    struct Row {
        bool header = false;
        QString headerTitle;
        ipc::Contact contact;
        bool isSelf = false;
        QString shownName;
        QString groupName;
    };
    explicit ContactModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setRows(const QVector<Row>& rows);
    const Row* at(int row) const;
    int count() const { return rows_.size(); }

private:
    QVector<Row> rows_;
};

class AttachmentModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        AttachmentIdRole = Qt::UserRole + 1,
        MsgUuidRole,
        FileNameRole,
        FileExtRole,
        IsImageRole,
        SizeTextRole,
        StateTextRole,
        ProgressRole,
        ShowProgressRole,
        ActionTextRole,
        ActionKindRole,
        FailedRole,
        LocalUrlRole,
        ImageUrlRole,
        TransferStateRole,
        UnavailableRole,
    };
    explicit AttachmentModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setAttachments(const QVector<ipc::Attachment>& list);
    void upsert(const ipc::Attachment& a);
    void clear();
    const ipc::Attachment* at(int row) const;
    const QVector<ipc::Attachment>& attachments() const { return rows_; }

private:
    QVector<ipc::Attachment> rows_;
};

} // namespace lw
