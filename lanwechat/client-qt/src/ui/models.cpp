#include "models.hpp"
#include "ui_common.hpp"

#include <QApplication>
#include <algorithm>
#include <QDateTime>
#include <QEvent>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QtMath>

namespace lanwechat::ui {

using ipc::Attachment;
using ipc::Contact;
using ipc::Conversation;
using ipc::Message;

static QString convTitle(const Conversation& c) {
    if (!c.title.empty()) return QString::fromStdString(c.title);
    if (!c.peer_id.empty()) return QString::fromStdString(c.peer_id);
    return QString::fromStdString(c.conv_id);
}

QString formatSessionTime(qint64 ms) {
    if (ms <= 0) return {};
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate today = QDate::currentDate();
    if (dt.date() == today) return dt.toString(QStringLiteral("HH:mm"));
    if (dt.date() == today.addDays(-1)) return QStringLiteral("昨天");
    if (dt.date() > today.addDays(-7))
        return QStringList{QStringLiteral("周一"), QStringLiteral("周二"), QStringLiteral("周三"),
                           QStringLiteral("周四"), QStringLiteral("周五"), QStringLiteral("周六"),
                           QStringLiteral("周日")}[dt.date().dayOfWeek() - 1];
    if (dt.date().year() == today.year()) return dt.toString(QStringLiteral("M月d日"));
    return dt.toString(QStringLiteral("yyyy/M/d"));
}

QString formatMessageTime(qint64 ms) {
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate today = QDate::currentDate();
    if (dt.date() == today) return dt.toString(QStringLiteral("HH:mm"));
    if (dt.date() == today.addDays(-1)) return QStringLiteral("昨天 ") + dt.toString(QStringLiteral("HH:mm"));
    if (dt.date().year() == today.year())
        return dt.toString(QStringLiteral("M月d日 HH:mm"));
    return dt.toString(QStringLiteral("yyyy年M月d日 HH:mm"));
}

QString formatFileSize(quint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024ull * 1024) return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024ull * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(bytes / 1024.0 / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / 1024.0 / 1024.0 / 1024.0, 0, 'f', 2);
}

// ---------- SessionListModel ----------

SessionListModel::SessionListModel(QObject* parent) : QAbstractListModel(parent) {}

int SessionListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QVariant SessionListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) return {};
    const auto& c = rows_[index.row()];
    switch (role) {
        case ConvIdRole: return QString::fromStdString(c.conv_id);
        case TitleRole: return convTitle(c);
        case PreviewRole: return QString::fromStdString(c.last_msg_preview);
        case TimeRole: return formatSessionTime(c.last_msg_at_ms);
        case UnreadRole: return static_cast<int>(c.unread_count);
        case PinnedRole: return c.pinned;
        case MutedRole: return c.muted;
        case DraftRole: return QString::fromStdString(c.draft);
        case TypeRole: return QString::fromStdString(c.conv_type);
        case PeerRole: return QString::fromStdString(c.peer_id);
        default: return {};
    }
}

void SessionListModel::setConversations(const QVector<Conversation>& convs) {
    beginResetModel();
    rows_ = convs;
    sortRows();
    endResetModel();
    emit changed();
}

void SessionListModel::sortRows() {
    std::stable_sort(rows_.begin(), rows_.end(), [](const Conversation& a, const Conversation& b) {
        if (a.pinned != b.pinned) return a.pinned;
        return a.last_msg_at_ms > b.last_msg_at_ms;
    });
}

void SessionListModel::upsert(const Conversation& conv) {
    const int idx = indexOf(QString::fromStdString(conv.conv_id));
    if (idx >= 0) {
        rows_[idx] = conv;
        sortRows();
        emit dataChanged(index(0), index(rows_.size() - 1));
        emit changed();
        return;
    }
    beginInsertRows({}, rows_.size(), rows_.size());
    rows_.push_back(conv);
    endInsertRows();
    sortRows();
    emit dataChanged(index(0), index(rows_.size() - 1));
    emit changed();
}

void SessionListModel::remove(const QString& convId) {
    const int idx = indexOf(convId);
    if (idx < 0) return;
    beginRemoveRows({}, idx, idx);
    rows_.removeAt(idx);
    endRemoveRows();
    emit changed();
}

