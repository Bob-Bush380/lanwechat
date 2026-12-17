#include "models.hpp"

#include "app_util.hpp"

#include <QFileInfo>
#include <QUrl>
#include <algorithm>

namespace ipc = lanwechat::ipc;

namespace lw {

using ipc::Attachment;
using ipc::Contact;
using ipc::Conversation;
using ipc::Message;

static QString convTitle(const Conversation& c) {
    if (!c.title.empty()) return QString::fromStdString(c.title);
    if (!c.peer_id.empty()) return QString::fromStdString(c.peer_id);
    return QString::fromStdString(c.conv_id);
}

static QString fileUrl(const std::string& path) {
    if (path.empty()) return {};
    const QString p = QString::fromStdString(path);
    if (!QFileInfo::exists(p)) return {};
    return QUrl::fromLocalFile(p).toString();
}

TransferView describeAttachment(const Attachment& a) {
    TransferView v;
    const QString st = QString::fromStdString(a.transfer_state).toLower();
    const bool active = st == QLatin1String("preparing") || st == QLatin1String("active") ||
                        st == QLatin1String("pending");
    const bool paused = st == QLatin1String("paused");
    const bool failed = st == QLatin1String("failed");
    const bool cancelled = st == QLatin1String("cancelled");
    v.active = active;
    v.paused = paused;
    v.failed = failed;
    v.completed = st.isEmpty() || st == QLatin1String("done") || st == QLatin1String("completed");
    v.showProgress = (active || paused) && a.total_bytes > 0;
    v.progress = a.total_bytes > 0
                     ? qBound(0.0, double(a.transferred_bytes) / double(a.total_bytes), 1.0)
                     : 0.0;

    if (active) {
        if (a.total_bytes > 0) {
            const int pct = int(100.0 * a.transferred_bytes / double(a.total_bytes));
            const QString dir = a.is_mine ? QStringLiteral("上传") : QStringLiteral("下载");
            v.stateText = st == QLatin1String("preparing")
                              ? QStringLiteral("%1 · 校验中 %2%").arg(formatFileSize(a.file_size)).arg(pct)
                              : QStringLiteral("%1 %2% · %3/%4")
                                    .arg(dir)
                                    .arg(pct)
                                    .arg(formatFileSize(a.transferred_bytes),
                                         formatFileSize(a.total_bytes));
        } else {
            v.stateText = st == QLatin1String("preparing")
                              ? QStringLiteral("%1 · 校验中").arg(formatFileSize(a.file_size))
                              : QStringLiteral("%1 · 准备中").arg(formatFileSize(a.file_size));
        }
        v.actionKind = QStringLiteral("pause");
        v.actionText = QStringLiteral("暂停");
    } else if (paused) {
        if (a.total_bytes > 0) {
            const int pct = int(100.0 * a.transferred_bytes / double(a.total_bytes));
            v.stateText = QStringLiteral("已暂停 %1% · %2/%3")
                              .arg(pct)
                              .arg(formatFileSize(a.transferred_bytes),
                                   formatFileSize(a.total_bytes));
        } else {
            v.stateText = QStringLiteral("%1 · 已暂停").arg(formatFileSize(a.file_size));
        }
        v.actionKind = QStringLiteral("resume");
        v.actionText = QStringLiteral("继续");
    } else if (failed) {
        const QString code = attachmentErrorCode(QString::fromStdString(a.error));
        if (code == QLatin1String("FILE_EXPIRED")) {
            v.unavailable = true;
            v.failed = false;
            v.stateText = QStringLiteral("%1 · 已过期，附件不可用").arg(formatFileSize(a.file_size));
            v.actionKind = QStringLiteral("none");
        } else if (code == QLatin1String("FILE_NOT_FOUND")) {
            v.unavailable = true;
            v.failed = false;
            v.stateText = QStringLiteral("%1 · 文件不存在，附件不可用").arg(formatFileSize(a.file_size));
            v.actionKind = QStringLiteral("none");
        } else if (code == QLatin1String("FILE_QUOTA_EXCEEDED")) {
            v.stateText = QStringLiteral("%1 · 配额超限，传输失败").arg(formatFileSize(a.file_size));
            v.actionKind = QStringLiteral("retry");
            v.actionText = QStringLiteral("重试");
        } else {
            v.stateText = QStringLiteral("%1 · 传输失败").arg(formatFileSize(a.file_size));
            v.actionKind = QStringLiteral("retry");
            v.actionText = QStringLiteral("重试");
        }
    } else if (cancelled) {
        v.stateText = QStringLiteral("%1 · 已取消").arg(formatFileSize(a.file_size));
        v.actionKind = QStringLiteral("none");
    } else if (v.completed) {
        v.stateText = a.is_mine ? formatFileSize(a.file_size)
                               : QStringLiteral("%1 · 已接收").arg(formatFileSize(a.file_size));
        v.actionKind = QStringLiteral("none");
    } else {
        v.stateText = formatFileSize(a.file_size);
        v.actionKind = QStringLiteral("none");
    }
    return v;
}

// ---------------- ConversationModel ----------------

ConversationModel::ConversationModel(QObject* parent) : QAbstractListModel(parent) {}

int ConversationModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QHash<int, QByteArray> ConversationModel::roleNames() const {
    return {{ConvIdRole, "convId"},     {TitleRole, "title"},
            {PreviewRole, "preview"},   {TimeRole, "time"},
            {UnreadRole, "unread"},     {UnreadTextRole, "unreadText"},
            {PinnedRole, "pinned"},     {MutedRole, "muted"},
            {DraftRole, "draft"},       {IsGroupRole, "isGroup"},
            {PeerIdRole, "peerId"},     {AvatarKeyRole, "avatarKey"}};
}

QVariant ConversationModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()) return {};
    const auto& c = rows_[index.row()];
    switch (role) {
        case ConvIdRole: return QString::fromStdString(c.conv_id);
        case TitleRole: return convTitle(c);
        case PreviewRole: return QString::fromStdString(c.last_msg_preview);
        case TimeRole: return formatSessionTime(c.last_msg_at_ms);
        case UnreadRole: return c.unread_count > 0 ? 1 : 0;
        case UnreadTextRole:
            return c.unread_count > 99 ? QStringLiteral("99+") : QString::number(c.unread_count);
        case PinnedRole: return c.pinned;
        case MutedRole: return c.muted;
        case DraftRole: return QString::fromStdString(c.draft);
        case IsGroupRole: return c.conv_type == "group";
        case PeerIdRole: return QString::fromStdString(c.peer_id);
        case AvatarKeyRole:
            return c.conv_type == "group" ? QString::fromStdString(c.conv_id)
                                          : QString::fromStdString(c.peer_id);
        default: return {};
    }
}

