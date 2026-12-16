#include "providers.hpp"

#include "app_util.hpp"
#include "icon_renderer.hpp"

#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRegularExpression>

namespace lw {

AvatarStore& AvatarStore::instance() {
    static AvatarStore store;
    return store;
}

void AvatarStore::setUser(const QString& id, const QString& spec, const QString& name) {
    const QString key = id.trimmed();
    if (key.isEmpty()) return;
    if (spec.trimmed().isEmpty()) specs_.remove(key);
    else specs_.insert(key, spec.trimmed());
    if (!name.trimmed().isEmpty()) names_.insert(key, name.trimmed());
    ++generation_;
}

void AvatarStore::setName(const QString& id, const QString& name) {
    const QString key = id.trimmed();
    if (key.isEmpty() || name.trimmed().isEmpty()) return;
    names_.insert(key, name.trimmed());
    ++generation_;
}

void AvatarStore::setGroup(const QString& convId, const QString& name, const QStringList& memberIds) {
    if (name.trimmed().isEmpty()) names_.insert(convId, convId);
    else names_.insert(convId, name.trimmed());
    groups_.insert(convId, memberIds);
    ++generation_;
}

QString AvatarStore::spec(const QString& id) const { return specs_.value(id.trimmed()); }
QString AvatarStore::name(const QString& id) const { return names_.value(id.trimmed()); }
QStringList AvatarStore::groupMembers(const QString& convId) const {
    return groups_.value(convId);
}

static QPixmap loadRawAvatarSpec(const QString& spec) {
    const QString s = spec.trimmed();
    if (s.isEmpty()) return {};
    if (s.startsWith(QStringLiteral("preset:"))) {
        for (const auto& p : presetAvatars()) {
            if (p.id == s) {
                QPixmap pm(p.resourcePath);
                if (!pm.isNull()) return pm;
            }
        }
        return {};
    }
    if (s.startsWith(QStringLiteral("data:image/"), Qt::CaseInsensitive)) {
        const int comma = s.indexOf(QLatin1Char(','));
        if (comma > 0) {
            QImage img;
            if (img.loadFromData(QByteArray::fromBase64(s.mid(comma + 1).toLatin1()))) {
                return QPixmap::fromImage(img);
            }
        }
        return {};
    }
    if (QFileInfo::exists(s)) {
        QPixmap pm(s);
        if (!pm.isNull()) return pm;
    }
    return {};
}

static QPixmap circularPixmap(const QPixmap& src, int size) {
    if (src.isNull() || size <= 0) return {};
    const QPixmap scaled = src.scaled(size, size, Qt::KeepAspectRatioByExpanding,
                                      Qt::SmoothTransformation);
    const QPixmap cropped = scaled.copy((scaled.width() - size) / 2, (scaled.height() - size) / 2,
                                        size, size);
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addEllipse(QRectF(0, 0, size, size));
    p.setClipPath(clip);
    p.drawPixmap(0, 0, cropped);
    return out;
}

static QPixmap renderUserAvatar(const QString& id, const QString& name, bool dark, int size) {
    const QString spec = AvatarStore::instance().spec(id);
    if (!spec.isEmpty()) {
        const QPixmap raw = loadRawAvatarSpec(spec);
        const QPixmap out = circularPixmap(raw, size);
        if (!out.isNull()) return out;
    }
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor("#333336") : QColor("#E9E9ED"));
    p.drawEllipse(QRectF(0.5, 0.5, size - 1.0, size - 1.0));
    QFont f;
    f.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI")});
    f.setPixelSize(qMax(9, int(size * 0.4)));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(dark ? QColor("#F5F5F7") : QColor("#1D1D1F"));
    const QString nm = name.trimmed().isEmpty() ? id : name;
    p.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, initialsFor(nm));
    return pm;
}

static QPixmap renderGroupAvatar(const QString& convId, bool dark, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath circle;
    circle.addEllipse(QRectF(0.5, 0.5, size - 1.0, size - 1.0));
    p.fillPath(circle, dark ? QColor("#333336") : QColor("#E9E9ED"));
    p.setClipPath(circle);

    QStringList members = AvatarStore::instance().groupMembers(convId);
    if (members.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(dark ? QColor("#A1A1A6") : QColor("#7A7A7A"));
        const qreal r = size * 0.22;
        p.drawEllipse(QPointF(size * 0.5, size * 0.44), r, r);
        QPainterPath body;
        body.addEllipse(QRectF(size * 0.22, size * 0.62, size * 0.56, size * 0.42));
        p.drawPath(body);
        return pm;
    }
    const int n = qMin(members.size(), 4);
    auto cell = [&](int idx, const QRectF& r) {
        const QString uid = members.at(idx);
        QPixmap av = renderUserAvatar(uid, AvatarStore::instance().name(uid), dark,
                                      qMax(12, int(qMax(r.width(), r.height()))));
        p.drawPixmap(r.topLeft(), av);
    };
    if (n == 1) {
        cell(0, QRectF(0, 0, size, size));
    } else if (n == 2) {
        const qreal h = size / 2.0;
        cell(0, QRectF(0, 0, h, size));
        cell(1, QRectF(h, 0, h, size));
    } else if (n == 3) {
        const qreal h = size / 2.0;
        cell(0, QRectF(0, 0, h, h));
        cell(1, QRectF(h, 0, h, h));
        cell(2, QRectF(0, h, h, h));
    } else {
        const qreal h = size / 2.0;
        cell(0, QRectF(0, 0, h, h));
        cell(1, QRectF(h, 0, h, h));
        cell(2, QRectF(0, h, h, h));
        cell(3, QRectF(h, h, h, h));
    }
    return pm;
}

IconImageProvider::IconImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage IconImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    QString path = id;
    const int q = path.indexOf(QLatin1Char('?'));
    if (q >= 0) path = path.left(q);
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.size() < 2) return {};
    const QString name = parts.at(0);
    const QString hex = parts.at(1);
    int px = requestedSize.isValid() && requestedSize.width() > 0 ? requestedSize.width() : 24;
    px = qBound(12, px * 2, 128);
    QImage img = icons::renderIcon(name, QColor(QStringLiteral("#") + hex), px);
    if (size) *size = img.size();
    return img;
}

AvatarImageProvider::AvatarImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage AvatarImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    QString path = id;
    const int q = path.indexOf(QLatin1Char('?'));
    if (q >= 0) path = path.left(q);
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    // Format: <revision>/<user|group>/<id...>
    int px = requestedSize.isValid() && requestedSize.height() > 0 ? requestedSize.height() : 64;
    px = qBound(16, px * 2, 256);
    if (parts.size() < 3) {
        QPixmap empty = renderUserAvatar(QString(), QString(), false, px);
        if (size) *size = empty.size();
        return empty.toImage();
    }
    const bool dark = parts.at(0).startsWith(QLatin1Char('d'));
    const QString kind = parts.at(1);
    const QString key = parts.mid(2).join(QLatin1Char('/'));
    QPixmap pm;
    if (kind == QStringLiteral("spec")) {
        const QPixmap raw = loadRawAvatarSpec(key);
        pm = circularPixmap(raw, px);
    } else if (kind == QStringLiteral("group")) {
        pm = renderGroupAvatar(key, dark, px);
    } else {
        pm = renderUserAvatar(key, AvatarStore::instance().name(key), dark, px);
    }
    if (size) *size = pm.size();
    return pm.toImage();
}

} // namespace lw
