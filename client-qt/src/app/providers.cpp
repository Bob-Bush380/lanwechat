#include "providers.hpp"
#include "app_util.hpp"
#include "icon_renderer.hpp"

#include <QFileInfo>
#include <QFont>
#include <QLinearGradient>
#include <QMutexLocker>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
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

struct AvatarGradient {
    const char* topLeft;
    const char* bottomRight;
};

// Deterministic gradient fallback avatar derived from display name / id:
// rich, harmonious tones paired with crisp pure-white initials (never harsh yellow or muddy gray).
static AvatarGradient avatarGradientFor(const QString& seed) {
    static const AvatarGradient kGradients[] = {
        {"#3B82F6", "#1D4ED8"}, // ocean blue
        {"#10B981", "#047857"}, // emerald
        {"#6366F1", "#4338CA"}, // indigo
        {"#F43F5E", "#BE123C"}, // coral rose
        {"#14B8A6", "#0F766E"}, // teal
        {"#8B5CF6", "#6D28D9"}, // violet
        {"#EA7C24", "#C2410C"}, // warm amber
        {"#0EA5E9", "#0369A1"}, // sky cyan
        {"#C026D3", "#86198F"}, // berry plum
        {"#64748B", "#334155"}, // slate steel
        {"#22A06B", "#166534"}, // mint pine
        {"#E15A87", "#9D174D"}, // dusty rose
    };
    const QString key = seed.trimmed().isEmpty() ? QStringLiteral("?") : seed.trimmed();
    uint32_t h = 2166136261u;
    for (const QChar ch : key) {
        h ^= static_cast<uint32_t>(ch.unicode());
        h *= 16777619u;
    }
    const int n = int(sizeof(kGradients) / sizeof(kGradients[0]));
    return kGradients[h % uint32_t(n)];
}

static void paintAvatarBackdrop(QPainter& p, const QRectF& rect, qreal radius,
                                const AvatarGradient& g) {
    QPainterPath shape;
    shape.addRoundedRect(rect, radius, radius);
    QLinearGradient grad(rect.topLeft(), rect.bottomRight());
    grad.setColorAt(0.0, QColor(QString::fromLatin1(g.topLeft)));
    grad.setColorAt(1.0, QColor(QString::fromLatin1(g.bottomRight)));
    p.fillPath(shape, grad);

    // Subtle top-left soft glow echoing the preset avatar series.
    p.save();
    p.setClipPath(shape);
    QRadialGradient sheen(QPointF(rect.left() + rect.width() * 0.24,
                                  rect.top() + rect.height() * 0.2),
                          rect.width() * 0.72);
    sheen.setColorAt(0.0, QColor(255, 255, 255, 42));
    sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(rect, sheen);
    p.restore();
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
    Q_UNUSED(dark);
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
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setPen(Qt::NoPen);
    const QString nm = name.trimmed().isEmpty() ? id : name;
    // Seed by display name so the settings preview ("__draft__") and the real
    // account avatar share the same fallback gradient.
    const AvatarGradient g = avatarGradientFor(nm.trimmed().isEmpty() ? id : nm);
    const qreal r = avatarRadius(size);
    paintAvatarBackdrop(p, QRectF(0.5, 0.5, size - 1.0, size - 1.0), r, g);

    const QString label = initialsFor(nm);
    QFont f;
    f.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("Microsoft YaHei UI"),
                   QStringLiteral("Noto Sans CJK SC"), QStringLiteral("Noto Sans")});
    f.setPixelSize(qMax(9, int(size * (label.size() >= 2 ? 0.36 : 0.42))));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(QColor(255, 255, 255, 248));
    p.drawText(QRectF(0, -size * 0.012, size, size), Qt::AlignCenter, label);
    return img;
}

static QImage renderGroupAvatar(const QString& convId, bool dark, int size) {
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath shape;
    const qreal r = avatarRadius(size);
    const QRectF bounds(0.5, 0.5, size - 1.0, size - 1.0);
    shape.addRoundedRect(bounds, r, r);
    const AvatarGradient g = avatarGradientFor(convId.isEmpty() ? QStringLiteral("group") : convId);
    paintAvatarBackdrop(p, bounds, r, g);
    p.setClipPath(shape);

    QStringList members = AvatarStore::instance().groupMembers(convId);
    if (members.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 240));
        const qreal r2 = size * 0.2;
        p.drawEllipse(QPointF(size * 0.5, size * 0.42), r2, r2);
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
