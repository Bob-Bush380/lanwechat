#include "app_util.hpp"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFont>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>

namespace lw {

QString formatSessionTime(qint64 ms) {
    if (ms <= 0) return {};
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate today = QDate::currentDate();
    if (dt.date() == today) return dt.toString(QStringLiteral("HH:mm"));
    if (dt.date() == today.addDays(-1)) return QStringLiteral("昨天");
    if (dt.date() > today.addDays(-7)) {
        static const QStringList kWeekdays = {
            QStringLiteral("周一"), QStringLiteral("周二"), QStringLiteral("周三"),
            QStringLiteral("周四"), QStringLiteral("周五"), QStringLiteral("周六"),
            QStringLiteral("周日")};
        return kWeekdays[dt.date().dayOfWeek() - 1];
    }
    if (dt.date().year() == today.year()) return dt.toString(QStringLiteral("M月d日"));
    return dt.toString(QStringLiteral("yyyy/M/d"));
}

QString formatMessageTime(qint64 ms) {
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate today = QDate::currentDate();
    if (dt.date() == today) return dt.toString(QStringLiteral("HH:mm"));
    if (dt.date() == today.addDays(-1))
        return QStringLiteral("昨天 ") + dt.toString(QStringLiteral("HH:mm"));
    if (dt.date().year() == today.year()) return dt.toString(QStringLiteral("M月d日 HH:mm"));
    return dt.toString(QStringLiteral("yyyy年M月d日 HH:mm"));
}

QString formatFileSize(quint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024ull * 1024) return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024ull * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(bytes / 1024.0 / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / 1024.0 / 1024.0 / 1024.0, 0, 'f', 2);
}

QString initialsFor(const QString& name) {
    const QString t = name.trimmed();
    if (t.isEmpty()) return QStringLiteral("?");
    const QChar first = t.at(0);
    if (first.script() == QChar::Script_Han || first.script() == QChar::Script_Hiragana ||
        first.script() == QChar::Script_Katakana) {
        return t.left(1);
    }
    const QStringList parts =
        t.split(QRegularExpression(QStringLiteral("[\\s_\\-.]+")), Qt::SkipEmptyParts);
    if (parts.size() >= 2) return (parts[0].left(1) + parts[1].left(1)).toUpper();
    return t.left(1).toUpper();
}

QString displayNameForContact(const QString& nickname, const QString& remark, const QString& userId) {
    QString name = remark.trimmed().isEmpty() ? nickname.trimmed() : remark.trimmed();
    if (name.isEmpty()) name = userId.trimmed();
    return name;
}

const QVector<PresetAvatar>& presetAvatars() {
    static const QVector<PresetAvatar> kPresets = {
        {QStringLiteral("preset:01"), QStringLiteral("碧海蓝鲸"), QStringLiteral(":/avatars/avatar_01.png")},
        {QStringLiteral("preset:02"), QStringLiteral("绯红晴空"), QStringLiteral(":/avatars/avatar_02.png")},
        {QStringLiteral("preset:03"), QStringLiteral("森屿青松"), QStringLiteral(":/avatars/avatar_03.png")},
        {QStringLiteral("preset:04"), QStringLiteral("琥珀暖阳"), QStringLiteral(":/avatars/avatar_04.png")},
        {QStringLiteral("preset:05"), QStringLiteral("暮紫星云"), QStringLiteral(":/avatars/avatar_05.png")},
        {QStringLiteral("preset:06"), QStringLiteral("薄荷微风"), QStringLiteral(":/avatars/avatar_06.png")},
        {QStringLiteral("preset:07"), QStringLiteral("珊瑚海湾"), QStringLiteral(":/avatars/avatar_07.png")},
        {QStringLiteral("preset:08"), QStringLiteral("极光靛蓝"), QStringLiteral(":/avatars/avatar_08.png")},
        {QStringLiteral("preset:09"), QStringLiteral("松石几何"), QStringLiteral(":/avatars/avatar_09.png")},
        {QStringLiteral("preset:10"), QStringLiteral("蜜桃日落"), QStringLiteral(":/avatars/avatar_10.png")},
        {QStringLiteral("preset:11"), QStringLiteral("雪岭冷灰"), QStringLiteral(":/avatars/avatar_11.png")},
        {QStringLiteral("preset:12"), QStringLiteral("金橘秋叶"), QStringLiteral(":/avatars/avatar_12.png")},
        {QStringLiteral("preset:13"), QStringLiteral("绀青夜航"), QStringLiteral(":/avatars/avatar_13.png")},
        {QStringLiteral("preset:14"), QStringLiteral("樱粉云朵"), QStringLiteral(":/avatars/avatar_14.png")},
        {QStringLiteral("preset:15"), QStringLiteral("翡翠山峦"), QStringLiteral(":/avatars/avatar_15.png")},
        {QStringLiteral("preset:16"), QStringLiteral("云端白鹤"), QStringLiteral(":/avatars/avatar_16.png")},
    };
    return kPresets;
}

