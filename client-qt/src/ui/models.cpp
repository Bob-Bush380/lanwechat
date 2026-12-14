#include "models.hpp"
#include "ui_common.hpp"

#include <QApplication>
#include <QDateTime>
#include <QEvent>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QtMath>
#include <algorithm>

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
    return QSize(256, 64);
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

    const QRect r = opt.rect.adjusted(6, 2, -6, -2);
    QColor rowBg = t.panelBg;
    if (opt.state & QStyle::State_Selected) {
        rowBg = t.selectedBg;
        p->setBrush(rowBg);
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(r, 6, 6);
    } else if (opt.state & QStyle::State_MouseOver) {
        rowBg = t.hoverBg;
        p->setBrush(rowBg);
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(r, 6, 6);
    } else if (pinned) {
        rowBg = t.dark ? QColor("#242424") : QColor("#ECECEC");
        p->setBrush(rowBg);
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(r, 6, 6);
    }

    const int av = 40;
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

    if (unread > 0) {
        if (muted) {
            const QRect dot(avRect.right() - 4, avRect.top() - 3, 9, 9);
            p->setPen(QPen(rowBg, 1.5));
            p->setBrush(t.badge);
            p->drawEllipse(dot);
        } else {
            const QString txt = unread > 99 ? QStringLiteral("99+") : QString::number(unread);
            QFont bf = opt.font;
            bf.setPixelSize(10);
            bf.setWeight(QFont::Medium);
            p->setFont(bf);
            const int bw = qMax(16, QFontMetrics(bf).horizontalAdvance(txt) + 8);
            const QRect badge(avRect.right() - bw / 2, avRect.top() - 5, bw, 16);
            p->setPen(QPen(rowBg, 1.5));
            p->setBrush(t.badge);
            p->drawRoundedRect(badge, 8, 8);
            p->setPen(Qt::white);
            p->drawText(badge, Qt::AlignCenter, txt);
        }
    }

    const int textLeft = avRect.right() + 10;
    const QRect titleRect(textLeft, r.top() + 9, r.right() - textLeft - 56, 20);
    QFont f = opt.font;
    f.setPixelSize(14);
    f.setWeight(QFont::Normal);
    p->setFont(f);
    p->setPen(t.text);
    const QFontMetrics fm(f);
    p->drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter,
                fm.elidedText(title, Qt::ElideRight, titleRect.width()));

    int previewLeft = textLeft;
    QFont pf = opt.font;
    pf.setPixelSize(12);
    pf.setWeight(QFont::Normal);
    const QFontMetrics pfm(pf);
    if (!draft.isEmpty()) {
        p->setFont(pf);
        p->setPen(t.danger);
        const QString tag = QStringLiteral("[草稿]");
        const int tw = pfm.horizontalAdvance(tag) + 2;
        p->drawText(QRect(previewLeft, r.top() + 33, tw, 18), Qt::AlignLeft | Qt::AlignVCenter, tag);
        previewLeft += tw + 3;
    }
    p->setFont(pf);
    p->setPen(t.subText);
    const QString shown = draft.isEmpty() ? preview : draft;
    const int previewRightPad = muted ? 26 : 8;
    const int previewWidth = qMax(20, r.right() - previewRightPad - previewLeft);
    p->drawText(QRect(previewLeft, r.top() + 33, previewWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
                pfm.elidedText(shown, Qt::ElideRight, previewWidth));

    if (muted) {
        p->drawPixmap(r.right() - 22, r.top() + 35,
                      iconPixmap(Icon::Mute, t.muted, 13, qApp->devicePixelRatio()));
    }

    QFont tf = opt.font;
    tf.setPixelSize(11);
    p->setFont(tf);
    p->setPen(t.muted);
    p->drawText(QRect(r.right() - 62, r.top() + 10, 54, 16), Qt::AlignRight | Qt::AlignVCenter, time);

    p->restore();
}

// ---------- Message delegate ----------