int SessionListModel::indexOf(const QString& convId) const {
    for (int i = 0; i < rows_.size(); ++i)
        if (QString::fromStdString(rows_[i].conv_id) == convId) return i;
    return -1;
}

const Conversation& SessionListModel::at(int row) const { return rows_.at(row); }

int SessionListModel::totalUnread() const {
    int total = 0;
    for (const auto& c : rows_) total += static_cast<int>(c.unread_count);
    return total;
}

// ---------- MessageListModel ----------

MessageListModel::MessageListModel(QObject* parent) : QAbstractListModel(parent) {}

int MessageListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QVariant MessageListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) return {};
    const auto& m = rows_[index.row()];
    switch (role) {
        case UuidRole: return QString::fromStdString(m.msg_uuid);
        case SenderRole: return QString::fromStdString(m.sender_name);
        case StatusRole: return QString::fromStdString(m.send_status);
        case MineRole: return m.is_mine;
        default: return {};
    }
}

void MessageListModel::setMessages(const QVector<Message>& messages) {
    beginResetModel();
    rows_ = messages;
    endResetModel();
}

void MessageListModel::prependMessages(const QVector<Message>& messages, bool hasMore) {
    if (messages.isEmpty()) {
        hasMore_ = hasMore;
        return;
    }
    beginInsertRows({}, 0, messages.size() - 1);
    for (int i = messages.size() - 1; i >= 0; --i) rows_.prepend(messages[i]);
    endInsertRows();
    hasMore_ = hasMore;
}

void MessageListModel::appendMessage(const Message& msg) {
    beginInsertRows({}, rows_.size(), rows_.size());
    rows_.push_back(msg);
    endInsertRows();
}

bool MessageListModel::updateMessage(const Message& msg) {
    const int idx = indexOfUuid(QString::fromStdString(msg.msg_uuid));
    if (idx < 0) return false;
    rows_[idx] = msg;
    emit dataChanged(index(idx), index(idx));
    return true;
}

void MessageListModel::removeMessage(const QString& uuid) {
    const int idx = indexOfUuid(uuid);
    if (idx < 0) return;
    beginRemoveRows({}, idx, idx);
    rows_.removeAt(idx);
    endRemoveRows();
}

void MessageListModel::clear() {
    beginResetModel();
    rows_.clear();
    hasMore_ = false;
    endResetModel();
}

const Message& MessageListModel::at(int row) const { return rows_.at(row); }

int MessageListModel::indexOfUuid(const QString& uuid) const {
    for (int i = 0; i < rows_.size(); ++i)
        if (QString::fromStdString(rows_[i].msg_uuid) == uuid) return i;
    return -1;
}

qint64 MessageListModel::lastTimestamp() const {
    return rows_.isEmpty() ? 0 : rows_.last().created_at_ms;
}

qint64 MessageListModel::firstTimestamp() const {
    return rows_.isEmpty() ? 0 : rows_.first().created_at_ms;
}

// ---------- ContactListModel ----------

ContactListModel::ContactListModel(QObject* parent) : QAbstractListModel(parent) {}

int ContactListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QVariant ContactListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) return {};
    const auto& c = rows_[index.row()];
    switch (role) {
        case UserIdRole: return QString::fromStdString(c.user_id);
        case NickRole: return QString::fromStdString(c.nickname);
        case RemarkRole: return QString::fromStdString(c.remark);
        case OnlineRole: return c.online;
        case VerifiedRole: return c.verified;
        default: return {};
    }
}

void ContactListModel::setContacts(const QVector<Contact>& contacts) {
    beginResetModel();
    rows_ = contacts;
    endResetModel();
}

void ContactListModel::upsert(const Contact& c) {
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_[i].user_id == c.user_id) {
            rows_[i] = c;
            emit dataChanged(index(i), index(i));
            return;
        }
    }
    beginInsertRows({}, rows_.size(), rows_.size());
    rows_.push_back(c);
    endInsertRows();
}

const Contact& ContactListModel::at(int row) const { return rows_.at(row); }

// ---------- AttachmentListModel ----------

