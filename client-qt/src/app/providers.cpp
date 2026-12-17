#include "providers.hpp"
#include "app_util.hpp"
#include "icon_renderer.hpp"

#include <QFileInfo>
#include <QFont>
#include <QMutexLocker>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>

namespace lw {

AvatarStore& AvatarStore::instance() {
    static AvatarStore store;
    return store;
}

void AvatarStore::setUser(const QString& id, const QString& spec, const QString& name) {
    const QString key = id.trimmed();
    if (key.isEmpty()) return;
    QMutexLocker lock(&mutex_);
    if (spec.trimmed().isEmpty()) specs_.remove(key);
    else specs_.insert(key, spec.trimmed());
    if (!name.trimmed().isEmpty()) names_.insert(key, name.trimmed());
    ++generation_;
}

void AvatarStore::setName(const QString& id, const QString& name) {
    const QString key = id.trimmed();
    if (key.isEmpty() || name.trimmed().isEmpty()) return;
    QMutexLocker lock(&mutex_);
    names_.insert(key, name.trimmed());
    ++generation_;
}

void AvatarStore::setGroup(const QString& convId, const QString& name, const QStringList& memberIds) {
    QMutexLocker lock(&mutex_);
    if (name.trimmed().isEmpty()) names_.insert(convId, convId);
    else names_.insert(convId, name.trimmed());
    groups_.insert(convId, memberIds);
    ++generation_;
}

QString AvatarStore::spec(const QString& id) const {
    QMutexLocker lock(&mutex_);
    return specs_.value(id.trimmed());
}

QString AvatarStore::name(const QString& id) const {
    QMutexLocker lock(&mutex_);
    return names_.value(id.trimmed());
}

QStringList AvatarStore::groupMembers(const QString& convId) const {
    QMutexLocker lock(&mutex_);
    return groups_.value(convId);
}

int AvatarStore::generation() const {
    QMutexLocker lock(&mutex_);
    return generation_;
}

static QImage loadRawAvatarSpec(const QString& spec) {
    const QString s = spec.trimmed();
    if (s.isEmpty()) return {};
    if (s.startsWith(QStringLiteral("preset:"))) {
        for (const auto& p : presetAvatars()) {
            if (p.id == s) {
                QImage img(p.resourcePath);
                if (!img.isNull()) return img;
            }
        }
        return {};
    }
    if (s.startsWith(QStringLiteral("data:image/"), Qt::CaseInsensitive)) {
        const int comma = s.indexOf(QLatin1Char(','));
        if (comma > 0) {
            QImage img;
            if (img.loadFromData(QByteArray::fromBase64(s.mid(comma + 1).toLatin1()))) {
                return img;
            }
        }
        return {};
    }
    if (QFileInfo::exists(s)) {
        QImage img(s);
        if (!img.isNull()) return img;
    }
    return {};
}

static QImage circularImage(const QImage& src, int size) {
    if (src.isNull() || size <= 0) return {};
    const QImage scaled = src.scaled(size, size, Qt::KeepAspectRatioByExpanding,
                                     Qt::SmoothTransformation);
    const QImage cropped = scaled.copy((scaled.width() - size) / 2, (scaled.height() - size) / 2,
                                       size, size);
    QImage out(size, size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addEllipse(QRectF(0, 0, size, size));
    p.setClipPath(clip);
    p.drawImage(0, 0, cropped);
    return out;
}

static QImage renderUserAvatar(const QString& id, const QString& name, bool dark, int size) {
    const QString spec = AvatarStore::instance().spec(id);
    if (!spec.isEmpty()) {
        const QImage raw = loadRawAvatarSpec(spec);
        const QImage out = circularImage(raw, size);
        if (!out.isNull()) return out;
    }
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor("#333336") : QColor("#E9E9ED"));
    p.drawEllipse(QRectF(0.5, 0.5, size - 1.0, size - 1.0));
    QFont f;
    f.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI"),
                   QStringLiteral("PingFang SC"), QStringLiteral("Noto Sans CJK SC")});
    f.setPixelSize(qMax(9, int(size * 0.4)));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(dark ? QColor("#F5F5F7") : QColor("#1D1D1F"));
    const QString nm = name.trimmed().isEmpty() ? id : name;
    p.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, initialsFor(nm));
    return img;
}

static QImage renderGroupAvatar(const QString& convId, bool dark, int size) {
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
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
        return img;
    }
    const int n = qMin(members.size(), 4);
    auto cell = [&](int idx, const QRectF& r) {
        const QString uid = members.at(idx);
        QImage av = renderUserAvatar(uid, AvatarStore::instance().name(uid), dark,
                                     qMax(12, int(qMax(r.width(), r.height()))));
        p.drawImage(r.topLeft(), av);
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
    return img;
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
    const bool dark = !parts.isEmpty() && parts.at(0).startsWith(QLatin1Char('d'));
    if (parts.size() < 3) {
        QImage empty = renderUserAvatar(QString(), QString(), dark, px);
        if (size) *size = empty.size();
        return empty;
    }
    const QString kind = parts.at(1);
    const QString key = parts.mid(2).join(QLatin1Char('/'));
    QImage img;
    if (kind == QStringLiteral("spec")) {
        const QImage raw = loadRawAvatarSpec(key);
        img = circularImage(raw, px);
    } else if (kind == QStringLiteral("group")) {
        img = renderGroupAvatar(key, dark, px);
    } else {
        img = renderUserAvatar(key, AvatarStore::instance().name(key), dark, px);
    }
    if (img.isNull()) img = renderUserAvatar(QString(), QString(), dark, px);
    if (size) *size = img.size();
    return img;
}

} // namespace lw