static QPainterPath buildBubblePath(const QRectF& br, qreal radius, bool mine) {
    QPainterPath p;
    p.addRoundedRect(br, radius, radius);
    QPainterPath tail;
    const qreal ty = qMin(br.top() + 13.0, br.bottom() - 10.0);
    if (mine) {
        tail.moveTo(br.right() - 0.5, ty);
        tail.lineTo(br.right() + 5.5, ty + 4.5);
        tail.lineTo(br.right() - 0.5, ty + 9.0);
    } else {
        tail.moveTo(br.left() + 0.5, ty);
        tail.lineTo(br.left() - 5.5, ty + 4.5);
        tail.lineTo(br.left() + 0.5, ty + 9.0);
    }
    tail.closeSubpath();
    return p.united(tail);
}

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
    if (l.showTime) y += 26;

    if (l.system) {
        l.height = y + 28 + 8;
        l.bubble = QRect(0, y, w, 28);
        return l;
    }

    const int margin = 20;
    const int av = 36;
    const int gap = 10;
    const int maxBubble = qMin(480, static_cast<int>(w * 0.62));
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
        replyH = 34;
        replyW = qMin(maxTextW, 170);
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
                const double scale = qMin(240.0 / a.width, 240.0 / a.height);
                iw = qMax(88, static_cast<int>(a.width * scale));
                ih = qMax(68, static_cast<int>(a.height * scale));
            }
            attachW = iw;
            attachH = ih;
        } else {
            const int cardW = qMin(312, maxBubble);
            const int tw = qMax(100, cardW - 76);
            QFont fnFont = opt.font;
            fnFont.setPixelSize(13);
            fnFont.setWeight(QFont::Medium);
            const QFontMetrics fnFm(fnFont);
            const QString fileName = QString::fromStdString(msg.attachment.file_name);
            const QRect fnRect = fnFm.boundingRect(
                QRect(0, 0, tw, 1000), Qt::TextWordWrap | Qt::TextWrapAnywhere, fileName);
            const QString st = QString::fromStdString(msg.attachment.transfer_state).toLower();
            const bool showBar =
                (st == QStringLiteral("preparing") || st == QStringLiteral("active") ||
                 st == QStringLiteral("pending") || st == QStringLiteral("paused")) &&
                msg.attachment.total_bytes > 0;
            attachW = cardW;
            attachH = qMax(82, 14 + fnRect.height() + 10 + 18 + (showBar ? 14 : 10));
        }
    }

    const bool standaloneImage = msg.has_attachment && isImage && textH == 0 && replyH == 0;
    const bool standaloneFile = msg.has_attachment && !isImage && textH == 0 && replyH == 0;

    const int contentW = qMax(textW, qMax(replyW, attachW));
    int bubbleW = contentW + 24;
    if (standaloneImage || standaloneFile) {
        bubbleW = attachW;
    } else {
        bubbleW = qMin(maxBubble, qMax(42, bubbleW));
    }

    int bubbleH = 18;
    if (standaloneImage || standaloneFile) {
        bubbleH = attachH;
    } else {
        if (textH > 0) bubbleH += textH;
        if (replyH > 0) bubbleH += replyH + (textH > 0 ? 6 : 0);
        if (attachH > 0) bubbleH += attachH + (textH > 0 || replyH > 0 ? 6 : 0);
        if (textH == 0 && replyH == 0 && attachH == 0) bubbleH = 36;
    }

    const int nameH = (!msg.is_mine && showSenderName && !msg.sender_name.empty()) ? 17 : 0;
    const int bubbleTop = y + nameH;
    const int sideX = msg.is_mine ? (w - margin - av - gap - bubbleW)
                                  : (margin + av + gap);
    l.avatar = QRect(msg.is_mine ? w - margin - av : margin, y, av, av);
    l.name = QRect(sideX, y - 1, bubbleW, 15);
    l.bubble = QRect(sideX, bubbleTop, bubbleW, bubbleH);

    if (standaloneImage || standaloneFile) {
        l.attachment = l.bubble;
        if (standaloneImage) l.image = l.attachment;
    } else {
        int cy = bubbleTop + 9;
        if (replyH > 0) {
            l.reply = QRect(sideX + 10, cy, bubbleW - 20, replyH);
            cy += replyH + 6;
        }
        if (textH > 0) {
            l.text = QRect(sideX + 12, cy, bubbleW - 24, textH);
            cy += textH + (attachH > 0 ? 6 : 0);
        }
        if (attachH > 0) {
            l.attachment = QRect(sideX + 10, cy, bubbleW - 20, attachH);
            if (isImage) l.image = l.attachment;
        }
    }
    if (msg.has_attachment && !isImage && !l.attachment.isNull()) {
        const QString st = QString::fromStdString(msg.attachment.transfer_state).toLower();
        if (st == QStringLiteral("preparing") || st == QStringLiteral("active") ||
            st == QStringLiteral("pending") || st == QStringLiteral("paused") ||
            st == QStringLiteral("failed")) {
            const bool showBar =
                (st == QStringLiteral("preparing") || st == QStringLiteral("active") ||
                 st == QStringLiteral("pending") || st == QStringLiteral("paused")) &&
                msg.attachment.total_bytes > 0;
            const int actionY = l.attachment.bottom() - (showBar ? 30 : 26);
            // Keep strictly inside the left text column (10px left of 38px badge at right - 52).
            l.fileAction = QRect(l.attachment.right() - 102, actionY, 40, 20);
        }
    }

    int bottom = bubbleTop + bubbleH;
    if (msg.is_mine) {
        l.status = QRect(sideX, bottom + 2, bubbleW, 15);
        l.retry = QRect(sideX + bubbleW - 16, bottom + 2, 15, 15);
        const QString st = QString::fromStdString(msg.send_status);
        if (st == "sending" || st == "failed") bottom += 17;
    }
    if (msg.is_revoked && msg.is_mine) {
        l.reedit = QRect(sideX + bubbleW + 8, bubbleTop + 6, 60, 18);
    }
    l.height = bottom + 10;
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
    p->setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addRoundedRect(rect, 6, 6);
    p->setClipPath(clip);
    QString path = QString::fromStdString(a.thumb_path);
    if (path.isEmpty()) path = QString::fromStdString(a.local_path);
    QPixmap pm;
    if (!path.isEmpty()) pm.load(path);
    const QString st = QString::fromStdString(a.transfer_state).toLower();
    if (!pm.isNull()) {
        const QPixmap scaled = pm.scaled(rect.size(), Qt::KeepAspectRatioByExpanding,
                                         Qt::SmoothTransformation);
        const QRect src((scaled.width() - rect.width()) / 2,
                        (scaled.height() - rect.height()) / 2, rect.width(), rect.height());
        p->drawPixmap(rect, scaled, src);
    } else {
        p->fillRect(rect, t.dark ? QColor("#2A2A2A") : QColor("#E4E4E4"));
        p->drawPixmap(rect.center() - QPoint(14, 14), iconPixmap(Icon::Image, t.muted, 28));
        if (st == QStringLiteral("preparing") || st == QStringLiteral("active") ||
            st == QStringLiteral("pending")) {
            p->setPen(t.accent);
            QFont f = p->font();
            f.setPixelSize(11);
            p->setFont(f);
            p->drawText(rect.adjusted(0, 0, 0, -8), Qt::AlignHCenter | Qt::AlignBottom,
                        QStringLiteral("传输中…"));
        }
    }
    const bool active = st == QStringLiteral("preparing") || st == QStringLiteral("active") ||
                        st == QStringLiteral("pending") || st == QStringLiteral("paused");
    if (active && a.total_bytes > 0) {
        const double ratio = qBound(0.0, a.transferred_bytes / double(a.total_bytes), 1.0);
        const int bh = 24;
        p->fillRect(QRect(rect.left(), rect.bottom() - bh, rect.width(), bh),
                    QColor(0, 0, 0, 120));
        p->setPen(Qt::white);
        QFont f = p->font();
        f.setPixelSize(11);
        p->setFont(f);
        const QString lbl = st == QStringLiteral("paused")
                                ? QStringLiteral("已暂停 %1%").arg(int(ratio * 100))
                                : QStringLiteral("%1%").arg(int(ratio * 100));
        p->drawText(QRect(rect.left(), rect.bottom() - bh, rect.width(), bh), Qt::AlignCenter, lbl);
    }
    if (st == QStringLiteral("failed")) {
        p->fillRect(rect, QColor(0, 0, 0, 100));
        p->drawPixmap(rect.center() - QPoint(16, 16),
                      iconPixmap(Icon::Retry, QColor("#FFFFFF"), 32));
    }
    p->setClipping(false);
    p->setPen(QPen(t.dark ? QColor(255, 255, 255, 22) : QColor(0, 0, 0, 20), 1));
    p->setBrush(Qt::NoBrush);
    p->drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
    p->restore();
}