AttachmentListModel::AttachmentListModel(QObject* parent) : QAbstractListModel(parent) {}

int AttachmentListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : rows_.size();
}

QVariant AttachmentListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) return {};
    const auto& a = rows_[index.row()];
    switch (role) {
        case AttachmentIdRole: return QString::fromStdString(a.attachment_id);
        case FileNameRole: return QString::fromStdString(a.file_name);
        case SizeRole: return static_cast<qulonglong>(a.file_size);
        case StateRole: return QString::fromStdString(a.transfer_state);
        case PathRole: return QString::fromStdString(a.local_path);
        case ImageRole: return a.is_image;
        default: return {};
    }
}

void AttachmentListModel::setAttachments(const QVector<Attachment>& list) {
    beginResetModel();
    rows_ = list;
    endResetModel();
}

void AttachmentListModel::upsert(const Attachment& a) {
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_[i].attachment_id == a.attachment_id) {
            rows_[i] = a;
            emit dataChanged(index(i), index(i));
            return;
        }
    }
    beginInsertRows({}, rows_.size(), rows_.size());
    rows_.push_back(a);
    endInsertRows();
}

const Attachment& AttachmentListModel::at(int row) const { return rows_.at(row); }

// ---------- Session delegate ----------

SessionItemDelegate::SessionItemDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QSize SessionItemDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
    return QSize(260, 66);
}

void SessionItemDelegate::paint(QPainter* p, const QStyleOptionViewItem& opt,
                                const QModelIndex& index) const {
    const auto& t = ThemeManager::instance().theme();
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);

    const QString convId = index.data(SessionListModel::ConvIdRole).toString();
    const QString title = index.data(SessionListModel::TitleRole).toString();
    const QString preview = index.data(SessionListModel::PreviewRole).toString();
    const QString draft = index.data(SessionListModel::DraftRole).toString();
    const QString time = index.data(SessionListModel::TimeRole).toString();
    const int unread = index.data(SessionListModel::UnreadRole).toInt();
    const bool pinned = index.data(SessionListModel::PinnedRole).toBool();
    const bool muted = index.data(SessionListModel::MutedRole).toBool();
    const QString type = index.data(SessionListModel::TypeRole).toString();
    const QString peer = index.data(SessionListModel::PeerRole).toString();

    QRect r = opt.rect.adjusted(6, 2, -6, -2);
    if (opt.state & QStyle::State_Selected) {
        p->setBrush(t.selectedBg);
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(r, 6, 6);
    } else if (opt.state & QStyle::State_MouseOver) {
        p->setBrush(t.hoverBg);
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(r, 6, 6);
    }

    const int av = 44;
    const QRect avRect(r.left() + 8, r.top() + (r.height() - av) / 2, av, av);
    if (type == QStringLiteral("group")) {
        QStringList members;
        const auto model = qobject_cast<const SessionListModel*>(index.model());
        if (model) {
            for (const auto& id : model->at(index.row()).member_ids)
                members << QString::fromStdString(id);
        }
        p->drawPixmap(avRect, renderGroupAvatar(members, av));
    } else {
        p->drawPixmap(avRect, renderAvatar(peer.isEmpty() ? convId : peer, title, av));
    }

    const int textLeft = avRect.right() + 10;
    const QRect titleRect(textLeft, r.top() + 11, r.width() - textLeft - r.left() - 48, 20);
    QFont f = opt.font;
    f.setPixelSize(14);
    f.setWeight(QFont::DemiBold);
    p->setFont(f);
    p->setPen(t.text);
    const QFontMetrics fm(f);
    p->drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter,
                fm.elidedText(title, Qt::ElideRight, titleRect.width()));

    int previewLeft = textLeft;
    if (!draft.isEmpty()) {
        QFont df = opt.font;
        df.setPixelSize(12);
        p->setFont(df);
        p->setPen(t.danger);
        const QString tag = QStringLiteral("[草稿]");
        p->drawText(QRect(previewLeft, r.top() + 37, fm.horizontalAdvance(tag) + 2, 18),
                    Qt::AlignLeft | Qt::AlignVCenter, tag);
        previewLeft += fm.horizontalAdvance(tag) + 4;
        f = df;
    } else {
        f.setPixelSize(12);
        f.setWeight(QFont::Normal);
        p->setFont(f);
    }
    p->setPen(t.subText);
    const QString shown = draft.isEmpty() ? preview : draft;
    const int previewWidth = r.right() - 40 - previewLeft;
    p->drawText(QRect(previewLeft, r.top() + 36, previewWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
                fm.elidedText(shown, Qt::ElideRight, previewWidth));

    if (muted) {
        p->drawPixmap(r.right() - 34, r.top() + 10,
                      iconPixmap(Icon::Mute, t.muted, 14, qApp->devicePixelRatio()));
    }
    if (pinned) {
        p->drawPixmap(r.left() + 2, r.top() + 8, iconPixmap(Icon::Pin, t.muted, 10, qApp->devicePixelRatio()));
    }

    QFont tf = opt.font;
    tf.setPixelSize(11);
    p->setFont(tf);
    p->setPen(t.muted);
    p->drawText(QRect(r.right() - 70, r.top() + 12, 62, 16), Qt::AlignRight | Qt::AlignVCenter, time);

    if (unread > 0) {
        const QString txt = unread > 99 ? QStringLiteral("99+") : QString::number(unread);
        QFont bf = opt.font;
        bf.setPixelSize(10);
        bf.setWeight(QFont::DemiBold);
        p->setFont(bf);
        const int w = qMax(17, QFontMetrics(bf).horizontalAdvance(txt) + 9);
        const QRect badge(r.right() - w - 6, r.top() + 38, w, 17);
        p->setPen(Qt::NoPen);
        p->setBrush(muted ? t.muted : t.badge);
        p->drawRoundedRect(badge, 8.5, 8.5);
        p->setPen(Qt::white);
        p->drawText(badge, Qt::AlignCenter, txt);
    }
    p->restore();
}