void ConversationModel::sortRows() {
    std::stable_sort(rows_.begin(), rows_.end(), [](const Conversation& a, const Conversation& b) {
        if (a.pinned != b.pinned) return a.pinned;
        return a.last_msg_at_ms > b.last_msg_at_ms;
    });
}

void ConversationModel::setConversations(const QVector<Conversation>& rows) {
    beginResetModel();
    rows_ = rows;
    sortRows();
    endResetModel();
}

void ConversationModel::refreshAll() {
    beginResetModel();
    endResetModel();
}

void ConversationModel::upsert(const Conversation& conv) {
    const QString id = QString::fromStdString(conv.conv_id);
    for (int i = 0; i < rows_.size(); ++i) {
        if (QString::fromStdString(rows_[i].conv_id) == id) {
            rows_[i] = conv;
            std::stable_sort(rows_.begin(), rows_.end(),
                             [](const Conversation& a, const Conversation& b) {
                                 if (a.pinned != b.pinned) return a.pinned;
                                 return a.last_msg_at_ms > b.last_msg_at_ms;
                             });
            const int row = indexOf(id);
            if (row >= 0) emit dataChanged(index(row), index(row));
            // Ordering may have changed; a reset is cheap for the small session list.
            beginResetModel();
            endResetModel();
            return;
        }
    }
    beginInsertRows({}, rows_.size(), rows_.size());
    rows_.push_back(conv);
    endInsertRows();
    beginResetModel();
    sortRows();
    endResetModel();
}

void ConversationModel::remove(const QString& convId) {
    const int row = indexOf(convId);
    if (row < 0) return;
    beginRemoveRows({}, row, row);
    rows_.removeAt(row);
    endRemoveRows();
}

int ConversationModel::indexOf(const QString& convId) const {
    for (int i = 0; i < rows_.size(); ++i)
        if (QString::fromStdString(rows_[i].conv_id) == convId) return i;
    return -1;
}

bool ConversationModel::contains(const QString& convId) const { return indexOf(convId) >= 0; }

const Conversation* ConversationModel::at(int row) const {
    if (row < 0 || row >= rows_.size()) return nullptr;
    return &rows_[row];
}