QString encodeAvatarImage(const QImage& image) {
    if (image.isNull()) return {};
    const int edge = qMin(image.width(), image.height());
    const int x = (image.width() - edge) / 2;
    const int y = (image.height() - edge) / 2;
    QImage square = image.copy(x, y, edge, edge)
                        .scaled(128, 128, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_RGBA8888);
    QByteArray pngBytes;
    {
        QBuffer buf(&pngBytes);
        buf.open(QIODevice::WriteOnly);
        square.save(&buf, "PNG");
    }
    if (!pngBytes.isEmpty()) {
        const QString pngUri =
            QStringLiteral("data:image/png;base64,") + QString::fromLatin1(pngBytes.toBase64());
        if (pngUri.toUtf8().size() <= 96 * 1024) return pngUri;
    }
    for (int quality : {88, 76, 62}) {
        QByteArray jpgBytes;
        QBuffer buf(&jpgBytes);
        buf.open(QIODevice::WriteOnly);
        square.convertToFormat(QImage::Format_RGB888).save(&buf, "JPEG", quality);
        const QString jpgUri =
            QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(jpgBytes.toBase64());
        if (jpgUri.toUtf8().size() <= 96 * 1024) return jpgUri;
    }
    return {};
}

QPixmap appLogoPixmap(int size) {
    const int px = qMax(8, size);
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(px / 64.0, px / 64.0);

    QPainterPath squircle;
    squircle.addRoundedRect(QRectF(2, 2, 60, 60), 15.0, 15.0);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0066CC"));
    p.drawPath(squircle);

    QPainterPath bubble;
    bubble.addRoundedRect(QRectF(13, 16, 38, 27), 13, 13);
    QPainterPath tail;
    tail.moveTo(19, 39);
    tail.lineTo(17, 49);
    tail.lineTo(28, 42);
    tail.closeSubpath();
    bubble = bubble.united(tail);
    p.setBrush(QColor("#FFFFFF"));
    p.drawPath(bubble);

    p.setBrush(QColor("#0066CC"));
    for (qreal x : {23.5, 32.0, 40.5}) p.drawEllipse(QPointF(x, 29.5), 2.5, 2.5);
    return pm;
}

QIcon appLogoIcon() {
    QIcon icon;
    for (int sz : {16, 24, 32, 48, 64, 128}) icon.addPixmap(appLogoPixmap(sz));
    return icon;
}

QIcon unreadTrayIcon() {
    QPixmap pm = appLogoPixmap(32);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int r = qMax(4, pm.width() / 5);
    const QRectF badge(pm.width() - 2 * r - 1, pm.height() - 2 * r - 1, 2 * r, 2 * r);
    p.setPen(QPen(Qt::white, 1.5));
    p.setBrush(QColor("#D70015"));
    p.drawEllipse(badge);
    return QIcon(pm);
}

QString attachmentErrorCode(const QString& raw) {
    const QString trimmed = raw.trimmed();
    const QChar bar = QLatin1Char('|');
    const int sep = trimmed.indexOf(bar);
    const QString head = (sep >= 0 ? trimmed.left(sep) : trimmed).trimmed();
    static const char* const codes[] = {"FILE_EXPIRED", "FILE_NOT_FOUND", "FILE_QUOTA_EXCEEDED"};
    for (const char* c : codes) {
        if (head == QLatin1String(c)) return QString::fromLatin1(c);
    }
    // Fallback for legacy/raw transport strings that embed the code token.
    for (const char* c : codes) {
        if (trimmed.contains(QLatin1String(c))) return QString::fromLatin1(c);
    }
    return {};
}

QString attachmentErrorMessage(const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return QStringLiteral("未知错误");
    const int sep = trimmed.indexOf(QLatin1Char('|'));
    if (sep >= 0) {
        const QString msg = trimmed.mid(sep + 1).trimmed();
        if (!msg.isEmpty()) return msg;
    }
    const QString code = attachmentErrorCode(trimmed);
    if (code == QLatin1String("FILE_EXPIRED"))
        return QStringLiteral("该文件已超过服务器 7 天保留期，无法下载，可请发送方重新发送或从本地归档恢复");
    if (code == QLatin1String("FILE_NOT_FOUND"))
        return QStringLiteral("文件不存在或已被服务器清理");
    if (code == QLatin1String("FILE_QUOTA_EXCEEDED"))
        return QStringLiteral("服务器附件存储配额已超限，请稍后重试或清理旧文件");
    return trimmed;
}

QPixmap renderFileBadge(const QString& fileName, int w, int h, bool dark) {
    QPixmap pm(qMax(8, w), qMax(8, h));
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QString ext = QFileInfo(fileName).suffix().toUpper();
    const qreal fold = qMin(w, h) * 0.24;
    QPainterPath doc;
    doc.moveTo(0.5, 0.5);
    doc.lineTo(w - fold - 1, 0.5);
    doc.lineTo(w - 1.5, fold + 1);
    doc.lineTo(w - 1.5, h - 3.5);
    doc.quadTo(w - 1.5, h - 0.5, w - 3.5, h - 0.5);
    doc.lineTo(2.5, h - 0.5);
    doc.quadTo(0.5, h - 0.5, 0.5, h - 2.5);
    doc.closeSubpath();
    p.setPen(QPen(dark ? QColor("#3A3A3C") : QColor("#D2D2D7"), 1));
    p.setBrush(dark ? QColor("#272729") : QColor("#FFFFFF"));
    p.drawPath(doc);
    const QString label = ext.isEmpty() ? QStringLiteral("FILE") : ext.left(4);
    QFont f;
    f.setFamilies({QStringLiteral("Inter"), QStringLiteral("Segoe UI")});
    f.setPixelSize(qMax(8, h / 4));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(QColor("#0066CC"));
    p.drawText(QRectF(1, h * 0.42, w - 2, h * 0.46), Qt::AlignCenter, label);
    return pm;
}

} // namespace lw