// ---------- Message delegate ----------

MessageItemDelegate::MessageItemDelegate(MessageListModel* model, QObject* parent)
    : QStyledItemDelegate(parent), model_(model) {}

MessageItemDelegate::Layout MessageItemDelegate::layoutFor(const Message& msg,
                                                           const QStyleOptionViewItem& opt,
                                                           int row) const {
    Layout l;
    const int w = opt.rect.width();
    l.row = QRect(0, 0, w, 0);
    l.showTime = false;
    if (row > 0 && model_) {
        const qint64 prev = model_->at(row - 1).created_at_ms;
        if (msg.created_at_ms - prev > 5 * 60 * 1000) l.showTime = true;
    } else {
        l.showTime = true;
    }
    l.system = msg.msg_type == "system" || msg.msg_type == "System" ||
               msg.sender_id == "system" || msg.is_revoked;

    int y = 6;
    if (l.showTime) y += 22;

    if (l.system) {
        l.height = y + 30 + 8;
        l.bubble = QRect(0, y, w, 30);
        return l;
    }

    const int margin = 16;
    const int av = 36;
    const int gap = 10;
    const int maxBubble = qMin(480, static_cast<int>(w * 0.60));
    const int maxTextW = maxBubble - 24;

    QFont textFont = opt.font;
    textFont.setPixelSize(14);
    const QFontMetrics fm(textFont);

    int textW = 0;
    int textH = 0;
    if (!msg.text.empty()) {
        const QString text = QString::fromStdString(msg.text);
        const QRect br = fm.boundingRect(QRect(0, 0, maxTextW, 10000), Qt::TextWordWrap, text);
        textW = qMin(maxTextW, qMax(24, br.width() + 2));
        textH = br.height();
    }

    int replyH = 0;
    int replyW = 0;
    if (!msg.reply_to_uuid.empty()) {
        replyH = 38;
        replyW = qMin(maxTextW, 150);
    }

    int attachW = 0;
    int attachH = 0;
    bool isImage = false;
    if (msg.has_attachment) {
        isImage = msg.attachment.is_image;
        if (isImage) {
            const auto& a = msg.attachment;
            int iw = 200, ih = 150;
            if (a.width > 0 && a.height > 0) {
                const double scale = qMin(230.0 / a.width, 230.0 / a.height);
                iw = qMax(90, static_cast<int>(a.width * scale));
                ih = qMax(70, static_cast<int>(a.height * scale));
            }
            attachW = iw;
            attachH = ih;
        } else {
            attachW = 260;
            attachH = 74;
        }
    }

    const int contentW = qMax(textW, qMax(replyW, attachW));
    int bubbleW = contentW + 24;
    if (isImage && textH == 0 && replyH == 0) bubbleW = attachW + 6;
    bubbleW = qMin(maxBubble, qMax(48, bubbleW));

    int bubbleH = 20; // padding
    if (textH > 0) bubbleH += textH;
    if (replyH > 0) bubbleH += replyH + (textH > 0 ? 6 : 0);
    if (attachH > 0) bubbleH += attachH + (textH > 0 || replyH > 0 ? 6 : 0);
    if (isImage && textH == 0 && replyH == 0) bubbleH = attachH + 6;
    if (textH == 0 && replyH == 0 && attachH == 0) bubbleH = 24;

    const int nameH = (msg.is_mine ? 0 : 16);
    const int bubbleTop = y + nameH;
    const int sideX = msg.is_mine ? (w - margin - av - gap - bubbleW)
                                  : (margin + av + gap);
    l.avatar = QRect(msg.is_mine ? w - margin - av : margin, y, av, av);
    l.name = QRect(sideX, y, bubbleW, 16);
    l.bubble = QRect(sideX, bubbleTop, bubbleW, bubbleH);

    int cy = bubbleTop + 10;
    if (replyH > 0) {
        l.reply = QRect(sideX + 10, cy, bubbleW - 20, replyH);
        cy += replyH + 6;
    }
    if (textH > 0) {
        l.text = QRect(sideX + 12, cy, bubbleW - 24, textH);
        cy += textH + (attachH > 0 ? 6 : 0);
    }
    if (attachH > 0) {
        if (isImage && textH == 0 && replyH == 0)
            l.attachment = QRect(sideX + 3, bubbleTop + 3, bubbleW - 6, bubbleH - 6);
        else
            l.attachment = QRect(sideX + 10, cy, bubbleW - 20, attachH);
        if (isImage) l.image = l.attachment;
    }

    int bottom = bubbleTop + bubbleH;
    if (msg.is_mine) {
        l.status = QRect(sideX, bottom + 2, bubbleW, 16);
        l.retry = QRect(sideX + bubbleW - 18, bottom + 2, 16, 16);
        bottom += 18;
    }
    if (msg.is_revoked && msg.is_mine) {
        l.reedit = QRect(sideX + bubbleW + 8, bubbleTop + 6, 60, 18);
    }
    l.height = bottom + 8;
    return l;
}