const Conversation* ConversationModel::find(const QString& convId) const {
    const int row = indexOf(convId);
    return row >= 0 ? &rows_[row] : nullptr;
}

int ConversationModel::totalUnread() const {
    int total = 0;
    for (const auto& c : rows_) total += int(c.unread_count);
    return total;
}

// ---------------- MessageModel ----------------

MessageModel::MessageModel(QObject* parent) : QAbstractListModel(parent) {}

int MessageModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QHash<int, QByteArray> MessageModel::roleNames() const {
    return {{UuidRole, "msgUuid"},          {ConvIdRole, "convId"},
            {SenderIdRole, "senderId"},     {SenderNameRole, "senderName"},
            {TextRole, "text"},             {TimeTextRole, "timeText"},
            {ShowTimeRole, "showTime"},     {IsMineRole, "isMine"},
            {SystemRole, "isSystem"},       {SendingRole, "sending"},
            {FailedRole, "failed"},         {ReplyToUuidRole, "replyToUuid"},
            {ReplyPreviewRole, "replyPreview"},
            {ReplySenderNameRole, "replySenderName"},
            {ReplyImageUrlRole, "replyImageUrl"},
            {HasReplyRole, "hasReply"},     {HasAttachmentRole, "hasAttachment"},
            {IsImageRole, "isImage"},       {ImageUrlRole, "imageUrl"},
            {ImageWRole, "imageW"},         {ImageHRole, "imageH"},
            {FileNameRole, "fileName"},     {FileExtRole, "fileExt"},
            {FileSizeTextRole, "fileSizeText"}, {TransferStateRole, "transferState"},
            {TransferTextRole, "transferText"}, {TransferProgressRole, "transferProgress"},
            {ShowProgressRole, "showProgress"}, {ActionTextRole, "actionText"},
            {ActionKindRole, "actionKind"}, {AttachmentIdRole, "attachmentId"},
            {LocalUrlRole, "localUrl"},     {LocalPathRole, "localPath"},
            {AttachmentErrorRole, "attachmentError"},
            {ShowSenderNameRole, "showSenderName"}, {HighlightedRole, "highlighted"},
            {CanRevealRole, "canReveal"},
            {TransferUnavailableRole, "transferUnavailable"}};
}

bool MessageModel::computeShowTime(int row) const {
    if (row < 0 || row >= rows_.size()) return false;
    if (row == 0) return true;
    return rows_[row].created_at_ms - rows_[row - 1].created_at_ms > 5 * 60 * 1000;
}

void MessageModel::recomputeTimes() {
    if (!rows_.isEmpty()) emit dataChanged(index(0), index(rows_.size() - 1), {ShowTimeRole});
}