static void paintFileCard(QPainter* p, const QRect& rect, const Attachment& a, const Theme& t,
                          bool mine, bool withTail) {
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    const QColor card = t.cardBg;
    const QColor edge = t.dark ? QColor(255, 255, 255, 14) : QColor(0, 0, 0, 18);
    const QRectF br = QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5);
    if (withTail) {
        const QPainterPath path = buildBubblePath(br, 6, mine);
        p->setPen(QPen(edge, 1));
        p->setBrush(card);
        p->drawPath(path);
    } else {
        p->setPen(QPen(edge, 1));
        p->setBrush(card);
        p->drawRoundedRect(br, 6, 6);
    }

    const QString st = QString::fromStdString(a.transfer_state).toLower();
    const bool showBar =
        (st == QStringLiteral("preparing") || st == QStringLiteral("active") ||
         st == QStringLiteral("pending") || st == QStringLiteral("paused")) &&
        a.total_bytes > 0;

    const QString fileName = QString::fromStdString(a.file_name);
    const QRect badgeRect(rect.right() - 52, rect.top() + 14, 38, 44);
    p->drawPixmap(badgeRect, renderFileBadge(fileName, 38, 44));

    const int tx = rect.left() + 14;
    const int tw = badgeRect.left() - tx - 10;
    QFont f = p->font();
    f.setPixelSize(13);
    f.setWeight(QFont::Medium);
    p->setFont(f);
    p->setPen(t.text);
    const int nameH = qMax(20, rect.height() - (showBar ? 46 : 42));
    p->drawText(QRect(tx, rect.top() + 14, tw, nameH),
                Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap | Qt::TextWrapAnywhere, fileName);

    f.setPixelSize(11);
    f.setWeight(QFont::Normal);
    p->setFont(f);
    const QFontMetrics sfm(f);

    QString state;
    QString actionText;
    QColor actionColor = t.accent;
    if (st == QStringLiteral("preparing")) {
        if (a.total_bytes > 0) {
            const int pct = int(100.0 * a.transferred_bytes / a.total_bytes);
            state = QStringLiteral("校验中 %1% · %2/%3")
                        .arg(pct)
                        .arg(formatFileSize(a.transferred_bytes), formatFileSize(a.total_bytes));
        } else {
            state = QStringLiteral("%1 · 校验中").arg(formatFileSize(a.file_size));
        }
        actionText = QStringLiteral("暂停");
    } else if (st == QStringLiteral("active") || st == QStringLiteral("pending")) {
        if (a.total_bytes > 0) {
            const int pct = int(100.0 * a.transferred_bytes / a.total_bytes);
            const QString dir = a.is_mine ? QStringLiteral("上传") : QStringLiteral("下载");
            state = QStringLiteral("%1 %2% · %3/%4")
                        .arg(dir)
                        .arg(pct)
                        .arg(formatFileSize(a.transferred_bytes), formatFileSize(a.total_bytes));
        } else {
            state = QStringLiteral("%1 · 准备中").arg(formatFileSize(a.file_size));
        }
        actionText = QStringLiteral("暂停");
    } else if (st == QStringLiteral("paused")) {
        if (a.total_bytes > 0) {
            const int pct = int(100.0 * a.transferred_bytes / a.total_bytes);
            state = QStringLiteral("已暂停 %1% · %2/%3")
                        .arg(pct)
                        .arg(formatFileSize(a.transferred_bytes), formatFileSize(a.total_bytes));
        } else {
            state = QStringLiteral("%1 · 已暂停").arg(formatFileSize(a.file_size));
        }
        actionText = QStringLiteral("继续");
    } else if (st == QStringLiteral("failed")) {
        state = QStringLiteral("%1 · 传输失败").arg(formatFileSize(a.file_size));
        actionText = QStringLiteral("重试");
        actionColor = t.danger;
    } else if (st == QStringLiteral("cancelled")) {
        state = QStringLiteral("%1 · 已取消").arg(formatFileSize(a.file_size));
    } else if (st == QStringLiteral("done") || st == QStringLiteral("completed") || st.isEmpty()) {
        state = a.is_mine ? formatFileSize(a.file_size)
                          : QStringLiteral("%1 · 已接收").arg(formatFileSize(a.file_size));
    } else {
        state = formatFileSize(a.file_size);
    }

    const int statusY = rect.bottom() - (showBar ? 29 : 25);
    const int textColRight = badgeRect.left() - 10;
    const int availStatusW = textColRight - tx - (actionText.isEmpty() ? 0 : 42);
    p->setPen(st == QStringLiteral("failed") ? t.danger : t.subText);
    p->drawText(QRect(tx, statusY, qMax(40, availStatusW), 18), Qt::AlignLeft | Qt::AlignVCenter,
                sfm.elidedText(state, Qt::ElideRight, qMax(40, availStatusW)));

    if (!actionText.isEmpty()) {
        QFont af = f;
        af.setWeight(QFont::Medium);
        p->setFont(af);
        p->setPen(actionColor);
        p->drawText(QRect(textColRight - 40, statusY, 40, 18),
                    Qt::AlignRight | Qt::AlignVCenter, actionText);
    }

    if (showBar) {
        const int barY = rect.bottom() - 8;
        const int barW = rect.right() - tx - 14;
        p->setPen(Qt::NoPen);
        p->setBrush(t.border);
        p->drawRoundedRect(QRect(tx, barY, barW, 4), 2.0, 2.0);
        p->setBrush(st == QStringLiteral("paused") ? t.muted : t.accent);
        const int pw = int(barW * qBound(0.0, a.transferred_bytes / double(a.total_bytes), 1.0));
        if (pw > 0) {
            p->drawRoundedRect(QRect(tx, barY, qMax(4, pw), 4), 2.0, 2.0);
        }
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

    const bool isHighlighted =
        !highlightUuid.isEmpty() && QString::fromStdString(msg.msg_uuid) == highlightUuid;
    if (isHighlighted) {
        p->fillRect(QRect(0, 0, opt.rect.width(), l.height),
                    t.dark ? QColor(7, 193, 96, 44) : QColor(7, 193, 96, 32));
    } else if (opt.state & QStyle::State_Selected) {
        p->fillRect(QRect(0, 0, opt.rect.width(), l.height),
                    t.dark ? QColor(255, 255, 255, 12) : QColor(0, 0, 0, 10));
    }

    if (l.showTime) {
        QFont f = opt.font;
        f.setPixelSize(11);
        p->setFont(f);
        p->setPen(t.muted);
        p->drawText(QRect(0, 6, opt.rect.width(), 18), Qt::AlignCenter,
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
        const int tw = fm.horizontalAdvance(text) + 16;
        const QRect pill((opt.rect.width() - tw) / 2, 6 + (l.showTime ? 26 : 0), tw, 22);
        p->setPen(Qt::NoPen);
        p->setBrush(t.dark ? QColor(255, 255, 255, 16) : QColor(0, 0, 0, 10));
        p->drawRoundedRect(pill, 4, 4);
        p->setPen(t.muted);
        p->drawText(pill, Qt::AlignCenter, text);
        if (msg.is_revoked && msg.is_mine) {
            const QString link = QStringLiteral("重新编辑");
            p->setPen(t.accent);
            p->drawText(QRect(pill.right() + 6, pill.top(), 60, 22), Qt::AlignLeft | Qt::AlignVCenter,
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

    const bool mine = msg.is_mine;
    const bool standaloneImage = msg.has_attachment && msg.attachment.is_image &&
                                 msg.text.empty() && msg.reply_to_uuid.empty();
    const bool standaloneFile = msg.has_attachment && !msg.attachment.is_image &&
                                msg.text.empty() && msg.reply_to_uuid.empty();

    if (standaloneImage) {
        paintAttachmentImage(p, l.image, msg.attachment, t);
    } else if (standaloneFile) {
        paintFileCard(p, l.attachment, msg.attachment, t, mine, true);
    } else {
        const QRectF br = QRectF(l.bubble).adjusted(0.5, 0.5, -0.5, -0.5);
        const QPainterPath bubble = buildBubblePath(br, 6, mine);
        const QColor borderCol = mine ? t.bubbleMine.darker(105)
                                      : (t.dark ? QColor("#363636") : QColor("#E6E6E6"));
        p->setPen(QPen(borderCol, 1));
        p->setBrush(mine ? t.bubbleMine : t.bubbleOther);
        p->drawPath(bubble);

        if (!msg.reply_to_uuid.empty() && !l.reply.isNull()) {
            p->save();
            QPainterPath rp;
            rp.addRoundedRect(l.reply, 4, 4);
            p->fillPath(rp, mine ? QColor(0, 0, 0, 16) : (t.dark ? QColor(255, 255, 255, 14)
                                                                 : QColor(0, 0, 0, 10)));
            p->fillRect(QRect(l.reply.left(), l.reply.top() + 4, 2, l.reply.height() - 8), t.accent);
            QFont f = opt.font;
            f.setPixelSize(11);
            p->setFont(f);
            p->setPen(mine ? (t.dark ? QColor(255, 255, 255, 190) : QColor(0, 0, 0, 140)) : t.subText);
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
                paintFileCard(p, l.attachment, a, t, mine, false);
            }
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
            p->drawText(l.status.adjusted(0, 0, -18, 0), Qt::AlignRight | Qt::AlignVCenter,
                        QStringLiteral("发送失败"));
            p->drawPixmap(l.retry, iconPixmap(Icon::Retry, t.danger, 13));
        }
    }

    if (isHighlighted) {
        QRect ringRect;
        if (standaloneImage && !l.image.isNull())
            ringRect = l.image;
        else if (standaloneFile && !l.attachment.isNull())
            ringRect = l.attachment;
        else if (!l.bubble.isNull())
            ringRect = l.bubble;
        if (!ringRect.isNull()) {
            p->save();
            p->setPen(QPen(t.accent, 2.0));
            p->setBrush(Qt::NoBrush);
            p->drawRoundedRect(QRectF(ringRect).adjusted(-1.5, -1.5, 1.5, 1.5), 8, 8);
            p->restore();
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
        const int pillY = 6 + (l.showTime ? 26 : 0);
        if (QRect(opt.rect.width() / 2 - 80, pillY, 200, 24).contains(pos)) {
            onAction(msg, MsgAction::Reedit);
            return true;
        }
        return false;
    }
    if (!l.attachment.isNull() && l.attachment.contains(pos)) {
        const QString st = QString::fromStdString(msg.attachment.transfer_state).toLower();
        if (!msg.attachment.is_image && !l.fileAction.isNull() && l.fileAction.contains(pos)) {
            if (st == QStringLiteral("preparing") || st == QStringLiteral("active") ||
                st == QStringLiteral("pending")) {
                onAction(msg, MsgAction::Pause);
                return true;
            }
            if (st == QStringLiteral("paused")) {
                onAction(msg, MsgAction::Resume);
                return true;
            }
            if (st == QStringLiteral("failed")) {
                onAction(msg, MsgAction::Retry);
                return true;
            }
        }
        if (st == QStringLiteral("failed")) {
            onAction(msg, MsgAction::Retry);
        } else if (!msg.attachment.is_image && st == QStringLiteral("paused")) {
            onAction(msg, MsgAction::Resume);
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