QSize MessageItemDelegate::sizeHint(const QStyleOptionViewItem& opt,
                                    const QModelIndex& index) const {
    if (!model_ || !index.isValid()) return QSize(opt.rect.width(), 60);
    const auto l = layoutFor(model_->at(index.row()), opt, index.row());
    return QSize(opt.rect.width(), l.height);
}

static void paintAttachmentImage(QPainter* p, const QRect& rect, const Attachment& a,
                                 const Theme& t) {
    p->save();
    QPainterPath clip;
    clip.addRoundedRect(rect, 5, 5);
    p->setClipPath(clip);
    QString path = QString::fromStdString(a.thumb_path);
    if (path.isEmpty()) path = QString::fromStdString(a.local_path);
    QPixmap pm;
    if (!path.isEmpty()) pm.load(path);
    if (!pm.isNull()) {
        const QPixmap scaled = pm.scaled(rect.size(), Qt::KeepAspectRatioByExpanding,
                                         Qt::SmoothTransformation);
        const QRect src((scaled.width() - rect.width()) / 2,
                        (scaled.height() - rect.height()) / 2, rect.width(), rect.height());
        p->drawPixmap(rect, scaled, src);
    } else {
        p->fillRect(rect, t.dark ? QColor("#2A2A2A") : QColor("#E4E4E4"));
        p->drawPixmap(rect.center() - QPoint(14, 14), iconPixmap(Icon::Image, t.muted, 28));
        if (a.transfer_state == "active" || a.transfer_state == "pending") {
            p->setPen(t.accent);
            QFont f = p->font();
            f.setPixelSize(11);
            p->setFont(f);
            p->drawText(rect.adjusted(0, 0, 0, -8), Qt::AlignHCenter | Qt::AlignBottom,
                        QStringLiteral("传输中…"));
        }
    }
    const bool active = a.transfer_state == "active" || a.transfer_state == "pending" ||
                        a.transfer_state == "paused";
    if (active && a.total_bytes > 0) {
        const double ratio = qBound(0.0, a.transferred_bytes / double(a.total_bytes), 1.0);
        const int bh = 26;
        p->fillRect(QRect(rect.left(), rect.bottom() - bh, rect.width(), bh),
                    QColor(0, 0, 0, 110));
        p->setPen(Qt::white);
        QFont f = p->font();
        f.setPixelSize(11);
        p->setFont(f);
        p->drawText(QRect(rect.left(), rect.bottom() - bh, rect.width(), bh), Qt::AlignCenter,
                    QStringLiteral("%1%").arg(int(ratio * 100)));
    }
    if (a.transfer_state == "failed") {
        p->fillRect(rect, QColor(0, 0, 0, 90));
        p->drawPixmap(rect.center() - QPoint(16, 16),
                      iconPixmap(Icon::Retry, QColor("#FFFFFF"), 32));
    }
    p->restore();
}