QVariant MessageModel::roleFor(const Message& msg, int row, int role) const {
    const QString uuid = QString::fromStdString(msg.msg_uuid);
    const bool system = msg.msg_type == "system" || msg.msg_type == "System" ||
                        msg.sender_id == "system";
    switch (role) {
        case UuidRole: return uuid;
        case ConvIdRole: return QString::fromStdString(msg.conv_id);
        case SenderIdRole: return QString::fromStdString(msg.sender_id);
        case SenderNameRole: return QString::fromStdString(msg.sender_name);
        case TextRole: return QString::fromStdString(msg.text);
        case TimeTextRole: return formatMessageTime(msg.created_at_ms);
        case ShowTimeRole: return computeShowTime(row);
        case IsMineRole: return msg.is_mine;
        case SystemRole: return system;
        case SendingRole: return msg.send_status == "sending";
        case FailedRole: return msg.send_status == "failed";
        case ReplyToUuidRole: return QString::fromStdString(msg.reply_to_uuid);
        case ReplyPreviewRole: return QString::fromStdString(msg.reply_preview);
        case ReplySenderNameRole: {
            if (!msg.reply_sender_name.empty())
                return QString::fromStdString(msg.reply_sender_name);
            if (!msg.reply_to_uuid.empty()) {
                const int idx = indexOfUuid(QString::fromStdString(msg.reply_to_uuid));
                if (idx >= 0) return QString::fromStdString(rows_[idx].sender_name);
            }
            return QString();
        }
        case ReplyImageUrlRole: {
            if (!msg.reply_image_path.empty()) {
                const QString u = fileUrl(msg.reply_image_path);
                if (!u.isEmpty()) return u;
            }
            if (!msg.reply_to_uuid.empty()) {
                const int idx = indexOfUuid(QString::fromStdString(msg.reply_to_uuid));
                if (idx >= 0 && rows_[idx].has_attachment && rows_[idx].attachment.is_image) {
                    QString p = QString::fromStdString(rows_[idx].attachment.local_path);
                    if (p.isEmpty() || !QFileInfo::exists(p))
                        p = QString::fromStdString(rows_[idx].attachment.thumb_path);
                    return fileUrl(p.toStdString());
                }
            }
            return QString();
        }
        case HasReplyRole: return !msg.reply_to_uuid.empty();
        case HasAttachmentRole: return msg.has_attachment;
        case HighlightedRole: return !highlightUuid_.isEmpty() && uuid == highlightUuid_;
        case ShowSenderNameRole:
            return group_ && !msg.is_mine && !msg.sender_name.empty() && !system;
        default: break;
    }
    if (msg.has_attachment) {
        const auto& a = msg.attachment;
        const TransferView tv = describeAttachment(a);
        switch (role) {
            case IsImageRole: return a.is_image;
            case ImageUrlRole: {
                if (!a.is_image) return QString();
                QString p = QString::fromStdString(a.local_path);
                if (p.isEmpty() || !QFileInfo::exists(p)) p = QString::fromStdString(a.thumb_path);
                return fileUrl(p.toStdString());
            }
            case ImageWRole: {
                if (a.width > 0 && a.height > 0) {
                    const double sc = qMin(240.0 / a.width, 240.0 / a.height);
                    return qMax(88, int(a.width * sc));
                }
                return 200;
            }
            case ImageHRole: {
                if (a.width > 0 && a.height > 0) {
                    const double sc = qMin(240.0 / a.width, 240.0 / a.height);
                    return qMax(68, int(a.height * sc));
                }
                return 150;
            }
            case FileNameRole: return QString::fromStdString(a.file_name);
            case FileExtRole: {
                const QString ext = QFileInfo(QString::fromStdString(a.file_name)).suffix().toUpper();
                return ext.isEmpty() ? QStringLiteral("FILE") : ext.left(4);
            }
            case FileSizeTextRole: return formatFileSize(a.file_size);
            case TransferStateRole: return QString::fromStdString(a.transfer_state).toLower();
            case TransferTextRole: return tv.stateText;
            case TransferProgressRole: return tv.progress;
            case ShowProgressRole: return tv.showProgress;
            case ActionTextRole: return tv.actionText;
            case ActionKindRole: return tv.actionKind;
            case AttachmentIdRole: return QString::fromStdString(a.attachment_id);
            case LocalPathRole: return QString::fromStdString(a.local_path);
            case LocalUrlRole: return fileUrl(a.local_path);
            case AttachmentErrorRole: return QString::fromStdString(a.error);
            case CanRevealRole: return !a.local_path.empty() && QFileInfo::exists(QString::fromStdString(a.local_path));
            case TransferUnavailableRole: return tv.unavailable;
            default: break;
        }
    }
    switch (role) {
        case IsImageRole: return false;
        case ImageUrlRole: return QString();
        case ImageWRole: return 200;
        case ImageHRole: return 150;
        case FileNameRole: return QString();
        case FileExtRole: return QString();
        case FileSizeTextRole: return QString();
        case TransferStateRole: return QString();
        case TransferTextRole: return QString();
        case TransferProgressRole: return 0.0;
        case ShowProgressRole: return false;
        case ActionTextRole: return QString();
        case ActionKindRole: return QStringLiteral("none");
        case AttachmentIdRole: return QString();
        case LocalPathRole: return QString();
        case LocalUrlRole: return QString();
        case AttachmentErrorRole: return QString();
        case CanRevealRole: return false;
        case TransferUnavailableRole: return false;
        default: return {};
    }
}

QVariant MessageModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()) return {};
    return roleFor(rows_[index.row()], index.row(), role);
}

void MessageModel::setMessages(const QVector<Message>& messages, bool hasMore) {
    beginResetModel();
    rows_ = messages;
    hasMore_ = hasMore;
    endResetModel();
}

void MessageModel::prependMessages(const QVector<Message>& messages, bool hasMore) {
    if (messages.isEmpty()) {
        hasMore_ = hasMore;
        return;
    }
    beginInsertRows({}, 0, messages.size() - 1);
    for (int i = messages.size() - 1; i >= 0; --i) rows_.prepend(messages[i]);
    hasMore_ = hasMore;
    endInsertRows();
    recomputeTimes();
}

