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

static qreal avatarRadius(int size) {
    // Reference WeChat 4 style: sticker-like rounded square (~22% corner radius).
    return qMax<qreal>(4.0, size * 0.22);
}

// Deterministic "random" fallback avatar color derived from the account /
// conversation id: stable per user, varied across users instead of one gray.
static QColor avatarColorFor(const QString& seed) {
    // Bright, fresh pastel-leaning palette (never dark/muddy) cycled
    // deterministically by display name.
    static const char* kColors[] = {
        "#6C9BF5", // sky blue
        "#F2996E", // apricot
        "#5BC98C", // fresh green
        "#9B8AFB", // lavender
        "#F486A8", // pink
        "#4FC3D0", // aqua
        "#F2C14E", // sunny yellow
        "#7C8CF8", // periwinkle
        "#E88BBF", // orchid
        "#6FBF73", // leaf
        "#E9856B", // salmon
        "#5DA9E9", // ocean
    };
    const QString key = seed.trimmed().isEmpty() ? QStringLiteral("?") : seed.trimmed();
    uint32_t h = 2166136261u;
    for (const QChar ch : key) {
        h ^= static_cast<uint32_t>(ch.unicode());
        h *= 16777619u;
    }
    const int n = int(sizeof(kColors) / sizeof(kColors[0]));
    return QColor(QString::fromLatin1(kColors[h % uint32_t(n)]));
}

static QColor avatarTextColorFor(const QColor& bg) {
    // Pick readable ink on bright backgrounds (dark text) and white on deeper ones.
    const int y = qRound(0.299 * bg.red() + 0.587 * bg.green() + 0.114 * bg.blue());
    return y >= 140 ? QColor(31, 35, 41) : QColor(255, 255, 255);
}

static QImage roundedImage(const QImage& src, int size) {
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
    const qreal r = avatarRadius(size);
    clip.addRoundedRect(QRectF(0, 0, size, size), r, r);
    p.setClipPath(clip);
    p.drawImage(0, 0, cropped);
    return out;
}

static QImage renderUserAvatar(const QString& id, const QString& name, bool dark, int size) {
    const QString spec = AvatarStore::instance().spec(id);
    if (!spec.isEmpty()) {
        const QImage raw = loadRawAvatarSpec(spec);
        const QImage out = roundedImage(raw, size);
        if (!out.isNull()) return out;
    }
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    const QString nm = name.trimmed().isEmpty() ? id : name;
    // Seed by display name so the settings preview ("__draft__") and the real
    // account avatar share the same fallback color.
    const QColor bg = avatarColorFor(nm.trimmed().isEmpty() ? id : nm);
    p.setBrush(bg);
    const qreal r = avatarRadius(size);
    p.drawRoundedRect(QRectF(0.5, 0.5, size - 1.0, size - 1.0), r, r);
    QFont f;
    f.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("Microsoft YaHei UI"),
                   QStringLiteral("Noto Sans CJK SC"), QStringLiteral("Noto Sans")});
    f.setPixelSize(qMax(9, int(size * 0.4)));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(avatarTextColorFor(bg));
    p.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, initialsFor(nm));
    return img;
}

static QImage renderGroupAvatar(const QString& convId, bool dark, int size) {
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath shape;
    const qreal r = avatarRadius(size);
    shape.addRoundedRect(QRectF(0.5, 0.5, size - 1.0, size - 1.0), r, r);
    const QColor groupBg = avatarColorFor(convId.isEmpty() ? QStringLiteral("group") : convId);
    p.fillPath(shape, groupBg);
    p.setClipPath(shape);

    QStringList members = AvatarStore::instance().groupMembers(convId);
    if (members.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(avatarTextColorFor(groupBg));
        const qreal r2 = size * 0.22;
        p.drawEllipse(QPointF(size * 0.5, size * 0.44), r2, r2);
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
        img = roundedImage(raw, px);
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