static void paintFileCard(QPainter* p, const QRect& rect, const Attachment& a, const Theme& t,
                          bool mine) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    const QColor card = mine ? (t.dark ? QColor("#1E4B36") : QColor("#FFFFFF")) : t.cardBg;
    p->setPen(QPen(t.border, 1));
    p->setBrush(card);
    p->drawRoundedRect(rect.adjusted(0, 0, -1, -1), 6, 6);

    const QRect iconRect(rect.left() + 10, rect.top() + 13, 46, 46);
    p->setPen(Qt::NoPen);
    p->setBrush(t.accentSoft);
    p->drawRoundedRect(iconRect, 5, 5);
    p->drawPixmap(iconRect.center() - QPoint(13, 13), iconPixmap(Icon::File, t.accent, 26));

    const int tx = iconRect.right() + 10;
    const int tw = rect.right() - tx - 10;
    QFont f = p->font();
    f.setPixelSize(13);
    f.setWeight(QFont::DemiBold);
    p->setFont(f);
    p->setPen(t.text);
    const QFontMetrics fm(f);
    p->drawText(QRect(tx, rect.top() + 12, tw, 20), Qt::AlignLeft | Qt::AlignVCenter,
                fm.elidedText(QString::fromStdString(a.file_name), Qt::ElideMiddle, tw));
    f.setPixelSize(11);
    f.setWeight(QFont::Normal);
    p->setFont(f);
    p->setPen(t.subText);
    QString state;
    if (a.transfer_state == "active" || a.transfer_state == "pending") {
        const int pct = a.total_bytes ? int(100.0 * a.transferred_bytes / a.total_bytes) : 0;
        state = QStringLiteral("%1 · %2%").arg(formatFileSize(a.file_size)).arg(pct);
    } else if (a.transfer_state == "paused") {
        state = QStringLiteral("%1 · 已暂停").arg(formatFileSize(a.file_size));
    } else if (a.transfer_state == "failed") {
        state = QStringLiteral("%1 · 失败，点击重试").arg(formatFileSize(a.file_size));
    } else if (a.transfer_state == "done" || a.transfer_state.empty()) {
        state = QStringLiteral("%1 · 已接收").arg(formatFileSize(a.file_size));
        if (a.is_mine) state = QStringLiteral("%1").arg(formatFileSize(a.file_size));
    } else {
        state = formatFileSize(a.file_size);
    }
    p->drawText(QRect(tx, rect.top() + 36, tw, 18), Qt::AlignLeft | Qt::AlignVCenter, state);

    const bool active = a.transfer_state == "active" || a.transfer_state == "pending" ||
                        a.transfer_state == "paused";
    if (active && a.total_bytes > 0) {
        const int barY = rect.bottom() - 10;
        p->setPen(Qt::NoPen);
        p->setBrush(t.border);
        p->drawRoundedRect(QRect(tx, barY, tw, 3), 1.5, 1.5);
        p->setBrush(t.accent);
        const int pw = int(tw * qBound(0.0, a.transferred_bytes / double(a.total_bytes), 1.0));
        p->drawRoundedRect(QRect(tx, barY, pw, 3), 1.5, 1.5);
    }
    p->restore();
}