void MessageModel::appendMessage(const Message& msg) {
    if (!msg.msg_uuid.empty() && hasMessage(QString::fromStdString(msg.msg_uuid))) {
        updateMessage(msg);
        return;
    }
    beginInsertRows({}, rows_.size(), rows_.size());
    rows_.push_back(msg);
    endInsertRows();
    recomputeTimes();
}

bool MessageModel::updateMessage(const Message& msg) {
    const QString uuid = QString::fromStdString(msg.msg_uuid);
    for (int i = 0; i < rows_.size(); ++i) {
        if (QString::fromStdString(rows_[i].msg_uuid) == uuid) {
            rows_[i] = msg;
            emit dataChanged(index(i), index(i));
            if (!msg.msg_uuid.empty()) {
                for (int j = 0; j < rows_.size(); ++j) {
                    if (rows_[j].reply_to_uuid == msg.msg_uuid) {
                        emit dataChanged(index(j), index(j),
                                         {ReplyPreviewRole, ReplySenderNameRole, ReplyImageUrlRole});
                    }
                }
            }
            return true;
        }
    }
    return false;
}

void MessageModel::removeMessage(const QString& uuid) {
    const int row = indexOfUuid(uuid);
    if (row < 0) return;
    beginRemoveRows({}, row, row);
    rows_.removeAt(row);
    endRemoveRows();
}

bool MessageModel::updateTransfer(const QString& attachmentId, const QString& msgUuid,
                                  quint64 transferred, quint64 total, const QString& state,
                                  const QString& error) {
    for (int i = 0; i < rows_.size(); ++i) {
        auto& msg = rows_[i];
        if (!msg.has_attachment) continue;
        const bool idMatch = !attachmentId.isEmpty() &&
                             QString::fromStdString(msg.attachment.attachment_id) == attachmentId;
        const bool uuidMatch = !msgUuid.isEmpty() &&
                               QString::fromStdString(msg.msg_uuid) == msgUuid;
        if (!idMatch && !uuidMatch) continue;
        msg.attachment.transferred_bytes = transferred;
        if (total > 0) msg.attachment.total_bytes = total;
        msg.attachment.transfer_state = state.toStdString();
        msg.attachment.error = error.toStdString();
        emit dataChanged(index(i), index(i));
        return true;
    }
    return false;
}

void MessageModel::clear() {
    beginResetModel();
    rows_.clear();
    hasMore_ = false;
    highlightUuid_.clear();
    endResetModel();
}

void MessageModel::setGroup(bool group) {
    if (group_ == group) return;
    group_ = group;
    if (!rows_.isEmpty()) emit dataChanged(index(0), index(rows_.size() - 1), {ShowSenderNameRole});
}

void MessageModel::setHighlight(const QString& uuid) {
    highlightUuid_ = uuid;
    if (!rows_.isEmpty()) emit dataChanged(index(0), index(rows_.size() - 1), {HighlightedRole});
}

void MessageModel::refreshAll() {
    if (!rows_.isEmpty())
        emit dataChanged(index(0), index(rows_.size() - 1));
}

const Message* MessageModel::at(int row) const {
    if (row < 0 || row >= rows_.size()) return nullptr;
    return &rows_[row];
}

int MessageModel::indexOfUuid(const QString& uuid) const {
    for (int i = 0; i < rows_.size(); ++i)
        if (QString::fromStdString(rows_[i].msg_uuid) == uuid) return i;
    return -1;
}

bool MessageModel::hasMessage(const QString& uuid) const { return indexOfUuid(uuid) >= 0; }

qint64 MessageModel::firstLocalId() const {
    if (rows_.isEmpty()) return 0;
    return static_cast<qint64>(rows_.first().local_id);
}

// ---------------- ContactModel ----------------

ContactModel::ContactModel(QObject* parent) : QAbstractListModel(parent) {}

int ContactModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QHash<int, QByteArray> ContactModel::roleNames() const {
    return {{HeaderRole, "isHeader"},   {UserIdRole, "userId"},
            {TitleRole, "title"},       {SubtitleRole, "subtitle"},
            {OnlineRole, "online"},     {IsSelfRole, "isSelf"},
            {VerifiedRole, "verified"}, {GroupNameRole, "groupName"},
            {AvatarKeyRole, "avatarKey"}};
}