void MessageItemDelegate::paint(QPainter* p, const QStyleOptionViewItem& opt,
                                const QModelIndex& index) const {
    if (!model_ || !index.isValid()) return;
    const auto& t = ThemeManager::instance().theme();
    const Message& msg = model_->at(index.row());
    const Layout l = layoutFor(msg, opt, index.row());

    p->save();
    p->translate(opt.rect.topLeft());
    p->setRenderHint(QPainter::Antialiasing, true);

    if (opt.state & QStyle::State_Selected) {
        p->fillRect(QRect(0, 0, opt.rect.width(), l.height), t.selectedBg);
    } else if (opt.state & QStyle::State_MouseOver) {
        p->fillRect(QRect(0, 0, opt.rect.width(), l.height), t.hoverBg);
    }

    if (l.showTime) {
        QFont f = opt.font;
        f.setPixelSize(11);
        p->setFont(f);
        p->setPen(t.muted);
        p->drawText(QRect(0, 4, opt.rect.width(), 18), Qt::AlignCenter,
                    formatMessageTime(msg.created_at_ms));
    }

    if (l.system) {
        QFont f = opt.font;
        f.setPixelSize(11);
        p->setFont(f);
        QString text = QString::fromStdString(msg.text);
        if (msg.is_revoked) {
            text = msg.is_mine ? QStringLiteral("你撤回了一条消息") : QStringLiteral("对方撤回了一条消息");
        }
        const QFontMetrics fm(f);
        const int tw = fm.horizontalAdvance(text) + 20;
        const QRect pill((opt.rect.width() - tw) / 2, 6 + (l.showTime ? 22 : 0), tw, 24);
        p->setPen(Qt::NoPen);
        p->setBrush(t.dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 12));
        p->drawRoundedRect(pill, 4, 4);
        p->setPen(t.muted);
        p->drawText(pill, Qt::AlignCenter, text);
        if (msg.is_revoked && msg.is_mine) {
            const QString link = QStringLiteral("重新编辑");
            p->setPen(t.accent);
            p->drawText(QRect(pill.right() + 4, pill.top(), 60, 24), Qt::AlignLeft | Qt::AlignVCenter,
                        link);
        }
        p->restore();
        return;
    }

    // avatar
    p->drawPixmap(l.avatar, renderAvatar(QString::fromStdString(msg.sender_id),
                                         QString::fromStdString(msg.sender_name), l.avatar.width()));

    if (!msg.is_mine && showSenderName && !msg.sender_name.empty()) {
        QFont f = opt.font;
        f.setPixelSize(11);
        p->setFont(f);
        p->setPen(t.subText);
        p->drawText(l.name, Qt::AlignLeft | Qt::AlignVCenter,
                    QString::fromStdString(msg.sender_name));
    }

    // bubble
    QPainterPath bubble;
    const qreal radius = 8;
    const QRectF br = l.bubble;
    bubble.addRoundedRect(br, radius, radius);
    const bool mine = msg.is_mine;
    QPainterPath tail;
    if (mine) {
        tail.moveTo(br.right() - 1, br.top() + 12);
        tail.lineTo(br.right() + 6, br.top() + 15);
        tail.lineTo(br.right() - 1, br.top() + 18);
    } else {
        tail.moveTo(br.left() + 1, br.top() + 12);
        tail.lineTo(br.left() - 6, br.top() + 15);
        tail.lineTo(br.left() + 1, br.top() + 18);
    }
    bubble.addPath(tail);
    p->setPen(Qt::NoPen);
    p->setBrush(mine ? t.bubbleMine : t.bubbleOther);
    p->drawPath(bubble);

    if (!msg.reply_to_uuid.empty() && !l.reply.isNull()) {
        p->save();
        QPainterPath rp;
        rp.addRoundedRect(l.reply, 4, 4);
        p->fillPath(rp, mine ? QColor(0, 0, 0, 18) : (t.dark ? QColor(255, 255, 255, 14)
                                                             : QColor(0, 0, 0, 10)));
        p->fillRect(QRect(l.reply.left(), l.reply.top() + 4, 2, l.reply.height() - 8), t.accent);
        QFont f = opt.font;
        f.setPixelSize(11);
        p->setFont(f);
        p->setPen(mine ? QColor(0, 0, 0, 130) : t.subText);
        QString preview = QString::fromStdString(msg.reply_preview);
        if (preview.isEmpty()) preview = QStringLiteral("[消息]");
        const QFontMetrics fm(f);
        p->drawText(l.reply.adjusted(8, 2, -6, -2), Qt::AlignLeft | Qt::AlignVCenter,
                    fm.elidedText(preview, Qt::ElideRight, l.reply.width() - 16));
        p->restore();
    }

    if (!msg.text.empty() && !l.text.isNull()) {
        QFont f = opt.font;
        f.setPixelSize(14);
        p->setFont(f);
        p->setPen(mine ? t.bubbleTextMine : t.bubbleTextOther);
        p->drawText(l.text, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                    QString::fromStdString(msg.text));
    }

    if (msg.has_attachment) {
        const auto& a = msg.attachment;
        if (a.is_image && !l.image.isNull()) {
            paintAttachmentImage(p, l.image, a, t);
        } else if (!l.attachment.isNull()) {
            paintFileCard(p, l.attachment, a, t, mine);
        }
    }

    if (mine) {
        QFont f = opt.font;
        f.setPixelSize(10);
        p->setFont(f);
        const QString status = QString::fromStdString(msg.send_status);
        if (status == "sending") {
            p->setPen(t.muted);
            p->drawText(l.status, Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("发送中…"));
        } else if (status == "failed") {
            p->setPen(t.danger);
            p->drawText(l.status, Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("发送失败"));
            p->drawPixmap(l.retry, iconPixmap(Icon::Retry, t.danger, 13));
        }
    }

    p->restore();
}

bool MessageItemDelegate::editorEvent(QEvent* event, QAbstractItemModel*, const QStyleOptionViewItem& opt,
                                      const QModelIndex& index) {
    if (!model_ || !index.isValid() || !onAction) return false;
    auto* me = dynamic_cast<QMouseEvent*>(event);
    if (!me) return false;
    const Message& msg = model_->at(index.row());
    const Layout l = layoutFor(msg, opt, index.row());
    const QPoint pos = me->position().toPoint() - opt.rect.topLeft();

    if (event->type() == QEvent::MouseButtonDblClick) {
        if (l.bubble.contains(pos) && !l.system && !l.attachment.contains(pos)) {
            onAction(msg, MsgAction::Reply);
            return true;
        }
        return false;
    }
    if (event->type() != QEvent::MouseButtonRelease || me->button() != Qt::LeftButton)
        return false;

    if (l.avatar.contains(pos)) {
        onAction(msg, MsgAction::Avatar);
        return true;
    }
    if (!l.retry.isNull() && l.retry.contains(pos)) {
        onAction(msg, MsgAction::Retry);
        return true;
    }
    if (msg.is_revoked && msg.is_mine) {
        const int pillY = 6 + (l.showTime ? 22 : 0);
        if (QRect(opt.rect.width() / 2 - 80, pillY, 200, 26).contains(pos)) {
            onAction(msg, MsgAction::Reedit);
            return true;
        }
        return false;
    }
    if (!l.attachment.isNull() && l.attachment.contains(pos)) {
        // Only the attachment card itself is actionable. Clicking elsewhere in
        // the bubble must never open a file.
        if (QString::fromStdString(msg.attachment.transfer_state).toLower() ==
            QStringLiteral("failed")) {
            onAction(msg, MsgAction::Retry);
        } else if (msg.attachment.is_image) {
            onAction(msg, MsgAction::Image);
        } else {
            onAction(msg, MsgAction::File);
        }
        return true;
    }
    if (l.bubble.contains(pos)) {
        onAction(msg, MsgAction::None);
        return false;
    }
    return false;
}

} // namespace lanwechat::ui