QVariant ContactModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()) return {};
    const auto& r = rows_[index.row()];
    if (r.header) {
        if (role == HeaderRole) return true;
        if (role == IsSelfRole) return false;
        if (role == TitleRole) return r.headerTitle;
        if (role == UserIdRole || role == AvatarKeyRole) return QString();
        return {};
    }
    const QString uid = QString::fromStdString(r.contact.user_id);
    switch (role) {
        case HeaderRole: return false;
        case UserIdRole: return uid;
        case TitleRole: return r.shownName;
        case SubtitleRole:
            return r.isSelf ? QStringLiteral("ID：%1 · 当前账号").arg(uid)
                            : QStringLiteral("ID：%1").arg(uid);
        case OnlineRole: return r.contact.online || r.isSelf;
        case IsSelfRole: return r.isSelf;
        case VerifiedRole: return r.contact.verified;
        case GroupNameRole: return r.groupName;
        case AvatarKeyRole: return uid;
        default: return {};
    }
}

void ContactModel::setRows(const QVector<Row>& rows) {
    beginResetModel();
    rows_ = rows;
    endResetModel();
}

const ContactModel::Row* ContactModel::at(int row) const {
    if (row < 0 || row >= rows_.size()) return nullptr;
    return &rows_[row];
}

// ---------------- AttachmentModel ----------------

AttachmentModel::AttachmentModel(QObject* parent) : QAbstractListModel(parent) {}

int AttachmentModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QHash<int, QByteArray> AttachmentModel::roleNames() const {
    return {{AttachmentIdRole, "attachmentId"}, {MsgUuidRole, "msgUuid"},
            {FileNameRole, "fileName"},         {FileExtRole, "fileExt"},
            {IsImageRole, "isImage"},           {SizeTextRole, "sizeText"},
            {StateTextRole, "stateText"},       {ProgressRole, "progress"},
            {ShowProgressRole, "showProgress"}, {ActionTextRole, "actionText"},
            {ActionKindRole, "actionKind"},     {FailedRole, "failed"},
            {LocalUrlRole, "localUrl"},         {ImageUrlRole, "imageUrl"},
            {TransferStateRole, "transferState"},
            {UnavailableRole, "unavailable"}};
}

QVariant AttachmentModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()) return {};
    const auto& a = rows_[index.row()];
    if (role == AttachmentIdRole) return QString::fromStdString(a.attachment_id);
    if (role == MsgUuidRole) return QString::fromStdString(a.msg_uuid);
    if (role == FileNameRole) return QString::fromStdString(a.file_name);
    if (role == IsImageRole) return a.is_image;
    if (role == FileExtRole) {
        const QString ext = QFileInfo(QString::fromStdString(a.file_name)).suffix().toUpper();
        return ext.isEmpty() ? QStringLiteral("FILE") : ext.left(4);
    }
    if (role == TransferStateRole) return QString::fromStdString(a.transfer_state).toLower();
    if (role == LocalUrlRole) {
        QString p = QString::fromStdString(a.local_path);
        if (p.isEmpty() || !QFileInfo::exists(p)) p = QString::fromStdString(a.thumb_path);
        return fileUrl(p.toStdString());
    }
    if (role == ImageUrlRole) {
        if (!a.is_image) return QString();
        QString p = QString::fromStdString(a.thumb_path);
        if (p.isEmpty() || !QFileInfo::exists(p)) p = QString::fromStdString(a.local_path);
        return fileUrl(p.toStdString());
    }
    const TransferView tv = describeAttachment(a);
    switch (role) {
        case SizeTextRole: return formatFileSize(a.file_size);
        case StateTextRole: return tv.stateText;
        case ProgressRole: return tv.progress;
        case ShowProgressRole: return tv.showProgress;
        case ActionTextRole: return tv.actionText;
        case ActionKindRole: return tv.actionKind;
        case FailedRole: return tv.failed;
        case UnavailableRole: return tv.unavailable;
        default: return {};
    }
}

void AttachmentModel::setAttachments(const QVector<Attachment>& list) {
    beginResetModel();
    rows_ = list;
    endResetModel();
}

void AttachmentModel::upsert(const Attachment& a) {
    const QString id = QString::fromStdString(a.attachment_id);
    for (int i = 0; i < rows_.size(); ++i) {
        if (QString::fromStdString(rows_[i].attachment_id) == id) {
            rows_[i] = a;
            emit dataChanged(index(i), index(i));
            return;
        }
    }
}

void AttachmentModel::clear() {
    beginResetModel();
    rows_.clear();
    endResetModel();
}

const Attachment* AttachmentModel::at(int row) const {
    if (row < 0 || row >= rows_.size()) return nullptr;
    return &rows_[row];
}

} // namespace lw
